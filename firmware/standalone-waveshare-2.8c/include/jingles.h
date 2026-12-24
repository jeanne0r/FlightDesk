#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>

// Jingles de demarrage et d'arret, et alarme : compositions originales, calculees au vol.
// Sans dependance Arduino, donc ecoutables et testables sur PC.
enum class Jingle : uint8_t { Startup, Shutdown, Alarm, Emergency };

struct JingleNote { float startS, hz, seconds, level; };

class JinglePlayer {
 public:
  static constexpr int kRate = 16000;

  explicit JinglePlayer(Jingle which) : which_(which) {
    // Nappe en re majeur qui s'ouvre vers l'aigu.
    static const JingleNote startup[] = {
        {0.00f, 146.83f, 3.4f, 0.55f}, {0.00f, 220.00f, 3.2f, 0.45f}, {0.18f, 369.99f, 2.8f, 0.45f},
        {0.42f, 440.00f, 2.6f, 0.45f}, {0.66f, 587.33f, 2.5f, 0.50f}, {0.90f, 659.26f, 2.4f, 0.40f},
        {1.20f, 880.00f, 2.4f, 0.45f}, {1.62f, 1174.66f, 2.2f, 0.30f}};
    // La meme couleur qui se referme vers le grave.
    static const JingleNote shutdown[] = {
        {0.00f, 880.00f, 1.6f, 0.50f}, {0.22f, 659.26f, 1.6f, 0.45f}, {0.44f, 440.00f, 1.7f, 0.50f},
        {0.70f, 293.66f, 1.9f, 0.55f}, {0.70f, 146.83f, 1.9f, 0.50f}};
    if (which == Jingle::Startup) { notes_ = startup; count_ = 8; total_ = 3.7f * kRate; }
    else if (which == Jingle::Shutdown) { notes_ = shutdown; count_ = 5; total_ = 2.7f * kRate; }
    else total_ = (which == Jingle::Emergency ? 4 * 0.8f : 2 * 0.8f) * kRate;
  }

  // Remplit `out` ; renvoie 0 a la fin.
  size_t render(int16_t* out, size_t capacity) {
    size_t n = 0;
    while (n < capacity && at_ < total_) {
      const float value = notes_ ? melody() : siren();
      const float clipped = value > 1 ? 1 : value < -1 ? -1 : value;
      out[n++] = static_cast<int16_t>(clipped * 26000);
      ++at_;
    }
    return n;
  }
  uint32_t samples() const { return total_; }

 private:
  struct Voice { float phase = 0, decay = 1; };

  static float sine(float turns) {  // sinus approche, precis a 0,1 %
    turns -= floorf(turns);
    float x = turns * 2 - 1;  // -1..1, soit -pi..pi
    float y = 4 * x * (1 - fabsf(x));
    return -(0.225f * (y * fabsf(y) - y) + y);
  }

  float melody() {
    const float t = static_cast<float>(at_) / kRate;
    float sum = 0;
    for (int i = 0; i < count_; ++i) {
      const JingleNote& note = notes_[i];
      const float age = t - note.startS;
      if (age < 0 || age >= note.seconds) continue;
      Voice& voice = voices_[i];
      voice.phase += note.hz / kRate;
      const float left = 1 - age / note.seconds;
      const float attack = age < 0.03f ? age / 0.03f : 1;
      const float envelope = attack * left * left;
      const float bright = envelope * left * left;  // les harmoniques s'eteignent plus vite
      sum += note.level * (envelope * sine(voice.phase) + 0.35f * envelope * sine(voice.phase * 1.003f + 0.3f) +
                           0.30f * bright * sine(voice.phase * 2) + 0.12f * bright * sine(voice.phase * 3));
    }
    return sum * 0.42f;
  }

  // Sirene : la frequence monte puis retombe, avec des harmoniques pour porter.
  float siren() {
    constexpr uint32_t period = 0.8f * kRate, sound = 0.72f * kRate;
    const uint32_t k = at_ % period;
    if (k >= sound) return 0;
    const float part = static_cast<float>(k) / sound;
    const float rise = part < 0.7f ? part / 0.7f : (1 - part) / 0.3f;
    const float low = which_ == Jingle::Emergency ? 700 : 600, high = which_ == Jingle::Emergency ? 1700 : 1200;
    voices_[0].phase += (low + (high - low) * rise) / kRate;
    if (voices_[0].phase > 1) voices_[0].phase -= 1;
    const uint32_t edge = kRate / 100;
    const float envelope = k < edge ? static_cast<float>(k) / edge : sound - k < edge ? static_cast<float>(sound - k) / edge : 1;
    const float p = voices_[0].phase;
    return envelope * (0.62f * sine(p) + 0.22f * sine(p * 3) + 0.10f * sine(p * 5));
  }

  Jingle which_;
  const JingleNote* notes_ = nullptr;
  int count_ = 0;
  uint32_t at_ = 0, total_ = 0;
  Voice voices_[8];
};
