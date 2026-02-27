#ifndef FAST_WFC_GRAPH_PROPAGATOR_HPP_
#define FAST_WFC_GRAPH_PROPAGATOR_HPP_

#include "array3D.hpp"
#include "graph.hpp"
#include <tuple>
#include <vector>

class Wave;

/**
 * Propagator for graph-based WFC.
 * propagator[pattern][edge_index] = allowed neighbor pattern IDs.
 * edge_index in [0, max_degree) — local edge index at each vertex.
 */
class GraphPropagator {
public:
  /** propagator[pattern][edge_index] = {allowed neighbor pattern ids} */
  using PropagatorState = std::vector<std::vector<std::vector<unsigned>>>;

private:
  const Graph &graph;
  const std::size_t patterns_size;
  const int max_degree;
  PropagatorState propagator_state;

  std::vector<std::tuple<int, unsigned>> propagating;
  Array3D<int> compatible;

  void init_compatible() noexcept;

public:
  GraphPropagator(const Graph &g, PropagatorState propagator) noexcept;

  void add_to_propagator(int vertex, unsigned pattern) noexcept;
  void propagate(Wave &wave) noexcept;
};

#endif // FAST_WFC_GRAPH_PROPAGATOR_HPP_
