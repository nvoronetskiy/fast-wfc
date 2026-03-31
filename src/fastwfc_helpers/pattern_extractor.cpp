#include "pattern_extractor.hpp"
#include "fastwfc/propagator_builder.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <map>
#include <unordered_map>
#include <vector>

namespace fastwfc_helpers {

namespace {

/** FNV-1a hash for N*N window in src. */
std::uint64_t hash_pattern_src(const Bitmap &src, int tx, int ty, int N) {
  constexpr std::uint64_t FNV_prime = 1099511628211ULL;
  constexpr std::uint64_t FNV_offset = 14695981039346656037ULL;
  std::uint64_t h = FNV_offset;
  for (int dy = 0; dy < N; ++dy)
    for (int dx = 0; dx < N; ++dx) {
      h ^= src.at(tx + dx, ty + dy);
      h *= FNV_prime;
    }
  return h;
}

/** Compare two N*N windows in src (no copy). */
bool patterns_equal_src(const Bitmap &src, int x1, int y1, int x2, int y2, int N) {
  for (int dy = 0; dy < N; ++dy)
    for (int dx = 0; dx < N; ++dx)
      if (src.at(x1 + dx, y1 + dy) != src.at(x2 + dx, y2 + dy))
        return false;
  return true;
}

struct TileKey {
  std::vector<std::uint32_t> pixels;
  bool operator<(const TileKey &o) const { return pixels < o.pixels; }
};

inline std::uint32_t quantize_pixel(std::uint32_t p, int bits) {
  if (bits <= 0 || bits >= 8) return p;
  const int shift = 8 - bits;
  const std::uint32_t r = ((p >> 0) & 0xFF) >> shift;   // R in bits 0-7
  const std::uint32_t g = ((p >> 8) & 0xFF) >> shift;   // G in bits 8-15
  const std::uint32_t b = ((p >> 16) & 0xFF) >> shift;  // B in bits 16-23
  const std::uint32_t a = ((p >> 24) & 0xFF) >> shift;  // A in bits 24-31
  return (a << (24 + shift)) | (b << (16 + shift)) | (g << (8 + shift)) | (r << shift);
}

TileKey make_tile_key(const Bitmap &bmp, int tx, int ty, int tw, int th,
                      int quantize_bits = 0) {
  TileKey k;
  k.pixels.reserve(static_cast<size_t>(tw) * th);
  for (int dy = 0; dy < th; ++dy)
    for (int dx = 0; dx < tw; ++dx) {
      std::uint32_t px = bmp.at(tx + dx, ty + dy);
      if (quantize_bits > 0 && quantize_bits < 8)
        px = quantize_pixel(px, quantize_bits);
      k.pixels.push_back(px);
    }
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

/** Get edge pixels from source image at (tx,ty). */
std::vector<std::uint32_t> get_edge_src(const Bitmap &src, int tx, int ty,
                                        int tw, int th, int dir) {
  std::vector<std::uint32_t> edge;
  if (dir == 0) {
    edge.reserve(static_cast<size_t>(tw));
    for (int x = 0; x < tw; ++x) edge.push_back(src.at(tx + x, ty));
  } else if (dir == 1) {
    edge.reserve(static_cast<size_t>(th));
    for (int y = 0; y < th; ++y) edge.push_back(src.at(tx, ty + y));
  } else if (dir == 2) {
    edge.reserve(static_cast<size_t>(th));
    for (int y = 0; y < th; ++y) edge.push_back(src.at(tx + tw - 1, ty + y));
  } else {
    edge.reserve(static_cast<size_t>(tw));
    for (int x = 0; x < tw; ++x) edge.push_back(src.at(tx + x, ty + th - 1));
  }
  return edge;
}

} // namespace

TilesetExtract extract_tileset(const Bitmap &src, int tile_w, int tile_h,
                               bool interior_only, int quantize_bits) {
  TilesetExtract out;
  if (src.empty() || tile_w <= 0 || tile_h <= 0 ||
      src.width < tile_w || src.height < tile_h)
    return out;

  const int grid_h_full = (src.height - tile_h) / tile_h + 1;
  const int grid_w_full = (src.width - tile_w) / tile_w + 1;

  // Interior: need grid >= 3x3 for at least 1 interior cell
  const bool use_interior =
      interior_only && (grid_h_full >= 3 && grid_w_full >= 3);
  const int interior_h = use_interior ? grid_h_full - 2 : grid_h_full;
  const int interior_w = use_interior ? grid_w_full - 2 : grid_w_full;

  std::map<TileKey, unsigned> key_to_pattern;
  std::vector<TileKey> pattern_keys;
  std::vector<int> pattern_counts;
  std::vector<std::vector<unsigned>> layout_full(
      static_cast<size_t>(grid_h_full),
      std::vector<unsigned>(static_cast<size_t>(grid_w_full), 0));

  // Build pattern IDs for full grid (needed for adjacency lookup)
  for (int row = 0; row < grid_h_full; ++row) {
    for (int col = 0; col < grid_w_full; ++col) {
      int ty = row * tile_h, tx = col * tile_w;
      TileKey k = make_tile_key(src, tx, ty, tile_w, tile_h, quantize_bits);
      unsigned id;
      auto it = key_to_pattern.find(k);
      if (it == key_to_pattern.end()) {
        id = static_cast<unsigned>(pattern_keys.size());
        key_to_pattern[k] = id;
        pattern_keys.push_back(k);
        pattern_counts.push_back(0);
      } else {
        id = it->second;
      }
      layout_full[static_cast<size_t>(row)][static_cast<size_t>(col)] = id;
      if (use_interior && row >= 1 && row < grid_h_full - 1 && col >= 1 &&
          col < grid_w_full - 1)
        pattern_counts[id]++;
      else if (!use_interior)
        pattern_counts[id]++;
    }
  }

  // source_layout: always full grid so every pattern gets a proper count
  // (patterns only on boundary would otherwise have count 0 with interior-only)
  out.source_layout.reserve(static_cast<size_t>(grid_h_full) * grid_w_full);
  for (int row = 0; row < grid_h_full; ++row) {
    for (int col = 0; col < grid_w_full; ++col) {
      out.source_layout.push_back(
          layout_full[static_cast<size_t>(row)][static_cast<size_t>(col)]);
    }
  }
  out.source_grid_h = grid_h_full;
  out.source_grid_w = grid_w_full;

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
  if (use_interior) {
    // Build propagator from observed adjacencies (FULL grid, not just interior)
    // so edge patterns get rules too. Interior-only was causing patterns that
    // appear only at borders to have empty propagator -> WFC collapses to one tile.
    const int dy[] = {-1, 0, 0, 1};
    const int dx[] = {0, -1, 1, 0};
    for (int row = 0; row < grid_h_full; ++row) {
      for (int col = 0; col < grid_w_full; ++col) {
        unsigned a =
            layout_full[static_cast<size_t>(row)][static_cast<size_t>(col)];
        for (int d = 0; d < 4; ++d) {
          int row2 = row + dy[d], col2 = col + dx[d];
          if (row2 < 0 || row2 >= grid_h_full || col2 < 0 || col2 >= grid_w_full)
            continue;
          unsigned b =
              layout_full[static_cast<size_t>(row2)][static_cast<size_t>(col2)];
          pb.add_rule(PatternId(a), EdgeIndex(d), PatternId(b));
          pb.add_rule(PatternId(b), EdgeIndex(reverse_dir(d)), PatternId(a));
        }
      }
    }
    // Fill empty propagator slots (boundary patterns have no observed neighbor
    // in that direction). Use edge comparison so they can be placed in interior.
    for (unsigned a = 0; a < num_patterns; ++a) {
      for (int d = 0; d < 4; ++d) {
        size_t cnt = pb.rule_count(PatternId(a), EdgeIndex(d));
        if (cnt == 0) {
          auto edge_a = get_edge(out.tiles[a], d);
          for (unsigned b = 0; b < num_patterns; ++b) {
            auto edge_b = get_edge(out.tiles[b], reverse_dir(d));
            if (edge_a == edge_b) {
              pb.add_rule(PatternId(a), EdgeIndex(d), PatternId(b));
              pb.add_rule(PatternId(b), EdgeIndex(reverse_dir(d)), PatternId(a));
            }
          }
        }
      }
    }
  } else {
    // Fallback: brute-force edge comparison for small grids
    for (unsigned a = 0; a < num_patterns; ++a) {
      for (unsigned b = 0; b < num_patterns; ++b) {
        for (int d = 0; d < 4; ++d) {
          auto edge_a = get_edge(out.tiles[a], d);
          auto edge_b = get_edge(out.tiles[b], reverse_dir(d));
          if (edge_a == edge_b) {
            pb.add_rule(PatternId(a), EdgeIndex(d), PatternId(b));
            pb.add_rule(PatternId(b), EdgeIndex(reverse_dir(d)), PatternId(a));
          }
        }
      }
    }
  }
  out.propagator = pb.build();
  return out;
}

// -----------------------------------------------------------------------------
// Merge identical tiles by full content (hash + compare)
// -----------------------------------------------------------------------------

namespace {

std::uint64_t hash_tile(const Bitmap &tile) {
  constexpr std::uint64_t FNV_prime = 1099511628211ULL;
  constexpr std::uint64_t FNV_offset = 14695981039346656037ULL;
  std::uint64_t h = FNV_offset;
  for (std::uint32_t p : tile.pixels) {
    h ^= (p & 0xFF);
    h *= FNV_prime;
    h ^= ((p >> 8) & 0xFF);
    h *= FNV_prime;
    h ^= ((p >> 16) & 0xFF);
    h *= FNV_prime;
    h ^= ((p >> 24) & 0xFF);
    h *= FNV_prime;
  }
  return h;
}

bool tiles_equal(const Bitmap &a, const Bitmap &b) noexcept {
  return a.width == b.width && a.height == b.height && a.pixels == b.pixels;
}

} // namespace

TilesetExtract merge_identical_tiles(const TilesetExtract &ext) {
  TilesetExtract out;
  const auto &prop = ext.propagator;
  if (prop.empty()) return ext;

  const unsigned num_patterns = static_cast<unsigned>(prop.size());
  std::unordered_map<std::uint64_t, std::vector<unsigned>> hash_to_ids;
  for (unsigned p = 0; p < num_patterns; ++p) {
    std::uint64_t h = hash_tile(ext.tiles[p]);
    hash_to_ids[h].push_back(p);
  }

  std::vector<unsigned> old_to_new(num_patterns, static_cast<unsigned>(-1));
  std::vector<unsigned> representatives;
  for (const auto &[h, ids] : hash_to_ids) {
    (void)h;
    std::vector<unsigned> reps_this_bucket;
    for (unsigned cand : ids) {
      unsigned rep = static_cast<unsigned>(-1);
      for (unsigned r : reps_this_bucket) {
        if (tiles_equal(ext.tiles[cand], ext.tiles[r])) {
          rep = old_to_new[r];
          break;
        }
      }
      if (rep == static_cast<unsigned>(-1)) {
        rep = static_cast<unsigned>(representatives.size());
        representatives.push_back(cand);
        reps_this_bucket.push_back(cand);
      }
      old_to_new[cand] = rep;
    }
  }

  const unsigned num_new = static_cast<unsigned>(representatives.size());
  if (num_new == num_patterns) return ext;

  out.tiles.resize(num_new);
  out.frequencies.resize(num_new, 0.0);
  for (unsigned i = 0; i < num_new; ++i) {
    out.tiles[i] = ext.tiles[representatives[i]];
    for (unsigned p = 0; p < num_patterns; ++p) {
      if (old_to_new[p] == i) out.frequencies[i] += ext.frequencies[p];
    }
  }
  double total = 0;
  for (double f : out.frequencies) total += f;
  if (total > 0) {
    for (auto &f : out.frequencies) f /= total;
  }

  PropagatorBuilder pb(num_new, 4);
  for (unsigned p = 0; p < num_patterns; ++p) {
    unsigned pnew = old_to_new[p];
    for (int d = 0; d < 4; ++d) {
      if (static_cast<int>(prop[p].size()) <= d) continue;
      for (unsigned q : prop[p][static_cast<size_t>(d)]) {
        unsigned qnew = old_to_new[q];
        if (qnew != static_cast<unsigned>(-1))
          pb.add_rule(PatternId(pnew), EdgeIndex(d), PatternId(qnew));
      }
    }
  }
  out.propagator = pb.build();

  out.source_grid_h = ext.source_grid_h;
  out.source_grid_w = ext.source_grid_w;
  out.source_layout.reserve(ext.source_layout.size());
  for (unsigned old_id : ext.source_layout)
    out.source_layout.push_back(old_to_new[old_id]);

  return out;
}

MergeStats merge_identical_tiles_with_stats(const TilesetExtract &ext_in,
                                            TilesetExtract &ext_out) {
  MergeStats stats;
  stats.patterns_before = ext_in.propagator.size();
  if (ext_in.propagator.empty()) {
    ext_out = ext_in;
    return stats;
  }
  ext_out = merge_identical_tiles(ext_in);
  stats.patterns_after = ext_out.propagator.size();
  stats.groups_merged = (stats.patterns_before > stats.patterns_after)
                           ? stats.patterns_before - stats.patterns_after
                           : 0;
  return stats;
}

// -----------------------------------------------------------------------------
// Merge similar tiles (quantize-based: visually close tiles become one)
// -----------------------------------------------------------------------------

namespace {

std::uint64_t hash_tile_quantized(const Bitmap &tile, int qbits) {
  constexpr std::uint64_t FNV_prime = 1099511628211ULL;
  constexpr std::uint64_t FNV_offset = 14695981039346656037ULL;
  std::uint64_t h = FNV_offset;
  for (std::uint32_t p : tile.pixels) {
    std::uint32_t q = quantize_pixel(p, qbits);
    h ^= (q & 0xFF);
    h *= FNV_prime;
    h ^= ((q >> 8) & 0xFF);
    h *= FNV_prime;
    h ^= ((q >> 16) & 0xFF);
    h *= FNV_prime;
    h ^= ((q >> 24) & 0xFF);
    h *= FNV_prime;
  }
  return h;
}

bool tiles_equal_quantized(const Bitmap &a, const Bitmap &b, int qbits) noexcept {
  if (a.width != b.width || a.height != b.height ||
      a.pixels.size() != b.pixels.size())
    return false;
  for (size_t i = 0; i < a.pixels.size(); ++i) {
    if (quantize_pixel(a.pixels[i], qbits) != quantize_pixel(b.pixels[i], qbits))
      return false;
  }
  return true;
}

} // namespace

TilesetExtract merge_similar_tiles(const TilesetExtract &ext, int quantize_bits,
                                   const char *debug_log_path) {
  if (quantize_bits <= 0 || quantize_bits >= 8) return ext;
  const auto &prop = ext.propagator;
  if (prop.empty()) return ext;

  const unsigned num_patterns = static_cast<unsigned>(prop.size());
  std::unordered_map<std::uint64_t, std::vector<unsigned>> hash_to_ids;
  for (unsigned p = 0; p < num_patterns; ++p) {
    std::uint64_t h = hash_tile_quantized(ext.tiles[p], quantize_bits);
    hash_to_ids[h].push_back(p);
  }

  // #region agent log
  if (debug_log_path) {
    std::ofstream df(debug_log_path, std::ios::app);
    if (df) {
      auto ts = std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch()).count();
      df << "{\"sessionId\":\"70e1f2\",\"timestamp\":" << ts
         << ",\"hypothesisId\":\"H1\",\"location\":\"merge_similar_tiles\",\"message\":\"merge_start\","
         << "\"data\":{\"num_patterns\":" << num_patterns << ",\"quantize_bits\":" << quantize_bits
         << ",\"num_buckets\":" << hash_to_ids.size() << "}}\n";
    }
  }
  // #endregion

  std::vector<unsigned> old_to_new(num_patterns, static_cast<unsigned>(-1));
  std::vector<unsigned> representatives;
  for (const auto &[h, ids] : hash_to_ids) {
    (void)h;
    std::vector<unsigned> reps_this_bucket;
    for (unsigned cand : ids) {
      unsigned rep = static_cast<unsigned>(-1);
      for (unsigned r : reps_this_bucket) {
        if (tiles_equal_quantized(ext.tiles[cand], ext.tiles[r], quantize_bits)) {
          rep = old_to_new[r];
          break;
        }
      }
      if (rep == static_cast<unsigned>(-1)) {
        rep = static_cast<unsigned>(representatives.size());
        representatives.push_back(cand);
        reps_this_bucket.push_back(cand);
      }
      old_to_new[cand] = rep;
    }
  }

  const unsigned num_new = static_cast<unsigned>(representatives.size());
  if (num_new == num_patterns) return ext;

  TilesetExtract out;
  out.tiles.resize(num_new);
  out.frequencies.resize(num_new, 0.0);
  for (unsigned i = 0; i < num_new; ++i) {
    out.tiles[i] = ext.tiles[representatives[i]];
    for (unsigned p = 0; p < num_patterns; ++p) {
      if (old_to_new[p] == i) out.frequencies[i] += ext.frequencies[p];
    }
  }
  double total = 0;
  for (double f : out.frequencies) total += f;
  if (total > 0) {
    for (auto &f : out.frequencies) f /= total;
  }

  PropagatorBuilder pb(num_new, 4);
  for (unsigned p = 0; p < num_patterns; ++p) {
    unsigned pnew = old_to_new[p];
    for (int d = 0; d < 4; ++d) {
      if (static_cast<int>(prop[p].size()) <= d) continue;
      for (unsigned q : prop[p][static_cast<size_t>(d)]) {
        unsigned qnew = old_to_new[q];
        if (qnew != static_cast<unsigned>(-1))
          pb.add_rule(PatternId(pnew), EdgeIndex(d), PatternId(qnew));
      }
    }
  }
  out.propagator = pb.build();
  out.source_grid_h = ext.source_grid_h;
  out.source_grid_w = ext.source_grid_w;
  out.source_layout.reserve(ext.source_layout.size());
  for (unsigned old_id : ext.source_layout)
    out.source_layout.push_back(old_to_new[old_id]);

  // #region agent log
  if (debug_log_path && num_new > 1 && !out.tiles.empty()) {
    std::ofstream df(debug_log_path, std::ios::app);
    if (df && out.tiles[0].width > 0 && out.tiles[0].height > 0) {
      auto ts = std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch()).count();
      df << "{\"sessionId\":\"70e1f2\",\"timestamp\":" << ts
         << ",\"hypothesisId\":\"H3\",\"location\":\"merge_similar_tiles\",\"message\":\"merge_result\","
         << "\"data\":{\"num_new\":" << num_new << ",\"merged\":" << (num_patterns - num_new) << "}}\n";
      int near_dup_count = 0;
      const size_t npix = out.tiles[0].pixels.size();
      for (unsigned i = 0; i < num_new && near_dup_count < 20; ++i) {
        for (unsigned j = i + 1; j < num_new && near_dup_count < 20; ++j) {
          if (out.tiles[i].pixels.size() != npix || out.tiles[j].pixels.size() != npix) continue;
          int max_r = 0, max_g = 0, max_b = 0, max_a = 0;
          for (size_t k = 0; k < npix; ++k) {
            std::uint32_t pa = out.tiles[i].pixels[k], pb = out.tiles[j].pixels[k];
            auto diff = [](int a, int b) { int d = a - b; return d < 0 ? -d : d; };
            max_r = std::max(max_r, diff(static_cast<int>(pa & 0xFF), static_cast<int>(pb & 0xFF)));
            max_g = std::max(max_g, diff(static_cast<int>((pa >> 8) & 0xFF), static_cast<int>((pb >> 8) & 0xFF)));
            max_b = std::max(max_b, diff(static_cast<int>((pa >> 16) & 0xFF), static_cast<int>((pb >> 16) & 0xFF)));
            max_a = std::max(max_a, diff(static_cast<int>((pa >> 24) & 0xFF), static_cast<int>((pb >> 24) & 0xFF)));
          }
          if (max_r <= 16 && max_g <= 16 && max_b <= 16 && max_a <= 32) {
            df << "{\"sessionId\":\"70e1f2\",\"timestamp\":" << ts
               << ",\"hypothesisId\":\"H3\",\"location\":\"merge_similar_tiles\",\"message\":\"near_dup\","
               << "\"data\":{\"i\":" << i << ",\"j\":" << j << ",\"max_r\":" << max_r
               << ",\"max_g\":" << max_g << ",\"max_b\":" << max_b << ",\"max_a\":" << max_a << "}}\n";
            ++near_dup_count;
          }
        }
      }
      if (near_dup_count > 0) {
        df << "{\"sessionId\":\"70e1f2\",\"timestamp\":" << ts
           << ",\"hypothesisId\":\"H3\",\"location\":\"merge_similar_tiles\",\"message\":\"near_dup_total\","
           << "\"data\":{\"count\":" << near_dup_count << "}}\n";
      }
    }
  }
  // #endregion

  return out;
}

// -----------------------------------------------------------------------------
// Overlapping model (step-1 sliding window)
// -----------------------------------------------------------------------------

namespace {

/** Extract overlap strip for compatibility. dir 0=up, 1=left, 2=right, 3=down.
 * For right: we need pattern's cols [1..N-1] (the part that overlaps neighbor).
 * For left: cols [0..N-2]. For down: rows [1..N-1]. For up: rows [0..N-2].
 * Returns (N-1)*N or N*(N-1) pixels depending on direction.
 */
std::vector<std::uint32_t> get_overlap_strip(const Bitmap &tile, int dir, int N) {
  std::vector<std::uint32_t> strip;
  if (dir == 0) {  // up: our top N-1 rows = neighbor's bottom N-1 rows
    strip.reserve(static_cast<size_t>(N) * (N - 1));
    for (int y = 0; y < N - 1; ++y)
      for (int x = 0; x < N; ++x) strip.push_back(tile.at(x, y));
  } else if (dir == 1) {  // left: our left N-1 cols
    strip.reserve(static_cast<size_t>(N - 1) * N);
    for (int y = 0; y < N; ++y)
      for (int x = 0; x < N - 1; ++x) strip.push_back(tile.at(x, y));
  } else if (dir == 2) {  // right: our right N-1 cols
    strip.reserve(static_cast<size_t>(N - 1) * N);
    for (int y = 0; y < N; ++y)
      for (int x = 1; x < N; ++x) strip.push_back(tile.at(x, y));
  } else {  // down: our bottom N-1 rows
    strip.reserve(static_cast<size_t>(N) * (N - 1));
    for (int y = 1; y < N; ++y)
      for (int x = 0; x < N; ++x) strip.push_back(tile.at(x, y));
  }
  return strip;
}

/** Check overlap compatibility: pattern at (tx_a,ty_a) can have (tx_b,ty_b)
 * as neighbor in direction dir. Reads directly from src, no copy. */
bool overlap_compatible_src(const Bitmap &src, int tx_a, int ty_a, int tx_b,
                            int ty_b, int dir, int N) {
  if (dir == 0) {  // a's top N-1 rows vs b's bottom N-1 rows
    for (int y = 0; y < N - 1; ++y)
      for (int x = 0; x < N; ++x)
        if (src.at(tx_a + x, ty_a + y) != src.at(tx_b + x, ty_b + (y + 1)))
          return false;
  } else if (dir == 1) {  // a's left N-1 cols vs b's right N-1 cols
    for (int y = 0; y < N; ++y)
      for (int x = 0; x < N - 1; ++x)
        if (src.at(tx_a + x, ty_a + y) != src.at(tx_b + (x + 1), ty_b + y))
          return false;
  } else if (dir == 2) {  // a's right N-1 cols vs b's left N-1 cols
    for (int y = 0; y < N; ++y)
      for (int x = 1; x < N; ++x)
        if (src.at(tx_a + x, ty_a + y) != src.at(tx_b + (x - 1), ty_b + y))
          return false;
  } else {  // a's bottom N-1 rows vs b's top N-1 rows
    for (int y = 1; y < N; ++y)
      for (int x = 0; x < N; ++x)
        if (src.at(tx_a + x, ty_a + y) != src.at(tx_b + x, ty_b + (y - 1)))
          return false;
  }
  return true;
}

} // namespace

TilesetExtract extract_overlapping_patterns(const Bitmap &src, int pattern_size) {
  TilesetExtract out;
  const int N = pattern_size;
  if (src.empty() || N <= 1 || src.width < N || src.height < N)
    return out;

  // Hash-based dedup: store (tx, ty) per pattern, no pixel copy during scan
  using HashBucket = std::vector<std::pair<unsigned, std::pair<int, int>>>;
  std::unordered_map<std::uint64_t, HashBucket> hash_to_patterns;
  std::vector<std::pair<int, int>> pattern_pos;  // (tx, ty) for each unique
  std::vector<int> pattern_counts;

  for (int ty = 0; ty + N <= src.height; ++ty) {
    for (int tx = 0; tx + N <= src.width; ++tx) {
      std::uint64_t h = hash_pattern_src(src, tx, ty, N);
      auto &bucket = hash_to_patterns[h];
      unsigned id = 0;
      bool found = false;
      for (const auto &[pid, pos] : bucket) {
        if (patterns_equal_src(src, tx, ty, pos.first, pos.second, N)) {
          id = pid;
          found = true;
          break;
        }
      }
      if (!found) {
        id = static_cast<unsigned>(pattern_pos.size());
        pattern_pos.emplace_back(tx, ty);
        pattern_counts.push_back(1);
        bucket.emplace_back(id, std::pair{tx, ty});
      } else {
        pattern_counts[id]++;
      }
    }
  }

  const unsigned num_patterns = static_cast<unsigned>(pattern_pos.size());
  if (num_patterns == 0) return out;

  // Safety: propagator is O(num_patterns²), too many can OOM/hang
  constexpr unsigned kMaxPatterns = 15000u;
  if (num_patterns > kMaxPatterns)
    return out;  // fallback: use smaller N or smaller input

  // Materialize tiles only for output (one copy per unique pattern)
  out.tiles.resize(num_patterns);
  for (unsigned p = 0; p < num_patterns; ++p) {
    const auto [tx, ty] = pattern_pos[p];
    out.tiles[p] = Bitmap(N, N);
    for (int dy = 0; dy < N; ++dy)
      for (int dx = 0; dx < N; ++dx)
        out.tiles[p].at(dx, dy) = src.at(tx + dx, ty + dy);
  }

  double total = 0;
  for (int c : pattern_counts) total += c;
  out.frequencies.resize(num_patterns);
  for (unsigned p = 0; p < num_patterns; ++p)
    out.frequencies[p] = total > 0 ? pattern_counts[p] / total : 1.0 / num_patterns;

  // Build propagator by reading from src (no tile copy for comparisons)
  PropagatorBuilder pb(static_cast<unsigned>(num_patterns), 4);
  for (unsigned a = 0; a < num_patterns; ++a) {
    const auto [tx_a, ty_a] = pattern_pos[a];
    for (unsigned b = 0; b < num_patterns; ++b) {
      const auto [tx_b, ty_b] = pattern_pos[b];
      for (int d = 0; d < 4; ++d) {
        if (overlap_compatible_src(src, tx_a, ty_a, tx_b, ty_b, d, N))
          pb.add_rule(PatternId(a), EdgeIndex(d), PatternId(b));
      }
    }
  }
  out.propagator = pb.build();
  return out;
}

// -----------------------------------------------------------------------------
// Augment tileset with reflections (hflip, vflip, hvflip)
// -----------------------------------------------------------------------------

namespace {

Bitmap flip_h(const Bitmap &tile) {
  Bitmap out(tile.width, tile.height);
  for (int y = 0; y < tile.height; ++y)
    for (int x = 0; x < tile.width; ++x)
      out.at(x, y) = tile.at(tile.width - 1 - x, y);
  return out;
}

Bitmap flip_v(const Bitmap &tile) {
  Bitmap out(tile.width, tile.height);
  for (int y = 0; y < tile.height; ++y)
    for (int x = 0; x < tile.width; ++x)
      out.at(x, y) = tile.at(x, tile.height - 1 - y);
  return out;
}

} // namespace

TilesetExtract augment_with_reflections(const TilesetExtract &ext) {
  if (ext.tiles.empty() || ext.propagator.empty()) return ext;

  const unsigned orig_count = static_cast<unsigned>(ext.tiles.size());

  // Hash-based deduplication (same approach as merge_identical_tiles)
  std::unordered_map<std::uint64_t, std::vector<unsigned>> hash_to_ids;
  std::vector<Bitmap> all_tiles;
  std::vector<double> all_freq;

  auto add_tile = [&](const Bitmap &tile, double freq) {
    std::uint64_t h = hash_tile(tile);
    auto &bucket = hash_to_ids[h];
    for (unsigned existing_id : bucket) {
      if (tiles_equal(all_tiles[existing_id], tile)) {
        all_freq[existing_id] += freq;
        return;
      }
    }
    unsigned id = static_cast<unsigned>(all_tiles.size());
    bucket.push_back(id);
    all_tiles.push_back(tile);
    all_freq.push_back(freq);
  };

  for (unsigned p = 0; p < orig_count; ++p) {
    const auto &tile = ext.tiles[p];
    double f = ext.frequencies[p] * 0.25;
    add_tile(tile, f);
    add_tile(flip_h(tile), f);
    add_tile(flip_v(tile), f);
    add_tile(flip_h(flip_v(tile)), f);
  }

  double total = 0;
  for (double f : all_freq) total += f;
  if (total > 0) for (auto &f : all_freq) f /= total;

  // Build propagator via edge-pixel matching (hash-accelerated)
  const unsigned num_new = static_cast<unsigned>(all_tiles.size());

  // Hash edges and group by hash for fast O(N) matching instead of O(N²)
  auto hash_edge = [](const std::vector<std::uint32_t> &e) -> std::uint64_t {
    constexpr std::uint64_t FNV_prime = 1099511628211ULL;
    constexpr std::uint64_t FNV_offset = 14695981039346656037ULL;
    std::uint64_t h = FNV_offset;
    for (auto p : e) { h ^= p; h *= FNV_prime; }
    return h;
  };

  // edges[d][tile_id] = edge pixels for direction d
  std::vector<std::vector<std::vector<std::uint32_t>>> edges(4);
  for (int d = 0; d < 4; ++d) {
    edges[d].resize(num_new);
    for (unsigned t = 0; t < num_new; ++t)
      edges[d][t] = get_edge(all_tiles[t], d);
  }

  // For each direction d, group tiles by hash of their reverse-edge
  // (the edge that a neighbor would present to direction d)
  PropagatorBuilder pb(num_new, 4);
  for (int d = 0; d < 4; ++d) {
    int rd = reverse_dir(d);
    std::unordered_map<std::uint64_t, std::vector<unsigned>> rev_edge_groups;
    for (unsigned b = 0; b < num_new; ++b) {
      std::uint64_t h = hash_edge(edges[rd][b]);
      rev_edge_groups[h].push_back(b);
    }
    for (unsigned a = 0; a < num_new; ++a) {
      std::uint64_t ha = hash_edge(edges[d][a]);
      auto it = rev_edge_groups.find(ha);
      if (it == rev_edge_groups.end()) continue;
      for (unsigned b : it->second) {
        if (edges[d][a] == edges[rd][b])
          pb.add_rule(PatternId(a), EdgeIndex(d), PatternId(b));
      }
    }
  }

  TilesetExtract out;
  out.tiles = std::move(all_tiles);
  out.frequencies = std::move(all_freq);
  out.propagator = pb.build();

  // Map source layout: keep original pattern IDs (first variant = self)
  out.source_grid_h = ext.source_grid_h;
  out.source_grid_w = ext.source_grid_w;
  out.source_layout = ext.source_layout;

  return out;
}

} // namespace fastwfc_helpers
