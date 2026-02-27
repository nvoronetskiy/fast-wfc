/**
 * Compatibility tests for WFC - testing the core constraint propagation
 * via ConstraintWFC model. Uses propagator_factories for common propagators.
 */

#include <catch2/catch_test_macros.hpp>

#include "constraint_wfc.hpp"
#include "graph.hpp"
#include "graph_wfc.hpp"
#include "propagator_factories.hpp"
#include "types.hpp"
#include "wfc_config.hpp"
#include "wfc_result.hpp"

#include <array>
#include <functional>
#include <vector>

using PropagatorState = GraphPropagator::PropagatorState;

/** Build propagator with max_degree edge slots (for path graph etc). */
PropagatorState make_propagator_nd(unsigned num_patterns, int max_degree,
                                   std::function<std::vector<unsigned>(unsigned pattern, int edge)> rule) {
  PropagatorState p(num_patterns);
  for (unsigned i = 0; i < num_patterns; i++) {
    p[i].resize(static_cast<size_t>(max_degree));
    for (int e = 0; e < max_degree; e++)
      p[i][static_cast<size_t>(e)] = rule(i, e);
  }
  return p;
}

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

/** Check rectangular output satisfies all adjacency constraints. */
bool output_satisfies_propagator(const WFCResult &output,
                                 const PropagatorState &propagator,
                                 bool periodic) {
  if (!output.is_rectangular()) return false;
  const int h = output.height();
  const int w = output.width();
  const int dx[] = {0, -1, 1, 0};
  const int dy[] = {-1, 0, 0, 1};

  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      unsigned p1 = output.at(y, x);
      for (int d = 0; d < 4; d++) {
        int y2 = y + dy[d];
        int x2 = x + dx[d];
        if (periodic) {
          y2 = (y2 + h) % h;
          x2 = (x2 + w) % w;
        } else {
          if (y2 < 0 || y2 >= h || x2 < 0 || x2 >= w) continue;
        }
        unsigned p2 = output.at(y2, x2);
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
  REQUIRE(result->height() == 2);
  REQUIRE(result->width() == 2);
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
  REQUIRE(result->height() == 3);
  REQUIRE(result->width() == 4);
  for (unsigned v : result->pattern_ids()) REQUIRE(v == 0);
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
  REQUIRE(r1->pattern_ids() == r2->pattern_ids());
}

TEST_CASE("ConstraintWFC - different seeds give potentially different output", "[compatibility]") {
  auto prop = make_chess_propagator();
  auto freq = uniform_frequencies(2);

  auto r1 = run_constraint_wfc(ConstraintWFCConfig{prop, freq, 4, 4, true, 1});
  auto r2 = run_constraint_wfc(ConstraintWFCConfig{prop, freq, 4, 4, true, 2});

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
  REQUIRE(g.edge_target.size() == g.edge_neighbor_direction.size());
  REQUIRE(g.degree(0) == 4);
  REQUIRE(g.degree(5) == 4);
  REQUIRE(g.max_degree() == 4);

  Graph g2 = make_rectangular_lattice(2, 2, false);
  REQUIRE(g2.num_vertices == 4);
  REQUIRE(g2.degree(0) == 2);
  REQUIRE(g2.max_degree() == 2);
}

/** Path graph: 0--1--2. Vertex 0:1 edge, 1:2 edges, 2:1 edge. max_degree=2. */
Graph make_path_graph() {
  Graph g;
  g.num_vertices = 3;
  g.vertex_offset = {0, 1, 3, 4};
  g.edge_target = {1, 0, 2, 1};
  g.edge_reverse = {1, 0, 3, 2};
  g.edge_direction = {0, 0, 1, 0};
  g.edge_neighbor_direction = {0, 0, 0, 1};
  return g;
}

TEST_CASE("GraphWFC - arbitrary path graph max_degree=2", "[compatibility]") {
  Graph g = make_path_graph();
  REQUIRE(g.max_degree() == 2);
  PropagatorState prop = make_propagator_nd(2, 2, [](unsigned p, int) {
    return std::vector<unsigned>{static_cast<unsigned>(1 - p)};
  });
  auto out = GraphWFC(g, {1.0, 1.0}, prop, 42).run();
  REQUIRE(out.has_value());
  REQUIRE(out->size() == 3);
  REQUIRE((*out)[1] != (*out)[0]);
  REQUIRE((*out)[1] != (*out)[2]);
}

// -----------------------------------------------------------------------------
// New API tests
// -----------------------------------------------------------------------------

TEST_CASE("WFCConfigBuilder - fluent API", "[compatibility]") {
  auto cfg = WFCConfigBuilder{}
      .propagator_state(make_chess_propagator())
      .frequencies({1.0, 1.0})
      .height(4).width(4).periodic(true).seed(42);
  REQUIRE(cfg.valid());
  auto result = run_constraint_wfc(cfg);
  REQUIRE(result.has_value());
  REQUIRE(result->height() == 4);
  REQUIRE(result->width() == 4);
}

TEST_CASE("Property-based: run() output satisfies propagator", "[compatibility]") {
  for (int seed = 0; seed < 5; ++seed) {
    ConstraintWFCConfig cfg{make_chess_propagator(), {1.0, 1.0}, 4, 4, true, seed};
    auto result = run_constraint_wfc(cfg);
    REQUIRE(result.has_value());
    REQUIRE(output_satisfies_propagator(*result, cfg.propagator, true));
  }
}

TEST_CASE("WFCResult.satisfies() - rectangular", "[compatibility]") {
  auto prop = make_chess_propagator();
  auto result = run_constraint_wfc(
      WFCConfigBuilder{}
          .propagator_state(prop)
          .frequencies({1.0, 1.0})
          .height(4).width(4).periodic(true).seed(42));
  REQUIRE(result.has_value());
  Graph g = make_rectangular_lattice(4, 4, true);
  REQUIRE(result->satisfies(g, prop));
}

TEST_CASE("GraphBuilder - path graph", "[compatibility]") {
  GraphBuilder b;
  auto v0 = b.add_vertex();
  auto v1 = b.add_vertex();
  auto v2 = b.add_vertex();
  b.add_edge(v0, v1, EdgeIndex(0), EdgeIndex(0));
  b.add_edge(v1, v2, EdgeIndex(1), EdgeIndex(0));
  Graph g = b.build();
  REQUIRE(g.num_vertices == 3);
  REQUIRE(g.max_degree() == 2);
  REQUIRE(validate_graph_consistency(g));
}

TEST_CASE("validate_graph_consistency - rectangular lattice", "[compatibility]") {
  Graph g = make_rectangular_lattice(3, 4, true);
  REQUIRE(validate_graph_consistency(g));
}

TEST_CASE("Step mode - observe and propagate manually", "[compatibility]") {
  Graph g = make_rectangular_lattice(2, 2, true);
  auto prop = make_chess_propagator();
  GraphWFC wfc(g, {1.0, 1.0}, prop, 42);
  int steps = 0;
  while (steps < 100) {
    auto status = wfc.observe();
    if (status == GraphWFC::failure) break;
    if (status == GraphWFC::success) break;
    wfc.propagate();
    ++steps;
  }
  auto out = GraphWFC(g, {1.0, 1.0}, prop, 42).run();
  REQUIRE(out.has_value());
}

TEST_CASE("Callbacks - on_collapse and on_progress", "[compatibility]") {
  int collapse_count = 0;
  double last_progress = 0;
  GraphWFCCallbacks cbs;
  cbs.on_collapse = [&](int, unsigned) { ++collapse_count; };
  cbs.on_progress = [&](double p) { last_progress = p; };
  auto result = run_constraint_wfc(
      WFCConfigBuilder{}
          .propagator_state(make_chess_propagator())
          .frequencies({1.0, 1.0})
          .height(2).width(2).periodic(true).seed(1),
      std::move(cbs));
  REQUIRE(result.has_value());
  REQUIRE(collapse_count >= 1);
  REQUIRE(last_progress == 1.0);
}
