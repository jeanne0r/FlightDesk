#include "remote_log.h"

#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <freertos/semphr.h>

#include "log_ring.h"

namespace {
constexpr size_t kLogBytes = 4096;
RTC_NOINIT_ATTR LogRing<kLogBytes> ring;
}  // namespace

RemoteLog Log;

void RemoteLog::begin() {
  if (mutex_) return;
  previous_ = static_cast<char*>(heap_caps_malloc(kLogBytes + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (previous_) ring.copy(previous_);
  ring.clear();
  mutex_ = xSemaphoreCreateMutex();
}

size_t RemoteLog::write(const uint8_t* data, size_t length) {
  Serial.write(data, length);
  if (!mutex_ || xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) != pdTRUE) return length;
  for (size_t i = 0; i < length; ++i) {
    const char c = static_cast<char>(data[i]);
    if (c == '\r') continue;
    if (lineStart_ && c != '\n') {
      char stamp[16];
      const uint32_t ms = millis();
      const int n = snprintf(stamp, sizeof(stamp), "%lu.%lu ", static_cast<unsigned long>(ms / 1000),
                             static_cast<unsigned long>(ms % 1000 / 100));
      ring.append(stamp, n);
    }
    ring.append(&c, 1);
    lineStart_ = c == '\n';
  }
  xSemaphoreGive(mutex_);
  return length;
}

String RemoteLog::current() {
  String out;
  char* copy = static_cast<char*>(heap_caps_malloc(kLogBytes + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!copy) return out;
  if (mutex_ && xSemaphoreTake(mutex_, pdMS_TO_TICKS(100)) == pdTRUE) {
    ring.copy(copy);
    xSemaphoreGive(mutex_);
    out = copy;
  }
  heap_caps_free(copy);
  return out;
}
