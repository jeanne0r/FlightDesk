#pragma once

#include <stdint.h>
#include <string.h>

#include "rotate_frame.h"

// L'écran est découpé en carreaux : seuls ceux qui changent sont recopiés, tournés et envoyés.
constexpr int kTileSize = 16;
constexpr int kTilesPerSide = 480 / kTileSize;

struct TileSet {
  uint8_t on[kTilesPerSide * kTilesPerSide] = {};
  void mark(int x, int y) { on[(y / kTileSize) * kTilesPerSide + x / kTileSize] = 1; }
  bool get(int column, int row) const { return on[row * kTilesPerSide + column]; }
  void fill(bool value) { memset(on, value, sizeof(on)); }
  void add(const TileSet& other) {
    for (unsigned i = 0; i < sizeof(on); ++i) on[i] |= other.on[i];
  }
};

// Remet le fond dans les carreaux marqués.
inline void restoreTiles(uint16_t* frame, const uint16_t* base, const TileSet& tiles) {
  constexpr int width = kTilesPerSide * kTileSize;
  for (int row = 0; row < kTilesPerSide; ++row) {
    for (int column = 0; column < kTilesPerSide; ++column) {
      if (!tiles.get(column, row)) continue;
      int end = column + 1;
      while (end < kTilesPerSide && tiles.get(end, row)) ++end;
      for (int y = row * kTileSize; y < (row + 1) * kTileSize; ++y) {
        const int at = y * width + column * kTileSize;
        memcpy(frame + at, base + at, (end - column) * kTileSize * sizeof(uint16_t));
      }
      column = end;
    }
  }
}

// Pour chaque carreau de l'écran, les carreaux de l'image dont il dépend une fois tourné.
struct TileFootprints {
  struct Box { uint8_t x0, y0, x1, y1; bool visible; };
  Box boxes[kTilesPerSide * kTilesPerSide];

  void build(const FrameRotation& rotation) {
    const int last = rotation.size - 1;
    const auto tile = [&](int32_t value) {
      const int pixel = value >> 16;
      return static_cast<uint8_t>((pixel < 0 ? 0 : pixel > last ? last : pixel) / kTileSize);
    };
    for (int row = 0; row < kTilesPerSide; ++row) {
      for (int column = 0; column < kTilesPerSide; ++column) {
        const int left = column * kTileSize, top = row * kTileSize;
        int32_t minX = INT32_MAX, minY = INT32_MAX, maxX = INT32_MIN, maxY = INT32_MIN;
        bool visible = false;
        for (int corner = 0; corner < 4; ++corner) {
          int32_t sx, sy;
          const int x = left + (corner & 1) * (kTileSize - 1), y = top + (corner >> 1) * (kTileSize - 1);
          rotation.source(x, y, sx, sy);
          if (sx < minX) minX = sx;
          if (sx > maxX) maxX = sx;
          if (sy < minY) minY = sy;
          if (sy > maxY) maxY = sy;
          const int dx = 2 * x - last, dy = 2 * y - last;
          visible |= dx * dx + dy * dy <= rotation.size * rotation.size;
        }
        // Une marge d'un pixel couvre le lissage et les arrondis.
        boxes[row * kTilesPerSide + column] = {tile(minX - 65536), tile(minY - 65536), tile(maxX + 2 * 65536),
                                               tile(maxY + 2 * 65536), visible};
      }
    }
  }

  bool changed(int column, int row, const TileSet& tiles) const {
    const Box& box = boxes[row * kTilesPerSide + column];
    if (!box.visible) return false;
    for (int y = box.y0; y <= box.y1; ++y) {
      for (int x = box.x0; x <= box.x1; ++x) {
        if (tiles.get(x, y)) return true;
      }
    }
    return false;
  }
};
