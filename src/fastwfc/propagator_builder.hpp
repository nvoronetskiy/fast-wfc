#ifndef FAST_WFC_PROPAGATOR_BUILDER_HPP_
#define FAST_WFC_PROPAGATOR_BUILDER_HPP_

#include "graph_propagator.hpp"
#include "types.hpp"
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
    state_.resize(num_patterns);
    for (unsigned i = 0; i < num_patterns; ++i)
      state_[i].resize(static_cast<size_t>(max_degree));
  }

  /** Add rule: pattern_a can have pattern_b as neighbor in direction edge_index. */
  PropagatorBuilder &add_rule(PatternId pattern_a, EdgeIndex direction, PatternId pattern_b) {
    unsigned pa = pattern_a.value, pb = pattern_b.value;
    int d = direction.value;
    if (pa >= num_patterns_ || pb >= num_patterns_ || d < 0 || d >= max_degree_)
      return *this;
    auto &v = state_[pa][static_cast<size_t>(d)];
    for (unsigned x : v)
      if (x == pb) return *this;
    v.push_back(pb);
    return *this;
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

  /** Build the propagator state. */
  GraphPropagator::PropagatorState build() { return std::move(state_); }
};

#endif // FAST_WFC_PROPAGATOR_BUILDER_HPP_
