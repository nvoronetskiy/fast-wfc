#pragma once

#include "bitmap.hpp"
#include "fastwfc/graph_propagator.hpp"
#include <cstddef>
#include <string>
#include <vector>

namespace fastwfc_helpers {

/** Edge encoding mode: tiled uses pixel row/col, overlapping uses overlap strip. */
enum class EdgeEncodingMode { tiled, overlapping };

/**
 * Encode adjacency into tile edges by coloring them.
 * Each unique edge signature gets a distinct color. Compatible edges (same
 * signature) will have the same color - visually confirms propagator rules.
 * @param tiles Original tiles (unchanged).
 * @param propagator Propagator state (pattern -> dir -> allowed neighbors).
 * @param mode tiled: use get_edge (full boundary); overlapping: use overlap strip.
 * @param pattern_size N for overlapping (ignored for tiled).
 * @return New tiles with colored edges (1px border per edge).
 */
std::vector<Bitmap> encode_edges_on_tiles(
    const std::vector<Bitmap> &tiles,
    const GraphPropagator::PropagatorState &propagator,
    EdgeEncodingMode mode, int pattern_size = 0);

/**
 * Dump propagator to JSON file.
 * Format: { "num_patterns", "directions", "propagator": [ [neighbors per dir]... ] }
 */
bool dump_propagator_json(const std::string &path,
                          const GraphPropagator::PropagatorState &propagator);

/**
 * Dump WFC result (pattern IDs grid) to JSON.
 * Format: { "grid_h", "grid_w", "pattern_ids": [...] }
 */
bool dump_result_json(const std::string &path, int grid_h, int grid_w,
                      const std::vector<unsigned> &pattern_ids);

/**
 * Dump source pattern metrics (reference for tuning).
 * Format: { "source_entropy", "source_entropy_norm", "source_cells", "source_unique_patterns" }
 * Output entropy should ideally be in the ballpark of source_entropy.
 */
bool dump_source_metrics(const std::string &path,
                         const std::vector<double> &frequencies,
                         size_t source_cells);

} // namespace fastwfc_helpers
