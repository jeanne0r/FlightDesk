#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minimp3.h"

// Outils de la musique en ligne, sans dependance Arduino, donc testables sur PC.

// Ramene du son (44,1 ou 48 kHz) a 16 kHz mono, avec un filtre contre le repliement.
class MusicResampler {
 public:
  void reset(int inputHz) {
    inputHz_ = inputHz;
    phase_ = 0;
    head_ = 0;
    memset(history_, 0, sizeof(history_));
    const float cutoff = (inputHz < 16000 ? inputHz * 0.45f : 7200.0f) / inputHz;
    for (int p = 0; p < kPhases; ++p) {
      float sum = 0;
      for (int t = 0; t < kTaps; ++t) {
        const float x = t - (kTaps / 2 - 1) - static_cast<float>(p) / kPhases;
        const float a = 2.0f * kPi * cutoff * x;
        const float sinc = fabsf(a) < 1e-5f ? 1.0f : sinf(a) / a;
        const float window = fabsf(x) >= kTaps / 2 ? 0.0f : 0.5f + 0.5f * cosf(2.0f * kPi * x / kTaps);
        sum += filter_[p][t] = sinc * window;
      }
      for (int t = 0; t < kTaps; ++t) filter_[p][t] /= sum;
    }
  }
  int inputHz() const { return inputHz_; }

  template <typename Sink>
  void push(float sample, Sink&& sink) {
    history_[head_] = history_[head_ + kTaps] = sample;
    head_ = (head_ + 1) % kTaps;
    // phase_ : position de la prochaine sortie, en 1/16000 d'echantillon d'entree.
    while (phase_ < 16000) {
      const float* taps = filter_[phase_ * kPhases / 16000];
      const float* samples = history_ + head_;
      float value = 0;
      for (int t = 0; t < kTaps; ++t) value += samples[t] * taps[t];
      sink(static_cast<int16_t>(value > 32767.0f ? 32767.0f : value < -32768.0f ? -32768.0f : value));
      phase_ += inputHz_;
    }
    phase_ -= 16000;
  }

 private:
  static constexpr int kTaps = 32, kPhases = 64;
  static constexpr float kPi = 3.14159265f;
  int inputHz_ = 0, phase_ = 0, head_ = 0;
  float history_[2 * kTaps] = {};
  float filter_[kPhases][kTaps] = {};
};

// Decode un flux MP3 decoupe n'importe ou.
class MusicDecoder {
 public:
  void reset() {
    mp3dec_init(&decoder_);
    fill_ = 0;
    resampler_.reset(44100);
  }

  template <typename Sink>
  void feed(const uint8_t* data, size_t size, Sink&& sink) {
    while (size) {
      const size_t count = size < sizeof(input_) - fill_ ? size : sizeof(input_) - fill_;
      memcpy(input_ + fill_, data, count);
      fill_ += count;
      data += count;
      size -= count;
      decode(kReserve, sink);
    }
  }
  template <typename Sink>
  void finish(Sink&& sink) { decode(1, sink); }

 private:
  // Assez pour deux trames : minimp3 verifie la suivante avant d'accepter la premiere.
  static constexpr size_t kReserve = 4096;

  template <typename Sink>
  void decode(size_t reserve, Sink& sink) {
    size_t used = 0;
    while (fill_ - used >= reserve) {
      mp3dec_frame_info_t info = {};
      const int count = mp3dec_decode_frame(&decoder_, input_ + used, static_cast<int>(fill_ - used), pcm_, &info);
      if (info.frame_bytes <= 0) break;
      used += info.frame_bytes;
      if (!count || info.hz < 8000) continue;
      if (info.hz != resampler_.inputHz()) resampler_.reset(info.hz);
      for (int i = 0; i < count; ++i) {
        resampler_.push(info.channels == 2 ? (pcm_[2 * i] + pcm_[2 * i + 1]) * 0.5f : pcm_[i], sink);
      }
    }
    // Rien de reconnu dans un tampon plein : on avance pour ne jamais rester bloque.
    if (!used && fill_ == sizeof(input_)) used = fill_ / 2;
    fill_ -= used;
    memmove(input_, input_ + used, fill_);
  }

  mp3dec_t decoder_;
  uint8_t input_[8192];
  size_t fill_ = 0;
  int16_t pcm_[MINIMP3_MAX_SAMPLES_PER_FRAME];
  MusicResampler resampler_;
};

// Retire les titres glisses dans le flux d'une webradio (ICY).
class IcyFilter {
 public:
  void reset(size_t interval) {
    interval_ = left_ = interval;
    meta_ = metaLength_ = 0;
    lengthNext_ = false;
    title_[0] = '\0';
    fresh_ = false;
  }

  // Audio(const uint8_t*, size_t) recoit uniquement le son.
  template <typename Audio>
  void feed(const uint8_t* data, size_t size, Audio&& audio) {
    if (!interval_) { audio(data, size); return; }
    while (size) {
      if (left_) {
        const size_t count = size < left_ ? size : left_;
        audio(data, count);
        data += count;
        size -= count;
        left_ -= count;
        lengthNext_ = !left_;
        continue;
      }
      const char c = static_cast<char>(*data++);
      --size;
      if (lengthNext_) {
        lengthNext_ = false;
        meta_ = static_cast<uint8_t>(c) * 16;
        metaLength_ = 0;
      } else {
        if (metaLength_ < sizeof(text_) - 1) text_[metaLength_++] = c;
        if (!--meta_) parse();
      }
      if (!meta_) left_ = interval_;
    }
  }

  // Vrai une seule fois par nouveau titre.
  bool takeTitle(char* out, size_t capacity) {
    if (!fresh_) return false;
    fresh_ = false;
    strncpy(out, title_, capacity - 1);
    out[capacity - 1] = '\0';
    return true;
  }

 private:
  static bool validUtf8(const char* s) {
    while (*s) {
      const uint8_t c = static_cast<uint8_t>(*s++);
      int more = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
      if (more < 0) return false;
      while (more--) if ((static_cast<uint8_t>(*s++) & 0xC0) != 0x80) return false;
    }
    return true;
  }

  void parse() {
    text_[metaLength_] = '\0';
    const char* start = strstr(text_, "StreamTitle='");
    if (!start) return;
    start += 13;
    const char* end = strstr(start, "';");
    if (!end) return;
    text_[end - text_] = '\0';
    const bool utf8 = validUtf8(start);
    size_t n = 0;
    for (; *start && n < sizeof(title_) - 3; ++start) {
      const uint8_t c = static_cast<uint8_t>(*start);
      if (utf8 || c < 0x80) title_[n++] = *start;
      else {  // ancien flux en Latin-1
        title_[n++] = static_cast<char>(0xC0 | (c >> 6));
        title_[n++] = static_cast<char>(0x80 | (c & 0x3F));
      }
    }
    title_[n] = '\0';
    fresh_ = true;
  }

  size_t interval_ = 0, left_ = 0, meta_ = 0, metaLength_ = 0;
  bool lengthNext_ = false, fresh_ = false;
  char text_[512];
  char title_[160] = "";
};
