#ifndef FAST_WFC_WFC_CONFIG_HPP_
#define FAST_WFC_WFC_CONFIG_HPP_

#include "graph_propagator.hpp"
#include <functional>
#include <vector>

/**
 * Config builder for rectangular constraint WFC.
 * Fluent API: .height(32).width(32).periodic(true).seed(42)
 */
struct WFCConfigBuilder {
  GraphPropagator::PropagatorState propagator;
  std::vector<double> pattern_frequencies;
  int height_ = 0;
  int width_ = 0;
  bool periodic_ = true;
  int seed_ = 0;

  WFCConfigBuilder() = default;

  WFCConfigBuilder &propagator_state(GraphPropagator::PropagatorState p) {
    propagator = std::move(p);
    return *this;
  }

  WFCConfigBuilder &frequencies(std::vector<double> f) {
    pattern_frequencies = std::move(f);
    return *this;
  }

  WFCConfigBuilder &height(int h) {
    height_ = h;
    return *this;
  }

  WFCConfigBuilder &width(int w) {
    width_ = w;
    return *this;
  }

  WFCConfigBuilder &periodic(bool p) {
    periodic_ = p;
    return *this;
  }

  WFCConfigBuilder &seed(int s) {
    seed_ = s;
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

  int height() const noexcept { return height_; }
  int width() const noexcept { return width_; }
  bool periodic() const noexcept { return periodic_; }
  int seed() const noexcept { return seed_; }
};

/** Callback: on_collapse(vertex_index, pattern_id). */
using WFCCollapseCallback = std::function<void(int, unsigned)>;

/** Callback: on_progress(fraction_collapsed in [0,1]). */
using WFCProgressCallback = std::function<void(double)>;

#endif // FAST_WFC_WFC_CONFIG_HPP_
