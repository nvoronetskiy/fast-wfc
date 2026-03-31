#pragma once

#include "bitmap.hpp"
#include "fastwfc/graph_propagator.hpp"
#include "fastwfc/types.hpp"
#include <cstdint>
#include <map>
#include <vector>

namespace fastwfc_helpers {

/** Result of tileset extraction. */
struct TilesetExtract {
  GraphPropagator::PropagatorState propagator;
  std::vector<double> frequencies;
  std::vector<Bitmap> tiles;
  /** Pattern ID at each grid cell (row-major), same order as extraction. */
  std::vector<unsigned> source_layout;
  int source_grid_h = 0;
  int source_grid_w = 0;
};

/**
 * Extract tile patterns from bitmap and build propagator from edge compatibility.
 * Quad lattice: up(0), left(1), right(2), down(3).
 * @param interior_only if true (default), use interior grid (exclude border row/col)
 *        for source_layout and frequencies. Use false for full-grid stats.
 * @param quantize_bits 0=exact match, 4-6=quantize RGB to group similar tiles.
 */
TilesetExtract extract_tileset(const Bitmap &src, int tile_w, int tile_h,
                               bool interior_only = true, int quantize_bits = 0);

/**
 * Overlapping model: slide NxN window with step 1. Patterns compatible when
 * overlapping regions match (like mxgmn WFC). Use with samples from
 * https://github.com/mxgmn/WaveFunctionCollapse/tree/master/samples
 */
TilesetExtract extract_overlapping_patterns(const Bitmap &src, int pattern_size);

/**
 * Merge identical tiles (same pixel content). Uses hash for grouping, then
 * byte-compare to confirm. Reduces pattern count when tiles are duplicated.
 * Call after extraction/filtering; idempotent if no duplicates.
 */
TilesetExtract merge_identical_tiles(const TilesetExtract &ext);

/** Stats from merge: patterns before/after, how many were merged. */
struct MergeStats {
  size_t patterns_before = 0;
  size_t patterns_after = 0;
  size_t groups_merged = 0;  /** Patterns merged into another (redundant). */
};

MergeStats merge_identical_tiles_with_stats(const TilesetExtract &ext_in,
                                            TilesetExtract &ext_out);

/**
 * Merge visually similar tiles (identical when quantized to quantize_bits).
 * Use 4-5 bits to merge near-identical tiles (e.g. gray that differs by 1-2 in RGB).
 * Call after merge_identical_tiles. quantize_bits 0 = no-op.
 * If debug_log_path is non-null, append NDJSON merge diagnostics to that file.
 */
TilesetExtract merge_similar_tiles(const TilesetExtract &ext, int quantize_bits,
                                   const char *debug_log_path = nullptr);

/**
 * Augment tileset with horizontal/vertical reflections.
 * Adds hflip, vflip, and hv-flip of each tile, deduplicates, and rebuilds
 * propagator via edge-pixel matching. Greatly increases neighbor diversity.
 */
TilesetExtract augment_with_reflections(const TilesetExtract &ext);

} // namespace fastwfc_helpers
