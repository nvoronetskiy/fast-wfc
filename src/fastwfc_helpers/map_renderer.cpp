#include "map_renderer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace fastwfc_helpers {

namespace {
void get_tile_edge(const Bitmap &tile, int dir, std::vector<std::uint32_t> &out) {
  const int w = tile.width, h = tile.height;
  out.clear();
  if (dir == 0) {
    for (int x = 0; x < w; ++x) out.push_back(tile.at(x, 0));
  } else if (dir == 1) {
    for (int y = 0; y < h; ++y) out.push_back(tile.at(0, y));
  } else if (dir == 2) {
    for (int y = 0; y < h; ++y) out.push_back(tile.at(w - 1, y));
  } else {
    for (int x = 0; x < w; ++x) out.push_back(tile.at(x, h - 1));
  }
}
} // namespace

bool check_no_seams(const std::vector<unsigned> &result, int grid_h, int grid_w,
                    const std::vector<Bitmap> &tiles) noexcept {
  if (static_cast<int>(result.size()) != grid_h * grid_w || tiles.empty()) return false;
  std::vector<std::uint32_t> ea, eb;
  for (int y = 0; y < grid_h; ++y) {
    for (int x = 0; x < grid_w; ++x) {
      unsigned pa = result[static_cast<size_t>(y * grid_w + x)];
      if (pa >= tiles.size()) return false;
      if (x + 1 < grid_w) {
        unsigned pb = result[static_cast<size_t>(y * grid_w + x + 1)];
        if (pb >= tiles.size()) return false;
        get_tile_edge(tiles[pa], 2, ea);
        get_tile_edge(tiles[pb], 1, eb);
        if (ea != eb) return false;
      }
      if (y + 1 < grid_h) {
        unsigned pb = result[static_cast<size_t>((y + 1) * grid_w + x)];
        if (pb >= tiles.size()) return false;
        get_tile_edge(tiles[pa], 3, ea);
        get_tile_edge(tiles[pb], 0, eb);
        if (ea != eb) return false;
      }
    }
  }
  return true;
}

Bitmap tiles_to_grid_image(const std::vector<Bitmap> &tiles, int tiles_per_row,
                           std::uint32_t bg_color) {
  if (tiles.empty()) return Bitmap();
  const int tw = tiles[0].width;
  const int th = tiles[0].height;
  if (tw <= 0 || th <= 0) return Bitmap();
  int cols = tiles_per_row > 0 ? tiles_per_row
                               : static_cast<int>(std::ceil(std::sqrt(static_cast<double>(tiles.size()))));
  if (cols < 1) cols = 1;
  const int rows = static_cast<int>((tiles.size() + static_cast<size_t>(cols) - 1) / cols);
  Bitmap out(cols * tw, rows * th);
  for (int i = 0; i < out.width * out.height; ++i)
    out.pixels[static_cast<size_t>(i)] = bg_color;
  for (size_t i = 0; i < tiles.size(); ++i) {
    int x = static_cast<int>(i % static_cast<size_t>(cols));
    int y = static_cast<int>(i / static_cast<size_t>(cols));
    const Bitmap &tile = tiles[i];
    for (int dy = 0; dy < th && dy < tile.height; ++dy)
      for (int dx = 0; dx < tw && dx < tile.width; ++dx)
        out.at(x * tw + dx, y * th + dy) = tile.at(dx, dy);
  }
  return out;
}

/** 5×7 digits + 'x' with 1px black outline — readable on any tile. */
static void draw_count_str(Bitmap &out, int ox, int oy, size_t count,
                           std::uint32_t fg, std::uint32_t bg) {
  static const unsigned char font[11][7] = {
    {0x1F,0x11,0x11,0x11,0x11,0x11,0x1F}, // 0
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // 1
    {0x1F,0x01,0x01,0x1F,0x10,0x10,0x1F}, // 2
    {0x1F,0x01,0x01,0x0F,0x01,0x01,0x1F}, // 3
    {0x11,0x11,0x11,0x1F,0x01,0x01,0x01}, // 4
    {0x1F,0x10,0x10,0x1F,0x01,0x01,0x1F}, // 5
    {0x1F,0x10,0x10,0x1F,0x11,0x11,0x1F}, // 6
    {0x1F,0x01,0x01,0x02,0x04,0x04,0x04}, // 7
    {0x1F,0x11,0x11,0x1F,0x11,0x11,0x1F}, // 8
    {0x1F,0x11,0x11,0x1F,0x01,0x01,0x1F}, // 9
    {0x11,0x0A,0x04,0x0A,0x11,0x00,0x00}, // x
  };
  const int cw = 6, ch = 7;
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%zu", count);
  const std::uint32_t outline = Bitmap::rgba(0, 0, 0);
  int x = ox;
  for (int ci = 0; buf[ci]; ++ci) {
    int idx = (buf[ci] >= '0' && buf[ci] <= '9') ? (buf[ci] - '0') : -1;
    if (idx < 0) continue;
    for (int dy = 0; dy < ch; ++dy) {
      unsigned row = font[idx][dy];
      for (int dx = 0; dx < 5; ++dx) {
        if (!(row & (1u << (4 - dx)))) continue;
        for (int oy2 = -1; oy2 <= 1; ++oy2)
          for (int ox2 = -1; ox2 <= 1; ++ox2) {
            int px = x + dx + ox2, py = oy + dy + oy2;
            if (px >= 0 && px < out.width && py >= 0 && py < out.height)
              out.at(px, py) = outline;
          }
      }
    }
    x += cw;
  }
  x = ox;
  for (int ci = 0; buf[ci]; ++ci) {
    int idx = (buf[ci] >= '0' && buf[ci] <= '9') ? (buf[ci] - '0') : -1;
    if (idx < 0) continue;
    for (int dy = 0; dy < ch; ++dy) {
      unsigned row = font[idx][dy];
      for (int dx = 0; dx < 5; ++dx) {
        if (!(row & (1u << (4 - dx)))) continue;
        int px = x + dx, py = oy + dy;
        if (px >= 0 && px < out.width && py >= 0 && py < out.height)
          out.at(px, py) = fg;
      }
    }
    x += cw;
  }
}

Bitmap tiles_legend_image(const std::vector<Bitmap> &tiles,
                          const std::vector<size_t> &counts,
                          int tiles_per_row, std::uint32_t bg_color) {
  if (tiles.empty()) return Bitmap();
  const int tw = tiles[0].width;
  const int th = tiles[0].height;
  if (tw <= 0 || th <= 0) return Bitmap();
  const int label_h = 12;
  const int pad = 2;
  int cols = tiles_per_row > 0 ? tiles_per_row
      : static_cast<int>(std::ceil(std::sqrt(static_cast<double>(tiles.size()))));
  if (cols < 1) cols = 1;
  int rows = static_cast<int>((tiles.size() + static_cast<size_t>(cols) - 1) / cols);
  int cell_w = tw + pad * 2;
  int cell_h = th + label_h + pad;
  Bitmap out(cols * cell_w + pad, rows * cell_h + pad);
  for (size_t i = 0; i < out.pixels.size(); ++i)
    out.pixels[i] = bg_color;
  const std::uint32_t fg = Bitmap::rgba(255, 255, 255);  // white + black outline
  for (size_t i = 0; i < tiles.size(); ++i) {
    int cx = static_cast<int>(i % static_cast<size_t>(cols));
    int cy = static_cast<int>(i / static_cast<size_t>(cols));
    int base_x = pad + cx * cell_w;
    int base_y = pad + cy * cell_h;
    const Bitmap &tile = tiles[i];
    for (int dy = 0; dy < th && dy < tile.height; ++dy)
      for (int dx = 0; dx < tw && dx < tile.width; ++dx)
        out.at(base_x + dx, base_y + dy) = tile.at(dx, dy);
    size_t cnt = (i < counts.size()) ? counts[i] : 0;
    draw_count_str(out, base_x, base_y + th, cnt, fg, bg_color);
  }
  return out;
}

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

Bitmap result_to_tileset_image_with_undecided(
    const std::vector<unsigned> &result, int height, int width,
    const std::vector<Bitmap> &tiles, int tile_w, int tile_h,
    unsigned undecided_sentinel, std::uint32_t undecided_color) {
  if (tiles.empty() || tile_w <= 0 || tile_h <= 0 ||
      static_cast<int>(result.size()) != height * width)
    return Bitmap();

  Bitmap out(width * tile_w, height * tile_h);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      unsigned pid = result[static_cast<size_t>(y * width + x)];
      if (pid == undecided_sentinel || pid >= tiles.size()) {
        for (int dy = 0; dy < tile_h && y * tile_h + dy < out.height; ++dy) {
          for (int dx = 0; dx < tile_w && x * tile_w + dx < out.width; ++dx) {
            out.at(x * tile_w + dx, y * tile_h + dy) = undecided_color;
          }
        }
      } else {
        const Bitmap &tile = tiles[pid];
        for (int dy = 0; dy < tile_h && y * tile_h + dy < out.height; ++dy) {
          for (int dx = 0; dx < tile_w && x * tile_w + dx < out.width; ++dx) {
            if (dx < tile.width && dy < tile.height)
              out.at(x * tile_w + dx, y * tile_h + dy) = tile.at(dx, dy);
          }
        }
      }
    }
  }
  return out;
}

Bitmap result_to_overlapping_image(const std::vector<unsigned> &result, int height,
                                   int width, const std::vector<Bitmap> &patterns,
                                   int pattern_size) {
  if (patterns.empty() || pattern_size <= 0 ||
      static_cast<int>(result.size()) != height * width)
    return Bitmap();
  const int cx = pattern_size / 2;
  const int cy = pattern_size / 2;
  if (cx >= pattern_size || cy >= pattern_size) return Bitmap();
  Bitmap out(width, height);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      unsigned pid = result[static_cast<size_t>(y * width + x)];
      if (pid >= patterns.size()) pid = 0;
      out.at(x, y) = patterns[pid].at(cx, cy);
    }
  }
  return out;
}

Bitmap result_to_overlapping_image_stitched(const std::vector<unsigned> &result,
                                            int height, int width,
                                            const std::vector<Bitmap> &patterns,
                                            int pattern_size) {
  if (patterns.empty() || pattern_size <= 0 ||
      static_cast<int>(result.size()) != height * width)
    return Bitmap();
  const int N = pattern_size;
  const int out_w = width + N - 1;
  const int out_h = height + N - 1;
  Bitmap out(out_w, out_h);
  for (int py = 0; py < out_h; ++py) {
    for (int px = 0; px < out_w; ++px) {
      int gx = std::max(0, std::min(px - N + 1, width - 1));
      int gy = std::max(0, std::min(py - N + 1, height - 1));
      int dx = px - gx;
      int dy = py - gy;
      if (dx < 0 || dx >= N || dy < 0 || dy >= N) {
        gx = std::min(px, width - 1);
        gy = std::min(py, height - 1);
        dx = px - gx;
        dy = py - gy;
      }
      unsigned pid = result[static_cast<size_t>(gy * width + gx)];
      if (pid >= patterns.size()) pid = 0;
      out.at(px, py) = patterns[pid].at(dx, dy);
    }
  }
  return out;
}

Bitmap result_to_overlapping_image_stitched_with_undecided(
    const std::vector<unsigned> &result, int height, int width,
    const std::vector<Bitmap> &patterns, int pattern_size,
    unsigned undecided_sentinel, std::uint32_t undecided_color) {
  if (patterns.empty() || pattern_size <= 0 ||
      static_cast<int>(result.size()) != height * width)
    return Bitmap();
  const int N = pattern_size;
  const int out_w = width + N - 1;
  const int out_h = height + N - 1;
  Bitmap out(out_w, out_h);
  for (int py = 0; py < out_h; ++py) {
    for (int px = 0; px < out_w; ++px) {
      int gx = std::max(0, std::min(px - N + 1, width - 1));
      int gy = std::max(0, std::min(py - N + 1, height - 1));
      int dx = px - gx;
      int dy = py - gy;
      if (dx < 0 || dx >= N || dy < 0 || dy >= N) {
        gx = std::min(px, width - 1);
        gy = std::min(py, height - 1);
        dx = px - gx;
        dy = py - gy;
      }
      unsigned pid = result[static_cast<size_t>(gy * width + gx)];
      if (pid == undecided_sentinel || pid >= patterns.size()) {
        out.at(px, py) = undecided_color;
      } else {
        out.at(px, py) = patterns[pid].at(dx, dy);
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
