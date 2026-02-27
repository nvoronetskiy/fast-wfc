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
};

/**
 * Extract tile patterns from bitmap and build propagator from edge compatibility.
 * Quad lattice: up(0), left(1), right(2), down(3).
 */
TilesetExtract extract_tileset(const Bitmap &src, int tile_w, int tile_h);

} // namespace fastwfc_helpers
