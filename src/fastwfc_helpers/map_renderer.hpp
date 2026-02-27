#pragma once

#include "bitmap.hpp"
#include "fastwfc/graph.hpp"
#include "fastwfc/wfc_result.hpp"
#include <optional>
#include <vector>

namespace fastwfc_helpers {

/**
 * Render WFCResult to bitmap using tileset.
 * Rectangular grid: result indices map to at(y, x) = y*width + x.
 */
Bitmap result_to_tileset_image(const std::vector<unsigned> &result, int height, int width,
                               const std::vector<Bitmap> &tiles, int tile_w, int tile_h);

/** Same but with color palette (one color per pattern index). */
Bitmap result_to_index_image(const std::vector<unsigned> &result, int height, int width,
                             const std::vector<std::uint32_t> &palette);

/**
 * Render hexagonal WFCResult to bitmap.
 * Flat-top hexagons; rows and cols.
 */
Bitmap result_to_hex_image(const std::vector<unsigned> &result, int rows, int cols,
                           const std::vector<std::uint32_t> &palette,
                           int hex_radius = 8);

} // namespace fastwfc_helpers
