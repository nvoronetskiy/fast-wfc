#pragma once

#include "fastwfc/graph.hpp"
#include "fastwfc/graph_propagator.hpp"
#include "fastwfc/graph_wfc.hpp"
#include "fastwfc/run_wfc.hpp"
#include "fastwfc/wfc_result.hpp"
#include <cstdint>
#include <optional>
#include <vector>

namespace fastwfc_helpers {

/**
 * Create rectangular 2D lattice (quad grid).
 * Vertices row-major: (y,x) = y * width + x.
 * Edge order: up(0), left(1), right(2), down(3).
 */
inline Graph make_rectangular_lattice(int height, int width, bool periodic) {
  Graph g;
  g.num_vertices = height * width;
  const int dx[] = {0, -1, 1, 0};
  const int dy[] = {-1, 0, 0, 1};
  g.vertex_offset.resize(g.num_vertices + 1);
  std::vector<int> edge_from;

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      int v = y * width + x;
      g.vertex_offset[v] = static_cast<int>(g.edge_target.size());
      for (int d = 0; d < 4; ++d) {
        int y2 = y + dy[d], x2 = x + dx[d];
        if (periodic) {
          y2 = (y2 + height) % height;
          x2 = (x2 + width) % width;
        } else {
          if (y2 < 0 || y2 >= height || x2 < 0 || x2 >= width) continue;
        }
        int u = y2 * width + x2;
        g.edge_target.push_back(u);
        g.edge_reverse.push_back(-1);
        g.edge_direction.push_back(d);
        g.edge_neighbor_direction.push_back(3 - d);
        edge_from.push_back(v);
      }
    }
  }
  g.vertex_offset[g.num_vertices] = static_cast<int>(g.edge_target.size());

  for (size_t i = 0; i < g.edge_target.size(); ++i) {
    int v = edge_from[i], u = g.edge_target[i];
    int d = g.edge_direction[i], rev_d = 3 - d;
    for (int j = g.vertex_offset[u]; j < g.vertex_offset[u + 1]; ++j) {
      if (g.edge_target[static_cast<size_t>(j)] == v &&
          g.edge_direction[static_cast<size_t>(j)] == rev_d) {
        g.edge_reverse[i] = j;
        g.edge_reverse[static_cast<size_t>(j)] = static_cast<int>(i);
        break;
      }
    }
  }
  return g;
}

/** Rectangular result: WFCResult + shape for at(y,x) access. */
struct RectangularResult {
  WFCResult result;
  int height_ = 0;
  int width_ = 0;

  RectangularResult() = default;
  RectangularResult(WFCResult r, int h, int w)
      : result(std::move(r)), height_(h), width_(w) {}

  bool empty() const noexcept { return result.empty(); }
  size_t size() const noexcept { return result.size(); }
  unsigned operator[](size_t i) const noexcept { return result[i]; }
  unsigned at(int y, int x) const noexcept {
    return result[static_cast<size_t>(y * width_ + x)];
  }
  int height() const noexcept { return height_; }
  int width() const noexcept { return width_; }
  const std::vector<unsigned> &pattern_ids() const noexcept {
    return result.pattern_ids();
  }
  bool satisfies(const Graph &g,
                 const GraphPropagator::PropagatorState &prop) const noexcept {
    return result.satisfies(g, prop);
  }
  auto begin() const noexcept { return result.begin(); }
  auto end() const noexcept { return result.end(); }
};

/** Run WFC on rectangular lattice. */
inline std::optional<RectangularResult>
run_wfc_rectangular(const Graph &g, int height, int width,
                    const std::vector<double> &pattern_freq,
                    const GraphPropagator::PropagatorState &prop_state,
                    std::uint32_t seed, GraphWFCCallbacks callbacks = {},
                    WFCRunOptions opts = {}) noexcept {
  auto out = run_wfc(g, pattern_freq, prop_state, seed, std::move(callbacks),
                    std::move(opts));
  if (!out || static_cast<int>(out->size()) != height * width)
    return std::nullopt;
  return RectangularResult(std::move(out.value()), height, width);
}

/** Config for rectangular WFC. */
struct RectangularConfig {
  GraphPropagator::PropagatorState propagator;
  std::vector<double> pattern_frequencies;
  int height_ = 0;
  int width_ = 0;
  bool periodic_ = true;
  std::uint32_t seed_ = 0;
  WFCRunOptions run_options;

  RectangularConfig &propagator_state(GraphPropagator::PropagatorState p) {
    propagator = std::move(p);
    return *this;
  }
  RectangularConfig &frequencies(std::vector<double> f) {
    pattern_frequencies = std::move(f);
    return *this;
  }
  RectangularConfig &height(int h) {
    height_ = h;
    return *this;
  }
  RectangularConfig &width(int w) {
    width_ = w;
    return *this;
  }
  RectangularConfig &periodic(bool p) {
    periodic_ = p;
    return *this;
  }
  RectangularConfig &seed(std::uint32_t s) {
    seed_ = s;
    return *this;
  }
  RectangularConfig &with_run_options(WFCRunOptions opts) {
    run_options = std::move(opts);
    return *this;
  }

  bool valid() const noexcept {
    if (propagator.empty() || pattern_frequencies.empty()) return false;
    if (propagator.size() != pattern_frequencies.size()) return false;
    if (height_ <= 0 || width_ <= 0) return false;
    for (double w : pattern_frequencies)
      if (w <= 0) return false;
    return true;
  }
};

/** Run with config. Validation and propagator check done inside run_wfc. */
inline std::optional<RectangularResult>
run_wfc_rectangular(const RectangularConfig &cfg,
                    GraphWFCCallbacks callbacks = {}) noexcept {
  if (!cfg.valid()) return std::nullopt;
  Graph g = make_rectangular_lattice(cfg.height_, cfg.width_, cfg.periodic_);
  return run_wfc_rectangular(g, cfg.height_, cfg.width_,
                             cfg.pattern_frequencies, cfg.propagator, cfg.seed_,
                             std::move(callbacks), cfg.run_options);
}

} // namespace fastwfc_helpers
