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
#include "fastwfc_helpers/bitmap.hpp"
#include "fastwfc_helpers/bitmap_io.hpp"
#include "fastwfc_helpers/hexagonal.hpp"
#include "fastwfc_helpers/map_renderer.hpp"
#include "fastwfc_helpers/pattern_extractor.hpp"
#include "fastwfc_helpers/rectangular.hpp"
#include "fastwfc_helpers/quad_propagators.hpp"

#include <functional>
#include <string>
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

TEST_CASE("WFC - empty propagator fails (no valid solution)", "[rect]") {
  auto prop = make_empty_propagator();
  auto cfg = RectangularConfig{}.propagator_state(prop).frequencies(uniform_frequencies(2))
      .height(2).width(2).periodic(true).seed(0);
  auto result = run_wfc_rectangular(cfg);
  // No patterns can be adjacent → init_constraint_propagation removes all, algorithm fails.
  REQUIRE_FALSE(result.has_value());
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
  Graph g = make_rectangular_lattice(2, 2, true);
  WFCRunOptions opts;
  opts.max_backtrack_depth = 1000;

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

// -----------------------------------------------------------------------------
// Bitmap and image tests (stages 1-2)
// -----------------------------------------------------------------------------

TEST_CASE("Bitmap - generate_checkerboard", "[bitmap]") {
  auto bmp = generate_checkerboard(8, 8);
  REQUIRE(bmp.width == 8);
  REQUIRE(bmp.height == 8);
  REQUIRE(bmp.at(0, 0) != bmp.at(1, 0));
  REQUIRE(bmp.at(0, 0) == bmp.at(1, 1));
}

TEST_CASE("Bitmap - generate_noise", "[bitmap]") {
  auto bmp = generate_noise(16, 16, 42);
  REQUIRE(bmp.width == 16);
  REQUIRE(bmp.height == 16);
  REQUIRE(bmp.size() == 256u);
}

TEST_CASE("Bitmap - generate_simple_tileset", "[bitmap]") {
  auto bmp = generate_simple_tileset(4, 4, 6);
  REQUIRE(bmp.width >= 4);
  REQUIRE(bmp.height >= 4);
}

TEST_CASE("Bitmap - save and load PNG roundtrip", "[bitmap]") {
  auto orig = generate_checkerboard(4, 4);
  std::string path = "test_checkerboard.png";
  REQUIRE(save_png(orig, path));
  auto loaded = load_image(path);
  REQUIRE(loaded.has_value());
  REQUIRE(loaded->width == orig.width);
  REQUIRE(loaded->height == orig.height);
  REQUIRE(loaded->pixels == orig.pixels);
}

// -----------------------------------------------------------------------------
// Pattern extractor (stage 3)
// -----------------------------------------------------------------------------

TEST_CASE("extract_tileset - from checkerboard 2x2 tiles", "[tileset]") {
  auto bmp = generate_checkerboard(8, 8);
  auto ext = extract_tileset(bmp, 2, 2);
  REQUIRE(ext.tiles.size() >= 1u);
  REQUIRE(ext.frequencies.size() == ext.tiles.size());
  REQUIRE(ext.propagator.size() == ext.tiles.size());
  Graph g = make_rectangular_lattice(2, 2, true);
  REQUIRE(static_cast<int>(ext.propagator[0].size()) > g.max_edge_direction());
}

TEST_CASE("extract_tileset - WFC from extracted tiles", "[tileset]") {
  auto bmp = generate_checkerboard(8, 8);
  auto ext = extract_tileset(bmp, 2, 2);
  Graph g = make_rectangular_lattice(2, 2, true);
  auto out = run_wfc(g, ext.frequencies, ext.propagator, 42u);
  REQUIRE(out.has_value());
  REQUIRE(out->size() == static_cast<size_t>(g.num_vertices));
}

TEST_CASE("tiled WFC - source_layout roundtrip (solid 4x4)", "[tileset]") {
  Bitmap src(4, 4);
  for (auto &p : src.pixels) p = Bitmap::rgba(100, 100, 100);
  auto ext = extract_tileset(src, 2, 2);
  REQUIRE(ext.tiles.size() == 1u);
  REQUIRE(ext.source_layout.size() == 4u);

  auto src_img = result_to_tileset_image(
      ext.source_layout, ext.source_grid_h, ext.source_grid_w, ext.tiles, 2, 2);
  REQUIRE(!src_img.empty());
  REQUIRE(src_img.pixels == src.pixels);
  REQUIRE(check_no_seams(ext.source_layout, ext.source_grid_h, ext.source_grid_w,
                         ext.tiles));
}

TEST_CASE("tiled WFC - checkerboard roundtrip (visual unit test)", "[tileset]") {
  auto src = generate_checkerboard(8, 8);
  const int tile_w = 2, tile_h = 2;
  auto ext = extract_tileset(src, tile_w, tile_h);
  REQUIRE(ext.tiles.size() >= 1u);

  auto src_img = result_to_tileset_image(
      ext.source_layout, ext.source_grid_h, ext.source_grid_w, ext.tiles,
      tile_w, tile_h);
  REQUIRE(!src_img.empty());
  // source_layout is full grid, so expected = full source
  Bitmap expected = crop_bitmap(src, 0, 0, ext.source_grid_w * tile_w,
                                ext.source_grid_h * tile_h);
  REQUIRE(src_img.pixels == expected.pixels);

  const int grid_h = ext.source_grid_h, grid_w = ext.source_grid_w;
  Graph g = make_rectangular_lattice(grid_h, grid_w, true);
  auto out = run_wfc(g, ext.frequencies, ext.propagator, 42u);
  REQUIRE(out.has_value());

  auto img = result_to_tileset_image(out->pattern_ids(), grid_h, grid_w,
                                     ext.tiles, tile_w, tile_h);
  REQUIRE(!img.empty());
  REQUIRE(img.pixels == expected.pixels);

  (void)save_png(img, "test_golden_checkerboard.png");
}

TEST_CASE("tiled WFC - source layout satisfies propagator (ref-0.png)", "[tileset]") {
  auto loaded = load_image("samples/ref-0.png");
  if (!loaded || loaded->empty())
    SKIP("samples/ref-0.png not found");

  // Crop (no scale) to avoid boundary artifacts: 96x96 -> interior 4x4 grid
  Bitmap work = crop_bitmap(*loaded, 0, 0, 96, 96);
  if (work.empty()) SKIP("ref-0.png too small");
  const int tile_w = 16, tile_h = 16;
  auto ext = extract_tileset(work, tile_w, tile_h);
  REQUIRE(!ext.tiles.empty());
  REQUIRE(ext.source_layout.size() ==
          static_cast<size_t>(ext.source_grid_h) *
              static_cast<size_t>(ext.source_grid_w));

  auto src_img = result_to_tileset_image(
      ext.source_layout, ext.source_grid_h, ext.source_grid_w, ext.tiles,
      tile_w, tile_h);
  REQUIRE(!src_img.empty());
  // source_layout is full grid, so expected = full work image
  Bitmap expected = crop_bitmap(work, 0, 0, ext.source_grid_w * tile_w,
                                ext.source_grid_h * tile_h);
  REQUIRE(src_img.pixels == expected.pixels);

  Graph g =
      make_rectangular_lattice(ext.source_grid_h, ext.source_grid_w, false);
  WFCResult src_result(ext.source_layout);
  REQUIRE(src_result.satisfies(g, ext.propagator));
}

TEST_CASE("merge_identical_tiles - deduplicates", "[tileset]") {
  PropagatorBuilder pb(3, 4);
  pb.add_rule(PatternId(0), EdgeIndex(0), PatternId(1));
  pb.add_rule(PatternId(1), EdgeIndex(3), PatternId(0));
  pb.add_rule(PatternId(0), EdgeIndex(1), PatternId(2));
  pb.add_rule(PatternId(2), EdgeIndex(2), PatternId(0));
  pb.add_rule(PatternId(1), EdgeIndex(0), PatternId(2));
  pb.add_rule(PatternId(2), EdgeIndex(3), PatternId(1));
  PropagatorState prop = pb.build();
  Bitmap tile_a(2, 2);
  for (auto &p : tile_a.pixels) p = Bitmap::rgba(255, 0, 0);
  Bitmap tile_b(2, 2);
  for (auto &p : tile_b.pixels) p = Bitmap::rgba(0, 255, 0);
  TilesetExtract ext;
  ext.tiles = {tile_a, tile_b, tile_a};
  ext.frequencies = {0.4, 0.2, 0.4};
  ext.propagator = prop;
  ext.source_layout = {0, 1, 2, 1};
  ext.source_grid_h = 2;
  ext.source_grid_w = 2;
  TilesetExtract merged;
  MergeStats stats = merge_identical_tiles_with_stats(ext, merged);
  REQUIRE(stats.patterns_before == 3u);
  REQUIRE(stats.patterns_after == 2u);
  REQUIRE(stats.groups_merged == 1u);
  REQUIRE(merged.tiles.size() == 2u);
  REQUIRE(merged.source_layout.size() == 4u);
}

// -----------------------------------------------------------------------------
// Hexagonal topology (stage 4)
// -----------------------------------------------------------------------------

TEST_CASE("make_hexagonal_lattice - structure", "[hex]") {
  Graph g = make_hexagonal_lattice(3, 4, false);
  REQUIRE(g.num_vertices == 12);
  REQUIRE(validate_graph_consistency(g));
}

TEST_CASE("WFC - hex chess propagator", "[hex]") {
  Graph g = make_hexagonal_lattice(2, 3, false);
  auto prop = make_hex_chess_propagator();
  REQUIRE(propagator_matches_graph(g, prop));
  REQUIRE(prop.size() == 2u);
  REQUIRE(prop[0].size() == 6u);
}

TEST_CASE("WFC - hex fully connected", "[hex]") {
  Graph g = make_hexagonal_lattice(2, 2, true);
  auto prop = make_hex_fully_connected_propagator(3);
  auto out = run_wfc(g, {1.0, 1.0, 1.0}, prop, 7u);
  REQUIRE(out.has_value());
  REQUIRE(out->satisfies(g, prop));
}

// -----------------------------------------------------------------------------
// Map renderer (stage 5)
// -----------------------------------------------------------------------------

TEST_CASE("result_to_tileset_image", "[render]") {
  auto bmp = generate_checkerboard(8, 8);
  auto ext = extract_tileset(bmp, 2, 2);
  // Use same setup as "extract_tileset - WFC from extracted tiles".
  auto out = run_wfc(make_rectangular_lattice(ext.source_grid_h, ext.source_grid_w, false),
                     ext.frequencies, ext.propagator, 1u);
  REQUIRE(out.has_value());
  auto img = result_to_tileset_image(out->pattern_ids(), ext.source_grid_h, ext.source_grid_w,
                                     ext.tiles, 2, 2);
  REQUIRE(!img.empty());
  REQUIRE(img.width == ext.source_grid_w * 2);
  REQUIRE(img.height == ext.source_grid_h * 2);
}

TEST_CASE("result_to_index_image", "[render]") {
  std::vector<unsigned> result = {0, 1, 1, 0};
  std::vector<std::uint32_t> palette = {Bitmap::rgba(255, 0, 0), Bitmap::rgba(0, 255, 0)};
  auto img = result_to_index_image(result, 2, 2, palette);
  REQUIRE(img.width == 2);
  REQUIRE(img.height == 2);
  REQUIRE(img.at(0, 0) == palette[0]);
  REQUIRE(img.at(1, 0) == palette[1]);
}

TEST_CASE("result_to_hex_image", "[render]") {
  Graph g = make_hexagonal_lattice(2, 2, true);
  auto prop = make_hex_fully_connected_propagator(2);
  auto out = run_wfc(g, {1.0, 1.0}, prop, 5u);
  REQUIRE(out.has_value());
  std::vector<std::uint32_t> palette = {Bitmap::rgba(255, 0, 0), Bitmap::rgba(0, 0, 255)};
  auto img = result_to_hex_image(out->pattern_ids(), 2, 2, palette, 4);
  REQUIRE(!img.empty());
}

TEST_CASE("RectangularConfig with backtrack - via with_run_options", "[backtrack]") {
  auto prop = make_chess_propagator();
  WFCRunOptions opts;
  opts.max_backtrack_depth = 1000;
  opts.max_restarts = 2;
  auto cfg = RectangularConfig{}.propagator_state(prop).frequencies({1.0, 1.0})
      .height(2).width(2).periodic(true).seed(99).with_run_options(opts);
  auto result = run_wfc_rectangular(cfg);
  REQUIRE(result.has_value());
  Graph g = make_rectangular_lattice(2, 2, true);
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
