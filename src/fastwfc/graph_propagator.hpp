#pragma once

#include "graph.hpp"
#include <tuple>
#include <vector>

class Wave;

/** Check propagator is compatible with graph (pattern count, edge slots > max_edge_direction). */
inline bool propagator_matches_graph(const Graph &g,
    const std::vector<std::vector<std::vector<unsigned>>> &prop) noexcept {
  if (prop.empty()) return false;
  int max_dir = g.max_edge_direction();
  if (max_dir < 0) return true;
  for (const auto &p : prop)
    if (static_cast<int>(p.size()) <= max_dir) return false;
  return true;
}

/**
 * Propagator for graph-based WFC.
 * propagator[pattern][edge_index] = allowed neighbor pattern IDs.
 */
class GraphPropagator {
public:
  using PropagatorState = std::vector<std::vector<std::vector<unsigned>>>;

private:
  const Graph &graph;
  const std::size_t patterns_size;
  const int num_directions;  // max_edge_direction + 1
  PropagatorState propagator_state;
  std::vector<std::tuple<int, unsigned>> propagating;

  /** compatible[vertex][pattern][edge_dir] — layout (v,p,d) for cache when iterating neighbors */
  std::vector<int> compatible;

  bool in_bounds(int d) const noexcept { return d >= 0 && d < num_directions; }

  size_t idx(int v, unsigned p, int d) const noexcept {
    return static_cast<size_t>(v) * patterns_size * num_directions +
           static_cast<size_t>(p) * num_directions + static_cast<size_t>(d);
  }
  void init_compatible() noexcept;

public:
  GraphPropagator(const Graph &g, const PropagatorState &propagator) noexcept;

  void add_to_propagator(int vertex, unsigned pattern) noexcept;
  void propagate(Wave &wave) noexcept;
};
