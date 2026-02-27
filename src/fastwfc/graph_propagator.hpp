#ifndef FAST_WFC_GRAPH_PROPAGATOR_HPP_
#define FAST_WFC_GRAPH_PROPAGATOR_HPP_

#include "graph.hpp"
#include <tuple>
#include <vector>

class Wave;

/** Check propagator is compatible with graph (pattern count, edge slots >= max_degree). */
inline bool propagator_matches_graph(const Graph &g,
    const std::vector<std::vector<std::vector<unsigned>>> &prop) noexcept {
  if (prop.empty()) return false;
  int md = g.max_degree();
  for (const auto &p : prop)
    if (static_cast<int>(p.size()) < md) return false;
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
  const int max_degree;
  PropagatorState propagator_state;
  std::vector<std::tuple<int, unsigned>> propagating;

  /** compatible[vertex][pattern][edge_dir] — count of allowed neighbors */
  std::vector<int> compatible;

  size_t idx(int v, unsigned p, int d) const noexcept {
    return static_cast<size_t>(v) * patterns_size * max_degree +
           static_cast<size_t>(p) * max_degree + static_cast<size_t>(d);
  }
  void init_compatible() noexcept;

public:
  GraphPropagator(const Graph &g, PropagatorState propagator) noexcept;

  void add_to_propagator(int vertex, unsigned pattern) noexcept;
  void propagate(Wave &wave) noexcept;
};

#endif // FAST_WFC_GRAPH_PROPAGATOR_HPP_
