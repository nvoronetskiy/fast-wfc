#include "graph_wfc.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <random>
#include <sstream>

void GraphWFC::reset(unsigned seed,
                     const std::vector<InitialConstraint> *initial) noexcept {
  gen.seed(seed);
  wave.reset();
  propagator.reset();
  pattern_usage_.assign(nb_patterns, 0);
  invalidate_progress_cache();
  propagator.init_constraint_propagation(wave);
  if (initial) apply_initial_constraints(*initial);
}

namespace {
std::vector<double> &normalize(std::vector<double> &v) {
  double sum = 0;
  for (double w : v) sum += w;
  if (sum <= 0) return v;
  double inv = 1.0 / sum;
  for (double &w : v) w *= inv;
  return v;
}
} // namespace

double GraphWFC::progress_fraction() const noexcept {
  int total = graph.num_vertices;
  if (total <= 0) return 1.0;
  if (cached_collapsed_ >= 0) return static_cast<double>(cached_collapsed_) / total;
  int collapsed = 0;
  for (int i = 0; i < total; ++i)
    if (wave.is_decided(VertexId(i))) ++collapsed;
  cached_collapsed_ = collapsed;
  return static_cast<double>(collapsed) / total;
}

std::vector<unsigned> GraphWFC::wave_to_output_1d() const noexcept {
  std::vector<unsigned> out(static_cast<size_t>(graph.num_vertices));
  if (nb_patterns == 1) {
    return out;  // all cells have pattern 0
  }
  for (int i = 0; i < graph.num_vertices; ++i) {
    for (size_t k = 0; k < nb_patterns; ++k) {
      if (wave.get(VertexId(i), PatternId(static_cast<unsigned>(k)))) {
        out[static_cast<size_t>(i)] = static_cast<unsigned>(k);
        break;
      }
    }
  }
  return out;
}

std::vector<unsigned> GraphWFC::get_partial_result(std::uint32_t rng_seed) const noexcept {
  std::vector<unsigned> out(static_cast<size_t>(graph.num_vertices));
  if (nb_patterns <= 1) return out;
  std::minstd_rand rng(rng_seed);
  std::vector<unsigned> allowed;
  allowed.reserve(nb_patterns);
  for (int i = 0; i < graph.num_vertices; ++i) {
    allowed.clear();
    for (size_t k = 0; k < nb_patterns; ++k) {
      if (wave.get(VertexId(i), PatternId(static_cast<unsigned>(k))))
        allowed.push_back(static_cast<unsigned>(k));
    }
    unsigned chosen;
    if (allowed.empty()) {
      chosen = static_cast<unsigned>(rng() % nb_patterns);
    } else {
      unsigned best = allowed[0];
      int best_violations = graph.num_vertices + 1;
      for (unsigned p : allowed) {
        int violations = 0;
        for (int e = graph.vertex_offset[i]; e < graph.vertex_offset[i + 1]; ++e) {
          int u = graph.edge_target[e];
          if (u >= i) continue;
          if (!propagator.allows_neighbor(p, graph.edge_direction[e],
                                         out[static_cast<size_t>(u)]))
            ++violations;
        }
        if (violations < best_violations) {
          best_violations = violations;
          best = p;
        }
      }
      chosen = best;
    }
    out[static_cast<size_t>(i)] = chosen;
  }
  return out;
}

std::vector<unsigned> GraphWFC::get_visualization_state(unsigned undecided_sentinel) const noexcept {
  std::vector<unsigned> out(static_cast<size_t>(graph.num_vertices));
  if (nb_patterns <= 1) return out;
  for (int i = 0; i < graph.num_vertices; ++i) {
    if (wave.is_decided(VertexId(i))) {
      for (size_t k = 0; k < nb_patterns; ++k) {
        if (wave.get(VertexId(i), PatternId(static_cast<unsigned>(k)))) {
          out[static_cast<size_t>(i)] = static_cast<unsigned>(k);
          break;
        }
      }
    } else {
      out[static_cast<size_t>(i)] = undecided_sentinel;
    }
  }
  return out;
}

GraphWFC::GraphWFC(const Graph &g, std::vector<double> pattern_freq,
                   GraphPropagator::PropagatorState prop_state, unsigned seed,
                   GraphWFCCallbacks cbs,
                   double diversity_penalty,
                   double hub_penalty, std::vector<double> hub_scores,
                   CellStrategy cell_strategy,
                   PatternStrategy pattern_strategy,
                   PropagationStrategy propagation_strategy) noexcept
    : gen(seed), patterns_frequencies(std::move(pattern_freq)), graph(g),
      wave(static_cast<unsigned>(g.num_vertices), patterns_frequencies),
      nb_patterns(prop_state.size()), propagator(g, std::move(prop_state)),
      callbacks(std::move(cbs)), pattern_usage_(nb_patterns, 0),
      diversity_penalty_(diversity_penalty),
      hub_penalty_(hub_penalty), hub_scores_(std::move(hub_scores)),
      cell_strategy_(std::move(cell_strategy)),
      pattern_strategy_(std::move(pattern_strategy)),
      propagation_strategy_(std::move(propagation_strategy)) {
  normalize(patterns_frequencies);
  propagator.init_constraint_propagation(wave);
}

GraphWFC::GraphWFC(const Graph &g, std::vector<double> pattern_freq,
                   GraphPropagator::PropagatorState prop_state, unsigned seed,
                   GraphWFCCallbacks cbs,
                   const std::vector<InitialConstraint> &initial,
                   double diversity_penalty,
                   double hub_penalty, std::vector<double> hub_scores,
                   CellStrategy cell_strategy,
                   PatternStrategy pattern_strategy,
                   PropagationStrategy propagation_strategy) noexcept
    : GraphWFC(g, std::move(pattern_freq), std::move(prop_state), seed, cbs,
               diversity_penalty,
               hub_penalty, std::move(hub_scores),
               std::move(cell_strategy), std::move(pattern_strategy),
               std::move(propagation_strategy)) {
  apply_initial_constraints(initial);
}

void GraphWFC::apply_initial_constraints(
    const std::vector<InitialConstraint> &initial) noexcept {
  for (const auto &c : initial) {
    if (c.vertex.value < 0 || c.vertex.value >= graph.num_vertices ||
        static_cast<size_t>(c.pattern.value) >= nb_patterns)
      continue;
    ++pattern_usage_[static_cast<size_t>(c.pattern.value)];
    for (size_t k = 0; k < nb_patterns; ++k) {
      if (k != c.pattern.value) {
        propagator.add_to_propagator(c.vertex, PatternId(static_cast<unsigned>(k)));
        wave.set(c.vertex, PatternId(static_cast<unsigned>(k)), false);
      }
    }
  }
  if (!initial.empty()) {
    propagator.propagate(wave);
    invalidate_progress_cache();
  }
}

void GraphWFC::propagate() noexcept {
  if (propagation_strategy_.propagate)
    propagation_strategy_.propagate(propagator, wave);
  else
    propagator.propagate(wave);
}

std::optional<std::vector<unsigned>> GraphWFC::run(size_t max_iterations) noexcept {
  size_t iter = 0;
  while (true) {
    if (max_iterations > 0 && iter >= max_iterations)
      return std::nullopt;
    ObserveStatus result = observe();
    if (result == failure) return std::nullopt;
    if (result == success) {
      if (callbacks.on_progress) callbacks.on_progress(1.0);
      return wave_to_output_1d();
    }
    propagate();
    ++iter;
  }
}

int GraphWFC::pick_cell_to_collapse() noexcept {
  if (wave.has_contradiction()) return WAVE_CONTRADICTION;
  if (cell_strategy_.pick)
    return cell_strategy_.pick(wave, pattern_usage_, hub_scores_, gen);
  return wave.get_min_entropy(gen);
}

GraphWFC::ObserveStatus GraphWFC::observe() noexcept {
  int argmin = pick_cell_to_collapse();
  if (argmin == WAVE_CONTRADICTION) {
    if (callbacks.on_contradiction) callbacks.on_contradiction();
    return failure;
  }
  if (argmin == WAVE_ALL_DECIDED) return success;

  std::vector<std::pair<size_t, double>> allowed;
  allowed.reserve(nb_patterns);
  for (size_t k = 0; k < nb_patterns; ++k) {
    if (wave.get(VertexId(argmin), PatternId(static_cast<unsigned>(k)))) {
      double w = patterns_frequencies[k] / (1.0 + diversity_penalty_ * pattern_usage_[k]);
      if (!hub_scores_.empty() && k < hub_scores_.size() && hub_penalty_ > 0)
        w /= (1.0 + hub_penalty_ * hub_scores_[k]);
      allowed.emplace_back(k, std::max(w, 1e-300));
    }
  }
  if (allowed.empty()) return failure;

  size_t chosen;
  if (pattern_strategy_.pick) {
    size_t idx = pattern_strategy_.pick(allowed, pattern_usage_, gen);
    chosen = allowed[idx].first;
  } else {
    double s = 0;
    for (const auto &[_, w] : allowed) s += w;
    if (s <= 0 || !std::isfinite(s)) {
      chosen = allowed[0].first;
    } else {
      std::uniform_real_distribution<> dis(0, s);
      double r = dis(gen);
      chosen = allowed.back().first;
      for (const auto &[pat, w] : allowed) {
        r -= w;
        if (r <= 0) { chosen = pat; break; }
      }
    }
  }

  VertexId argmin_v(argmin);
  PatternId chosen_p(static_cast<unsigned>(chosen));
  for (const auto &[k, _] : allowed) {
    if (k != chosen) {
      propagator.add_to_propagator(argmin_v, PatternId(static_cast<unsigned>(k)));
      wave.set(argmin_v, PatternId(static_cast<unsigned>(k)), false);
    }
  }
  ++pattern_usage_[chosen];
  invalidate_progress_cache();
  if (callbacks.on_collapse) callbacks.on_collapse(argmin_v, chosen_p);
  if (callbacks.on_progress) callbacks.on_progress(progress_fraction());
  return to_continue;
}

std::optional<std::vector<unsigned>> GraphWFC::run_backtrack(
    size_t max_backtrack_depth) noexcept {
  std::function<std::optional<std::vector<unsigned>>(size_t depth)> solve;
  solve = [this, max_backtrack_depth, &solve](
              size_t depth) -> std::optional<std::vector<unsigned>> {
    if (max_backtrack_depth > 0 && depth > max_backtrack_depth)
      return std::nullopt;

    int argmin = pick_cell_to_collapse();
    if (argmin == WAVE_CONTRADICTION) return std::nullopt;
    if (argmin == WAVE_ALL_DECIDED) return wave_to_output_1d();

    std::vector<unsigned> allowed;
    for (size_t k = 0; k < nb_patterns; ++k) {
      if (wave.get(VertexId(argmin), PatternId(static_cast<unsigned>(k))))
        allowed.push_back(static_cast<unsigned>(k));
    }
    if (allowed.empty()) return std::nullopt;

    std::shuffle(allowed.begin(), allowed.end(), gen);

    VertexId cell_v(argmin);
    for (unsigned p : allowed) {
      BacktrackSnapshot snap = make_backtrack_snapshot(wave, propagator);

      for (size_t k = 0; k < nb_patterns; ++k) {
        if (k != p) {
          propagator.add_to_propagator(cell_v, PatternId(static_cast<unsigned>(k)));
          wave.set(cell_v, PatternId(static_cast<unsigned>(k)), false);
        }
      }
      propagate();
      invalidate_progress_cache();

      if (wave.has_contradiction()) {
        restore_backtrack_snapshot(wave, propagator, snap);
        invalidate_progress_cache();
        continue;
      }

      if (wave.all_decided()) return wave_to_output_1d();

      if (max_backtrack_depth > 0 && depth + 1 > max_backtrack_depth) {
        restore_backtrack_snapshot(wave, propagator, snap);
        invalidate_progress_cache();
        continue;
      }

      auto result = solve(depth + 1);
      if (result) return result;

      restore_backtrack_snapshot(wave, propagator, snap);
      invalidate_progress_cache();
    }
    return std::nullopt;
  };

  return solve(0);
}

std::string GraphWFC::get_wave_stats_json() const noexcept {
  std::vector<int> hist(11, 0);  // 1,2,..,9,10,10+
  int decided = 0;
  for (int v = 0; v < graph.num_vertices; ++v) {
    int n = 0;
    for (size_t k = 0; k < nb_patterns; ++k)
      if (wave.get(VertexId(v), PatternId(static_cast<unsigned>(k)))) ++n;
    if (n == 1) ++decided;
    if (n >= 1 && n <= 10) ++hist[static_cast<size_t>(n - 1)];
    else if (n > 10) ++hist[10];
  }
  std::ostringstream o;
  o << "{\"decided\":" << decided << ",\"total\":" << graph.num_vertices;
  for (int i = 0; i < 10; ++i) o << ",\"n" << (i + 1) << "\":" << hist[i];
  o << ",\"n10plus\":" << hist[10];
  o << "}";
  return o.str();
}
