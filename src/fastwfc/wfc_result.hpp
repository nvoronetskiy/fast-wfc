#pragma once

#include "graph.hpp"
#include "graph_propagator.hpp"
#include "types.hpp"
#include <unordered_set>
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
  WFCResult(const WFCResult &) = default;
  WFCResult &operator=(const WFCResult &) = default;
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
  [[nodiscard]] bool satisfies(const Graph &graph,
                               const GraphPropagator::PropagatorState &propagator) const noexcept;

  auto begin() const noexcept { return data_.begin(); }
  auto end() const noexcept { return data_.end(); }
};

namespace {
constexpr size_t SATISFIES_LINEAR_THRESHOLD = 8;

inline bool allowed_contains(const std::vector<unsigned> &vec, unsigned npat) noexcept {
  for (unsigned a : vec)
    if (a == npat) return true;
  return false;
}

inline bool allowed_contains_set(const std::unordered_set<unsigned> &s, unsigned npat) noexcept {
  return s.count(npat) != 0;
}
} // namespace

inline bool WFCResult::satisfies(const Graph &graph,
                                 const GraphPropagator::PropagatorState &propagator) const
    noexcept {
  if (static_cast<int>(data_.size()) != graph.num_vertices) return false;
  if (!propagator_matches_graph(graph, propagator)) return false;

  int max_dir = graph.max_edge_direction();
  const size_t ndir = static_cast<size_t>(max_dir >= 0 ? max_dir + 1 : 0);
  std::vector<std::unordered_set<unsigned>> allowed_sets(propagator.size() * ndir);
  for (size_t pat = 0; pat < propagator.size(); ++pat) {
    for (int d = 0; d <= max_dir && d < static_cast<int>(propagator[pat].size()); ++d) {
      const auto &vec = propagator[pat][static_cast<size_t>(d)];
      if (vec.size() > SATISFIES_LINEAR_THRESHOLD)
        allowed_sets[pat * ndir + static_cast<size_t>(d)] =
            std::unordered_set<unsigned>(vec.begin(), vec.end());
    }
  }

  for (int v = 0; v < graph.num_vertices; ++v) {
    unsigned pat = data_[static_cast<size_t>(v)];
    if (pat >= propagator.size()) return false;
    for (int i = graph.vertex_offset[v]; i < graph.vertex_offset[v + 1]; ++i) {
      int u = graph.edge_target[static_cast<size_t>(i)];
      if (u < 0 || u >= graph.num_vertices) return false;
      int d = graph.edge_direction[static_cast<size_t>(i)];
      if (d < 0 || (max_dir >= 0 && d > max_dir) ||
          static_cast<int>(propagator[pat].size()) <= d)
        return false;
      unsigned npat = data_[static_cast<size_t>(u)];
      if (npat >= propagator.size()) return false;
      const auto &vec = propagator[pat][static_cast<size_t>(d)];
      bool ok = (vec.size() <= SATISFIES_LINEAR_THRESHOLD)
                    ? allowed_contains(vec, npat)
                    : allowed_contains_set(
                          allowed_sets[pat * ndir + static_cast<size_t>(d)], npat);
      if (!ok) return false;
    }
  }
  return true;
}
