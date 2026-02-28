#pragma once

#include "fastwfc/graph_propagator.hpp"
#include "fastwfc/propagator_builder.hpp"
#include "fastwfc/types.hpp"
#include <vector>

namespace fastwfc_helpers {

/** Quad lattice: 4 edges. Up(0), Left(1), Right(2), Down(3). */

/** Chess: 2 patterns, each only next to the other. */
inline GraphPropagator::PropagatorState make_chess_propagator() {
  return PropagatorBuilder(2, 4)
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(0), EdgeIndex(3))
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(1), EdgeIndex(2))
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(2), EdgeIndex(1))
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(3), EdgeIndex(0))
      .build();
}

/** Chain: A-B-C, no A-C. */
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

/** Landscape: grass(0), water(1), sand(2). Grass<->grass/sand, water<->water/sand, sand<->all. */
inline GraphPropagator::PropagatorState make_landscape_propagator() {
  PropagatorBuilder b(3, 4);
  for (int d = 0; d < 4; ++d) {
    b.add_rule(PatternId(0), EdgeIndex(d), PatternId(0));
    b.add_rule(PatternId(0), EdgeIndex(d), PatternId(2));
    b.add_rule(PatternId(2), EdgeIndex(d), PatternId(0));
    b.add_rule(PatternId(1), EdgeIndex(d), PatternId(1));
    b.add_rule(PatternId(1), EdgeIndex(d), PatternId(2));
    b.add_rule(PatternId(2), EdgeIndex(d), PatternId(1));
    b.add_rule(PatternId(2), EdgeIndex(d), PatternId(2));
  }
  return b.build();
}

} // namespace fastwfc_helpers
