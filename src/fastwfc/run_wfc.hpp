#pragma once

#include "graph.hpp"
#include "graph_propagator.hpp"
#include "graph_wfc.hpp"
#include "wfc_result.hpp"
#include "wfc_strategies.hpp"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <vector>

/**
 * run_wfc: run WFC algorithm on a graph.
 *
 * Determinism: With a fixed seed, the same (graph, pattern_freq, propagator, seed)
 * produces the same result. The RNG (std::minstd_rand) is deterministic.
 * Use run_wfc(..., seed) for reproducible output.
 */

/** Options for run_wfc. */
struct WFCRunOptions {
  size_t max_restarts = 0;
  size_t max_iterations = 0;
  size_t max_backtrack_depth = 0;
  std::vector<InitialConstraint> initial_constraints;
  double diversity_penalty = 0.25;
  double hub_penalty = 0.0;

  bool diversity_seed_center = false;
  int diversity_seed_count = 1;

  std::function<void(const std::vector<unsigned> &)> on_step;

  CellStrategy cell_strategy;
  PatternStrategy pattern_strategy;
  PropagationStrategy propagation_strategy;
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

  /** Human-readable error message for logging. */
  [[nodiscard]] static const char *error_message(Error e) noexcept {
    switch (e) {
      case Error::none: return "none";
      case Error::invalid_graph: return "invalid graph";
      case Error::graph_inconsistent: return "graph inconsistent";
      case Error::propagator_mismatch: return "propagator mismatch";
      case Error::algorithm_failed: return "algorithm failed";
    }
    return "unknown";
  }

  std::optional<WFCResult> result;
  /** Partial pattern IDs when algorithm_failed; use to save incomplete output. */
  std::optional<std::vector<unsigned>> partial_result;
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

  /** Return result or default if error. */
  [[nodiscard]] WFCResult value_or(WFCResult default_val) const& {
    return result.has_value() ? *result : std::move(default_val);
  }
  [[nodiscard]] WFCResult value_or(WFCResult default_val) && {
    return result.has_value() ? std::move(*result) : std::move(default_val);
  }
};

namespace detail {
/** Compute normalized hub scores [0,1] from propagator: more neighbors = higher. */
inline std::vector<double> compute_hub_scores(
    const GraphPropagator::PropagatorState &prop) noexcept {
  if (prop.empty()) return {};
  std::vector<size_t> counts(prop.size(), 0);
  size_t max_count = 0;
  for (size_t p = 0; p < prop.size(); ++p) {
    std::set<unsigned> all;
    for (const auto &dir : prop[p])
      for (unsigned n : dir) all.insert(n);
    counts[p] = all.size();
    if (counts[p] > max_count) max_count = counts[p];
  }
  std::vector<double> out(prop.size(), 0.0);
  if (max_count > 0) {
    for (size_t i = 0; i < prop.size(); ++i)
      out[i] = static_cast<double>(counts[i]) / static_cast<double>(max_count);
  }
  return out;
}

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
  const size_t nb_patterns = prop_state.size();
  std::vector<double> pf = pattern_freq;
  GraphPropagator::PropagatorState ps = prop_state;

  const bool need_hub_scores = opts.diversity_seed_center || opts.hub_penalty > 0;
  std::vector<double> hub_scores =
      need_hub_scores ? compute_hub_scores(ps) : std::vector<double>{};

  auto initial = opts.initial_constraints;
  if (opts.diversity_seed_center && g.num_vertices > 0 &&
      hub_scores.size() == ps.size()) {
    std::vector<size_t> by_rarity(hub_scores.size());
    for (size_t i = 0; i < hub_scores.size(); ++i) by_rarity[i] = i;
    std::sort(by_rarity.begin(), by_rarity.end(),
              [&hub_scores](size_t a, size_t b) {
                return hub_scores[a] < hub_scores[b];
              });
    size_t exclude = hub_scores.size() / 10;
    size_t n_rare = std::max(size_t(1), hub_scores.size() - exclude);
    int n_seed = std::clamp(opts.diversity_seed_count, 1, 9);
    std::minstd_rand rng(seed);
    std::uniform_int_distribution<size_t> dist(0, n_rare - 1);
    for (int i = 0; i < n_seed; ++i) {
      int v = static_cast<int>(
          (i + 1) * static_cast<size_t>(g.num_vertices) / (n_seed + 1));
      if (v >= g.num_vertices) v = g.num_vertices - 1;
      unsigned rare_pat = static_cast<unsigned>(by_rarity[dist(rng)]);
      initial.push_back(InitialConstraint{VertexId(v), PatternId(rare_pat)});
    }
  }

  GraphWFC wfc(g, std::move(pf), std::move(ps), static_cast<unsigned>(seed),
               callbacks, initial, opts.diversity_penalty, opts.hub_penalty,
               need_hub_scores ? hub_scores : std::vector<double>{},
               opts.cell_strategy, opts.pattern_strategy,
               opts.propagation_strategy);

  for (size_t attempt = 0; attempt <= opts.max_restarts; ++attempt) {
    if (attempt > 0) {
      auto reinit = opts.initial_constraints;
      if (opts.diversity_seed_center && g.num_vertices > 0 &&
          !hub_scores.empty()) {
        std::vector<size_t> by_rarity(hub_scores.size());
        for (size_t i = 0; i < hub_scores.size(); ++i) by_rarity[i] = i;
        std::sort(by_rarity.begin(), by_rarity.end(),
                  [&hub_scores](size_t a, size_t b) {
                    return hub_scores[a] < hub_scores[b];
                  });
        size_t exclude = hub_scores.size() / 10;
        size_t n_rare = std::max(size_t(1), hub_scores.size() - exclude);
        int n_seed = std::clamp(opts.diversity_seed_count, 1, 9);
        std::minstd_rand rng(seed + static_cast<unsigned>(attempt));
        std::uniform_int_distribution<size_t> dist(0, n_rare - 1);
        for (int i = 0; i < n_seed; ++i) {
          int v = static_cast<int>(
              (i + 1) * static_cast<size_t>(g.num_vertices) / (n_seed + 1));
          if (v >= g.num_vertices) v = g.num_vertices - 1;
          unsigned rare_pat = static_cast<unsigned>(by_rarity[dist(rng)]);
          reinit.push_back(
              InitialConstraint{VertexId(v), PatternId(rare_pat)});
        }
      }
      wfc.reset(seed + static_cast<unsigned>(attempt), &reinit);
    }

    std::optional<std::vector<unsigned>> raw;
    const unsigned undecided_sentinel = static_cast<unsigned>(nb_patterns);

    if (opts.on_step) {
      opts.on_step(wfc.get_visualization_state(undecided_sentinel));
      for (size_t iter = 0;
           opts.max_iterations == 0 || iter < opts.max_iterations; ++iter) {
        auto status = wfc.observe();
        if (status == GraphWFC::failure) break;
        opts.on_step(wfc.get_visualization_state(undecided_sentinel));
        if (status == GraphWFC::success) {
          raw = wfc.get_visualization_state(undecided_sentinel);
          break;
        }
        wfc.propagate();
      }
      if (!raw || static_cast<int>(raw->size()) != g.num_vertices)
        raw = std::nullopt;
    } else if (opts.max_backtrack_depth > 0) {
      raw = wfc.run_backtrack(opts.max_backtrack_depth);
    } else {
      raw = wfc.run(opts.max_iterations);
    }

    if (raw && static_cast<int>(raw->size()) == g.num_vertices) {
      out.result = WFCResult(std::move(*raw));
      return out;
    }
    out.partial_result =
        wfc.get_partial_result(seed + static_cast<std::uint32_t>(attempt));
    if (attempt < opts.max_restarts) callbacks = {};
  }
  out.error = WFCRunResult::Error::algorithm_failed;
  return out;
}
}  // namespace detail

/** Run WFC on any graph. */
[[nodiscard]] inline WFCRunResult run_wfc(
    const Graph &g, const std::vector<double> &pattern_freq,
    const GraphPropagator::PropagatorState &prop_state, std::uint32_t seed,
    GraphWFCCallbacks callbacks = {}, WFCRunOptions opts = {}) noexcept {
  return detail::run_wfc_impl(g, pattern_freq, prop_state, seed,
                              std::move(callbacks), std::move(opts));
}

/** Move overloads: avoid copying when caller passes rvalues. */
[[nodiscard]] inline WFCRunResult run_wfc(
    const Graph &g, std::vector<double> &&pattern_freq,
    GraphPropagator::PropagatorState &&prop_state, std::uint32_t seed,
    GraphWFCCallbacks callbacks = {}, WFCRunOptions opts = {}) noexcept {
  std::vector<double> pf = (opts.max_restarts > 0)
                               ? std::vector<double>(pattern_freq)
                               : std::vector<double>(std::move(pattern_freq));
  GraphPropagator::PropagatorState ps =
      (opts.max_restarts > 0)
          ? prop_state
          : GraphPropagator::PropagatorState(std::move(prop_state));
  return detail::run_wfc_impl(g, pf, ps, seed, std::move(callbacks),
                              std::move(opts));
}
