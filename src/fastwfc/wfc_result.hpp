#pragma once

#include "graph.hpp"
#include "graph_propagator.hpp"
#include "types.hpp"
#include <utility>
#include <vector>

/**
 * Result of WFC: pattern ID per vertex.
 * Move-only; data stored by value to avoid copies.
 */
class WFCResult {
  std::vector<unsigned> data_;

public:
  WFCResult() = default;
  WFCResult(const WFCResult &) = delete;
  WFCResult &operator=(const WFCResult &) = delete;
  WFCResult(WFCResult &&) = default;
  WFCResult &operator=(WFCResult &&) = default;

  explicit WFCResult(std::vector<unsigned> data) : data_(std::move(data)) {}

  bool empty() const noexcept { return data_.empty(); }
  size_t size() const noexcept { return data_.size(); }

  unsigned operator[](VertexId v) const noexcept {
    return data_[static_cast<size_t>(v.value)];
  }
  unsigned operator[](size_t i) const noexcept { return data_[i]; }

  const std::vector<unsigned> &pattern_ids() const noexcept { return data_; }

  /** Check that result satisfies the propagator. */
  bool satisfies(const Graph &graph,
                 const GraphPropagator::PropagatorState &propagator) const noexcept;

  auto begin() const noexcept { return data_.begin(); }
  auto end() const noexcept { return data_.end(); }
};

inline bool WFCResult::satisfies(const Graph &graph,
                                 const GraphPropagator::PropagatorState &propagator) const
    noexcept {
  if (static_cast<int>(data_.size()) != graph.num_vertices) return false;
  if (!propagator_matches_graph(graph, propagator)) return false;

  int max_dir = graph.max_edge_direction();
  for (int v = 0; v < graph.num_vertices; ++v) {
    unsigned pat = data_[static_cast<size_t>(v)];
    if (pat >= propagator.size()) return false;
    for (int i = graph.vertex_offset[v]; i < graph.vertex_offset[v + 1]; ++i) {
      int u = graph.edge_target[static_cast<size_t>(i)];
      int d = graph.edge_direction[static_cast<size_t>(i)];
      if (d < 0 || (max_dir >= 0 && d > max_dir) ||
          static_cast<int>(propagator[pat].size()) <= d)
        return false;
      unsigned npat = data_[static_cast<size_t>(u)];
      const auto &allowed = propagator[pat][static_cast<size_t>(d)];
      bool ok = false;
      for (unsigned a : allowed) {
        if (a == npat) {
          ok = true;
          break;
        }
      }
      if (!ok) return false;
    }
  }
  return true;
}
