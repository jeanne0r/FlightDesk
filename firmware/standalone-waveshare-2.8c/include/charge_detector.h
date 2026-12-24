#pragma once

#include <stdint.h>

// Appareil eteint : la carte n'a pas de fil « chargeur present », mais la tension de la batterie
// saute de 70 a 350 mV quand la charge demarre (mesure du 24.12.2026). Un releve par seconde.
class ChargeDetector {
 public:
  bool plugged(int millivolts) {
    if (count_ < kSettle) {  // la batterie remonte un peu juste apres l'arret
      ++count_;
      for (int& v : past_) v = millivolts;
      return false;
    }
    int lowest = past_[0];
    for (int v : past_) if (v < lowest) lowest = v;
    high_ = millivolts - lowest >= kStepMv ? high_ + 1 : 0;
    if (!high_) {
      past_[next_] = millivolts;
      next_ = (next_ + 1) % kPast;
    }
    return high_ >= 3;
  }

 private:
  static constexpr int kSettle = 20, kPast = 10, kStepMv = 45;
  int past_[kPast] = {};
  int count_ = 0, next_ = 0, high_ = 0;
};
