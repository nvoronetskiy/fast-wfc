/**
 * Compatibility tests for WFC - testing the core constraint propagation
 * via ConstraintWFC model. Uses programmatic propagators covering all cases.
 */

#include <catch2/catch_test_macros.hpp>

#include "constraint_wfc.hpp"
#include "array2D.hpp"
#include "graph.hpp"

#include <array>
#include <vector>

using PropagatorState = GraphPropagator::PropagatorState;

// -----------------------------------------------------------------------------
// Programmatic propagators
// -----------------------------------------------------------------------------

/** Chess: 2 patterns, each only next to the other. */
PropagatorState make_chess_propagator() {
  PropagatorState p(2);
  for (int dir = 0; dir < 4; dir++) {
    p[0][dir] = {1};
    p[1][dir] = {0};
  }
  return p;
}

/** Empty: no patterns can be adjacent (all empty). Output will fail validation. */
PropagatorState make_empty_propagator() {
  PropagatorState p(2);
  for (int dir = 0; dir < 4; dir++) {
    p[0][dir] = {};
    p[1][dir] = {};
  }
  return p;
}

/** Chain: A-B-C, no A-C. */
PropagatorState make_chain_propagator() {
  PropagatorState p(3);
  p[0][0] = p[0][1] = p[0][2] = p[0][3] = {1};
  p[1][0] = p[1][1] = p[1][2] = p[1][3] = {0, 2};
  p[2][0] = p[2][1] = p[2][2] = p[2][3] = {1};
  return p;
}

/** Single pattern: only pattern 0, can be next to itself. */
PropagatorState make_single_pattern_propagator() {
  PropagatorState p(1);
  for (int dir = 0; dir < 4; dir++) {
    p[0][dir] = {0};
  }
  return p;
}

/** Fully connected: every pattern allows every pattern (including self). */
PropagatorState make_fully_connected_propagator(unsigned n) {
  PropagatorState p(n);
  std::vector<unsigned> all(n);
  for (unsigned i = 0; i < n; i++) all[i] = i;
  for (unsigned i = 0; i < n; i++) {
    for (int dir = 0; dir < 4; dir++) {
      p[i][dir] = all;
    }
  }
  return p;
}

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

/** Check output satisfies all adjacency constraints. */
bool output_satisfies_propagator(const Array2D<unsigned> &output,
                                 const PropagatorState &propagator,
                                 bool periodic) {
  const int h = static_cast<int>(output.height);
  const int w = static_cast<int>(output.width);
  const int dx[] = {0, -1, 1, 0};
  const int dy[] = {-1, 0, 0, 1};

  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      unsigned p1 = output.get(y, x);
      for (int d = 0; d < 4; d++) {
        int y2 = y + dy[d];
        int x2 = x + dx[d];
        if (periodic) {
          y2 = (y2 + h) % h;
          x2 = (x2 + w) % w;
        } else {
          if (y2 < 0 || y2 >= h || x2 < 0 || x2 >= w) continue;
        }
        unsigned p2 = output.get(y2, x2);
        const auto &allowed = propagator[p1][d];
        bool found = false;
        for (unsigned a : allowed) {
          if (a == p2) {
            found = true;
            break;
          }
        }
        if (!found) return false;
      }
    }
  }
  return true;
}

/** Build uniform frequencies for n patterns. */
std::vector<double> uniform_frequencies(unsigned n) {
  return std::vector<double>(n, 1.0);
}

// -----------------------------------------------------------------------------
// Tests
// -----------------------------------------------------------------------------

TEST_CASE("ConstraintWFC - chess 2x2 periodic valid output", "[compatibility]") {
  ConstraintWFCConfig cfg{
      make_chess_propagator(), uniform_frequencies(2), 2, 2, true, 42};
  auto result = run_constraint_wfc(cfg);

  REQUIRE(result.has_value());
  REQUIRE(result->height == 2);
  REQUIRE(result->width == 2);
  REQUIRE(output_satisfies_propagator(*result, cfg.propagator, true));
}

TEST_CASE("ConstraintWFC - chess 4x4 periodic valid output", "[compatibility]") {
  ConstraintWFCConfig cfg{
      make_chess_propagator(), uniform_frequencies(2), 4, 4, true, 123};
  auto result = run_constraint_wfc(cfg);

  REQUIRE(result.has_value());
  REQUIRE(output_satisfies_propagator(*result, cfg.propagator, true));
}

TEST_CASE("ConstraintWFC - empty propagator output fails validation", "[compatibility]") {
  ConstraintWFCConfig cfg{
      make_empty_propagator(), uniform_frequencies(2), 2, 2, true, 0};
  auto result = run_constraint_wfc(cfg);

  REQUIRE(result.has_value());
  REQUIRE_FALSE(output_satisfies_propagator(*result, cfg.propagator, true));
}

TEST_CASE("ConstraintWFC - chain propagator valid output", "[compatibility]") {
  ConstraintWFCConfig cfg{
      make_chain_propagator(), uniform_frequencies(3), 2, 2, true, 7};
  auto result = run_constraint_wfc(cfg);

  REQUIRE(result.has_value());
  REQUIRE(output_satisfies_propagator(*result, cfg.propagator, true));
}

TEST_CASE("ConstraintWFC - single pattern produces all zeros", "[compatibility]") {
  ConstraintWFCConfig cfg{
      make_single_pattern_propagator(), uniform_frequencies(1), 3, 4, true, 99};
  auto result = run_constraint_wfc(cfg);

  REQUIRE(result.has_value());
  REQUIRE(result->height == 3);
  REQUIRE(result->width == 4);
  for (unsigned v : result->data) REQUIRE(v == 0);
  REQUIRE(output_satisfies_propagator(*result, cfg.propagator, true));
}

TEST_CASE("ConstraintWFC - fully connected propagator valid output", "[compatibility]") {
  ConstraintWFCConfig cfg{
      make_fully_connected_propagator(4), uniform_frequencies(4), 5, 5, true, 13};
  auto result = run_constraint_wfc(cfg);

  REQUIRE(result.has_value());
  REQUIRE(output_satisfies_propagator(*result, cfg.propagator, true));
}

TEST_CASE("ConstraintWFC - deterministic with same seed", "[compatibility]") {
  ConstraintWFCConfig cfg{
      make_chess_propagator(), uniform_frequencies(2), 2, 2, true, 111};

  auto r1 = run_constraint_wfc(cfg);
  auto r2 = run_constraint_wfc(cfg);

  REQUIRE(r1.has_value());
  REQUIRE(r2.has_value());
  REQUIRE(r1->data == r2->data);
}

TEST_CASE("ConstraintWFC - different seeds give potentially different output", "[compatibility]") {
  auto prop = make_chess_propagator();
  auto freq = uniform_frequencies(2);

  auto r1 = run_constraint_wfc({prop, freq, 4, 4, true, 1});
  auto r2 = run_constraint_wfc({prop, freq, 4, 4, true, 2});

  REQUIRE(r1.has_value());
  REQUIRE(r2.has_value());
  REQUIRE(output_satisfies_propagator(*r1, prop, true));
  REQUIRE(output_satisfies_propagator(*r2, prop, true));
  // Chess 4x4 has only 2 valid solutions up to symmetry; different seeds may still match
  // So we just check both are valid, not that they differ
}

TEST_CASE("ConstraintWFC - non-periodic boundary handling", "[compatibility]") {
  ConstraintWFCConfig cfg{
      make_chess_propagator(), uniform_frequencies(2), 2, 2, false, 55};
  auto result = run_constraint_wfc(cfg);

  REQUIRE(result.has_value());
  REQUIRE(output_satisfies_propagator(*result, cfg.propagator, false));
}

TEST_CASE("ConstraintWFC - non-periodic 3x3 valid", "[compatibility]") {
  ConstraintWFCConfig cfg{
      make_chess_propagator(), uniform_frequencies(2), 3, 3, false, 77};
  auto result = run_constraint_wfc(cfg);

  REQUIRE(result.has_value());
  REQUIRE(output_satisfies_propagator(*result, cfg.propagator, false));
}

TEST_CASE("ConstraintWFC - invalid config returns nullopt", "[compatibility]") {
  PropagatorState empty_prop;
  ConstraintWFCConfig bad1{empty_prop, {}, 2, 2, true, 0};
  REQUIRE_FALSE(run_constraint_wfc(bad1).has_value());

  ConstraintWFCConfig bad2{make_chess_propagator(), {1.0}, 2, 2, true, 0};
  REQUIRE_FALSE(run_constraint_wfc(bad2).has_value());
}

TEST_CASE("Graph - rectangular lattice structure", "[compatibility]") {
  Graph g = make_rectangular_lattice(3, 4, true);
  REQUIRE(g.num_vertices == 12);
  REQUIRE(g.vertex_offset.size() == 13u);
  REQUIRE(g.edge_target.size() == g.edge_reverse.size());
  REQUIRE(g.edge_target.size() == g.edge_direction.size());
  REQUIRE(g.degree(0) == 4);
  REQUIRE(g.degree(5) == 4);
  REQUIRE(g.max_degree() == 4);

  Graph g2 = make_rectangular_lattice(2, 2, false);
  REQUIRE(g2.num_vertices == 4);
  REQUIRE(g2.degree(0) == 2);
  REQUIRE(g2.max_degree() == 2);
}
