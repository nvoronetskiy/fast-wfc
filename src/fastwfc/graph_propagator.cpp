#include "graph_propagator.hpp"
#include "wave.hpp"

void GraphPropagator::init_compatible() noexcept {
  for (int v = 0; v < graph.num_vertices; ++v) {
    for (unsigned pattern = 0; pattern < patterns_size; ++pattern) {
      std::array<int, 4> value = {};
      for (int i = graph.vertex_offset[v]; i < graph.vertex_offset[v + 1];
           ++i) {
        int d = graph.edge_direction[i];
        value[d] =
            static_cast<int>(propagator_state[pattern][static_cast<unsigned>(d)].size());
      }
      compatible.get(static_cast<size_t>(v), pattern, 0) = value;
    }
  }
}

void GraphPropagator::add_to_propagator(int vertex, unsigned pattern) noexcept {
  std::array<int, 4> temp = {};
  compatible.get(static_cast<size_t>(vertex), pattern, 0) = temp;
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
      int rev = get_opposite_direction(static_cast<unsigned>(d));

      const auto &patterns = propagator_state[pattern][d];
      for (unsigned q : patterns) {
        auto &arr = compatible.get(static_cast<size_t>(u), q, 0);
        arr[rev]--;
        if (arr[rev] == 0) {
          add_to_propagator(u, q);
          wave.set(static_cast<unsigned>(u), q, false);
        }
      }
    }
  }
}
