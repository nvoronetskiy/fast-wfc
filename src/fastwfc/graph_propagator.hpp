#pragma once

#include "graph.hpp"
#include "types.hpp"
#include <cstdint>
#include <utility>
#include <vector>

class Wave;

/**
 * Propagator for graph-based WFC.
 * propagator[pattern][edge_index] = allowed neighbor pattern IDs.
 *
 * Limit: max 65535 patterns per direction (compatible uses uint16_t).
 */
class GraphPropagator {
public:
  using PropagatorState = std::vector<std::vector<std::vector<unsigned>>>;

private:
  const Graph &graph;
  const std::size_t patterns_size;
  const int num_directions;  // max_edge_direction + 1
  PropagatorState propagator_state;
  std::vector<std::pair<int, unsigned>> propagating;

  /** compatible[vertex][pattern][edge_dir] — layout (v,p,d). uint16_t: max 65535 patterns per slot. */
  std::vector<std::uint16_t> compatible;

  bool in_bounds(int d) const noexcept { return d >= 0 && d < num_directions; }

  size_t idx(int v, unsigned p, int d) const noexcept {
    return static_cast<size_t>(v) * patterns_size * num_directions +
           static_cast<size_t>(p) * num_directions + static_cast<size_t>(d);
  }
  void init_compatible() noexcept;

public:
  GraphPropagator(const Graph &g, const PropagatorState &propagator) noexcept;

  /** Reset to initial state (recompute compatible counts, clear propagation queue). */
  void reset() noexcept;

  void add_to_propagator(VertexId vertex, PatternId pattern) noexcept;
  void propagate(Wave &wave) noexcept;

  /** BFS propagation with depth limit. Stops enqueuing beyond max_depth hops. */
  void propagate_limited(Wave &wave, int max_depth) noexcept;

  /** Discard pending propagation queue without processing. */
  void clear_pending() noexcept { propagating.clear(); }

  /** Ban patterns with 0 compatible count in any direction, then propagate.
   * Must be called after init, before first observe. Ensures boundary-only
   * patterns are removed from cells where they have no valid neighbor. */
  void init_constraint_propagation(Wave &wave) noexcept;

  /** For backtracking: copy compatible array (size = V*P*D). */
  void copy_compatible_to(std::vector<std::uint16_t> &out) const noexcept;
  /** For backtracking: restore compatible from snapshot. */
  void restore_compatible_from(const std::vector<std::uint16_t> &src) noexcept;

  /** True if pattern p can have pattern q as neighbor in direction d. */
  bool allows_neighbor(unsigned pattern_p, int direction_d,
                      unsigned pattern_q) const noexcept;
};

/** Check propagator is compatible with graph (pattern count, edge slots > max_edge_direction). */
inline bool propagator_matches_graph(
    const Graph &g, const GraphPropagator::PropagatorState &prop) noexcept {
  if (prop.empty()) return false;
  int max_dir = g.max_edge_direction();
  if (max_dir < 0) return true;
  for (const auto &p : prop)
    if (static_cast<int>(p.size()) <= max_dir) return false;
  return true;
}
