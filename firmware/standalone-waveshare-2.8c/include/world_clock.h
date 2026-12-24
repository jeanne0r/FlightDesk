#pragma once

#include <stdint.h>

// Heure locale d'un aéroport sans toucher au fuseau du système (réglé sur la Suisse).
// Règles d'été : 0 aucune, 1 Europe, 2 Amérique du Nord, 3 Australie, 4 Nouvelle-Zélande,
// 5 inconnue : on n'affiche pas d'heure plutôt que d'en donner une fausse.
constexpr uint8_t kUnknownSummerRule = 5;

// Jours depuis le 1er janvier 1970 (calendrier grégorien).
inline int64_t daysFromCivil(int64_t y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

inline int yearOf(int64_t days) {
  int64_t year = 1970 + days / 366;
  while (daysFromCivil(year + 1, 1, 1) <= days) ++year;
  return static_cast<int>(year);
}

// Le 1er janvier 1970 était un jeudi.
inline int64_t sundayOnOrAfter(int64_t days) { return days + (10 - days % 7) % 7; }
inline int64_t nthSunday(int year, int month, int n) {
  return sundayOnOrAfter(daysFromCivil(year, month, 1)) + 7 * (n - 1);
}
inline int64_t lastSunday(int year, int month) { return sundayOnOrAfter(daysFromCivil(year, month + 1, 1)) - 7; }

inline bool summerTime(int64_t utc, int offsetMinutes, uint8_t rule) {
  const int year = yearOf(utc / 86400);
  const int64_t shift = offsetMinutes * 60;
  int64_t from = 0, to = 0;
  switch (rule) {
    case 1: from = lastSunday(year, 3) * 86400 + 3600; to = lastSunday(year, 10) * 86400 + 3600; break;
    case 2: from = nthSunday(year, 3, 2) * 86400 + 7200 - shift; to = nthSunday(year, 11, 1) * 86400 + 3600 - shift; break;
    case 3: from = nthSunday(year, 10, 1) * 86400 + 7200 - shift; to = nthSunday(year, 4, 1) * 86400 + 7200 - shift; break;
    case 4: from = lastSunday(year, 9) * 86400 + 7200 - shift; to = nthSunday(year, 4, 1) * 86400 + 7200 - shift; break;
    default: return false;
  }
  return from < to ? utc >= from && utc < to : utc >= from || utc < to;
}

// Minutes depuis minuit, ou -1 si l'heure est inconnue.
inline int airportMinutes(int64_t utc, int offsetMinutes, uint8_t rule) {
  if (utc < 1700000000 || rule >= kUnknownSummerRule) return -1;
  const int64_t there = utc + (offsetMinutes + (summerTime(utc, offsetMinutes, rule) ? 60 : 0)) * 60;
  return static_cast<int>(there % 86400 / 60);
}
