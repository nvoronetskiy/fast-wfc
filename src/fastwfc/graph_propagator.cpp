#include "graph_propagator.hpp"
#include "wave.hpp"

#include <algorithm>
#include <cassert>

/** Max patterns per (pattern, direction) slot — compatible uses uint16_t. */
constexpr size_t MAX_PATTERNS_PER_SLOT = 65535;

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

void GraphPropagator::reset() noexcept {
  propagating.clear();
  init_compatible();
}

void GraphPropagator::init_compatible() noexcept {
  if (graph.num_vertices <= 0) return;
  for (int v = 0; v < graph.num_vertices; ++v) {
    for (unsigned pattern = 0; pattern < patterns_size; ++pattern) {
      for (int i = graph.vertex_offset[v]; i < graph.vertex_offset[v + 1]; ++i) {
        int d = graph.edge_direction[i];
        if (!in_bounds(d)) continue;
        size_t cnt = propagator_state[pattern][static_cast<size_t>(d)].size();
        assert(cnt <= MAX_PATTERNS_PER_SLOT &&
               "propagator slot has >65535 patterns; GraphPropagator uses uint16_t");
        compatible[idx(v, pattern, d)] = static_cast<std::uint16_t>(cnt);
      }
    }
  }
}

void GraphPropagator::add_to_propagator(VertexId vertex, PatternId pattern) noexcept {
  int v = vertex.value;
  unsigned p = pattern.value;
  for (int i = graph.vertex_offset[v]; i < graph.vertex_offset[v + 1]; ++i) {
    int d = graph.edge_direction[i];
    if (!in_bounds(d)) continue;
    compatible[idx(v, p, d)] = 0;
  }
  propagating.emplace_back(v, p);
}

void GraphPropagator::propagate(Wave &wave) noexcept {
  while (!propagating.empty()) {
    auto [v, pattern] = propagating.back();
    propagating.pop_back();

    for (int i = graph.vertex_offset[v]; i < graph.vertex_offset[v + 1]; ++i) {
      int u = graph.edge_target[i];
      int d = graph.edge_direction[i];
      int rev = graph.edge_neighbor_direction[i];
      if (!in_bounds(d) || !in_bounds(rev)) continue;

      const auto &patterns = propagator_state[pattern][static_cast<size_t>(d)];
      for (unsigned q : patterns) {
        auto &val = compatible[idx(u, q, rev)];
        if (val == 0) continue;
        --val;
        if (val == 0) {
          add_to_propagator(VertexId(u), PatternId(q));
          wave.set(VertexId(u), PatternId(q), false);
        }
      }
    }
  }
}

void GraphPropagator::copy_compatible_to(std::vector<std::uint16_t> &out) const noexcept {
  out = compatible;
}

void GraphPropagator::restore_compatible_from(const std::vector<std::uint16_t> &src) noexcept {
  if (src.size() == compatible.size()) {
    compatible = src;
  }
  propagating.clear();
}

bool GraphPropagator::allows_neighbor(unsigned pattern_p, int direction_d,
                                     unsigned pattern_q) const noexcept {
  if (!in_bounds(direction_d) || pattern_p >= patterns_size) return false;
  const auto &vec = propagator_state[pattern_p][static_cast<size_t>(direction_d)];
  return std::find(vec.begin(), vec.end(), pattern_q) != vec.end();
}
