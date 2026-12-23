#pragma once

#include <stddef.h>
#include <stdint.h>

// Convertit sur place du PCM 24 kHz en 16 kHz, au fur et à mesure de son arrivée :
// trois échantillons donnent deux échantillons, avec un court filtre passe-bas.
// La sortie reste toujours en retard sur l'entrée, donc le même tampon suffit.
class VoiceResampler {
 public:
  explicit VoiceResampler(int16_t* samples) : samples_(samples) {}

  // `available` : échantillons 24 kHz reçus au total. Retourne le total à 16 kHz.
  size_t advance(size_t available) {
    while (in_ + 3 <= available) {
      const int a = samples_[in_], b = samples_[in_ + 1], c = samples_[in_ + 2];
      if (!in_) previous_ = a;
      samples_[out_++] = static_cast<int16_t>((previous_ + 2 * a + b) / 4);
      samples_[out_++] = static_cast<int16_t>((b + c) / 2);
      previous_ = c;
      in_ += 3;
    }
    return out_;
  }

 private:
  int16_t* samples_;
  size_t in_ = 0, out_ = 0;
  int previous_ = 0;
};
