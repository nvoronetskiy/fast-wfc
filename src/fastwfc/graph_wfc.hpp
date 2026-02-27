#ifndef FAST_WFC_GRAPH_WFC_HPP_
#define FAST_WFC_GRAPH_WFC_HPP_

#include <optional>
#include <random>
#include <vector>

#include "array2D.hpp"
#include "graph.hpp"
#include "graph_propagator.hpp"
#include "wave.hpp"

/**
 * WFC algorithm operating on a Graph.
 * For rectangular lattice, output can be reshaped to Array2D.
 */
class GraphWFC {
private:
  std::minstd_rand gen;
  const std::vector<double> patterns_frequencies;
  const Graph graph;
  Wave wave;
  const size_t nb_patterns;
  GraphPropagator propagator;

  std::vector<unsigned> wave_to_output_1d() const noexcept;

public:
  GraphWFC(const Graph &g, std::vector<double> pattern_freq,
           GraphPropagator::PropagatorState prop_state, int seed) noexcept;

  enum ObserveStatus { success, failure, to_continue };
  ObserveStatus observe() noexcept;
  void propagate() noexcept { propagator.propagate(wave); }

  /** Run until done. Returns pattern IDs per vertex, or nullopt on failure. */
  std::optional<std::vector<unsigned>> run() noexcept;

  /** For rectangular lattice: reshape 1D output to Array2D. */
  static std::optional<Array2D<unsigned>>
  run_rectangular(const Graph &g, int height, int width,
                  std::vector<double> pattern_freq,
                  GraphPropagator::PropagatorState prop_state, int seed) noexcept;
};

#endif // FAST_WFC_GRAPH_WFC_HPP_
