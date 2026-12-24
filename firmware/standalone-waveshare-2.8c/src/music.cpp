#pragma GCC optimize("O2")  // le decodeur, pas la taille
#include "music.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <esp_heap_caps.h>

#include <atomic>
#include <memory>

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

struct Station { const char* name; const char* url; };
constexpr Station kStations[] = {
    {"Blasmusikradio", "http://stream.laut.fm/blasmusikradio"},
    {"Blasmusikradio mit Bernd", "http://stream.laut.fm/blasmusikradio_mit_bernd"},
    {"WirtshausMusik", "http://stream.laut.fm/wirtshausmusik"},
    {"Zusamstream", "http://stream.laut.fm/zusamstream"},
};
constexpr int kStationCount = sizeof(kStations) / sizeof(kStations[0]);

struct Track { char title[80]; char url[300]; };
constexpr int kMaxTracks = 50;
constexpr uint32_t kListMaxAgeMs = 10 * 60 * 1000;  // les adresses d'extraits expirent

constexpr size_t kRingSamples = 1 << 17;  // 8 s a 16 kHz
constexpr size_t kPrebuffer = kAudioSampleRate * 2;

class PsramAllocator : public ArduinoJson::Allocator {
 public:
  void* allocate(size_t size) override { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM); }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t size) override { return heap_caps_realloc(p, size, MALLOC_CAP_SPIRAM); }
};

TaskHandle_t task = nullptr;
int16_t* ring = nullptr;
MusicDecoder* decoder = nullptr;
IcyFilter icy;
Track* tracks = nullptr;
int trackCount = 0;
uint32_t listMs = 0;

std::atomic<bool> wanted{false};
std::atomic<uint32_t> generation{0};  // change a chaque commande : le flux en cours s'arrete
std::atomic<int> trackIndex{0}, stationIndex{0};
std::atomic<MusicSource> wantedSource{MusicSource::Brassaranka};
std::atomic<int> lastHttp{0};
std::atomic<uint32_t> reconnects{0}, stackFree{0}, decodeLoad{0};

portMUX_TYPE textMux = portMUX_INITIALIZER_UNLOCKED;
char shownTitle[160] = "", shownDetail[64] = "", shownStatus[40] = "";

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
  if (!tracks) tracks = static_cast<Track*>(psram(kMaxTracks * sizeof(Track)));
  return ring && mp3Scratch && decoder && tracks;
}

bool loadTracks() {
  if (trackCount && millis() - listMs < kListMaxAgeMs) return true;
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(8000);
  http.useHTTP10(true);
  http.setReuse(false);
  if (!http.begin(client, "http://api.deezer.com/search?q=brassaranka&limit=60")) return false;
  lastHttp = http.GET();
  if (lastHttp != HTTP_CODE_OK) { http.end(); return false; }
  // D'abord tout recevoir : lire la reponse octet par octet prenait plus de 10 s.
  constexpr size_t kMaxReply = 256 * 1024;
  std::unique_ptr<char, decltype(&heap_caps_free)> reply(
      static_cast<char*>(heap_caps_malloc(kMaxReply, MALLOC_CAP_SPIRAM)), heap_caps_free);
  size_t length = 0;
  WiFiClient* stream = http.getStreamPtr();
  for (uint32_t last = millis(); reply && length < kMaxReply && millis() - last < 5000;) {
    const int available = stream->available();
    if (available > 0) {
      const int count = stream->read(reinterpret_cast<uint8_t*>(reply.get()) + length,
                                     min<size_t>(available, kMaxReply - length));
      if (count <= 0) break;
      length += count;
      last = millis();
    } else if (!stream->connected()) break;
    else vTaskDelay(pdMS_TO_TICKS(5));
  }
  http.end();
  if (!reply || !length) return false;
  JsonDocument filter;
  filter["data"][0]["title"] = true;
  filter["data"][0]["preview"] = true;
  filter["data"][0]["artist"]["name"] = true;
  PsramAllocator allocator;
  JsonDocument doc(&allocator);
  const DeserializationError error = deserializeJson(doc, reply.get(), length, DeserializationOption::Filter(filter));
  if (error) return false;
  int count = 0;
  for (JsonObject item : doc["data"].as<JsonArray>()) {
    const char* title = item["title"] | "";
    String url = item["preview"] | "";
    if (count >= kMaxTracks || strcmp(item["artist"]["name"] | "", "Brassaranka") || !title[0]) continue;
    if (url.startsWith("https://")) url = "http://" + url.substring(8);  // meme fichier, sans TLS
    if (!url.length() || url.length() >= sizeof(tracks[0].url)) continue;
    bool known = false;
    for (int i = 0; i < count; ++i) known |= !strncmp(tracks[i].title, title, sizeof(tracks[i].title) - 1);
    if (known) continue;
    strlcpy(tracks[count].title, title, sizeof(tracks[count].title));
    strlcpy(tracks[count].url, url.c_str(), sizeof(tracks[count].url));
    ++count;
  }
  if (!count) return false;
  trackCount = count;
  listMs = millis();
  return true;
}

// Joue une adresse jusqu'a sa fin, une commande ou une coupure. Vrai si du son est arrive.
bool playUrl(const char* url, bool radio, uint32_t id) {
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
  if (radio) http.addHeader("Icy-MetaData", "1");
  lastHttp = http.GET();
  if (lastHttp != HTTP_CODE_OK) { http.end(); return false; }
  icy.reset(radio ? http.header("icy-metaint").toInt() : 0);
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
  int remaining = http.getSize();  // -1 : webradio, sans fin
  WiFiClient* stream = http.getStreamPtr();
  uint32_t lastData = millis();
  while (current(id) && remaining != 0) {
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
    if (remaining > 0) remaining -= min(count, remaining);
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
  if (current(id)) {
    decoder->finish(sink);
    if (written != first) start();
    while (current(id) && audioMusicPlaying() && audioMusicPlayed() != written) vTaskDelay(pdMS_TO_TICKS(20));
  }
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
    const bool radio = wantedSource.load() == MusicSource::Radio;
    char detail[64];
    bool ok = false;
    if (!failures) setStatus("CONNEXION...");
    if (WiFi.status() == WL_CONNECTED) {
      if (radio) {
        const Station& station = kStations[stationIndex.load()];
        show(shownDetail, sizeof(shownDetail), station.name);
        ok = playUrl(station.url, true, id);
      } else if (loadTracks() && current(id)) {
        const int index = ((trackIndex.load() % trackCount) + trackCount) % trackCount;
        show(shownTitle, sizeof(shownTitle), tracks[index].title);
        snprintf(detail, sizeof(detail), "Brassaranka · extrait %d / %d", index + 1, trackCount);
        show(shownDetail, sizeof(shownDetail), detail);
        ok = playUrl(tracks[index].url, false, id);
        if (ok && current(id)) trackIndex = (index + 1) % trackCount;  // enchaine
        if (!ok) trackCount = 0;                                       // adresse perimee : liste a refaire
      }
    }
    if (!current(id)) continue;
    if (ok) { failures = 0; if (radio) { ++reconnects; setStatus("RECONNEXION..."); } continue; }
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

void musicPlay(MusicSource source) {
  if (!audioReady()) return;
  if (source != wantedSource.load() || !wanted.load()) show(shownTitle, sizeof(shownTitle), "");
  wantedSource = source;
  begin();
}

void musicSkip(int step) {
  if (!audioReady()) return;
  if (wantedSource.load() == MusicSource::Radio) stationIndex = (stationIndex.load() + step + kStationCount) % kStationCount;
  else trackIndex = trackIndex.load() + step;
  show(shownTitle, sizeof(shownTitle), "");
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
  strlcpy(info.detail, shownDetail, sizeof(info.detail));
  strlcpy(info.status, shownStatus, sizeof(info.status));
  portEXIT_CRITICAL(&textMux);
  info.source = wantedSource.load();
  info.active = wanted.load();
  return info;
}

void musicFillStatus(JsonObject out) {
  const MusicInfo info = musicInfo();
  out["active"] = info.active;
  out["playing"] = audioMusicPlaying();
  out["status"] = String(info.status);
  out["title"] = String(info.title);
  out["detail"] = String(info.detail);
  out["http"] = lastHttp.load();
  out["buffer_ms"] = audioMusicPlaying() ? audioMusicBuffered() * 1000 / kAudioSampleRate : 0;
  out["stalls"] = audioMusicStalls();
  out["reconnects"] = reconnects.load();
  out["decode_pct"] = decodeLoad.load();
  out["stack_free"] = stackFree.load();
}
