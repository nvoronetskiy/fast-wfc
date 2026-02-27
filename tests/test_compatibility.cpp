/**
 * Tests for WFC core and rectangular helpers.
 */

#include <catch2/catch_test_macros.hpp>

#include "fastwfc/graph.hpp"
#include "fastwfc/graph_wfc.hpp"
#include "fastwfc/propagator_builder.hpp"
#include "fastwfc/run_wfc.hpp"
#include "fastwfc/types.hpp"
#include "fastwfc/wfc_result.hpp"
#include "fastwfc_helpers/rectangular.hpp"
#include "fastwfc_helpers/quad_propagators.hpp"

#include <functional>
#include <vector>

using namespace fastwfc_helpers;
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

std::vector<double> uniform_frequencies(unsigned n) {
  return std::vector<double>(n, 1.0);
}

// -----------------------------------------------------------------------------
// Core tests (GraphWFC, run_wfc, arbitrary graphs)
// -----------------------------------------------------------------------------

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

TEST_CASE("GraphWFC - arbitrary path graph max_degree=2", "[core]") {
  Graph g = make_path_graph();
  REQUIRE(g.max_degree() == 2);
  PropagatorState prop = make_propagator_nd(2, 2, [](unsigned p, int) {
    return std::vector<unsigned>{static_cast<unsigned>(1 - p)};
  });
  auto out = run_wfc(g, {1.0, 1.0}, prop, 42);
  REQUIRE(out.has_value());
  REQUIRE(out->size() == 3);
  REQUIRE((*out)[1] != (*out)[0]);
  REQUIRE((*out)[1] != (*out)[2]);
}

TEST_CASE("GraphBuilder - path graph", "[core]") {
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

TEST_CASE("validate_graph_consistency - rectangular lattice", "[core]") {
  Graph g = make_rectangular_lattice(3, 4, true);
  REQUIRE(validate_graph_consistency(g));
}

TEST_CASE("run_wfc - empty graph returns success", "[core]") {
  Graph g;
  g.num_vertices = 0;
  g.vertex_offset = {0};
  PropagatorState prop = make_propagator_nd(2, 2, [](unsigned p, int) {
    return std::vector<unsigned>{static_cast<unsigned>(1 - p)};
  });
  auto out = run_wfc(g, {1.0, 1.0}, prop, 42u);
  REQUIRE(out.has_value());
  REQUIRE(out->empty());
}

TEST_CASE("run_wfc - propagator_mismatch returns error", "[core]") {
  Graph g = make_path_graph();
  PropagatorState prop = make_propagator_nd(2, 1, [](unsigned p, int) {
    return std::vector<unsigned>{static_cast<unsigned>(1 - p)};
  });
  auto out = run_wfc(g, {1.0, 1.0}, prop, 42u);
  REQUIRE_FALSE(out.has_value());
  REQUIRE(out.get_error() == WFCRunResult::Error::propagator_mismatch);
}

TEST_CASE("run_wfc - invalid graph returns error", "[core]") {
  Graph g;
  g.num_vertices = -1;
  PropagatorState prop = make_propagator_nd(2, 2, [](unsigned p, int) {
    return std::vector<unsigned>{static_cast<unsigned>(1 - p)};
  });
  auto out = run_wfc(g, {1.0, 1.0}, prop, 42u);
  REQUIRE_FALSE(out.has_value());
  REQUIRE(out.get_error() == WFCRunResult::Error::invalid_graph);
}

TEST_CASE("GraphBuilder - invalid edge throws", "[core]") {
  GraphBuilder b;
  b.add_vertex();
  b.add_vertex();
  b.add_edge(VertexId(0), VertexId(5), EdgeIndex(0), EdgeIndex(0));
  REQUIRE_THROWS_AS(b.build(), std::invalid_argument);
}

TEST_CASE("PropagatorBuilder::try_add_rule returns bool", "[core]") {
  PropagatorBuilder pb(2, 4);
  REQUIRE(pb.try_add_rule(PatternId(0), EdgeIndex(0), PatternId(1)));
  REQUIRE_FALSE(pb.try_add_rule(PatternId(0), EdgeIndex(0), PatternId(1)));
  REQUIRE_FALSE(pb.try_add_rule(PatternId(10), EdgeIndex(0), PatternId(1)));
}

// -----------------------------------------------------------------------------
// Rectangular helper tests
// -----------------------------------------------------------------------------

TEST_CASE("Graph - rectangular lattice structure", "[rect]") {
  Graph g = make_rectangular_lattice(3, 4, true);
  REQUIRE(g.num_vertices == 12);
  REQUIRE(g.vertex_offset.size() == 13u);
  REQUIRE(g.degree(0) == 4);
  REQUIRE(g.max_degree() == 4);

  Graph g2 = make_rectangular_lattice(2, 2, false);
  REQUIRE(g2.num_vertices == 4);
  REQUIRE(g2.degree(0) == 2);
  REQUIRE(g2.max_degree() == 2);
}

TEST_CASE("WFC - chess 2x2 periodic", "[rect]") {
  auto prop = make_chess_propagator();
  RectangularConfig cfg;
  cfg.propagator_state(prop).frequencies(uniform_frequencies(2))
     .height(2).width(2).periodic(true).seed(42);
  auto result = run_wfc_rectangular(cfg);

  REQUIRE(result.has_value());
  REQUIRE(result->height() == 2);
  REQUIRE(result->width() == 2);
  Graph g = make_rectangular_lattice(2, 2, true);
  REQUIRE(result->satisfies(g, prop));
}

TEST_CASE("WFC - chess 4x4 periodic", "[rect]") {
  auto prop = make_chess_propagator();
  auto cfg = RectangularConfig{}.propagator_state(prop).frequencies(uniform_frequencies(2))
      .height(4).width(4).periodic(true).seed(123);
  auto result = run_wfc_rectangular(cfg);

  REQUIRE(result.has_value());
  Graph g = make_rectangular_lattice(4, 4, true);
  REQUIRE(result->satisfies(g, prop));
}

TEST_CASE("WFC - empty propagator fails validation", "[rect]") {
  auto prop = make_empty_propagator();
  auto cfg = RectangularConfig{}.propagator_state(prop).frequencies(uniform_frequencies(2))
      .height(2).width(2).periodic(true).seed(0);
  auto result = run_wfc_rectangular(cfg);

  REQUIRE(result.has_value());
  Graph g = make_rectangular_lattice(2, 2, true);
  REQUIRE_FALSE(result->satisfies(g, prop));
}

TEST_CASE("WFC - chain propagator", "[rect]") {
  auto prop = make_chain_propagator();
  auto cfg = RectangularConfig{}.propagator_state(prop).frequencies(uniform_frequencies(3))
      .height(2).width(2).periodic(true).seed(7);
  auto result = run_wfc_rectangular(cfg);

  REQUIRE(result.has_value());
  Graph g = make_rectangular_lattice(2, 2, true);
  REQUIRE(result->satisfies(g, prop));
}

TEST_CASE("WFC - single pattern all zeros", "[rect]") {
  auto prop = make_single_pattern_propagator();
  auto cfg = RectangularConfig{}.propagator_state(prop).frequencies(uniform_frequencies(1))
      .height(3).width(4).periodic(true).seed(99);
  auto result = run_wfc_rectangular(cfg);

  REQUIRE(result.has_value());
  REQUIRE(result->height() == 3);
  REQUIRE(result->width() == 4);
  for (unsigned v : result->pattern_ids()) REQUIRE(v == 0);
  Graph g = make_rectangular_lattice(3, 4, true);
  REQUIRE(result->satisfies(g, prop));
}

TEST_CASE("WFC - fully connected propagator", "[rect]") {
  auto prop = make_fully_connected_propagator(4);
  auto cfg = RectangularConfig{}.propagator_state(prop).frequencies(uniform_frequencies(4))
      .height(5).width(5).periodic(true).seed(13);
  auto result = run_wfc_rectangular(cfg);

  REQUIRE(result.has_value());
  Graph g = make_rectangular_lattice(5, 5, true);
  REQUIRE(result->satisfies(g, prop));
}

TEST_CASE("WFC - deterministic with same seed", "[rect]") {
  auto cfg = RectangularConfig{}.propagator_state(make_chess_propagator())
      .frequencies(uniform_frequencies(2)).height(2).width(2).periodic(true).seed(111);

  auto r1 = run_wfc_rectangular(cfg);
  auto r2 = run_wfc_rectangular(cfg);

  REQUIRE(r1.has_value());
  REQUIRE(r2.has_value());
  REQUIRE(r1->pattern_ids() == r2->pattern_ids());
}

TEST_CASE("WFC - different seeds valid output", "[rect]") {
  auto prop = make_chess_propagator();
  auto freq = uniform_frequencies(2);

  auto r1 = run_wfc_rectangular(RectangularConfig{}.propagator_state(prop).frequencies(freq)
      .height(4).width(4).periodic(true).seed(1));
  auto r2 = run_wfc_rectangular(RectangularConfig{}.propagator_state(prop).frequencies(freq)
      .height(4).width(4).periodic(true).seed(2));

  REQUIRE(r1.has_value());
  REQUIRE(r2.has_value());
  Graph g = make_rectangular_lattice(4, 4, true);
  REQUIRE(r1->satisfies(g, prop));
  REQUIRE(r2->satisfies(g, prop));
}

TEST_CASE("WFC - non-periodic 2x2", "[rect]") {
  auto prop = make_chess_propagator();
  auto cfg = RectangularConfig{}.propagator_state(prop).frequencies(uniform_frequencies(2))
      .height(2).width(2).periodic(false).seed(55);
  auto result = run_wfc_rectangular(cfg);

  REQUIRE(result.has_value());
  Graph g = make_rectangular_lattice(2, 2, false);
  REQUIRE(result->satisfies(g, prop));
}

TEST_CASE("WFC - non-periodic 3x3", "[rect]") {
  auto prop = make_chess_propagator();
  auto cfg = RectangularConfig{}.propagator_state(prop).frequencies(uniform_frequencies(2))
      .height(3).width(3).periodic(false).seed(77);
  auto result = run_wfc_rectangular(cfg);

  REQUIRE(result.has_value());
  Graph g = make_rectangular_lattice(3, 3, false);
  REQUIRE(result->satisfies(g, prop));
}

TEST_CASE("WFC - invalid config returns nullopt", "[rect]") {
  REQUIRE_FALSE(run_wfc_rectangular(
      RectangularConfig{}.propagator_state(PropagatorState{}).frequencies({})
          .height(2).width(2).periodic(true).seed(0)).has_value());

  REQUIRE_FALSE(run_wfc_rectangular(
      RectangularConfig{}.propagator_state(make_chess_propagator()).frequencies({1.0})
          .height(2).width(2).periodic(true).seed(0)).has_value());
}

TEST_CASE("RectangularConfig - fluent API", "[rect]") {
  auto cfg = RectangularConfig{}.propagator_state(make_chess_propagator())
      .frequencies({1.0, 1.0}).height(4).width(4).periodic(true).seed(42);
  REQUIRE(cfg.valid());
  auto result = run_wfc_rectangular(cfg);
  REQUIRE(result.has_value());
  REQUIRE(result->height() == 4);
  REQUIRE(result->width() == 4);
}

TEST_CASE("Property-based: run() output satisfies propagator", "[rect]") {
  auto prop = make_chess_propagator();
  Graph g = make_rectangular_lattice(4, 4, true);
  for (int seed = 0; seed < 5; ++seed) {
    auto cfg = RectangularConfig{}.propagator_state(prop).frequencies({1.0, 1.0})
        .height(4).width(4).periodic(true).seed(seed);
    auto result = run_wfc_rectangular(cfg);
    REQUIRE(result.has_value());
    REQUIRE(result->satisfies(g, prop));
  }
}

TEST_CASE("WFCResult.satisfies() - rectangular", "[rect]") {
  auto prop = make_chess_propagator();
  auto result = run_wfc_rectangular(
      RectangularConfig{}.propagator_state(prop).frequencies({1.0, 1.0})
          .height(4).width(4).periodic(true).seed(42));
  REQUIRE(result.has_value());
  Graph g = make_rectangular_lattice(4, 4, true);
  REQUIRE(result->satisfies(g, prop));
}

TEST_CASE("Step mode - observe and propagate manually", "[rect]") {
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
  auto out = run_wfc(g, {1.0, 1.0}, prop, 42);
  REQUIRE(out.has_value());
}

TEST_CASE("Initial constraints - precollapse single pattern", "[rect]") {
  auto prop = make_single_pattern_propagator();
  Graph g = make_rectangular_lattice(2, 2, true);
  WFCRunOptions opts;
  opts.initial_constraints = {InitialConstraint(VertexId(0), PatternId(0))};
  auto out = run_wfc(g, {1.0}, prop, 42u, {}, opts);
  REQUIRE(out.has_value());
  REQUIRE((*out)[0] == 0);
}


TEST_CASE("max_restarts - retry on contradiction", "[rect]") {
  auto prop = make_chess_propagator();
  Graph g = make_rectangular_lattice(2, 2, true);
  WFCRunOptions opts;
  opts.max_restarts = 3;
  auto out = run_wfc(g, {1.0, 1.0}, prop, 0u, {}, opts);
  REQUIRE(out.has_value());
  REQUIRE(out->satisfies(g, prop));
}

TEST_CASE("max_iterations - limits loop", "[rect]") {
  auto prop = make_fully_connected_propagator(2);
  Graph g = make_rectangular_lattice(4, 4, true);
  WFCRunOptions opts;
  opts.max_iterations = 1;
  auto out = run_wfc(g, {1.0, 1.0}, prop, 42u, {}, opts);
  REQUIRE_FALSE(out.has_value());
}

TEST_CASE("Graph::invalidate_cache", "[core]") {
  Graph g = make_rectangular_lattice(2, 2, true);
  REQUIRE(g.max_degree() == 4);
  g.invalidate_cache();
  REQUIRE(g.max_degree() == 4);
}

// -----------------------------------------------------------------------------
// Backtracking tests (immer + run_wfc_backtrack)
// -----------------------------------------------------------------------------

TEST_CASE("run_wfc with backtracking - chess 2x2", "[backtrack]") {
  auto prop = make_chess_propagator();
  Graph g = make_rectangular_lattice(2, 2, true);
  WFCRunOptions opts;
  opts.max_backtrack_depth = 1000;
  auto out = run_wfc(g, {1.0, 1.0}, prop, 42u, {}, opts);
  REQUIRE(out.has_value());
  REQUIRE(out->satisfies(g, prop));
}

TEST_CASE("run_wfc with backtracking - chess 4x4", "[backtrack]") {
  auto prop = make_chess_propagator();
  Graph g = make_rectangular_lattice(4, 4, true);
  WFCRunOptions opts;
  opts.max_backtrack_depth = 2000;
  auto out = run_wfc(g, {1.0, 1.0}, prop, 123u, {}, opts);
  REQUIRE(out.has_value());
  REQUIRE(out->satisfies(g, prop));
}

TEST_CASE("run_wfc backtracking - deterministic with same seed", "[backtrack]") {
  auto prop = make_chess_propagator();
  Graph g = make_rectangular_lattice(3, 3, true);
  WFCRunOptions opts;
  opts.max_backtrack_depth = 500;

  auto r1 = run_wfc(g, {1.0, 1.0}, prop, 7u, {}, opts);
  auto r2 = run_wfc(g, {1.0, 1.0}, prop, 7u, {}, opts);

  REQUIRE(r1.has_value());
  REQUIRE(r2.has_value());
  REQUIRE(r1->pattern_ids() == r2->pattern_ids());
}

TEST_CASE("run_wfc backtracking - max_backtrack_depth limits search", "[backtrack]") {
  auto prop = make_chess_propagator();
  Graph g = make_rectangular_lattice(2, 2, true);
  WFCRunOptions opts;
  opts.max_backtrack_depth = 1;
  auto out = run_wfc(g, {1.0, 1.0}, prop, 42u, {}, opts);
  REQUIRE(out.has_value());
  REQUIRE(out->satisfies(g, prop));
}

TEST_CASE("run_wfc backtracking - path graph", "[backtrack]") {
  Graph g = make_path_graph();
  PropagatorState prop = make_propagator_nd(2, 2, [](unsigned p, int) {
    return std::vector<unsigned>{static_cast<unsigned>(1 - p)};
  });
  WFCRunOptions opts;
  opts.max_backtrack_depth = 100;
  auto out = run_wfc(g, {1.0, 1.0}, prop, 42u, {}, opts);
  REQUIRE(out.has_value());
  REQUIRE(out->size() == 3);
}

TEST_CASE("RectangularConfig with backtrack - via with_run_options", "[backtrack]") {
  auto prop = make_chess_propagator();
  WFCRunOptions opts;
  opts.max_backtrack_depth = 500;
  auto cfg = RectangularConfig{}.propagator_state(prop).frequencies({1.0, 1.0})
      .height(3).width(3).periodic(true).seed(99).with_run_options(opts);
  auto result = run_wfc_rectangular(cfg);
  REQUIRE(result.has_value());
  Graph g = make_rectangular_lattice(3, 3, true);
  REQUIRE(result->satisfies(g, prop));
}

TEST_CASE("Callbacks - on_collapse and on_progress", "[rect]") {
  int collapse_count = 0;
  double last_progress = 0;
  GraphWFCCallbacks cbs;
  cbs.on_collapse = [&](int, unsigned) { ++collapse_count; };
  cbs.on_progress = [&](double p) { last_progress = p; };
  auto result = run_wfc_rectangular(
      RectangularConfig{}.propagator_state(make_chess_propagator())
          .frequencies({1.0, 1.0}).height(2).width(2).periodic(true).seed(1),
      std::move(cbs));
  REQUIRE(result.has_value());
  REQUIRE(collapse_count >= 1);
  REQUIRE(last_progress == 1.0);
}
