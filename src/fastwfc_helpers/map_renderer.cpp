#include "map_renderer.hpp"
#include <algorithm>
#include <cmath>

namespace fastwfc_helpers {

Bitmap result_to_tileset_image(const std::vector<unsigned> &result, int height, int width,
                               const std::vector<Bitmap> &tiles, int tile_w, int tile_h) {
  if (tiles.empty() || tile_w <= 0 || tile_h <= 0 ||
      static_cast<int>(result.size()) != height * width)
    return Bitmap();

  Bitmap out(width * tile_w, height * tile_h);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      unsigned pid = result[static_cast<size_t>(y * width + x)];
      if (pid >= tiles.size()) pid = 0;
      const Bitmap &tile = tiles[pid];
      for (int dy = 0; dy < tile_h && y * tile_h + dy < out.height; ++dy) {
        for (int dx = 0; dx < tile_w && x * tile_w + dx < out.width; ++dx) {
          if (dx < tile.width && dy < tile.height)
            out.at(x * tile_w + dx, y * tile_h + dy) = tile.at(dx, dy);
        }
      }
    }
  }
  return out;
}

Bitmap result_to_index_image(const std::vector<unsigned> &result, int height, int width,
                             const std::vector<std::uint32_t> &palette) {
  if (static_cast<int>(result.size()) != height * width) return Bitmap();
  Bitmap out(width, height);
  std::uint32_t default_color = palette.empty() ? Bitmap::rgba(128, 128, 128)
                                                : palette[0];
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      unsigned pid = result[static_cast<size_t>(y * width + x)];
      out.at(x, y) = (pid < palette.size()) ? palette[pid] : default_color;
    }
  }
  return out;
}

Bitmap result_to_hex_image(const std::vector<unsigned> &result, int rows, int cols,
                           const std::vector<std::uint32_t> &palette,
                           int hex_radius) {
  if (static_cast<int>(result.size()) != rows * cols || hex_radius <= 0) return Bitmap();

  const double sqrt3 = 1.7320508075688772;
  const double w = hex_radius * 2.0;
  const double h = sqrt3 * hex_radius;
  const double stride_x = w * 0.75;
  const double stride_y = h;

  int img_w = static_cast<int>(std::ceil(cols * stride_x + hex_radius));
  int img_h = static_cast<int>(std::ceil(rows * stride_y + h));
  Bitmap out(std::max(img_w, 1), std::max(img_h, 1));

  std::uint32_t default_color = palette.empty() ? Bitmap::rgba(128, 128, 128)
                                                : palette[0];

  auto hex_center = [&](int r, int c) {
    double x = hex_radius + c * stride_x;
    double y = h * 0.5 + r * stride_y;
    if (r % 2 == 1) x += hex_radius * 0.5;
    return std::pair<double, double>(x, y);
  };

  auto in_hex = [hex_radius, sqrt3](double px, double py, double cx, double cy) {
    double dx = std::abs(px - cx);
    double dy = std::abs(py - cy);
    if (dy > hex_radius * sqrt3 / 2) return false;
    return dx <= hex_radius && dx * sqrt3 + dy <= hex_radius * sqrt3;
  };

  for (int py = 0; py < out.height; ++py) {
    for (int px = 0; px < out.width; ++px) {
      for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
          auto [cx, cy] = hex_center(r, c);
          if (in_hex(static_cast<double>(px), static_cast<double>(py), cx, cy)) {
            unsigned pid = result[static_cast<size_t>(r * cols + c)];
            out.at(px, py) = (pid < palette.size()) ? palette[pid] : default_color;
            goto next_pixel;
          }
        }
      }
      out.at(px, py) = Bitmap::rgba(0, 0, 0, 0);
    next_pixel:;
    }
  }
  return out;
}

} // namespace fastwfc_helpers
