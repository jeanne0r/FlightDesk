#pragma once

#include <math.h>
#include <stdint.h>

// OpenStreetMap n'existe qu'à des échelles doublant à chaque niveau. On la ramène à celle du
// radar, pour qu'un avion soit dessiné au-dessus du bon village.

// Pixels de carte pour un pixel de radar.
inline double mapPixelsPerRadarPixel(double lat, int zoom, int rangeKm, int plotRadius) {
  const double mapMeters = 156543.03392 * cos(lat * M_PI / 180.0) / static_cast<double>(1UL << zoom);
  return rangeKm * 1000.0 / plotRadius / mapMeters;
}

// Réduit ou agrandit l'image carrée `src` autour de son centre, avec lissage.
inline void resampleMap(const uint16_t* src, int side, uint16_t* dst, int size, double scale, int radius,
                        uint16_t outside) {
  const auto spread = [](uint16_t v) { return (v | (static_cast<uint32_t>(v) << 16)) & 0x07E0F81Fu; };
  const int32_t step = static_cast<int32_t>(lround(scale * 65536.0));
  const int32_t limit = (side - 1) << 16;
  const int middle = size / 2;
  for (int y = 0; y < size; ++y) {
    const int dy = y - middle;
    for (int x = 0; x < size; ++x) {
      const int dx = x - middle;
      uint16_t& out = dst[y * size + x];
      if (dx * dx + dy * dy > radius * radius) { out = outside; continue; }
      int32_t px = (side / 2 << 16) + dx * step, py = (side / 2 << 16) + dy * step;
      px = px < 0 ? 0 : px >= limit ? limit - 1 : px;
      py = py < 0 ? 0 : py >= limit ? limit - 1 : py;
      const uint16_t* p = src + (py >> 16) * side + (px >> 16);
      const uint32_t fx = (px >> 11) & 31, fy = (py >> 11) & 31, both = (fx * fy + 16) >> 5;
      const uint32_t mixed = spread(p[0]) * (32 - fx - fy + both) + spread(p[1]) * (fx - both) +
                             spread(p[side]) * (fy - both) + spread(p[side + 1]) * both;
      const uint32_t r = (mixed >> 5) & 0x07E0F81Fu;
      out = static_cast<uint16_t>(r | (r >> 16));
    }
  }
}
