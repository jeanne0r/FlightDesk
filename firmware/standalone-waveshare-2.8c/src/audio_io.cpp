#include "audio_io.h"
#include "voice_level.h"
#include "speech_detector.h"
#include "remote_log.h"

#include <math.h>
#include <atomic>
#include <mbedtls/base64.h>

#include "driver/gpio.h"
#include "soc/soc.h"
#include "driver/i2s.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/usb_serial_jtag_reg.h"

namespace {

constexpr i2s_port_t kPort = I2S_NUM_0;
constexpr size_t kBlockFrames = 256;                     // trames stéréo par bloc
constexpr size_t kRecordCapacity = kAudioSampleRate * 12;  // plus longue question

enum class Job : uint8_t { None, Tone, Jingle, Echo, Level, Question, Speech, Loopback, Lines, Music };
enum class State : uint8_t { Off, Idle, Playing, Recording, Measuring, Error };

std::atomic<Job> pendingJob{Job::None};
std::atomic<bool> cancelVoice{false};
std::atomic<bool> questionReady{false};
std::atomic<bool> questionIdle{false};   // personne n'a parle avant la fin de l'attente
std::atomic<bool> speechHeard{false};    // une phrase est en cours d'enregistrement
char* questionData = nullptr;
// Voix lue pendant son telechargement : la tache reseau remplit, la tache audio lit.
// Tampon alloue une fois et garde, donc jamais libere sous les pieds de l'autre tache.
constexpr size_t kSpeechCapacity = kAudioSampleRate * 55;
constexpr size_t kSpeechRebuffer = kAudioSampleRate / 2;
int16_t* speechPcm = nullptr;
std::atomic<size_t> speechWritten{0};
std::atomic<bool> speechDone{true};
std::atomic<uint32_t> speechStalls{0};
std::atomic<size_t> loopbackSamples{0};  // capture d'autotest disponible dans recordBuffer
uint8_t clockDrive = 3, dataDrive = 2;   // 0 = 5 mA ... 3 = 40 mA (valeurs par defaut du S3)
volatile uint16_t pendingFreq = 880;
volatile uint32_t pendingMs = 0;
volatile State state = State::Off;
volatile uint8_t volumePercent = 25;

bool ready = false;
TaskHandle_t taskHandle = nullptr;
int32_t* ioBlock = nullptr;        // kBlockFrames * 2 canaux, 32 bits
int16_t* recordBuffer = nullptr;   // mono 16 bits, PSRAM
size_t recordedSamples = 0;

// Le micro (L/R à la masse) sort sur le canal gauche ; on le détecte quand même,
// car l'ordre des canaux du pilote I2S n'est pas garanti sur toutes les versions.
int micChannel = -1;  // -1 = pas encore détecté, 0 = gauche, 1 = droite

// Mesures exposées dans /status.
float lastPeakDbfs = -120.0f;
float lastRmsDbfs = -120.0f;
float lastEchoGain = 1.0f;
float lastSpeechDbfs = -120.0f;
uint32_t lastJobMs = 0;
uint32_t i2sErrors = 0;
const char* lastError = "";

// L'INMP441 donne une voix normale vers -55 dBFS : on garde 3 bits de plus (x8) avant de
// passer en 16 bits. Les niveaux affiches restent ceux du micro, sans ce gain.
constexpr int kMicPreShift = 3;
constexpr float kMicPreGain = 1 << kMicPreShift;
constexpr float kSpeechFloor = 130.0f;  // apres x8, soit -66 dBFS au micro ; bruit de fond vers -73
constexpr float kSpeechMaxGain = 32.0f; // en plus du x8

float toDbfs(float value) {
  if (value <= 0.0f) return -120.0f;
  const float db = 20.0f * log10f(value / 32768.0f);
  return db < -120.0f ? -120.0f : db;
}

// Libère GPIO19/20 du contrôleur USB Serial/JTAG intégré (pull-up D+ actif au boot).
void releaseUsbPads() {
  CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_USB_PAD_ENABLE);
  SET_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_PAD_PULL_OVERRIDE);
  CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG,
                      USB_SERIAL_JTAG_DP_PULLUP | USB_SERIAL_JTAG_DP_PULLDOWN |
                          USB_SERIAL_JTAG_DM_PULLUP | USB_SERIAL_JTAG_DM_PULLDOWN);
}

// GPIO19/20 sont aussi D-/D+ du port USB. Un chargeur ou un cable de donnees peut relier
// ou polariser ces lignes, ce qui deforme BCLK et LRCLK. Test fait avant de lancer l'I2S,
// avec une seule sortie active a la fois ; micro et ampli n'y ont que des entrees.
const char* clockLines = "non teste";

int readWithPull(gpio_num_t pin, gpio_pull_mode_t pull) {
  gpio_set_pull_mode(pin, pull);
  delay(2);
  return gpio_get_level(pin);
}

bool linesLinked(gpio_num_t driven, gpio_num_t sensed) {
  gpio_set_direction(sensed, GPIO_MODE_INPUT);
  gpio_set_direction(driven, GPIO_MODE_OUTPUT);
  gpio_set_level(driven, 0);
  const bool followsLow = readWithPull(sensed, GPIO_PULLUP_ONLY) == 0;
  gpio_set_level(driven, 1);
  const bool followsHigh = readWithPull(sensed, GPIO_PULLDOWN_ONLY) == 1;
  gpio_set_direction(driven, GPIO_MODE_INPUT);
  return followsLow && followsHigh;
}

void checkClockLines() {
  const auto bclk = static_cast<gpio_num_t>(kAudioPinBclk);
  const auto lrclk = static_cast<gpio_num_t>(kAudioPinLrclk);
  gpio_set_direction(bclk, GPIO_MODE_INPUT);
  gpio_set_direction(lrclk, GPIO_MODE_INPUT);
  // Une ligne libre suit sa resistance interne (~45 kohms).
  const bool bclkFree = readWithPull(bclk, GPIO_PULLUP_ONLY) == 1 && readWithPull(bclk, GPIO_PULLDOWN_ONLY) == 0;
  const bool lrclkFree = readWithPull(lrclk, GPIO_PULLUP_ONLY) == 1 && readWithPull(lrclk, GPIO_PULLDOWN_ONLY) == 0;
  if (linesLinked(bclk, lrclk) || linesLinked(lrclk, bclk)) clockLines = "BCLK et LRCLK reliees";
  else if (!bclkFree && !lrclkFree) clockLines = "BCLK et LRCLK polarisees";
  else if (!bclkFree) clockLines = "BCLK polarisee";
  else if (!lrclkFree) clockLines = "LRCLK polarisee";
  else clockLines = "libres";
  gpio_set_pull_mode(bclk, GPIO_FLOATING);
  gpio_set_pull_mode(lrclk, GPIO_FLOATING);
}

// Écrit un bloc de trames mono (même échantillon sur les deux canaux).
const int16_t* musicRing = nullptr;
size_t musicCapacity = 0;
std::atomic<uint32_t> musicWritten{0}, musicPlayed{0}, musicStalls{0};
std::atomic<bool> musicStopping{false}, musicFlush{false}, musicChime{false};
std::atomic<Jingle> pendingJingle{Jingle::Startup};

bool writeMono(const int16_t* samples, size_t count, float gain) {
  const float volume = (volumePercent / 100.0f) * gain;
  size_t offset = 0;
  while (offset < count) {
    if (pendingJob == Job::Speech && cancelVoice.load()) return false;
    if (pendingJob == Job::Music && musicStopping.load()) return false;
    const size_t frames = min(kBlockFrames, count - offset);
    for (size_t i = 0; i < frames; ++i) {
      float v = samples[offset + i] * volume;
      if (v > 32767.0f) v = 32767.0f;
      if (v < -32768.0f) v = -32768.0f;
      const int32_t s = static_cast<int32_t>(v) * 65536;
      ioBlock[2 * i] = s;
      ioBlock[2 * i + 1] = s;
    }
    size_t written = 0;
    if (i2s_write(kPort, ioBlock, frames * 2 * sizeof(int32_t), &written, pdMS_TO_TICKS(500)) != ESP_OK ||
        written != frames * 2 * sizeof(int32_t)) {
      ++i2sErrors;
      lastError = "i2s_write";
      return false;
    }
    offset += frames;
  }
  return true;
}

void writeSilence(uint32_t ms) {
  memset(ioBlock, 0, kBlockFrames * 2 * sizeof(int32_t));
  uint32_t frames = kAudioSampleRate * ms / 1000;
  while (frames) {
    const size_t n = min<size_t>(kBlockFrames, frames);
    size_t written = 0;
    i2s_write(kPort, ioBlock, n * 2 * sizeof(int32_t), &written, pdMS_TO_TICKS(500));
    frames -= n;
  }
}

void playTone(uint16_t frequency, uint32_t ms) {
  static int16_t block[kBlockFrames];
  const uint32_t total = kAudioSampleRate * ms / 1000;
  const uint32_t fade = kAudioSampleRate / 100;  // 10 ms, évite les clics
  const float step = 2.0f * PI * frequency / kAudioSampleRate;
  float phase = 0.0f;
  uint32_t done = 0;
  while (done < total) {
    const size_t n = min<size_t>(kBlockFrames, total - done);
    for (size_t i = 0; i < n; ++i) {
      const uint32_t k = done + i;
      float env = 1.0f;
      if (k < fade) env = static_cast<float>(k) / fade;
      else if (total - k < fade) env = static_cast<float>(total - k) / fade;
      block[i] = static_cast<int16_t>(sinf(phase) * 12000.0f * env);
      phase += step;
      if (phase > 2.0f * PI) phase -= 2.0f * PI;
    }
    if (!writeMono(block, n, 1.0f)) return;
    done += n;
  }
}

void playJingle() {
  static int16_t block[kBlockFrames];
  JinglePlayer player(pendingJingle.load());
  while (const size_t n = player.render(block, kBlockFrames)) {
    if (!writeMono(block, n, 1.0f)) return;
  }
}

// Lit `count` échantillons micro. Si `dest` est nul, ne fait que mesurer.
// Retourne le nombre d'échantillons lus et met à jour crête/RMS.
size_t readMic(int16_t* dest, size_t count) {
  i2s_zero_dma_buffer(kPort);
  // Jette ~30 ms : le micro sort d'un mode veille quand l'horloge démarre.
  size_t discard = kAudioSampleRate * 30 / 1000;
  while (discard) {
    const size_t n = min(kBlockFrames, discard);
    size_t got = 0;
    i2s_read(kPort, ioBlock, n * 2 * sizeof(int32_t), &got, pdMS_TO_TICKS(500));
    discard -= n;
  }

  double sumSq = 0.0;
  int32_t peak = 0;
  size_t total = 0;
  while (total < count) {
    if (pendingJob == Job::Question && cancelVoice.load()) return 0;
    const size_t want = min(kBlockFrames, count - total);
    size_t got = 0;
    if (i2s_read(kPort, ioBlock, want * 2 * sizeof(int32_t), &got, pdMS_TO_TICKS(500)) != ESP_OK ||
        got == 0) {
      ++i2sErrors;
      lastError = "i2s_read";
      break;
    }
    const size_t frames = got / (2 * sizeof(int32_t));
    if (micChannel < 0) {
      int64_t energy[2] = {0, 0};
      for (size_t i = 0; i < frames; ++i) {
        energy[0] += llabs(static_cast<int64_t>(ioBlock[2 * i] >> 16));
        energy[1] += llabs(static_cast<int64_t>(ioBlock[2 * i + 1] >> 16));
      }
      if (energy[0] || energy[1]) micChannel = energy[1] > energy[0] ? 1 : 0;
    }
    const int ch = micChannel < 0 ? 0 : micChannel;
    for (size_t i = 0; i < frames && total < count; ++i, ++total) {
      // INMP441 : 24 bits alignés à gauche dans 32 bits.
      const int32_t s = ioBlock[2 * i + ch] >> (16 - kMicPreShift);
      const int32_t v = constrain(s, -32768, 32767);
      if (dest) dest[total] = static_cast<int16_t>(v);
      const int32_t a = abs(v);
      if (a > peak) peak = a;
      sumSq += static_cast<double>(v) * v;
    }
  }
  lastPeakDbfs = toDbfs(peak / kMicPreGain);
  lastRmsDbfs = total ? toDbfs(static_cast<float>(sqrt(sumSq / total)) / kMicPreGain) : -120.0f;
  return total;
}

// Joue une note et enregistre en meme temps : 300 ms de silence, la note, 300 ms de silence.
// La capture brute se recupere en WAV pour mesurer la purete du son sans oreille humaine.
void runLoopback(uint16_t frequency, uint32_t ms) {
  if (!recordBuffer) {
    lastError = "no record buffer";
    return;
  }
  const size_t lead = kAudioSampleRate * 300 / 1000;
  const size_t tone = kAudioSampleRate * ms / 1000;
  const size_t total = min(kRecordCapacity, lead * 2 + tone);
  static int16_t block[kBlockFrames];
  size_t got = 0;
  // Vide les anciens blocs du DMA de reception.
  while (i2s_read(kPort, ioBlock, kBlockFrames * 2 * sizeof(int32_t), &got, 0) == ESP_OK && got) {}
  const float step = 2.0f * PI * frequency / kAudioSampleRate;
  float phase = 0.0f;
  size_t captured = 0;
  for (size_t done = 0; done < total; done += kBlockFrames) {
    for (size_t i = 0; i < kBlockFrames; ++i) {
      const size_t k = done + i;
      const bool on = k >= lead && k < lead + tone;
      block[i] = on ? static_cast<int16_t>(sinf(phase) * 12000.0f) : 0;
      if (on) phase += step;
      if (phase > 2.0f * PI) phase -= 2.0f * PI;
    }
    if (!writeMono(block, kBlockFrames, 1.0f)) return;
    if (i2s_read(kPort, ioBlock, kBlockFrames * 2 * sizeof(int32_t), &got, pdMS_TO_TICKS(500)) != ESP_OK) {
      ++i2sErrors;
      lastError = "i2s_read";
      return;
    }
    const size_t frames = got / (2 * sizeof(int32_t));
    // L/R du micro est a la masse : canal gauche.
    const int ch = micChannel < 0 ? 0 : micChannel;
    for (size_t i = 0; i < frames && captured < total; ++i) {
      recordBuffer[captured++] = static_cast<int16_t>(ioBlock[2 * i + ch] >> 16);
    }
  }
  loopbackSamples = captured;
}

void applyDrive() {
  gpio_set_drive_capability(static_cast<gpio_num_t>(kAudioPinBclk), static_cast<gpio_drive_cap_t>(clockDrive));
  gpio_set_drive_capability(static_cast<gpio_num_t>(kAudioPinLrclk), static_cast<gpio_drive_cap_t>(clockDrive));
  gpio_set_drive_capability(static_cast<gpio_num_t>(kAudioPinDout), static_cast<gpio_drive_cap_t>(dataDrive));
}

bool routePins() {
  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = kAudioPinBclk;
  pins.ws_io_num = kAudioPinLrclk;
  pins.data_out_num = kAudioPinDout;
  pins.data_in_num = kAudioPinDin;
  if (i2s_set_pin(kPort, &pins) != ESP_OK) return false;
  applyDrive();
  return true;
}

// Refait le test des horloges sans redemarrer, puis rend les broches a l'I2S.
void recheckLines() {
  i2s_stop(kPort);
  gpio_reset_pin(static_cast<gpio_num_t>(kAudioPinBclk));
  gpio_reset_pin(static_cast<gpio_num_t>(kAudioPinLrclk));
  checkClockLines();
  if (!routePins()) lastError = "i2s_set_pin";
  i2s_start(kPort);
}

// Attend une phrase, l'enregistre et s'arrete apres 1 s de silence (12 s au plus).
// Rien ne quitte l'appareil tant que personne ne parle.
size_t captureQuestion() {
  constexpr size_t kWindow = SpeechDetector::kWindow;
  constexpr size_t kPreroll = kWindow * 25;       // 0,5 s gardee avant le debut detecte
  constexpr size_t kWaitLimit = kWindow * 100;
  constexpr uint32_t kIdleMs = 120000;
  questionIdle = false;
  speechHeard = false;
  if (!recordBuffer) return 0;

  // Laisse passer la fin de la lecture encore presente dans les tampons et la piece.
  size_t got = 0;
  for (size_t left = kAudioSampleRate * 350 / 1000; left && !cancelVoice.load();) {
    const size_t n = min(kBlockFrames, left);
    if (i2s_read(kPort, ioBlock, n * 2 * sizeof(int32_t), &got, pdMS_TO_TICKS(500)) != ESP_OK || !got) return 0;
    left -= n;
  }

  SpeechDetector detector(kSpeechFloor);
  const uint32_t started = millis();
  const int ch = micChannel < 0 ? 0 : micChannel;  // L/R a la masse : canal gauche
  size_t total = 0, analysed = 0;
  while (!cancelVoice.load()) {
    if (i2s_read(kPort, ioBlock, kBlockFrames * 2 * sizeof(int32_t), &got, pdMS_TO_TICKS(500)) != ESP_OK || !got) {
      ++i2sErrors;
      lastError = "i2s_read";
      return 0;
    }
    const size_t frames = min(got / (2 * sizeof(int32_t)), kRecordCapacity - total);
    for (size_t i = 0; i < frames; ++i) {
      recordBuffer[total++] = static_cast<int16_t>(
          constrain(ioBlock[2 * i + ch] >> (16 - kMicPreShift), -32768, 32767));
    }
    while (analysed + kWindow <= total) {
      const auto state = detector.feed(recordBuffer + analysed);
      analysed += kWindow;
      if (state == SpeechDetector::State::Speaking) speechHeard = true;
      if (state == SpeechDetector::State::Finished) return analysed - kWindow * 35;  // silence final
    }
    if (total == kRecordCapacity) return total;
    if (!speechHeard) {
      if (millis() - started > kIdleMs) {
        questionIdle = true;
        return 0;
      }
      if (analysed >= kWaitLimit) {  // ne garde que la derniere demi-seconde
        const size_t drop = analysed - kPreroll;
        memmove(recordBuffer, recordBuffer + drop, (total - drop) * sizeof(int16_t));
        total -= drop;
        analysed -= drop;
      }
    }
  }
  return 0;
}

void runEcho(uint32_t ms) {
  if (!recordBuffer) {
    lastError = "no record buffer";
    return;
  }
  playTone(1320, 90);  // bip : « parle maintenant »
  writeSilence(60);
  state = State::Recording;
  const size_t want = min<size_t>(kRecordCapacity, kAudioSampleRate * ms / 1000);
  recordedSamples = readMic(recordBuffer, want);

  const VoiceLevel level = levelVoice(recordBuffer, recordedSamples, kSpeechFloor, kSpeechMaxGain);
  lastEchoGain = level.gain * kMicPreGain;
  lastSpeechDbfs = toDbfs(level.speechRms / kMicPreGain);

  state = State::Playing;
  writeSilence(150);
  writeMono(recordBuffer, recordedSamples, 1.0f);
  writeSilence(80);
}

void playSpeechStream() {
  size_t position = 0;
  while (!cancelVoice.load()) {
    const bool done = speechDone.load();  // lire avant speechWritten
    const size_t available = speechWritten.load() - position;
    if (!available) {
      if (done) break;
      // Reseau en retard : l'I2S joue du silence, on reprend avec une petite reserve.
      ++speechStalls;
      while (!cancelVoice.load() && !speechDone.load() &&
             speechWritten.load() - position < kSpeechRebuffer) {
        vTaskDelay(pdMS_TO_TICKS(10));
      }
      continue;
    }
    const size_t count = min(kBlockFrames, available);
    if (!writeMono(speechPcm + position, count, 1.0f)) break;
    position += count;
  }
  writeSilence(100);
}

void playMusic() {
  while (!musicStopping.load()) {
    if (musicFlush.load()) {
      musicPlayed = musicWritten.load();
      musicFlush = false;
    }
    if (musicChime.exchange(false)) {  // une alerte passe par-dessus la musique
      playJingle();
      writeSilence(120);
    }
    const uint32_t played = musicPlayed.load();
    const uint32_t available = musicWritten.load() - played;
    if (!available) {
      ++musicStalls;  // compte aussi le passage d'un morceau au suivant
      while (!musicStopping.load() && !musicFlush.load() && !musicChime.load() &&
             musicWritten.load() - musicPlayed.load() < kSpeechRebuffer) {
        vTaskDelay(pdMS_TO_TICKS(10));
        // Fin d'un morceau plus court que la reserve : on joue ce qui reste.
        static uint32_t last = 0, since = 0;
        const uint32_t now = musicWritten.load();
        if (now != last) { last = now; since = millis(); }
        if (now != musicPlayed.load() && millis() - since > 300) break;
      }
      continue;
    }
    const size_t offset = played & (musicCapacity - 1);
    const size_t count = min<size_t>(min<size_t>(kBlockFrames, available), musicCapacity - offset);
    if (!writeMono(musicRing + offset, count, 1.0f)) break;
    musicPlayed = played + count;
  }
  musicFlush = false;
  writeSilence(60);
}

void audioTask(void*) {
  for (;;) {
    const Job job = pendingJob;
    if (job == Job::None) {
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
    const uint32_t started = millis();
    lastError = "";
    loopbackSamples = 0;  // recordBuffer va peut-etre etre reutilise
    switch (job) {
      case Job::Tone:
        state = State::Playing;
        playTone(pendingFreq, pendingMs);
        writeSilence(40);
        break;
      case Job::Jingle:
        state = State::Playing;
        playJingle();
        writeSilence(40);
        break;
      case Job::Lines:
        state = State::Measuring;
        recheckLines();
        break;
      case Job::Loopback:
        state = State::Measuring;
        runLoopback(pendingFreq, pendingMs);
        break;
      case Job::Echo:
        runEcho(pendingMs);
        break;
      case Job::Question: {
        state = State::Recording;
        const size_t count = captureQuestion();
        questionData = nullptr;
        const VoiceLevel level = levelVoice(recordBuffer, count, kSpeechFloor / 2, kSpeechMaxGain);
        lastEchoGain = level.gain * kMicPreGain;
        lastSpeechDbfs = toDbfs(level.speechRms / kMicPreGain);
        if (count && !cancelVoice.load()) {
          const size_t capacity = 4 * ((count * sizeof(int16_t) + 2) / 3) + 1;
          questionData = static_cast<char*>(heap_caps_malloc(capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
          size_t encodedLength = 0;
          if (!questionData || mbedtls_base64_encode(reinterpret_cast<uint8_t*>(questionData),
                  capacity, &encodedLength, reinterpret_cast<const uint8_t*>(recordBuffer),
                  count * sizeof(int16_t)) != 0) {
            free(questionData);
            questionData = nullptr;
            lastError = "question alloc/encode";
          }
        }
        memset(recordBuffer, 0, kRecordCapacity * sizeof(int16_t));
        speechHeard = false;
        questionReady.store(true);
        break;
      }
      case Job::Speech:
        state = State::Playing;
        playSpeechStream();
        break;
      case Job::Music:
        state = State::Playing;
        playMusic();
        break;
      case Job::Level:
        state = State::Measuring;
        readMic(nullptr, kAudioSampleRate * pendingMs / 1000);
        break;
      default:
        break;
    }
    lastJobMs = millis() - started;
    state = State::Idle;
    pendingJob = Job::None;
  }
}

bool request(Job job, uint16_t freq, uint32_t ms) {
  if (!ready || pendingJob != Job::None) return false;
  pendingFreq = freq;
  pendingMs = ms;
  pendingJob = job;
  return true;
}

const char* stateName() {
  switch (state) {
    case State::Off: return "off";
    case State::Idle: return "idle";
    case State::Playing: return "playing";
    case State::Recording: return "recording";
    case State::Measuring: return "measuring";
    case State::Error: return "error";
  }
  return "?";
}

}  // namespace

bool audioBegin() {
#if !FLIGHTDESK_AUDIO
  return false;
#else
  if (ready) return true;

  ioBlock = static_cast<int32_t*>(
      heap_caps_malloc(kBlockFrames * 2 * sizeof(int32_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  recordBuffer = static_cast<int16_t*>(
      heap_caps_malloc(kRecordCapacity * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!ioBlock) {
    state = State::Error;
    lastError = "alloc";
    return false;
  }

  // GPIO43/44 = UART0 : on libère les lignes pour l'ampli et le micro.
  Log.println("[AUDIO] Demarrage I2S, le port serie se ferme (GPIO43 ampli, GPIO44 micro).");
  Serial.flush();
  Serial.end();

  releaseUsbPads();
  gpio_reset_pin(static_cast<gpio_num_t>(kAudioPinBclk));
  gpio_reset_pin(static_cast<gpio_num_t>(kAudioPinLrclk));
  gpio_reset_pin(static_cast<gpio_num_t>(kAudioPinDout));
  gpio_reset_pin(static_cast<gpio_num_t>(kAudioPinDin));
  checkClockLines();

  i2s_config_t cfg = {};
  cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX | I2S_MODE_RX);
  cfg.sample_rate = kAudioSampleRate;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 6;
  cfg.dma_buf_len = kBlockFrames;
  cfg.use_apll = false;
  cfg.tx_desc_auto_clear = true;  // silence si plus rien à jouer
  cfg.fixed_mclk = 0;

  if (i2s_driver_install(kPort, &cfg, 0, nullptr) != ESP_OK) {
    state = State::Error;
    lastError = "i2s_driver_install";
    return false;
  }

  if (!routePins()) {
    i2s_driver_uninstall(kPort);
    state = State::Error;
    lastError = "i2s_set_pin";
    return false;
  }
  i2s_zero_dma_buffer(kPort);

  if (xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 3, &taskHandle, 0) != pdPASS) {
    state = State::Error;
    lastError = "task";
    return false;
  }
  ready = true;
  state = State::Idle;
  return true;
#endif
}

bool audioRequestTone(uint16_t frequencyHz, uint16_t durationMs) {
  return request(Job::Tone, constrain(frequencyHz, 100, 6000), constrain(durationMs, 20, 3000));
}

bool audioRequestJingle(Jingle which) {
  if (pendingJob == Job::None || pendingJob == Job::Music) pendingJingle = which;
  if (pendingJob != Job::Music) return request(Job::Jingle, 0, 0);
  musicChime = true;
  return true;
}

bool audioRequestEcho(uint32_t recordMs) {
  return request(Job::Echo, 0, constrain(recordMs, 500UL, kAudioMaxRecordMs));
}

bool audioRequestLevel(uint32_t durationMs) {
  return request(Job::Level, 0, constrain(durationMs, 50UL, 2000UL));
}

bool audioRequestLoopback(uint16_t frequencyHz, uint32_t durationMs) {
  return request(Job::Loopback, constrain(frequencyHz, 100, 6000), constrain(durationMs, 200UL, 4000UL));
}

bool audioRequestLinesCheck() { return request(Job::Lines, 0, 0); }

const int16_t* audioLoopbackCapture(size_t& count) {
  count = audioBusy() ? 0 : loopbackSamples.load();
  return count ? recordBuffer : nullptr;
}

void audioSetDrive(uint8_t clock, uint8_t data) {
  clockDrive = min<uint8_t>(clock, 3);
  dataDrive = min<uint8_t>(data, 3);
  if (ready) applyDrive();
}

void audioSetVolume(uint8_t percent) { volumePercent = percent > 100 ? 100 : percent; }
uint8_t audioVolume() { return volumePercent; }
bool audioReady() { return ready; }
bool audioBusy() { return pendingJob != Job::None; }

void audioFillStatus(JsonObject out) {
  out["enabled"] = static_cast<bool>(FLIGHTDESK_AUDIO);
  out["ready"] = ready;
  out["state"] = stateName();
  out["volume"] = volumePercent;
  out["mic_channel"] = micChannel < 0 ? "?" : (micChannel == 0 ? "left" : "right");
  out["peak_dbfs"] = roundf(lastPeakDbfs * 10.0f) / 10.0f;
  out["rms_dbfs"] = roundf(lastRmsDbfs * 10.0f) / 10.0f;
  out["speech_dbfs"] = roundf(lastSpeechDbfs * 10.0f) / 10.0f;
  out["echo_gain"] = roundf(lastEchoGain * 10.0f) / 10.0f;
  out["recorded_ms"] = static_cast<uint32_t>(recordedSamples * 1000 / kAudioSampleRate);
  out["last_job_ms"] = lastJobMs;
  out["clock_lines"] = clockLines;
  out["clock_drive"] = clockDrive;
  out["data_drive"] = dataDrive;
  out["speech_stalls"] = speechStalls.load();
  out["i2s_errors"] = i2sErrors;
  out["error"] = lastError;
  out["pins"] = "BCLK=19 LRCLK=20 DOUT=43 DIN=44";
}

bool audioCaptureQuestion() {
  if (!ready || !recordBuffer || audioBusy() || questionReady.load()) return false;
  cancelVoice = false;
  return request(Job::Question, 0, 0);
}

bool audioQuestionIdle() { return questionIdle; }
bool audioSpeechHeard() { return speechHeard; }

bool audioTakeQuestion(char*& encoded) {
  if (!questionReady.load()) return false;
  encoded = questionData;
  questionData = nullptr;
  questionReady = false;
  return true;
}

int16_t* audioSpeechBegin(size_t& capacity) {
  if (!ready || audioBusy()) return nullptr;
  if (!speechPcm) {
    speechPcm = static_cast<int16_t*>(heap_caps_malloc(kSpeechCapacity * sizeof(int16_t),
                                                       MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  }
  capacity = speechPcm ? kSpeechCapacity : 0;
  speechWritten = 0;
  speechStalls = 0;
  speechDone = false;
  cancelVoice = false;
  return speechPcm;
}

void audioSpeechWritten(size_t samples) { speechWritten = samples; }
void audioSpeechEnd() { speechDone = true; }
bool audioSpeechPlay() { return request(Job::Speech, 0, 0); }
bool audioSpeechPlaying() { return pendingJob == Job::Speech; }

bool audioMusicStart(const int16_t* ring, size_t capacity) {
  if (!ready || audioBusy()) return false;
  musicRing = ring;
  musicCapacity = capacity;
  musicStopping = musicChime = false;
  return request(Job::Music, 0, 0);
}
void audioMusicWritten(uint32_t total) { musicWritten = total; }
uint32_t audioMusicPlayed() { return musicPlayed; }
uint32_t audioMusicBuffered() { return musicWritten - musicPlayed; }
uint32_t audioMusicFlush() {
  if (audioMusicPlaying()) {
    musicFlush = true;
    for (int i = 0; i < 100 && musicFlush.load() && audioMusicPlaying(); ++i) vTaskDelay(pdMS_TO_TICKS(5));
  }
  if (!audioMusicPlaying()) musicPlayed = musicWritten.load();
  return musicWritten;
}
uint32_t audioMusicStalls() { return musicStalls; }
bool audioMusicPlaying() { return pendingJob == Job::Music; }
void audioMusicStop() { musicStopping = true; }

void audioCancelVoice() {
  cancelVoice = true;
}
