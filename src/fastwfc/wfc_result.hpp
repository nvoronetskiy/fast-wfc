#ifndef FAST_WFC_WFC_RESULT_HPP_
#define FAST_WFC_WFC_RESULT_HPP_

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
  int height_ = 0;
  int width_ = 0;
  const Graph *graph_ = nullptr;

public:
  WFCResult() = default;
  WFCResult(const WFCResult &) = delete;
  WFCResult &operator=(const WFCResult &) = delete;
  WFCResult(WFCResult &&) = default;
  WFCResult &operator=(WFCResult &&) = default;

  /** Construct from 1D data. If graph provided, validates data.size() == graph.num_vertices. */
  WFCResult(std::vector<unsigned> data, const Graph *graph = nullptr)
      : data_(std::move(data)), graph_(graph) {
    if (graph_ && static_cast<int>(data_.size()) != graph_->num_vertices)
      data_.clear();
  }

  /** Construct rectangular result with shape. */
  WFCResult(std::vector<unsigned> data, int height, int width, const Graph *graph = nullptr)
      : data_(std::move(data)), height_(height), width_(width), graph_(graph) {
    if (graph_ && static_cast<int>(data_.size()) != graph_->num_vertices)
      data_.clear();
    if (height_ > 0 && width_ > 0 && static_cast<int>(data_.size()) != height_ * width_)
      data_.clear();
  }

  bool empty() const noexcept { return data_.empty(); }
  size_t size() const noexcept { return data_.size(); }

  unsigned operator[](VertexId v) const noexcept {
    return data_[static_cast<size_t>(v.value)];
  }
  unsigned operator[](size_t i) const noexcept { return data_[i]; }

  /** Rectangular access. Only valid if height/width were set. */
  unsigned at(int y, int x) const noexcept {
    return data_[static_cast<size_t>(y * width_ + x)];
  }

  const std::vector<unsigned> &pattern_ids() const noexcept { return data_; }
  int height() const noexcept { return height_; }
  int width() const noexcept { return width_; }
  bool is_rectangular() const noexcept { return height_ > 0 && width_ > 0; }

  /** Check that result satisfies the propagator. Requires graph. */
  bool satisfies(const Graph &graph,
                 const GraphPropagator::PropagatorState &propagator) const noexcept;

  /** Check using stored graph reference if available. */
  bool satisfies(const GraphPropagator::PropagatorState &propagator) const noexcept {
    if (!graph_) return false;
    return satisfies(*graph_, propagator);
  }

  auto begin() const noexcept { return data_.begin(); }
  auto end() const noexcept { return data_.end(); }
};

inline bool WFCResult::satisfies(const Graph &graph,
                                 const GraphPropagator::PropagatorState &propagator) const
    noexcept {
  if (static_cast<int>(data_.size()) != graph.num_vertices) return false;
  if (propagator.size() == 0) return false;
  int md = graph.max_degree();
  for (const auto &p : propagator)
    if (static_cast<int>(p.size()) < md) return false;

  for (int v = 0; v < graph.num_vertices; ++v) {
    unsigned pat = data_[static_cast<size_t>(v)];
    if (pat >= propagator.size()) return false;
    for (int i = graph.vertex_offset[v]; i < graph.vertex_offset[v + 1]; ++i) {
      int u = graph.edge_target[static_cast<size_t>(i)];
      int d = graph.edge_direction[static_cast<size_t>(i)];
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

#endif // FAST_WFC_WFC_RESULT_HPP_
