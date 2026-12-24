#pragma once
#include <math.h>
#include <stdint.h>

// Suivi d'un avion : il glisse sur une carte fixe, recentrée seulement près du bord.
struct GeoPoint {
  double lat;
  double lon;
};

enum class FollowSignal : uint8_t { Good, Weak, Lost };

constexpr uint32_t kFollowWeakMs = 25000;    // position normale : jusqu'à 15 s environ
constexpr uint32_t kFollowLostMs = 60000;    // au-delà, on n'extrapole plus
constexpr uint32_t kFollowHomeMs = 120000;   // retour automatique à la maison
constexpr double kFollowEdge = 0.62;         // part du rayon qui déclenche un recentrage
constexpr double kFollowLead = 0.45;         // place laissée en plus devant l'avion

inline FollowSignal followSignal(uint32_t ageMs) {
  return ageMs < kFollowWeakMs ? FollowSignal::Good
         : ageMs < kFollowLostMs ? FollowSignal::Weak : FollowSignal::Lost;
}

// Position après un trajet en ligne droite ; suffisant pour quelques dizaines de km.
inline GeoPoint travel(double lat, double lon, double trackDeg, double km) {
  const double rad = trackDeg * M_PI / 180.0;
  const double nextLat = lat + cos(rad) * km / 111.32;
  const double cosLat = cos((lat + nextLat) * 0.5 * M_PI / 180.0);
  return {nextLat, fabs(cosLat) > 0.01 ? lon + sin(rad) * km / (111.32 * cosLat) : lon};
}

inline GeoPoint extrapolate(double lat, double lon, double trackDeg, int speedKmh, bool motionKnown,
                            uint32_t ageMs, uint32_t maxAgeMs) {
  if (!motionKnown || speedKmh <= 0 || speedKmh > 1500) return {lat, lon};
  return travel(lat, lon, trackDeg, speedKmh * ((ageMs < maxAgeMs ? ageMs : maxAgeMs) / 3600000.0));
}

inline bool followNeedsRecenter(double distanceKm, int rangeKm) {
  return distanceKm > rangeKm * kFollowEdge;
}

// Nouveau centre : en avant de l'avion, qui repart donc du côté opposé à sa route.
inline GeoPoint followCenter(GeoPoint plane, double trackDeg, bool moving, int rangeKm) {
  return moving ? travel(plane.lat, plane.lon, trackDeg, rangeKm * kFollowLead) : plane;
}
