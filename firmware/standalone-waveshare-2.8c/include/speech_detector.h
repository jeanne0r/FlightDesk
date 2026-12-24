#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>

// Repère le début et la fin d'une phrase, par fenêtres de 20 ms à 16 kHz.
// Le seuil suit le bruit de la pièce. Sans dépendance Arduino, donc testable sur PC.
class SpeechDetector {
 public:
  static constexpr size_t kWindow = 320;
  enum class State : uint8_t { Waiting, Speaking, Finished };

  explicit SpeechDetector(float minimumRms) : minimum_(minimumRms), noise_(minimumRms / 2) {}

  State feed(const int16_t* window) {
    if (state_ == State::Finished) return state_;
    float mean = 0, energy = 0;
    for (size_t i = 0; i < kWindow; ++i) mean += window[i];
    mean /= kWindow;
    for (size_t i = 0; i < kWindow; ++i) energy += (window[i] - mean) * (window[i] - mean);
    const float rms = sqrtf(energy / kWindow);
    if (calibration_ < kCalibrationWindows) {
      // Le minimum resiste a une phrase deja commencee ; borne pour ne pas devenir sourd.
      quietest_ = calibration_ ? fminf(quietest_, rms) : rms;
      if (++calibration_ == kCalibrationWindows) noise_ = fminf(quietest_ * 1.1f, minimum_ * 2.3f);
      return state_;
    }
    const float start = fmaxf(minimum_, noise_ * 2.5f);

    if (state_ == State::Waiting) {
      // Descend vite vers le calme, monte lentement avec un bruit qui s'installe.
      noise_ += (rms - noise_) * (rms < noise_ ? 0.2f : 0.01f);
      recent_ = static_cast<uint8_t>((recent_ << 1) | (rms > start));
      if (__builtin_popcount(recent_) >= 6) {  // 120 ms sur 160 : écarte les claquements
        state_ = State::Speaking;
        threshold_ = start * 0.7f;
        quiet_ = 0;
        level_ = rms;
      }
    } else {
      level_ = rms > level_ ? rms : level_ * 0.995f;
      quiet_ = rms > fmaxf(threshold_, level_ * 0.15f) ? 0 : quiet_ + 1;
      if (quiet_ >= kEndWindows) state_ = State::Finished;
    }
    return state_;
  }
  State state() const { return state_; }

 private:
  static constexpr int kEndWindows = 50;  // 1 s de silence termine la phrase
  static constexpr int kCalibrationWindows = 15;  // 300 ms
  float minimum_, noise_, threshold_ = 0, level_ = 0, quietest_ = 0;
  int calibration_ = 0;
  uint8_t recent_ = 0;
  int quiet_ = 0;
  State state_ = State::Waiting;
};
