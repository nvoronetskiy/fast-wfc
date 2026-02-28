#include "graph_wfc.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

void GraphWFC::reset(unsigned seed,
                     const std::vector<InitialConstraint> *initial) noexcept {
  gen.seed(seed);
  wave.reset();
  propagator.reset();
  pattern_usage_.assign(nb_patterns, 0);
  invalidate_progress_cache();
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
                   GraphWFCCallbacks cbs, double max_entropy_probability,
                   double diversity_penalty, double hub_penalty_factor,
                   double rarity_boost, bool orderly_collapse,
                   std::vector<double> hub_scores) noexcept
    : gen(seed), patterns_frequencies(std::move(pattern_freq)), graph(g),
      wave(static_cast<unsigned>(g.num_vertices), patterns_frequencies),
      nb_patterns(prop_state.size()), propagator(g, std::move(prop_state)),
      callbacks(std::move(cbs)), pattern_usage_(nb_patterns, 0),
      max_entropy_probability_(max_entropy_probability),
      diversity_penalty_(diversity_penalty), hub_penalty_factor_(hub_penalty_factor),
      rarity_boost_(rarity_boost), orderly_collapse_(orderly_collapse),
      hub_scores_(std::move(hub_scores)) {
  normalize(patterns_frequencies);
  if (hub_scores_.size() != nb_patterns) hub_scores_.clear();
}

GraphWFC::GraphWFC(const Graph &g, std::vector<double> pattern_freq,
                   GraphPropagator::PropagatorState prop_state, unsigned seed,
                   GraphWFCCallbacks cbs,
                   const std::vector<InitialConstraint> &initial,
                   double max_entropy_probability, double diversity_penalty,
                   double hub_penalty_factor, double rarity_boost,
                   bool orderly_collapse, std::vector<double> hub_scores) noexcept
    : GraphWFC(g, std::move(pattern_freq), std::move(prop_state), seed, cbs,
               max_entropy_probability, diversity_penalty, hub_penalty_factor,
               rarity_boost, orderly_collapse, std::move(hub_scores)) {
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
    propagator.propagate(wave);
    ++iter;
  }
}

GraphWFC::ObserveStatus GraphWFC::observe() noexcept {
  int argmin;
  if (orderly_collapse_) {
    argmin = wave.get_first_undecided_in_order();
  } else {
    std::uniform_real_distribution<> pick_dis(0, 1);
    bool use_max = (max_entropy_probability_ > 0 && pick_dis(gen) < max_entropy_probability_);
    argmin = use_max ? wave.get_max_entropy(gen) : wave.get_min_entropy(gen);
  }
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
      if (hub_penalty_factor_ > 0 && k < hub_scores_.size())
        w /= (1.0 + hub_penalty_factor_ * hub_scores_[k]);
      if (rarity_boost_ > 0 && k < hub_scores_.size())
        w *= (1.0 + rarity_boost_ * (1.0 - hub_scores_[k]));
      allowed.emplace_back(k, std::max(w, 1e-300));
    }
  }

  size_t chosen;
  if (allowed.empty()) {
    return failure;
  }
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
      if (r <= 0) {
        chosen = pat;
        break;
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
  if (callbacks.on_collapse)
    callbacks.on_collapse(argmin_v, chosen_p);
  if (callbacks.on_progress)
    callbacks.on_progress(progress_fraction());
  return to_continue;
}

std::optional<std::vector<unsigned>> GraphWFC::run_backtrack(
    size_t max_backtrack_depth) noexcept {
  std::function<std::optional<std::vector<unsigned>>(size_t depth)> solve;
  solve = [this, max_backtrack_depth, &solve](
              size_t depth) -> std::optional<std::vector<unsigned>> {
    if (max_backtrack_depth > 0 && depth > max_backtrack_depth)
      return std::nullopt;

    int argmin = wave.get_min_entropy(gen);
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
      propagator.propagate(wave);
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
