// The Gemini PCM response may contain a Base64 string larger than 64 KiB.
// Keep the wider ArduinoJson string length local to this translation unit.
#define ARDUINOJSON_STRING_LENGTH_SIZE 4
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <mbedtls/base64.h>
#include "voice_response.h"

namespace {
class VoiceJsonAllocator : public ArduinoJson::Allocator {
 public:
  void* allocate(size_t size) override {
    return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
  void deallocate(void* ptr) override { heap_caps_free(ptr); }
  void* reallocate(void* ptr, size_t size) override {
    return heap_caps_realloc(ptr, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
};
}  // namespace

size_t decodeVoiceResponse(const uint8_t* json, size_t length,
                           uint8_t* pcm, size_t capacity, const char*& error) {
  VoiceJsonAllocator allocator;
  JsonDocument filter(&allocator);
  filter["steps"][0]["type"] = true;
  filter["steps"][0]["content"][0]["type"] = true;
  filter["steps"][0]["content"][0]["data"] = true;
  JsonDocument response(&allocator);
  const auto result = deserializeJson(response, json, length, DeserializationOption::Filter(filter));
  if (result) {
    error = result.c_str();
    return 0;
  }

  size_t total = 0;
  for (JsonObject step : response["steps"].as<JsonArray>()) {
    if (strcmp(step["type"] | "", "model_output") != 0) continue;
    for (JsonObject output : step["content"].as<JsonArray>()) {
      if (strcmp(output["type"] | "", "audio") != 0) continue;
      JsonString encoded = output["data"].as<JsonString>();
      if (!encoded.size()) continue;
      size_t decoded = 0;
      if (mbedtls_base64_decode(pcm + total, capacity - total, &decoded,
                                reinterpret_cast<const uint8_t*>(encoded.c_str()),
                                encoded.size()) != 0) {
        error = "PCM base64";
        return 0;
      }
      total += decoded;
    }
  }
  error = total ? "OK" : "no audio content";
  return total;
}
