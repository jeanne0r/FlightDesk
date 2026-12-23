#pragma once

#include <Arduino.h>

enum class AircraftIcon : uint8_t { Light, Medium, Heavy, Super, Helicopter };

inline AircraftIcon classifyAircraft(String type, String category, String description) {
  type.trim();
  type.toUpperCase();
  category.trim();
  category.toUpperCase();
  if (category == "A7") return AircraftIcon::Helicopter;
  description.toUpperCase();
  if (type == "A388" || type == "A380" || type == "A225" || type == "AN225" ||
      description.indexOf("A380") >= 0) return AircraftIcon::Super;

  constexpr const char *helicopters[] = {
    "A109", "A119", "A139", "A169", "A189", "AS32", "AS50", "AS55", "AS65",
    "B06", "B212", "B407", "B412", "B429", "BK17", "EC20", "EC25", "EC30",
    "EC35", "EC45", "EC55", "H125", "H135", "H145", "H160", "H175", "H47",
    "H60", "MD52", "MD60", "R22", "R44", "R66", "S61", "S76", "S92",
  };
  for (const char *code : helicopters) if (type == code) return AircraftIcon::Helicopter;
  if (description.indexOf("HELICOPTER") >= 0 || description.indexOf("HÉLICOPTÈRE") >= 0) {
    return AircraftIcon::Helicopter;
  }
  if (type.startsWith("A33") || type.startsWith("A34") ||
      type.startsWith("A35") || type.startsWith("B74") || type.startsWith("B76") ||
      type.startsWith("B77") || type.startsWith("B78") || type == "A124") {
    return AircraftIcon::Heavy;
  }

  constexpr const char *light_types[] = {
    "C150", "C152", "C162", "C170", "C172", "C175", "C177", "C180", "C182",
    "C185", "C206", "C207", "C208", "C210", "C310", "D40", "DA40", "DA42",
    "DR40", "PA18", "PA28", "PA32", "P28A", "P28B", "P28R", "P28T", "SR20", "SR22",
  };
  for (const char *code : light_types) if (type == code) return AircraftIcon::Light;
  if (category == "A1" || category == "B1" || category == "B4") return AircraftIcon::Light;
  return category == "A5" ? AircraftIcon::Heavy : AircraftIcon::Medium;
}
