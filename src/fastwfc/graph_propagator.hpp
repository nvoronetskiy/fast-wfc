#ifndef FAST_WFC_GRAPH_PROPAGATOR_HPP_
#define FAST_WFC_GRAPH_PROPAGATOR_HPP_

#include "array3D.hpp"
#include "graph.hpp"
#include "direction.hpp"
#include <array>
#include <tuple>
#include <vector>

class Wave;

/**
 * Propagator for graph-based WFC.
 * propagator[pattern][direction] = allowed neighbor pattern IDs.
 * For rectangular lattice: 4 directions (up, left, right, down).
 */
class GraphPropagator {
public:
  using PropagatorState = std::vector<std::array<std::vector<unsigned>, 4>>;

private:
  const Graph &graph;
  const std::size_t patterns_size;
  PropagatorState propagator_state;
  const int num_directions = 4;

  std::vector<std::tuple<int, unsigned>> propagating;
  Array3D<std::array<int, 4>> compatible;

  void init_compatible() noexcept;

public:
  GraphPropagator(const Graph &g, PropagatorState propagator) noexcept
      : graph(g), patterns_size(propagator.size()),
        propagator_state(std::move(propagator)),
        compatible(static_cast<size_t>(g.num_vertices), patterns_size, 1) {
    init_compatible();
  }

  void add_to_propagator(int vertex, unsigned pattern) noexcept;
  void propagate(Wave &wave) noexcept;
};

#endif // FAST_WFC_GRAPH_PROPAGATOR_HPP_
