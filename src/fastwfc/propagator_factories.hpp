#ifndef FAST_WFC_PROPAGATOR_FACTORIES_HPP_
#define FAST_WFC_PROPAGATOR_FACTORIES_HPP_

#include "graph_propagator.hpp"
#include "propagator_builder.hpp"
#include "types.hpp"
#include <functional>
#include <vector>

/**
 * Factory helpers for common propagators.
 * Public API; usable outside tests.
 */

/** Chess: 2 patterns, each only next to the other. Quad lattice: 4 edges. */
inline GraphPropagator::PropagatorState make_chess_propagator() {
  return PropagatorBuilder(2, 4)
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(0), EdgeIndex(3))
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(1), EdgeIndex(2))
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(2), EdgeIndex(1))
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(3), EdgeIndex(0))
      .build();
}

/** Chain: A-B-C, no A-C. For quad lattice. */
inline GraphPropagator::PropagatorState make_chain_propagator() {
  PropagatorBuilder b(3, 4);
  for (int d = 0; d < 4; ++d) {
    b.add_rule(PatternId(0), EdgeIndex(d), PatternId(1));
    b.add_rule(PatternId(1), EdgeIndex(d), PatternId(0));
    b.add_rule(PatternId(1), EdgeIndex(d), PatternId(2));
    b.add_rule(PatternId(2), EdgeIndex(d), PatternId(1));
  }
  return std::move(b).build();
}

/** Single pattern: only pattern 0, can be next to itself. */
inline GraphPropagator::PropagatorState make_single_pattern_propagator() {
  return PropagatorBuilder(1, 4)
      .add_rule(PatternId(0), EdgeIndex(0), PatternId(0))
      .add_rule(PatternId(0), EdgeIndex(1), PatternId(0))
      .add_rule(PatternId(0), EdgeIndex(2), PatternId(0))
      .add_rule(PatternId(0), EdgeIndex(3), PatternId(0))
      .build();
}

/** Fully connected: every pattern allows every pattern (including self). */
inline GraphPropagator::PropagatorState make_fully_connected_propagator(unsigned n) {
  PropagatorBuilder b(n, 4);
  for (unsigned i = 0; i < n; ++i) {
    for (int d = 0; d < 4; ++d) {
      for (unsigned j = 0; j < n; ++j)
        b.add_rule(PatternId(i), EdgeIndex(d), PatternId(j));
    }
  }
  return std::move(b).build();
}

/** Empty: no patterns can be adjacent. */
inline GraphPropagator::PropagatorState make_empty_propagator() {
  return PropagatorBuilder(2, 4).build();
}

#endif // FAST_WFC_PROPAGATOR_FACTORIES_HPP_
