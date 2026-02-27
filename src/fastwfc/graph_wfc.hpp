#ifndef FAST_WFC_GRAPH_WFC_HPP_
#define FAST_WFC_GRAPH_WFC_HPP_

#include <functional>
#include <optional>
#include <random>
#include <vector>

#include "graph.hpp"
#include "graph_propagator.hpp"
#include "wave.hpp"

/** Callbacks for visualization / debugging. */
struct GraphWFCCallbacks {
  /** Called when a vertex is collapsed to a pattern. */
  std::function<void(int vertex, unsigned pattern)> on_collapse;
  /** Called with progress in [0,1] (fraction of collapsed cells). */
  std::function<void(double)> on_progress;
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

  std::vector<unsigned> wave_to_output_1d() const noexcept;
  double progress_fraction() const noexcept;

public:
  GraphWFC(const Graph &g, std::vector<double> pattern_freq,
           GraphPropagator::PropagatorState prop_state, int seed,
           GraphWFCCallbacks cbs = {}) noexcept;

  enum ObserveStatus { success, failure, to_continue };
  ObserveStatus observe() noexcept;
  void propagate() noexcept { propagator.propagate(wave); }

  /** Progress: fraction of vertices that are collapsed (0..1). */
  double progress() const noexcept { return progress_fraction(); }

  /** Run until done. Returns pattern IDs per vertex, or nullopt on failure. */
  std::optional<std::vector<unsigned>> run() noexcept;
};

#endif // FAST_WFC_GRAPH_WFC_HPP_
