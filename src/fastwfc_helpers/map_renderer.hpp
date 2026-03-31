#pragma once

#include "bitmap.hpp"
#include "fastwfc/graph.hpp"
#include "fastwfc/wfc_result.hpp"
#include <optional>
#include <vector>

namespace fastwfc_helpers {

/** Render tileset as a grid image (unique tiles only). bg_color for empty cells. */
Bitmap tiles_to_grid_image(const std::vector<Bitmap> &tiles, int tiles_per_row = 0,
                           std::uint32_t bg_color = 0);

/** Legend: each unique tile with count below. bg_color for background. */
Bitmap tiles_legend_image(const std::vector<Bitmap> &tiles,
                          const std::vector<size_t> &counts,
                          int tiles_per_row = 0,
                          std::uint32_t bg_color = 0);

/** Check that adjacent tiles match at edges (no visible seams). Dir: 0=top,1=left,2=right,3=bottom. */
bool check_no_seams(const std::vector<unsigned> &result, int grid_h, int grid_w,
                    const std::vector<Bitmap> &tiles) noexcept;

/**
 * Render WFCResult to bitmap using tileset.
 * Rectangular grid: result indices map to at(y, x) = y*width + x.
 */
Bitmap result_to_tileset_image(const std::vector<unsigned> &result, int height, int width,
                               const std::vector<Bitmap> &tiles, int tile_w, int tile_h);

/** Like result_to_tileset_image but cells with undecided_sentinel are filled with
 *  undecided_color (e.g. red for WIP visualization). */
Bitmap result_to_tileset_image_with_undecided(
    const std::vector<unsigned> &result, int height, int width,
    const std::vector<Bitmap> &tiles, int tile_w, int tile_h,
    unsigned undecided_sentinel, std::uint32_t undecided_color);

/** Same but with color palette (one color per pattern index). */
Bitmap result_to_index_image(const std::vector<unsigned> &result, int height, int width,
                             const std::vector<std::uint32_t> &palette);

/** Render overlapping-model result: each cell = center pixel of its NxN pattern. */
Bitmap result_to_overlapping_image(const std::vector<unsigned> &result, int height,
                                   int width, const std::vector<Bitmap> &patterns,
                                   int pattern_size);

/**
 * Render overlapping-model result by placing NxN patterns with 1-pixel stride.
 * Output (width+N-1) x (height+N-1). Patterns overlap; overlapping regions match.
 */
Bitmap result_to_overlapping_image_stitched(const std::vector<unsigned> &result,
                                            int height, int width,
                                            const std::vector<Bitmap> &patterns,
                                            int pattern_size);

/** Like result_to_overlapping_image_stitched but undecided cells use undecided_color. */
Bitmap result_to_overlapping_image_stitched_with_undecided(
    const std::vector<unsigned> &result, int height, int width,
    const std::vector<Bitmap> &patterns, int pattern_size,
    unsigned undecided_sentinel, std::uint32_t undecided_color);

/**
 * Render hexagonal WFCResult to bitmap.
 * Flat-top hexagons; rows and cols.
 */
Bitmap result_to_hex_image(const std::vector<unsigned> &result, int rows, int cols,
                           const std::vector<std::uint32_t> &palette,
                           int hex_radius = 8);

} // namespace fastwfc_helpers
