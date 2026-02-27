#pragma once

#include "graph.hpp"
#include "graph_propagator.hpp"
#include "graph_wfc.hpp"
#include "wfc_result.hpp"
#include <cassert>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

/** Options for run_wfc. */
struct WFCRunOptions {
  /** Max restarts on contradiction; 0 = no restarts. */
  size_t max_restarts = 0;
  /** Max observe+propagate iterations per attempt; 0 = unlimited. */
  size_t max_iterations = 0;
  /** Fixed (vertex, pattern) constraints applied before main loop. */
  std::vector<InitialConstraint> initial_constraints;
};

/** WFC run outcome: result or error code. */
struct WFCRunResult {
  enum class Error : std::uint8_t {
    none,
    invalid_graph,
    graph_inconsistent,
    propagator_mismatch,
    algorithm_failed
  };

  std::optional<WFCResult> result;
  Error error = Error::none;

  bool has_value() const noexcept { return result.has_value(); }
  Error get_error() const noexcept { return error; }
  const WFCResult &value() const {
    assert(result.has_value() && "WFCRunResult::value() called without result");
    return *result;
  }
  WFCResult &value() {
    assert(result.has_value() && "WFCRunResult::value() called without result");
    return *result;
  }

  const WFCResult *operator->() const {
    assert(result.has_value());
    return &*result;
  }
  WFCResult *operator->() {
    assert(result.has_value());
    return &*result;
  }
  const WFCResult &operator*() const {
    assert(result.has_value());
    return *result;
  }
  WFCResult &operator*() {
    assert(result.has_value());
    return *result;
  }
  explicit operator bool() const noexcept { return has_value(); }
};

namespace detail {
inline WFCRunResult run_wfc_impl(
    const Graph &g, const std::vector<double> &pattern_freq,
    const GraphPropagator::PropagatorState &prop_state, std::uint32_t seed,
    GraphWFCCallbacks callbacks, WFCRunOptions opts) noexcept {
  WFCRunResult out;
  if (g.num_vertices < 0) {
    out.error = WFCRunResult::Error::invalid_graph;
    return out;
  }
  if (g.num_vertices == 0) {
    out.result = WFCResult(std::vector<unsigned>{});
    return out;
  }
  if (!validate_graph_consistency(g)) {
    out.error = WFCRunResult::Error::graph_inconsistent;
    return out;
  }
  if (!propagator_matches_graph(g, prop_state)) {
    out.error = WFCRunResult::Error::propagator_mismatch;
    return out;
  }
  for (size_t attempt = 0; attempt <= opts.max_restarts; ++attempt) {
    std::vector<double> pf = pattern_freq;
    GraphPropagator::PropagatorState ps = prop_state;
    std::uint32_t s = seed + static_cast<std::uint32_t>(attempt);
    GraphWFC wfc(g, std::move(pf), std::move(ps), static_cast<unsigned>(s),
                 callbacks, opts.initial_constraints);
    auto raw = wfc.run(opts.max_iterations);
    if (raw && static_cast<int>(raw->size()) == g.num_vertices) {
      out.result = WFCResult(std::move(*raw));
      return out;
    }
    if (attempt < opts.max_restarts) callbacks = {};
  }
  out.error = WFCRunResult::Error::algorithm_failed;
  return out;
}
} // namespace detail

/** Run WFC on any graph. */
inline WFCRunResult run_wfc(
    const Graph &g, const std::vector<double> &pattern_freq,
    const GraphPropagator::PropagatorState &prop_state, std::uint32_t seed,
    GraphWFCCallbacks callbacks = {}, WFCRunOptions opts = {}) noexcept {
  return detail::run_wfc_impl(g, pattern_freq, prop_state, seed,
                              std::move(callbacks), std::move(opts));
}

/** Move overloads: avoid copying when caller passes rvalues. */
inline WFCRunResult run_wfc(
    const Graph &g, std::vector<double> &&pattern_freq,
    GraphPropagator::PropagatorState &&prop_state, std::uint32_t seed,
    GraphWFCCallbacks callbacks = {}, WFCRunOptions opts = {}) noexcept {
  std::vector<double> pf = (opts.max_restarts > 0)
                              ? std::vector<double>(pattern_freq)
                              : std::vector<double>(std::move(pattern_freq));
  GraphPropagator::PropagatorState ps =
      (opts.max_restarts > 0) ? prop_state
                             : GraphPropagator::PropagatorState(std::move(prop_state));
  return detail::run_wfc_impl(g, pf, ps, seed, std::move(callbacks),
                              std::move(opts));
}
