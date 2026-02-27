#include "graph_wfc.hpp"
#include <limits>

namespace {
std::vector<double> &normalize(std::vector<double> &v) {
  double sum = 0;
  for (double w : v) sum += w;
  double inv = 1.0 / sum;
  for (double &w : v) w *= inv;
  return v;
}
} // namespace

double GraphWFC::progress_fraction() const noexcept {
  int total = graph.num_vertices;
  if (total <= 0) return 1.0;
  int collapsed = 0;
  for (int i = 0; i < total; ++i) {
    int count = 0;
    for (size_t k = 0; k < nb_patterns; ++k) {
      if (wave.get(static_cast<unsigned>(i), static_cast<unsigned>(k))) ++count;
    }
    if (count == 1) ++collapsed;
  }
  return static_cast<double>(collapsed) / total;
}

std::vector<unsigned> GraphWFC::wave_to_output_1d() const noexcept {
  std::vector<unsigned> out(static_cast<size_t>(graph.num_vertices));
  for (int i = 0; i < graph.num_vertices; ++i) {
    for (size_t k = 0; k < nb_patterns; ++k) {
      if (wave.get(static_cast<unsigned>(i), static_cast<unsigned>(k))) {
        out[static_cast<size_t>(i)] = static_cast<unsigned>(k);
        break;
      }
    }
  }
  return out;
}

GraphWFC::GraphWFC(const Graph &g, std::vector<double> pattern_freq,
                   GraphPropagator::PropagatorState prop_state, int seed,
                   GraphWFCCallbacks cbs) noexcept
    : gen(seed), patterns_frequencies(normalize(pattern_freq)), graph(g),
      wave(static_cast<unsigned>(g.num_vertices), 1, patterns_frequencies),
      nb_patterns(prop_state.size()), propagator(g, std::move(prop_state)),
      callbacks(std::move(cbs)) {}

std::optional<std::vector<unsigned>> GraphWFC::run() noexcept {
  while (true) {
    ObserveStatus result = observe();
    if (result == failure) return std::nullopt;
    if (result == success) {
      if (callbacks.on_progress) callbacks.on_progress(1.0);
      return wave_to_output_1d();
    }
    propagator.propagate(wave);
  }
}

GraphWFC::ObserveStatus GraphWFC::observe() noexcept {
  int argmin = wave.get_min_entropy(gen);
  if (argmin == -2) return failure;
  if (argmin == -1) return success;

  double s = 0;
  for (size_t k = 0; k < nb_patterns; ++k) {
    if (wave.get(static_cast<unsigned>(argmin), static_cast<unsigned>(k)))
      s += patterns_frequencies[k];
  }

  std::uniform_real_distribution<> dis(0, s);
  double r = dis(gen);
  size_t chosen = nb_patterns - 1;
  for (size_t k = 0; k < nb_patterns; ++k) {
    if (wave.get(static_cast<unsigned>(argmin), static_cast<unsigned>(k))) {
      r -= patterns_frequencies[k];
      if (r <= 0) {
        chosen = k;
        break;
      }
    }
  }

  for (size_t k = 0; k < nb_patterns; ++k) {
    if (wave.get(static_cast<unsigned>(argmin), static_cast<unsigned>(k)) !=
        (k == chosen)) {
      propagator.add_to_propagator(argmin, static_cast<unsigned>(k));
      wave.set(static_cast<unsigned>(argmin), static_cast<unsigned>(k), false);
    }
  }
  if (callbacks.on_collapse)
    callbacks.on_collapse(argmin, static_cast<unsigned>(chosen));
  if (callbacks.on_progress)
    callbacks.on_progress(progress_fraction());
  return to_continue;
}
