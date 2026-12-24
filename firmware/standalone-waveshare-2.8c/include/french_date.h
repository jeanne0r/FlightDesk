#pragma once
#include <stdio.h>
#include <time.h>

// Heure suisse, été et hiver compris. Faux tant que l'horloge n'est pas réglée.
// Le fuseau est remis à chaque appel : configTime() le repasse en UTC.
inline bool swissClock(time_t now, struct tm& clock) {
  if (now < 1700000000) return false;
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
  return localtime_r(&now, &clock) != nullptr;
}

// « jeudi 24 décembre 2026, 14 h 05 »
inline void frenchDate(const struct tm& clock, char* out, size_t size) {
  static const char* const days[] = {"dimanche", "lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi"};
  static const char* const months[] = {"janvier", "février", "mars", "avril", "mai", "juin", "juillet",
                                       "août", "septembre", "octobre", "novembre", "décembre"};
  snprintf(out, size, "%s %d%s %s %d, %d h %02d", days[clock.tm_wday % 7], clock.tm_mday,
           clock.tm_mday == 1 ? "er" : "", months[clock.tm_mon % 12], clock.tm_year + 1900, clock.tm_hour,
           clock.tm_min);
}
