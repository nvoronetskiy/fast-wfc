#ifndef FAST_WFC_WFC_ADAPTERS_HPP_
#define FAST_WFC_WFC_ADAPTERS_HPP_

#include <optional>
#include <vector>

#include "graph.hpp"
#include "graph_propagator.hpp"
#include "graph_wfc.hpp"
#include "wfc_result.hpp"

/**
 * Adapters that reshape GraphWFC output for specific topologies.
 * Run WFC, then convert vector<unsigned> to WFCResult.
 */

/** Run WFC on rectangular lattice, return WFCResult (row-major: vertex i = (i/width, i%width)). */
inline std::optional<WFCResult>
run_wfc_rectangular(const Graph &g, int height, int width,
                    std::vector<double> pattern_freq,
                    GraphPropagator::PropagatorState prop_state,
                    int seed,
                    GraphWFCCallbacks callbacks = {}) noexcept {
  auto out = GraphWFC(g, std::move(pattern_freq), std::move(prop_state), seed,
                     std::move(callbacks))
                 .run();
  if (!out || static_cast<int>(out->size()) != height * width)
    return std::nullopt;
  return WFCResult(std::move(*out), height, width, nullptr);
}

#endif // FAST_WFC_WFC_ADAPTERS_HPP_
