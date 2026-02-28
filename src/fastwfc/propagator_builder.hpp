#pragma once

#include "graph_propagator.hpp"
#include "types.hpp"
#include <stdexcept>
#include <unordered_set>
#include <vector>

/**
 * Builder for propagator rules: add_rule(pattern_a, direction, pattern_b)
 * instead of manual vector filling.
 */
class PropagatorBuilder {
  unsigned num_patterns_;
  int max_degree_;
  GraphPropagator::PropagatorState state_;

public:
  explicit PropagatorBuilder(unsigned num_patterns, int max_degree)
      : num_patterns_(num_patterns), max_degree_(max_degree) {
    if (max_degree < 0)
      throw std::invalid_argument("PropagatorBuilder: max_degree must be >= 0");
    state_.resize(num_patterns);
    const size_t nslots =
        static_cast<size_t>(num_patterns) * static_cast<size_t>(max_degree > 0 ? max_degree : 0);
    slots_.resize(nslots);
    for (unsigned i = 0; i < num_patterns; ++i) {
      state_[i].resize(static_cast<size_t>(max_degree));
      for (auto &slot : state_[i]) slot.reserve(num_patterns);
    }
  }

  /** Add rule: pattern_a can have pattern_b as neighbor in direction edge_index.
   * Ignores invalid indices or duplicates. Use try_add_rule to check. */
  PropagatorBuilder &add_rule(PatternId pattern_a, EdgeIndex direction, PatternId pattern_b) {
    (void)try_add_rule(pattern_a, direction, pattern_b);
    return *this;
  }

  /** Same as add_rule but returns true if added, false if invalid or duplicate. */
  [[nodiscard]] bool try_add_rule(PatternId pattern_a, EdgeIndex direction, PatternId pattern_b) {
    unsigned pa = pattern_a.value, pb = pattern_b.value;
    int d = direction.value;
    if (pa >= num_patterns_ || pb >= num_patterns_ || d < 0 || d >= max_degree_)
      return false;
    auto &s = slots_[static_cast<size_t>(pa) * static_cast<size_t>(max_degree_) +
                    static_cast<size_t>(d)];
    if (s.count(pb)) return false;
    s.insert(pb);
    state_[pa][static_cast<size_t>(d)].push_back(pb);
    return true;
  }

  /**
   * Add symmetric rule: A next to B and B next to A.
   * direction and reverse_direction are the two edge directions for the pair.
   */
  PropagatorBuilder &add_symmetric(PatternId a, PatternId b, EdgeIndex direction,
                                   EdgeIndex reverse_direction) {
    add_rule(a, direction, b);
    add_rule(b, reverse_direction, a);
    return *this;
  }

  /** Number of rules for (pattern, direction). */
  [[nodiscard]] size_t rule_count(PatternId pattern_a, EdgeIndex direction) const noexcept {
    unsigned pa = pattern_a.value;
    int d = direction.value;
    if (pa >= num_patterns_ || d < 0 || d >= max_degree_) return 0;
    return state_[pa][static_cast<size_t>(d)].size();
  }

  /** Build the propagator state. */
  GraphPropagator::PropagatorState build() { return std::move(state_); }

private:
  std::vector<std::unordered_set<unsigned>> slots_;
};
