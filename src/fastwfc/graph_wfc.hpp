#pragma once

#include <functional>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "graph.hpp"
#include "graph_propagator.hpp"
#include "types.hpp"
#include "wave.hpp"
#include "wave_backtrack.hpp"
#include "wfc_strategies.hpp"

/** Callbacks for visualization / debugging. */
struct GraphWFCCallbacks {
  /** Called when a vertex is collapsed to a pattern. */
  std::function<void(VertexId vertex, PatternId pattern)> on_collapse;
  /** Called with progress in [0,1] (fraction of collapsed cells). */
  std::function<void(double)> on_progress;
  /** Called when a contradiction is detected (before returning failure). */
  std::function<void()> on_contradiction;
};

/** (vertex, pattern) for initial constraints. */
struct InitialConstraint {
  VertexId vertex{0};
  PatternId pattern{0};
  constexpr InitialConstraint() = default;
  constexpr InitialConstraint(VertexId v, PatternId p) noexcept : vertex(v), pattern(p) {}
  constexpr InitialConstraint(int v, unsigned p) noexcept : vertex(v), pattern(p) {}
  constexpr InitialConstraint(std::pair<int, unsigned> p) noexcept
      : vertex(p.first), pattern(p.second) {}
};

/**
 * WFC algorithm operating on a Graph.
 * Step mode: call observe() and propagate() manually for animation/debugging.
 */
class GraphWFC {
private:
  std::minstd_rand gen;
  std::vector<double> patterns_frequencies;
  const Graph graph;
  Wave wave;
  size_t nb_patterns;
  GraphPropagator propagator;
  GraphWFCCallbacks callbacks;
  mutable int cached_collapsed_ = -1;
  std::vector<size_t> pattern_usage_;
  double diversity_penalty_ = 0.15;
  double hub_penalty_ = 0.0;
  std::vector<double> hub_scores_;

  CellStrategy cell_strategy_;
  PatternStrategy pattern_strategy_;
  PropagationStrategy propagation_strategy_;

  int pick_cell_to_collapse() noexcept;

  std::vector<unsigned> wave_to_output_1d() const noexcept;
  double progress_fraction() const noexcept;
  void invalidate_progress_cache() const noexcept { cached_collapsed_ = -1; }
  void apply_initial_constraints(
      const std::vector<InitialConstraint> &initial) noexcept;

public:
  GraphWFC(const Graph &g, std::vector<double> pattern_freq,
           GraphPropagator::PropagatorState prop_state, unsigned seed,
           GraphWFCCallbacks cbs = {},
           double diversity_penalty = 0.15,
           double hub_penalty = 0.0, std::vector<double> hub_scores = {},
           CellStrategy cell_strategy = {},
           PatternStrategy pattern_strategy = {},
           PropagationStrategy propagation_strategy = {}) noexcept;

  GraphWFC(const Graph &g, std::vector<double> pattern_freq,
           GraphPropagator::PropagatorState prop_state, unsigned seed,
           GraphWFCCallbacks cbs,
           const std::vector<InitialConstraint> &initial,
           double diversity_penalty = 0.15,
           double hub_penalty = 0.0, std::vector<double> hub_scores = {},
           CellStrategy cell_strategy = {},
           PatternStrategy pattern_strategy = {},
           PropagationStrategy propagation_strategy = {}) noexcept;

  enum ObserveStatus { success, failure, to_continue };
  ObserveStatus observe() noexcept;

  /** Run propagation through the configured strategy (default = full fixpoint). */
  void propagate() noexcept;

  /** Progress: fraction of vertices that are collapsed (0..1). */
  double progress() const noexcept { return progress_fraction(); }

  /** Run until done. max_iterations=0 means unlimited. */
  std::optional<std::vector<unsigned>> run(size_t max_iterations = 0) noexcept;

  /** Current state as pattern IDs. Use on failure to save partial. Picks randomly among allowed. */
  std::vector<unsigned> get_partial_result(std::uint32_t rng_seed = 12345u) const noexcept;

  /**
   * Current visualization state: decided cells have pattern ID, undecided have
   * undecided_sentinel (e.g. nb_patterns). For rendering: show tile or solid color.
   */
  std::vector<unsigned> get_visualization_state(unsigned undecided_sentinel) const noexcept;

  /** Reset for restart with new seed. Reuses allocated memory. */
  void reset(unsigned seed,
             const std::vector<InitialConstraint> *initial = nullptr) noexcept;

  /**
   * Run with backtracking instead of restarts. Uses immer snapshots.
   * max_backtrack_depth limits recursion; 0 = unlimited.
   */
  std::optional<std::vector<unsigned>> run_backtrack(
      size_t max_backtrack_depth = 1000) noexcept;

  /** Debug: returns JSON with decided count, options histogram (n1, n2, n3..n10plus). */
  std::string get_wave_stats_json() const noexcept;
};
