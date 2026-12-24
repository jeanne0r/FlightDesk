#pragma GCC optimize("O2")  // le decodeur, pas la taille
#include "music.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <esp_heap_caps.h>

#include <atomic>

#include "audio_io.h"

namespace {
void* mp3Scratch = nullptr;
}
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_MONO_BANDS 14  // 9,6 kHz a 44,1 kHz : au-dela, rien ne passe a 16 kHz
#define MINIMP3_EXTERNAL_SCRATCH mp3Scratch
#include "music_stream.h"

namespace {

struct Station { const char* label; const char* url; };
constexpr Station kStations[kMusicStations] = {
    {"BLASMUSIK", "http://stream.laut.fm/blasmusikradio"},
    {"RADIO BERND", "http://stream.laut.fm/blasmusikradio_mit_bernd"},
    {"WIRTSHAUS", "http://stream.laut.fm/wirtshausmusik"},
    {"ZUSAMSTREAM", "http://stream.laut.fm/zusamstream"},
};

constexpr size_t kRingSamples = 1 << 17;  // 8 s a 16 kHz
constexpr size_t kPrebuffer = kAudioSampleRate * 2;

TaskHandle_t task = nullptr;
int16_t* ring = nullptr;
MusicDecoder* decoder = nullptr;
IcyFilter icy;
std::atomic<bool> wanted{false};
std::atomic<uint32_t> generation{0};  // change a chaque commande : le flux en cours s'arrete
std::atomic<int> stationIndex{0};
std::atomic<int> lastHttp{0};
std::atomic<uint32_t> reconnects{0}, stackFree{0}, decodeLoad{0};

portMUX_TYPE textMux = portMUX_INITIALIZER_UNLOCKED;
char shownTitle[160] = "", shownStatus[40] = "";

void show(char* target, size_t capacity, const char* value) {
  portENTER_CRITICAL(&textMux);
  strlcpy(target, value, capacity);
  portEXIT_CRITICAL(&textMux);
}
void setStatus(const char* value) { show(shownStatus, sizeof(shownStatus), value); }

bool current(uint32_t id) { return wanted.load() && generation.load() == id; }

bool allocateBuffers() {
  const auto psram = [](size_t size) { return heap_caps_calloc(1, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); };
  if (!ring) ring = static_cast<int16_t*>(psram(kRingSamples * sizeof(int16_t)));
  if (!mp3Scratch) mp3Scratch = psram(sizeof(mp3dec_scratch_t));
  if (!decoder) decoder = static_cast<MusicDecoder*>(psram(sizeof(MusicDecoder)));
  return ring && mp3Scratch && decoder;
}

// Joue une radio jusqu'a une commande ou une coupure. Vrai si du son est arrive.
bool playUrl(const char* url, uint32_t id) {
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(8000);
  http.useHTTP10(true);
  http.setReuse(false);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  const char* headers[] = {"icy-metaint"};
  http.collectHeaders(headers, 1);
  if (!http.begin(client, url)) return false;
  http.addHeader("Icy-MetaData", "1");
  lastHttp = http.GET();
  if (lastHttp != HTTP_CODE_OK) { http.end(); return false; }
  icy.reset(http.header("icy-metaint").toInt());
  decoder->reset();

  // Nouveau flux : le reste de l'ancien est jete.
  uint32_t written = audioMusicFlush();
  const uint32_t first = written;
  bool started = false;
  uint32_t waitedUs = 0;
  const auto sink = [&](int16_t sample) {
    while (written - audioMusicPlayed() >= kRingSamples) {
      if (!current(id) || !audioMusicPlaying()) return;
      audioMusicWritten(written);
      const uint32_t from = micros();
      vTaskDelay(pdMS_TO_TICKS(20));
      waitedUs += micros() - from;
    }
    ring[written++ & (kRingSamples - 1)] = sample;
  };
  const auto start = [&]() {
    audioMusicWritten(written);
    if (!started && (started = audioMusicPlaying() || audioMusicStart(ring, kRingSamples))) setStatus("EN LECTURE");
  };
  static uint8_t chunk[1024];
  WiFiClient* stream = http.getStreamPtr();
  uint32_t lastData = millis();
  while (current(id)) {
    if (started && !audioMusicPlaying()) break;
    const int available = stream->available();
    if (available <= 0) {
      if (!stream->connected() || millis() - lastData > 10000) break;
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    const int count = stream->read(chunk, min<size_t>(available, sizeof(chunk)));
    if (count <= 0) break;
    lastData = millis();
    const uint32_t before = micros(), samplesBefore = written;
    waitedUs = 0;
    icy.feed(chunk, count, [&](const uint8_t* data, size_t size) { decoder->feed(data, size, sink); });
    char title[160];
    if (icy.takeTitle(title, sizeof(title))) show(shownTitle, sizeof(shownTitle), title);
    audioMusicWritten(written);
    if (!started && written - first >= kPrebuffer) start();
    stackFree = uxTaskGetStackHighWaterMark(nullptr);
    if (written != samplesBefore) {  // charge du decodage, en % d'un coeur
      const uint32_t load = 100.0f * (micros() - before - waitedUs) * 1e-6f * kAudioSampleRate / (written - samplesBefore);
      decodeLoad = (decodeLoad * 15 + load) / 16;
    }
    // La reserve se remplit deux a trois fois plus vite que la lecture, pas plus : a pleine
    // vitesse, le decodage affame le coeur 0 et le chien de garde redemarre la carte.
    vTaskDelay(pdMS_TO_TICKS(written - first < kPrebuffer ? 5 : 20));
  }
  http.end();
  return written != first;
}

void musicTask(void*) {
  int failures = 0;
  uint32_t failureId = 0;
  for (;;) {
    if (!wanted.load()) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    const uint32_t id = generation.load();
    if (failureId != id) { failureId = id; failures = 0; }
    if (!failures) setStatus("CONNEXION...");
    const bool ok = WiFi.status() == WL_CONNECTED && playUrl(kStations[stationIndex.load()].url, id);
    if (!current(id)) continue;
    if (ok) { failures = 1; ++reconnects; setStatus("RECONNEXION..."); continue; }
    if (++failures >= 4) {
      setStatus(WiFi.status() == WL_CONNECTED ? "MUSIQUE INDISPONIBLE" : "WIFI HORS LIGNE");
      audioMusicStop();
      // Seulement si aucune commande n'est arrivee entre-temps.
      if (generation.load() == id) wanted = false;
      continue;
    }
    for (int i = 0; i < 20 && current(id); ++i) vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void begin() {
  if (!allocateBuffers()) { setStatus("MÉMOIRE INSUFFISANTE"); return; }
  if (!task && xTaskCreatePinnedToCore(musicTask, "music", 8192, nullptr, 2, &task, 0) != pdPASS) {
    task = nullptr;
    setStatus("MÉMOIRE INSUFFISANTE");
    return;
  }
  setStatus("CONNEXION...");
  ++generation;
  wanted = true;
  xTaskNotifyGive(task);
}

}  // namespace

const char* musicStationLabel(int station) { return kStations[station].label; }

void musicPlay(int station) {
  if (!audioReady() || station < 0 || station >= kMusicStations) return;
  show(shownTitle, sizeof(shownTitle), "");
  stationIndex = station;
  begin();
}

void musicStop() {
  if (!wanted.load() && !audioMusicPlaying()) return;
  wanted = false;
  ++generation;
  setStatus("ARRÊTÉ");
  audioMusicStop();
  for (int i = 0; i < 60 && audioMusicPlaying(); ++i) delay(5);
}

bool musicActive() { return wanted.load(); }

MusicInfo musicInfo() {
  MusicInfo info;
  portENTER_CRITICAL(&textMux);
  strlcpy(info.title, shownTitle, sizeof(info.title));
  strlcpy(info.status, shownStatus, sizeof(info.status));
  portEXIT_CRITICAL(&textMux);
  info.station = stationIndex.load();
  info.active = wanted.load();
  return info;
}

void musicFillStatus(JsonObject out) {
  const MusicInfo info = musicInfo();
  out["active"] = info.active;
  out["playing"] = audioMusicPlaying();
  out["status"] = String(info.status);
  out["title"] = String(info.title);
  out["station"] = kStations[info.station].label;
  out["http"] = lastHttp.load();
  out["buffer_ms"] = audioMusicPlaying() ? audioMusicBuffered() * 1000 / kAudioSampleRate : 0;
  out["stalls"] = audioMusicStalls();
  out["reconnects"] = reconnects.load();
  out["decode_pct"] = decodeLoad.load();
  out["stack_free"] = stackFree.load();
}
