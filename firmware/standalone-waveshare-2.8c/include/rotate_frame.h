#pragma once

#include <math.h>
#include <stdint.h>

// Rotation d'une image carrée RGB565 au degré près, dans le sens horaire, autour du centre.
// Sans dépendance Arduino, donc testable sur PC.
struct FrameRotation {
  int size = 0;
  int32_t c = 65536, s = 0;  // cosinus et sinus en virgule fixe 16.16
  bool exact = true;         // 0, 90, 180, 270 : copie sans lissage

  FrameRotation(int frameSize, int degrees) : size(frameSize) {
    const double a = degrees * 3.14159265358979323846 / 180.0;
    c = static_cast<int32_t>(lround(cos(a) * 65536.0));
    s = static_cast<int32_t>(lround(sin(a) * 65536.0));
    exact = degrees % 90 == 0;
  }

  // Coordonnées (16.16) dans l'image d'origine pour un pixel de l'écran.
  void source(int x, int y, int32_t& sx, int32_t& sy) const {
    const int32_t dx = 2 * x - (size - 1), dy = 2 * y - (size - 1);
    const int32_t mid = (size - 1) * 32768;
    sx = mid + (c / 2) * dx + (s / 2) * dy;
    sy = mid - (s / 2) * dx + (c / 2) * dy;
  }

  // Le doigt suit la même transformation que l'image.
  void touch(uint16_t& x, uint16_t& y) const {
    int32_t sx, sy;
    source(x, y, sx, sy);
    x = clamp((sx + 32768) >> 16);
    y = clamp((sy + 32768) >> 16);
  }

  void strip(const uint16_t* src, uint16_t* out, int top, int rows) const { block(src, out, 0, size, top, rows); }

  // Calcule un rectangle de l'écran, rangé sans trou dans `out`. Travail par petits carrés : les
  // lectures en PSRAM restent groupées, même à 90 degrés.
  __attribute__((optimize("O3"))) void block(const uint16_t* src, uint16_t* out, int from,
                                              int width, int top, int rows) const {
    constexpr int kTile = 16;
    const int32_t radius2 = size * size;
    const int32_t limit = (size - 1) << 16;
    for (int left = from; left < from + width; left += kTile) {
      const int right = left + kTile < from + width ? left + kTile : from + width;
      for (int row = 0; row < rows; ++row) {
        const int y = top + row;
        const int32_t dy = 2 * y - (size - 1);
        uint16_t* dst = out + row * width + left - from;
        int32_t sx, sy;
        source(left, y, sx, sy);
        for (int x = left; x < right; ++x, ++dst, sx += c, sy -= s) {
          const int32_t dx = 2 * x - (size - 1);
          if (dx * dx + dy * dy > radius2) {  // hors de la dalle ronde
            *dst = 0;
            continue;
          }
          if (exact) {
            *dst = src[clamp((sy + 32768) >> 16) * size + clamp((sx + 32768) >> 16)];
            continue;
          }
          const int32_t px = sx < 0 ? 0 : sx >= limit ? limit - 1 : sx;
          const int32_t py = sy < 0 ? 0 : sy >= limit ? limit - 1 : sy;
          const uint16_t* p = src + (py >> 16) * size + (px >> 16);
          const uint32_t fx = (px >> 11) & 31, fy = (py >> 11) & 31;
          const uint16_t a = p[0], b = p[1], d = p[size], e = p[size + 1];
          if (a == b && a == d && a == e) {  // aplats : la majorité de l'image
            *dst = a;
            continue;
          }
          const uint32_t we = (fx * fy + 16) >> 5;
          const uint32_t mixed = spread(a) * (32 - fx - fy + we) + spread(b) * (fx - we) +
                                 spread(d) * (fy - we) + spread(e) * we;
          const uint32_t r = (mixed >> 5) & 0x07E0F81F;
          *dst = static_cast<uint16_t>(r | (r >> 16));
        }
      }
    }
  }

 private:
  int clamp(int v) const { return v < 0 ? 0 : v >= size ? size - 1 : v; }
  // Écarte les trois couleurs pour les mélanger en une seule multiplication.
  static inline uint32_t spread(uint16_t v) { return (v | (static_cast<uint32_t>(v) << 16)) & 0x07E0F81F; }
};
