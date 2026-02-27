#ifndef FAST_WFC_CONSTRAINT_WFC_HPP_
#define FAST_WFC_CONSTRAINT_WFC_HPP_

#include <optional>
#include <vector>

#include "graph.hpp"
#include "graph_propagator.hpp"
#include "wfc_adapters.hpp"
#include "wfc_config.hpp"
#include "wfc_result.hpp"

/**
 * Configuration for the constraint-based WFC model.
 * Uses graph as base; rectangular lattice is built from height/width/periodic.
 */
struct ConstraintWFCConfig {
  GraphPropagator::PropagatorState propagator;
  std::vector<double> pattern_frequencies;
  unsigned height;
  unsigned width;
  bool periodic = true;
  int seed = 0;

  bool valid() const noexcept {
    if (propagator.empty() || pattern_frequencies.empty()) return false;
    if (propagator.size() != pattern_frequencies.size()) return false;
    if (height == 0 || width == 0) return false;
    for (double w : pattern_frequencies) {
      if (w <= 0) return false;
    }
    return true;
  }
};

/**
 * Constraint-based WFC: runs the core algorithm on rectangular lattice.
 * Returns WFCResult (move semantics, supports result.satisfies(graph, propagator)), or nullopt on failure.
 */
inline std::optional<WFCResult>
run_constraint_wfc(const ConstraintWFCConfig &config,
                   GraphWFCCallbacks callbacks = {}) noexcept {
  if (!config.valid()) return std::nullopt;
  Graph g = make_rectangular_lattice(static_cast<int>(config.height),
                                    static_cast<int>(config.width),
                                    config.periodic);
  int md = g.max_degree();
  for (const auto &p : config.propagator)
    if (static_cast<int>(p.size()) < md) return std::nullopt;
  return run_wfc_rectangular(
      g, static_cast<int>(config.height), static_cast<int>(config.width),
      config.pattern_frequencies, config.propagator, config.seed,
      std::move(callbacks));
}

/**
 * Run with config builder. Example:
 *   run_constraint_wfc(WFCConfigBuilder{}
 *     .propagator_state(make_chess_propagator())
 *     .frequencies({1.0, 1.0})
 *     .height(32).width(32).periodic(true).seed(42));
 */
inline std::optional<WFCResult>
run_constraint_wfc(const WFCConfigBuilder &cfg,
                   GraphWFCCallbacks callbacks = {}) noexcept {
  if (!cfg.valid()) return std::nullopt;
  Graph g = make_rectangular_lattice(cfg.height_, cfg.width_, cfg.periodic_);
  int md = g.max_degree();
  for (const auto &p : cfg.propagator)
    if (static_cast<int>(p.size()) < md) return std::nullopt;
  return run_wfc_rectangular(g, cfg.height_, cfg.width_, cfg.pattern_frequencies,
                             cfg.propagator, cfg.seed_, std::move(callbacks));
}

#endif // FAST_WFC_CONSTRAINT_WFC_HPP_
