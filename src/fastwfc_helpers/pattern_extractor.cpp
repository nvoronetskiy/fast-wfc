#include "pattern_extractor.hpp"
#include "fastwfc/propagator_builder.hpp"
#include <algorithm>
#include <map>
#include <vector>

namespace fastwfc_helpers {

namespace {

struct TileKey {
  std::vector<std::uint32_t> pixels;
  bool operator<(const TileKey &o) const { return pixels < o.pixels; }
};

TileKey make_tile_key(const Bitmap &bmp, int tx, int ty, int tw, int th) {
  TileKey k;
  k.pixels.reserve(static_cast<size_t>(tw) * th);
  for (int dy = 0; dy < th; ++dy)
    for (int dx = 0; dx < tw; ++dx)
      k.pixels.push_back(bmp.at(tx + dx, ty + dy));
  return k;
}

/** Get edge pixels: dir 0=top, 1=left, 2=right, 3=bottom. */
std::vector<std::uint32_t> get_edge(const Bitmap &tile, int dir) {
  const int w = tile.width, h = tile.height;
  std::vector<std::uint32_t> edge;
  if (dir == 0) {
    edge.reserve(static_cast<size_t>(w));
    for (int x = 0; x < w; ++x) edge.push_back(tile.at(x, 0));
  } else if (dir == 1) {
    edge.reserve(static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) edge.push_back(tile.at(0, y));
  } else if (dir == 2) {
    edge.reserve(static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) edge.push_back(tile.at(w - 1, y));
  } else {
    edge.reserve(static_cast<size_t>(w));
    for (int x = 0; x < w; ++x) edge.push_back(tile.at(x, h - 1));
  }
  return edge;
}

/** Reverse direction: 0<->3, 1<->2. */
int reverse_dir(int d) {
  if (d == 0) return 3;
  if (d == 1) return 2;
  if (d == 2) return 1;
  return 0;
}

} // namespace

TilesetExtract extract_tileset(const Bitmap &src, int tile_w, int tile_h) {
  TilesetExtract out;
  if (src.empty() || tile_w <= 0 || tile_h <= 0 ||
      src.width < tile_w || src.height < tile_h)
    return out;

  std::map<TileKey, unsigned> key_to_pattern;
  std::vector<TileKey> pattern_keys;
  std::vector<int> pattern_counts;

  for (int ty = 0; ty + tile_h <= src.height; ty += tile_h) {
    for (int tx = 0; tx + tile_w <= src.width; tx += tile_w) {
      TileKey k = make_tile_key(src, tx, ty, tile_w, tile_h);
      auto it = key_to_pattern.find(k);
      if (it == key_to_pattern.end()) {
        unsigned id = static_cast<unsigned>(pattern_keys.size());
        key_to_pattern[k] = id;
        pattern_keys.push_back(k);
        pattern_counts.push_back(1);
      } else {
        pattern_counts[it->second]++;
      }
    }
  }

  const unsigned num_patterns = static_cast<unsigned>(pattern_keys.size());
  if (num_patterns == 0) return out;

  out.tiles.resize(num_patterns);
  for (unsigned p = 0; p < num_patterns; ++p) {
    out.tiles[p] = Bitmap(tile_w, tile_h);
    const auto &key = pattern_keys[p];
    for (size_t i = 0; i < key.pixels.size(); ++i)
      out.tiles[p].pixels[i] = key.pixels[i];
  }

  double total = 0;
  for (int c : pattern_counts) total += c;
  out.frequencies.resize(num_patterns);
  for (unsigned p = 0; p < num_patterns; ++p)
    out.frequencies[p] = total > 0 ? pattern_counts[p] / total : 1.0 / num_patterns;

  PropagatorBuilder pb(static_cast<unsigned>(num_patterns), 4);
  for (unsigned a = 0; a < num_patterns; ++a) {
    for (unsigned b = 0; b < num_patterns; ++b) {
      for (int d = 0; d < 4; ++d) {
        auto edge_a = get_edge(out.tiles[a], d);
        auto edge_b = get_edge(out.tiles[b], reverse_dir(d));
        if (edge_a == edge_b)
          pb.add_rule(PatternId(a), EdgeIndex(d), PatternId(b));
      }
    }
  }
  out.propagator = pb.build();
  return out;
}

} // namespace fastwfc_helpers
