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
 */
TilesetExtract extract_tileset(const Bitmap &src, int tile_w, int tile_h);

/**
 * Overlapping model: slide NxN window with step 1. Patterns compatible when
 * overlapping regions match (like mxgmn WFC). Use with samples from
 * https://github.com/mxgmn/WaveFunctionCollapse/tree/master/samples
 */
TilesetExtract extract_overlapping_patterns(const Bitmap &src, int pattern_size);

/**
 * Remove patterns that have 0 allowed neighbors in any direction.
 * Such "boundary-only" tiles have unique edges and constrain placement.
 * Returns filtered extract; keeps patterns that can go in any cell (periodic).
 */
TilesetExtract filter_remove_boundary_only_patterns(const TilesetExtract &ext);

} // namespace fastwfc_helpers
