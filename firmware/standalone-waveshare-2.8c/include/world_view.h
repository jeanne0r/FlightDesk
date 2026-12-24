#pragma once

#include <math.h>
#include <stdint.h>

// Carte du monde de l'écran VOYAGE : le monde entier, ou une région agrandie.
struct WorldView {
  double lat = 12, lon = 0;       // centre
  double perLat = 1.45, perLon = 1.18;  // pixels par degré
  bool region = false;

  static WorldView around(double lat, double lon) {
    WorldView view;
    view.region = true;
    view.lat = lat > 68 ? 68 : lat < -50 ? -50 : lat;
    view.lon = lon;
    view.perLat = 10;
    view.perLon = 10 * cos(view.lat * M_PI / 180.0);
    return view;
  }
  static double wrap(double lon) { return lon > 180 ? lon - 360 : lon < -180 ? lon + 360 : lon; }

  void project(double toLat, double toLon, int& x, int& y) const {
    x = 240 + static_cast<int>(lround(wrap(toLon - lon) * perLon));
    y = 240 - static_cast<int>(lround((toLat - lat) * perLat));
  }
  // Faux en dehors de la carte.
  bool locate(int x, int y, double& toLat, double& toLon) const {
    const double east = (x - 240) / perLon;
    toLat = lat - (y - 240) / perLat;
    toLon = wrap(lon + east);
    return fabs(east) <= 180 && toLat <= 82 && toLat >= -57;
  }
};

constexpr int kWorldMapW = 2160;
constexpr int kWorldMapH = 1080;

inline bool worldLand(const uint8_t* bits, int column, int row) {
  if (row < 0 || row >= kWorldMapH) return false;
  column = (column % kWorldMapW + kWorldMapW) % kWorldMapW;
  return bits[row * (kWorldMapW / 8) + column / 8] >> (7 - column % 8) & 1;
}

// Part de terre autour d'un point, de 0 à 16, pour des côtes lissées.
inline int landShare(const uint8_t* bits, double lat, double lon, bool region) {
  const float column = static_cast<float>((lon + 180) * (kWorldMapW / 360.0) - 0.5);
  const float row = static_cast<float>((90 - lat) * (kWorldMapH / 180.0) - 0.5);
  const int c = static_cast<int>(floorf(column)), r = static_cast<int>(floorf(row));
  if (!region) {  // un pixel d'écran couvre environ 5 points : moyenne sur 4 x 4
    int land = 0;
    for (int dy = -1; dy <= 2; ++dy) for (int dx = -1; dx <= 2; ++dx) land += worldLand(bits, c + dx, r + dy);
    return land;
  }
  const float fx = column - c, fy = row - r;
  const float share = (worldLand(bits, c, r) * (1 - fx) + worldLand(bits, c + 1, r) * fx) * (1 - fy) +
                      (worldLand(bits, c, r + 1) * (1 - fx) + worldLand(bits, c + 1, r + 1) * fx) * fy;
  const float sharp = (share - 0.5f) * 2.5f + 0.5f;  // côte nette mais sans escalier
  return sharp <= 0 ? 0 : sharp >= 1 ? 16 : static_cast<int>(sharp * 16);
}
