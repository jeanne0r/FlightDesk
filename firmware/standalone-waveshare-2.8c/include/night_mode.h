#pragma once

#include <stdint.h>

// Une valeur de jour et une de nuit ; les boutons +/- reglent celle qui est en service.
struct DayNightLevel {
  uint8_t day, night;
  uint8_t current(bool isNight) const { return isNight ? night : day; }
  // Rend vrai si la valeur a change.
  bool adjust(bool isNight, int offset, int minimum) {
    uint8_t& level = isNight ? night : day;
    int next = level + offset;
    next = next < minimum ? minimum : next > 100 ? 100 : next;
    if (next == level) return false;
    level = static_cast<uint8_t>(next);
    return true;
  }
};

constexpr bool isNightHour(int hour) { return hour >= 22 || hour < 7; }
