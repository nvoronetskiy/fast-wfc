#include "graph_propagator.hpp"
#include "wave.hpp"

GraphPropagator::GraphPropagator(const Graph &g, PropagatorState propagator) noexcept
    : graph(g), patterns_size(propagator.size()), max_degree(g.max_degree()),
      propagator_state(std::move(propagator)),
      compatible(static_cast<size_t>(g.num_vertices), patterns_size,
                 static_cast<size_t>(max_degree)) {
  init_compatible();
}

void GraphPropagator::init_compatible() noexcept {
  for (int v = 0; v < graph.num_vertices; ++v) {
    for (unsigned pattern = 0; pattern < patterns_size; ++pattern) {
      for (int i = graph.vertex_offset[v]; i < graph.vertex_offset[v + 1];
           ++i) {
        int d = graph.edge_direction[i];
        int cnt = static_cast<int>(
            propagator_state[pattern][static_cast<size_t>(d)].size());
        compatible.get(static_cast<size_t>(v), pattern,
                       static_cast<size_t>(d)) = cnt;
      }
    }
  }
}

void GraphPropagator::add_to_propagator(int vertex, unsigned pattern) noexcept {
  for (int i = graph.vertex_offset[vertex];
       i < graph.vertex_offset[vertex + 1]; ++i) {
    int d = graph.edge_direction[i];
    compatible.get(static_cast<size_t>(vertex), pattern,
                   static_cast<size_t>(d)) = 0;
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

      const auto &patterns = propagator_state[pattern][static_cast<size_t>(d)];
      for (unsigned q : patterns) {
        int &val = compatible.get(static_cast<size_t>(u), q,
                                  static_cast<size_t>(rev));
        val--;
        if (val == 0) {
          add_to_propagator(u, q);
          wave.set(static_cast<unsigned>(u), q, false);
        }
      }
    }
  }
}
