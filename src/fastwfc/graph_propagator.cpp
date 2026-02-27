#include "graph_propagator.hpp"
#include "wave.hpp"

GraphPropagator::GraphPropagator(const Graph &g,
                                 const PropagatorState &propagator) noexcept
    : graph(g), patterns_size(propagator.size()),
      num_directions(g.edge_direction.empty() ? 0 : g.max_edge_direction() + 1),
      propagator_state(propagator),
      compatible(static_cast<size_t>(g.num_vertices) * patterns_size *
                 static_cast<size_t>(num_directions)) {
  propagating.reserve(static_cast<size_t>(g.num_vertices) * patterns_size);
  init_compatible();
}

void GraphPropagator::init_compatible() noexcept {
  if (graph.num_vertices <= 0) return;
  for (int v = 0; v < graph.num_vertices; ++v) {
    for (unsigned pattern = 0; pattern < patterns_size; ++pattern) {
      for (int i = graph.vertex_offset[v]; i < graph.vertex_offset[v + 1]; ++i) {
        int d = graph.edge_direction[i];
        if (!in_bounds(d)) continue;
        int cnt = static_cast<int>(
            propagator_state[pattern][static_cast<size_t>(d)].size());
        compatible[idx(v, pattern, d)] = cnt;
      }
    }
  }
}

void GraphPropagator::add_to_propagator(int vertex, unsigned pattern) noexcept {
  for (int i = graph.vertex_offset[vertex]; i < graph.vertex_offset[vertex + 1]; ++i) {
    int d = graph.edge_direction[i];
    if (!in_bounds(d)) continue;
    compatible[idx(vertex, pattern, d)] = 0;
  }
  propagating.emplace_back(vertex, pattern);
}

void GraphPropagator::propagate(Wave &wave) noexcept {
  while (!propagating.empty()) {
    int v;
    unsigned pattern;
    std::tie(v, pattern) = propagating.back();
    propagating.pop_back();

    for (int i = graph.vertex_offset[v]; i < graph.vertex_offset[v + 1]; ++i) {
      int u = graph.edge_target[i];
      int d = graph.edge_direction[i];
      int rev = graph.edge_neighbor_direction[i];
      if (!in_bounds(d) || !in_bounds(rev)) continue;

      const auto &patterns = propagator_state[pattern][static_cast<size_t>(d)];
      for (unsigned q : patterns) {
        int &val = compatible[idx(u, q, rev)];
        val--;
        if (val == 0) {
          add_to_propagator(u, q);
          wave.set(static_cast<unsigned>(u), q, false);
        }
      }
    }
  }
}
