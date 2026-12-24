#pragma once

// Curseur horizontal : le doigt donne directement la valeur, de 0 a 100.
constexpr int kSliderX = 88;
constexpr int kSliderW = 304;
constexpr int kSliderH = 37;
constexpr int kSliderKnob = 13;  // rayon du bouton
constexpr int kSliderFrom = kSliderX + 20;
constexpr int kSliderTo = kSliderX + kSliderW - 20;

constexpr int sliderValue(int x) {
  return x <= kSliderFrom ? 0 : x >= kSliderTo ? 100
         : ((x - kSliderFrom) * 100 + (kSliderTo - kSliderFrom) / 2) / (kSliderTo - kSliderFrom);
}
constexpr int sliderKnobX(int value) { return kSliderFrom + (kSliderTo - kSliderFrom) * value / 100; }
