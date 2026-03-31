#pragma once

#include "graph.hpp"
#include "graph_propagator.hpp"
#include "wave.hpp"
#include "types.hpp"

#include <algorithm>
#include <functional>
#include <random>
#include <vector>

// ---------------------------------------------------------------------------
// Strategy types: pluggable decision points for the WFC solver loop.
// All are dimension-agnostic — they operate through Graph/Wave/Propagator.
// An empty (default-constructed) strategy means "use default behavior".
// ---------------------------------------------------------------------------

struct CellStrategy {
  std::function<int(const Wave &, const std::vector<size_t> &pattern_usage,
                    const std::vector<double> &hub_scores,
                    std::minstd_rand &gen)>
      pick;
};

struct PatternStrategy {
  std::function<size_t(const std::vector<std::pair<size_t, double>> &allowed,
                       const std::vector<size_t> &pattern_usage,
                       std::minstd_rand &gen)>
      pick;
};

struct PropagationStrategy {
  std::function<void(GraphPropagator &, Wave &)> propagate;
};

// ---------------------------------------------------------------------------
// Factory functions
// ---------------------------------------------------------------------------

namespace wfc_strategy {

// ---- Cell strategies -------------------------------------------------------

inline CellStrategy min_entropy() {
  return CellStrategy{
      [](const Wave &w, const std::vector<size_t> &, const std::vector<double> &,
         std::minstd_rand &gen) -> int { return w.get_min_entropy(gen); }};
}

inline CellStrategy max_entropy() {
  return CellStrategy{
      [](const Wave &w, const std::vector<size_t> &, const std::vector<double> &,
         std::minstd_rand &gen) -> int { return w.get_max_entropy(gen); }};
}

inline CellStrategy mid_entropy() {
  return CellStrategy{
      [](const Wave &w, const std::vector<size_t> &, const std::vector<double> &,
         std::minstd_rand &gen) -> int { return w.get_mid_entropy(gen); }};
}

inline CellStrategy sequential() {
  return CellStrategy{[](const Wave &w, const std::vector<size_t> &,
                         const std::vector<double> &,
                         std::minstd_rand &) -> int {
    return w.get_first_undecided_in_order();
  }};
}

inline CellStrategy random() {
  return CellStrategy{
      [](const Wave &w, const std::vector<size_t> &, const std::vector<double> &,
         std::minstd_rand &gen) -> int {
        return w.get_random_undecided(gen);
      }};
}

inline CellStrategy frontier(const Graph &g) {
  return CellStrategy{
      [&g](const Wave &w, const std::vector<size_t> &,
           const std::vector<double> &, std::minstd_rand &gen) -> int {
        if (w.has_contradiction()) return WAVE_CONTRADICTION;
        std::vector<unsigned> front;
        front.reserve(static_cast<size_t>(g.num_vertices));
        for (int v = 0; v < g.num_vertices; ++v) {
          if (w.is_decided(VertexId(v))) continue;
          bool has_decided = false;
          for (int e = g.vertex_offset[static_cast<size_t>(v)];
               e < g.vertex_offset[static_cast<size_t>(v) + 1]; ++e) {
            int u = g.edge_target[static_cast<size_t>(e)];
            if (w.is_decided(VertexId(u))) { has_decided = true; break; }
          }
          if (has_decided) front.push_back(static_cast<unsigned>(v));
        }
        if (front.empty()) return w.get_random_undecided(gen);
        std::uniform_int_distribution<size_t> dis(0, front.size() - 1);
        return static_cast<int>(front[dis(gen)]);
      }};
}

inline CellStrategy rarity_aware() {
  return CellStrategy{
      [](const Wave &w, const std::vector<size_t> &usage,
         const std::vector<double> &, std::minstd_rand &gen) -> int {
        if (w.has_contradiction()) return WAVE_CONTRADICTION;
        size_t np = usage.size();
        std::vector<std::pair<double, unsigned>> scores;
        scores.reserve(w.size);
        for (unsigned v = 0; v < w.size; ++v) {
          if (w.is_decided(VertexId(static_cast<int>(v)))) continue;
          double rarity_sum = 0;
          for (size_t k = 0; k < np; ++k) {
            if (w.get(VertexId(static_cast<int>(v)),
                      PatternId(static_cast<unsigned>(k))))
              rarity_sum += 1.0 / (1.0 + static_cast<double>(usage[k]));
          }
          scores.emplace_back(rarity_sum, v);
        }
        if (scores.empty()) return WAVE_ALL_DECIDED;
        double best = 0;
        for (const auto &[s, _] : scores) if (s > best) best = s;
        if (best <= 0) return static_cast<int>(scores[0].second);
        std::vector<unsigned> cands;
        for (const auto &[s, idx] : scores)
          if (s >= best - 1e-9) cands.push_back(idx);
        std::uniform_int_distribution<size_t> dis(0, cands.size() - 1);
        return static_cast<int>(cands[dis(gen)]);
      }};
}

// ---- Pattern strategies ----------------------------------------------------

inline PatternStrategy weighted_random() {
  return PatternStrategy{
      [](const std::vector<std::pair<size_t, double>> &allowed,
         const std::vector<size_t> &, std::minstd_rand &gen) -> size_t {
        if (allowed.empty()) return 0;
        double s = 0;
        for (const auto &[_, w] : allowed) s += w;
        if (s <= 0) return 0;
        std::uniform_real_distribution<> dis(0, s);
        double r = dis(gen);
        for (size_t i = 0; i < allowed.size(); ++i) {
          r -= allowed[i].second;
          if (r <= 0) return i;
        }
        return allowed.size() - 1;
      }};
}

inline PatternStrategy min_usage() {
  return PatternStrategy{
      [](const std::vector<std::pair<size_t, double>> &allowed,
         const std::vector<size_t> &usage, std::minstd_rand &gen) -> size_t {
        if (allowed.empty()) return 0;
        size_t min_u = usage[allowed[0].first];
        for (size_t i = 1; i < allowed.size(); ++i) {
          size_t u = usage[allowed[i].first];
          if (u < min_u) min_u = u;
        }
        std::vector<size_t> indices;
        for (size_t i = 0; i < allowed.size(); ++i)
          if (usage[allowed[i].first] == min_u) indices.push_back(i);
        std::uniform_int_distribution<size_t> dis(0, indices.size() - 1);
        return indices[dis(gen)];
      }};
}

inline PatternStrategy min_usage_low_hub(const std::vector<double> &hub_scores,
                                         double hub_weight = 50.0) {
  return PatternStrategy{
      [hub_scores, hub_weight](
          const std::vector<std::pair<size_t, double>> &allowed,
          const std::vector<size_t> &usage, std::minstd_rand &gen) -> size_t {
        if (allowed.empty()) return 0;
        auto score = [&](size_t idx) -> double {
          size_t p = allowed[idx].first;
          double u = static_cast<double>(usage[p]);
          double h = (p < hub_scores.size()) ? hub_scores[p] : 0.0;
          return u + hub_weight * h;
        };
        double best = score(0);
        for (size_t i = 1; i < allowed.size(); ++i) {
          double s = score(i);
          if (s < best) best = s;
        }
        std::vector<size_t> indices;
        for (size_t i = 0; i < allowed.size(); ++i)
          if (score(i) <= best + 1e-9) indices.push_back(i);
        std::uniform_int_distribution<size_t> dis(0, indices.size() - 1);
        return indices[dis(gen)];
      }};
}

inline PatternStrategy unused_first() {
  return PatternStrategy{
      [](const std::vector<std::pair<size_t, double>> &allowed,
         const std::vector<size_t> &usage, std::minstd_rand &gen) -> size_t {
        if (allowed.empty()) return 0;
        std::vector<size_t> unused_idx;
        for (size_t i = 0; i < allowed.size(); ++i)
          if (usage[allowed[i].first] == 0) unused_idx.push_back(i);
        if (!unused_idx.empty()) {
          std::uniform_int_distribution<size_t> dis(0, unused_idx.size() - 1);
          return unused_idx[dis(gen)];
        }
        // fallback: pick min-usage
        size_t min_u = usage[allowed[0].first];
        for (size_t i = 1; i < allowed.size(); ++i) {
          size_t u = usage[allowed[i].first];
          if (u < min_u) min_u = u;
        }
        std::vector<size_t> indices;
        for (size_t i = 0; i < allowed.size(); ++i)
          if (usage[allowed[i].first] == min_u) indices.push_back(i);
        std::uniform_int_distribution<size_t> dis(0, indices.size() - 1);
        return indices[dis(gen)];
      }};
}

// ---- Propagation strategies ------------------------------------------------

inline PropagationStrategy full() {
  return PropagationStrategy{
      [](GraphPropagator &p, Wave &w) { p.propagate(w); }};
}

inline PropagationStrategy limited(int max_depth) {
  return PropagationStrategy{[max_depth](GraphPropagator &p, Wave &w) {
    p.propagate_limited(w, max_depth);
  }};
}

inline PropagationStrategy none() {
  return PropagationStrategy{
      [](GraphPropagator &p, Wave &) { p.clear_pending(); }};
}

}  // namespace wfc_strategy
