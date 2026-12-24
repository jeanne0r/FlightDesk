#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include <algorithm>

// Met une prise de voix à un niveau confortable. Le gain vient des passages parlés (90e centile
// des fenêtres de 20 ms) et non de la crête : un claquement ne bloque plus l'amplification.
// Sans dépendance Arduino, donc testable sur PC.
struct VoiceLevel {
  float speechRms = 0;  // niveau des passages parlés, avant gain
  float gain = 1;
};

inline VoiceLevel levelVoice(int16_t* samples, size_t count, float minSpeechRms, float maxGain) {
  constexpr size_t kWindow = 320;  // 20 ms à 16 kHz
  constexpr size_t kMaxWindows = 640;
  constexpr float kTargetRms = 5000.0f;  // environ -16 dBFS
  static float energy[kMaxWindows];
  VoiceLevel result;

  // Passe-haut vers 100 Hz : retire composante continue et grondements.
  float previousIn = count ? samples[0] : 0, previousOut = 0;
  size_t windows = 0, filled = 0;
  float sum = 0;
  for (size_t i = 0; i < count; ++i) {
    const float in = samples[i];
    previousOut = 0.9615f * (previousOut + in - previousIn);
    previousIn = in;
    samples[i] = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, previousOut)));
    sum += previousOut * previousOut;
    if (++filled == kWindow) {
      if (windows < kMaxWindows) energy[windows++] = sum / kWindow;
      filled = 0;
      sum = 0;
    }
  }
  if (!windows) return result;
  const size_t rank = windows * 9 / 10;
  std::nth_element(energy, energy + rank, energy + windows);
  result.speechRms = sqrtf(energy[rank]);
  if (result.speechRms < minSpeechRms) return result;  // silence : ne pas amplifier le souffle

  result.gain = std::max(1.0f, std::min(maxGain, kTargetRms / result.speechRms));
  constexpr float kKnee = 22000.0f, kRoom = 10700.0f;
  for (size_t i = 0; i < count; ++i) {
    float v = samples[i] * result.gain;
    const float a = fabsf(v);
    if (a > kKnee) v = copysignf(kKnee + kRoom * (1.0f - expf((kKnee - a) / kRoom)), v);
    samples[i] = static_cast<int16_t>(v);
  }
  return result;
}
