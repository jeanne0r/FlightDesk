#pragma once

#include <stdint.h>
#include <string.h>

// Regles d'alerte du radar. Sans dependance Arduino, donc testables sur PC.
enum class AlertKind : uint8_t { None, Rare, Helicopter, Emergency };

constexpr double kHelicopterAlertKm = 10;
constexpr double kRareAlertKm = 50;

inline bool rareType(const char* type) {
  // Geants, avions cargo speciaux et avions historiques.
  static const char* const types[] = {"A388", "A124", "A225", "A3ST", "A337", "BLCF", "CONC", "CONI", "DC3",
                                      "DC4", "DC6", "JU52", "B17", "B29", "SPIT", "HURI", "P51", "ME09",
                                      "CORS", "HUNT", "VAMP", "L39", "CAT"};
  for (const char* code : types) if (!strcmp(type, code)) return true;
  return false;
}

// Les codes 7500, 7600 et 7700 valent partout sur le radar ; le reste seulement pres de la maison.
inline AlertKind classifyAlert(const char* squawk, bool military, bool helicopter, const char* type, double homeKm) {
  if (!strcmp(squawk, "7700") || !strcmp(squawk, "7600") || !strcmp(squawk, "7500")) return AlertKind::Emergency;
  if (helicopter && homeKm <= kHelicopterAlertKm) return AlertKind::Helicopter;
  if ((military || rareType(type)) && homeKm <= kRareAlertKm) return AlertKind::Rare;
  return AlertKind::None;
}

// Un meme appareil n'alerte qu'une fois par heure, sauf si le motif devient plus grave.
class AlertMemory {
 public:
  bool shouldAlert(const char* hex, AlertKind kind, uint32_t now) const {
    for (const auto& e : entries_) {
      if (e.hex[0] && !strcmp(e.hex, hex) && now - e.at < kRepeatMs && e.kind >= kind) return false;
    }
    return true;
  }
  void remember(const char* hex, AlertKind kind, uint32_t now) {
    Entry* slot = nullptr;
    for (auto& e : entries_) if (!strcmp(e.hex, hex)) slot = &e;
    if (!slot) { slot = &entries_[next_]; next_ = (next_ + 1) % kSize; }
    strncpy(slot->hex, hex, sizeof(slot->hex) - 1);
    slot->kind = kind;
    slot->at = now;
  }

 private:
  static constexpr uint32_t kRepeatMs = 60 * 60 * 1000;
  static constexpr int kSize = 32;
  struct Entry { char hex[8] = ""; AlertKind kind = AlertKind::None; uint32_t at = 0; };
  Entry entries_[kSize];
  int next_ = 0;
};
