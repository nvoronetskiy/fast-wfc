#pragma once

#include "graph.hpp"
#include "graph_propagator.hpp"
#include "graph_wfc.hpp"
#include "wfc_result.hpp"
#include <optional>
#include <vector>

/** Run WFC on any graph. Returns pattern IDs per vertex, or nullopt on failure. */
inline std::optional<WFCResult>
run_wfc(const Graph &g, std::vector<double> pattern_freq,
        GraphPropagator::PropagatorState prop_state, int seed,
        GraphWFCCallbacks callbacks = {}) noexcept {
  if (g.num_vertices < 0) return std::nullopt;
  if (g.num_vertices == 0)
    return WFCResult(std::vector<unsigned>{});
  if (!validate_graph_consistency(g)) return std::nullopt;
  if (!propagator_matches_graph(g, prop_state)) return std::nullopt;
  auto out = GraphWFC(g, std::move(pattern_freq), std::move(prop_state), seed,
                     std::move(callbacks))
                 .run();
  if (!out || static_cast<int>(out->size()) != g.num_vertices)
    return std::nullopt;
  return WFCResult(std::move(*out));
}
