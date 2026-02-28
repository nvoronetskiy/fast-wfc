#pragma once

#include <cstdint>
#include <random>
#include <vector>

namespace fastwfc_helpers {

/**
 * Simple bitmap: RGBA pixels, row-major.
 * Index: y * width + x.
 */
struct Bitmap {
  int width = 0;
  int height = 0;
  std::vector<std::uint32_t> pixels;

  Bitmap() = default;
  Bitmap(int w, int h) : width(w), height(h), pixels(static_cast<size_t>(w) * h) {}

  bool empty() const noexcept { return width <= 0 || height <= 0; }
  size_t size() const noexcept { return pixels.size(); }

  std::uint32_t &at(int x, int y) {
    return pixels[static_cast<size_t>(y) * width + x];
  }
  std::uint32_t at(int x, int y) const {
    return pixels[static_cast<size_t>(y) * width + x];
  }

  static std::uint32_t rgba(std::uint8_t r, std::uint8_t g, std::uint8_t b,
                            std::uint8_t a = 255) {
    return (static_cast<std::uint32_t>(a) << 24) | (static_cast<std::uint32_t>(b) << 16) |
           (static_cast<std::uint32_t>(g) << 8) | r;
  }
};

/** Generate checkerboard (2x2 pattern). */
inline Bitmap generate_checkerboard(int width, int height,
                                   std::uint32_t color_a = Bitmap::rgba(255, 255, 255),
                                   std::uint32_t color_b = Bitmap::rgba(0, 0, 0)) {
  Bitmap bmp(width, height);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      bool light = ((x + y) % 2) == 0;
      bmp.at(x, y) = light ? color_a : color_b;
    }
  }
  return bmp;
}

/** Generate noise (random pixels). */
inline Bitmap generate_noise(int width, int height, unsigned seed = 0) {
  Bitmap bmp(width, height);
  std::minstd_rand gen(seed);
  std::uniform_int_distribution<std::uint32_t> dist(0, 0xFFFFFF);
  for (auto &p : bmp.pixels) {
    std::uint32_t v = dist(gen);
    p = Bitmap::rgba(static_cast<std::uint8_t>(v & 0xFF),
                     static_cast<std::uint8_t>((v >> 8) & 0xFF),
                     static_cast<std::uint8_t>((v >> 16) & 0xFF));
  }
  return bmp;
}

/** Crop region [x, x+w) x [y, y+h). */
inline Bitmap crop_bitmap(const Bitmap &src, int x, int y, int w, int h) {
  if (src.empty() || w <= 0 || h <= 0 || x < 0 || y < 0 ||
      x + w > src.width || y + h > src.height)
    return Bitmap();
  Bitmap out(w, h);
  for (int dy = 0; dy < h; ++dy)
    for (int dx = 0; dx < w; ++dx)
      out.at(dx, dy) = src.at(x + dx, y + dy);
  return out;
}

/** Scale bitmap by nearest-neighbor. */
inline Bitmap scale_bitmap(const Bitmap &src, int new_w, int new_h) {
  if (src.empty() || new_w <= 0 || new_h <= 0) return Bitmap();
  Bitmap out(new_w, new_h);
  for (int y = 0; y < new_h; ++y) {
    for (int x = 0; x < new_w; ++x) {
      int sx = (new_w > 1 && src.width > 0)
                   ? (x * src.width) / new_w
                   : 0;
      int sy = (new_h > 1 && src.height > 0)
                   ? (y * src.height) / new_h
                   : 0;
      if (sx >= src.width) sx = src.width - 1;
      if (sy >= src.height) sy = src.height - 1;
      out.at(x, y) = src.at(sx, sy);
    }
  }
  return out;
}

/** Generate simple tileset: N patterns as tile_w x tile_h blocks. */
inline Bitmap generate_simple_tileset(int tile_w, int tile_h, int num_tiles,
                                     std::uint32_t bg = Bitmap::rgba(200, 200, 200)) {
  int cols = (num_tiles <= 0) ? 1 : static_cast<int>((num_tiles + 3) & ~3u);
  int width = cols * tile_w;
  int height = ((num_tiles + cols - 1) / cols) * tile_h;
  Bitmap bmp(width, height);
  for (int i = 0; i < width * height; ++i)
    bmp.pixels[static_cast<size_t>(i)] = bg;

  std::minstd_rand gen(42);
  std::uniform_int_distribution<int> hue(0, 5);
  const std::uint32_t palette[] = {
      Bitmap::rgba(255, 0, 0),   Bitmap::rgba(0, 255, 0),   Bitmap::rgba(0, 0, 255),
      Bitmap::rgba(255, 255, 0), Bitmap::rgba(255, 0, 255), Bitmap::rgba(0, 255, 255),
  };

  for (int t = 0; t < num_tiles && t < cols * ((height + tile_h - 1) / tile_h); ++t) {
    int tx = (t % cols) * tile_w;
    int ty = (t / cols) * tile_h;
    std::uint32_t c = palette[hue(gen) % 6];
    for (int dy = 0; dy < tile_h && ty + dy < height; ++dy)
      for (int dx = 0; dx < tile_w && tx + dx < width; ++dx)
        bmp.at(tx + dx, ty + dy) = c;
  }
  return bmp;
}

} // namespace fastwfc_helpers
