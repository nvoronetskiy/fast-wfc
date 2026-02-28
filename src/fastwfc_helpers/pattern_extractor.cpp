#include "pattern_extractor.hpp"
#include "fastwfc/propagator_builder.hpp"
#include <algorithm>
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

TilesetExtract extract_tileset(const Bitmap &src, int tile_w, int tile_h) {
  TilesetExtract out;
  if (src.empty() || tile_w <= 0 || tile_h <= 0 ||
      src.width < tile_w || src.height < tile_h)
    return out;

  const int grid_h_full = (src.height - tile_h) / tile_h + 1;
  const int grid_w_full = (src.width - tile_w) / tile_w + 1;

  // Interior-only path: need grid >= 3x3 for at least 1 interior cell
  const bool use_interior = (grid_h_full >= 3 && grid_w_full >= 3);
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
      TileKey k = make_tile_key(src, tx, ty, tile_w, tile_h);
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

  // source_layout: interior only (if use_interior), else full grid
  out.source_layout.reserve(static_cast<size_t>(interior_h) * interior_w);
  if (use_interior) {
    for (int row = 1; row <= grid_h_full - 2; ++row) {
      for (int col = 1; col <= grid_w_full - 2; ++col) {
        out.source_layout.push_back(
            layout_full[static_cast<size_t>(row)][static_cast<size_t>(col)]);
      }
    }
  } else {
    for (int row = 0; row < grid_h_full; ++row) {
      for (int col = 0; col < grid_w_full; ++col) {
        out.source_layout.push_back(
            layout_full[static_cast<size_t>(row)][static_cast<size_t>(col)]);
      }
    }
  }
  out.source_grid_h = interior_h;
  out.source_grid_w = interior_w;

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
// Filter: remove boundary-only patterns (0 neighbors in some direction)
// -----------------------------------------------------------------------------

TilesetExtract filter_remove_boundary_only_patterns(const TilesetExtract &ext) {
  TilesetExtract out;
  const auto &prop = ext.propagator;
  if (prop.empty()) return out;

  std::vector<unsigned> old_to_new(prop.size(), static_cast<unsigned>(-1));
  std::vector<unsigned> kept;
  for (unsigned p = 0; p < prop.size(); ++p) {
    bool ok = true;
    for (int d = 0; d < 4 && ok; ++d) {
      if (static_cast<int>(prop[p].size()) <= d || prop[p][static_cast<size_t>(d)].empty())
        ok = false;
    }
    if (ok) {
      old_to_new[p] = static_cast<unsigned>(kept.size());
      kept.push_back(p);
    }
  }

  if (kept.empty() || kept.size() == prop.size()) return ext;

  out.tiles.resize(kept.size());
  out.frequencies.resize(kept.size());
  double total = 0;
  for (size_t i = 0; i < kept.size(); ++i) {
    out.tiles[i] = ext.tiles[kept[i]];
    out.frequencies[i] = ext.frequencies[kept[i]];
    total += out.frequencies[i];
  }
  if (total > 0) {
    for (auto &f : out.frequencies) f /= total;
  }

  PropagatorBuilder pb(static_cast<unsigned>(kept.size()), 4);
  for (unsigned p : kept) {
    unsigned pnew = old_to_new[p];
    for (int d = 0; d < 4; ++d) {
      for (unsigned q : prop[p][static_cast<size_t>(d)]) {
        if (old_to_new[q] != static_cast<unsigned>(-1)) {
          pb.add_rule(PatternId(pnew), EdgeIndex(d), PatternId(old_to_new[q]));
        }
      }
    }
  }
  out.propagator = pb.build();

  out.source_grid_h = ext.source_grid_h;
  out.source_grid_w = ext.source_grid_w;
  bool any_removed = false;
  for (unsigned old_id : ext.source_layout) {
    if (old_to_new[old_id] == static_cast<unsigned>(-1)) {
      any_removed = true;
      break;
    }
  }
  if (!any_removed) {
    out.source_layout.reserve(ext.source_layout.size());
    for (unsigned old_id : ext.source_layout)
      out.source_layout.push_back(old_to_new[old_id]);
  }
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

} // namespace fastwfc_helpers
