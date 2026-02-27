#ifndef FAST_WFC_CONSTRAINT_WFC_HPP_
#define FAST_WFC_CONSTRAINT_WFC_HPP_

#include <optional>
#include <vector>

#include "array2D.hpp"
#include "graph.hpp"
#include "graph_propagator.hpp"
#include "graph_wfc.hpp"

/**
 * Configuration for the constraint-based WFC model.
 * Uses graph as base; rectangular lattice is built from height/width/periodic.
 */
struct ConstraintWFCConfig {
  /** Adjacency rules: propagator[pattern_id][direction] = allowed neighbor pattern IDs. */
  GraphPropagator::PropagatorState propagator;
  /** Relative frequencies for pattern selection (weighted random). */
  std::vector<double> pattern_frequencies;
  /** Output grid height. */
  unsigned height;
  /** Output grid width. */
  unsigned width;
  /** If true, output wraps (torus). */
  bool periodic = true;
  /** Random seed for reproducibility. */
  int seed = 0;

  /** Validate config. */
  bool valid() const noexcept {
    if (propagator.empty() || pattern_frequencies.empty()) return false;
    if (propagator.size() != pattern_frequencies.size()) return false;
    if (height == 0 || width == 0) return false;
    for (double w : pattern_frequencies) {
      if (w <= 0) return false;
    }
    return true;
  }
};

/**
 * Constraint-based WFC: runs the core algorithm on rectangular lattice.
 * Returns Array2D<unsigned> of pattern IDs, or nullopt on failure.
 */
inline std::optional<Array2D<unsigned>>
run_constraint_wfc(const ConstraintWFCConfig &config) noexcept {
  if (!config.valid()) return std::nullopt;
  Graph g = make_rectangular_lattice(static_cast<int>(config.height),
                                    static_cast<int>(config.width),
                                    config.periodic);
  return GraphWFC::run_rectangular(
      g, static_cast<int>(config.height), static_cast<int>(config.width),
      config.pattern_frequencies, config.propagator, config.seed);
}

#endif // FAST_WFC_CONSTRAINT_WFC_HPP_
