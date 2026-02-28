/**
 * WFC Debug: extract → encode edges with colors → dump propagator JSON →
 * run WFC → dump result JSON → render with encoded tiles.
 * Use verify_wfc_result.py to validate the output against propagator.
 *
 * Usage: wfc_debug image.png [--tiled] [--diverse] [--animate] [--orderly] [--no-boundary-tiles] [tiles_x] [tiles_y] [output_size]
 *   Default: overlapping mode, 24x24 grid.
 *   --tiled: use tiled extraction by tile COUNT; tiles_x tiles_y (e.g. 8 8) = grid to cut source into.
 *     Tile size = width/tiles_x x height/tiles_y. Works for any image size.
 *   --no-boundary-tiles: (tiled only) remove tiles with 0 neighbors in any direction.
 */

#include "fastwfc/graph.hpp"
#include "fastwfc/run_wfc.hpp"
#include "fastwfc_helpers/bitmap.hpp"
#include "fastwfc_helpers/bitmap_io.hpp"
#include "fastwfc_helpers/debug_visualization.hpp"
#include "fastwfc_helpers/map_renderer.hpp"
#include "fastwfc_helpers/output_dir.hpp"
#include "fastwfc_helpers/pattern_extractor.hpp"
#include "fastwfc_helpers/rectangular.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace fastwfc_helpers;

static constexpr int kMaxInputDim = 64;

static Bitmap maybe_downscale(Bitmap src) {
  if (src.width <= kMaxInputDim && src.height <= kMaxInputDim) return src;
  int new_w = src.width, new_h = src.height;
  if (src.width >= src.height) {
    new_w = kMaxInputDim;
    new_h = (src.height * kMaxInputDim) / src.width;
    if (new_h < 2) new_h = 2;
  } else {
    new_h = kMaxInputDim;
    new_w = (src.width * kMaxInputDim) / src.height;
    if (new_w < 2) new_w = 2;
  }
  return scale_bitmap(src, new_w, new_h);
}

static int pick_pattern_size(int w, int h) {
  int m = (w < h) ? w : h;
  if (m <= 12) return 2;
  if (m <= 32) return 3;
  if (m <= 64) return 4;
  if (m <= 128) return 5;
  return 6;
}

int main(int argc, char **argv) {
  std::string sample = (argc > 1 && argv[1] && argv[1][0]) ? argv[1] : "samples/Knot.png";
  bool tiled = false;
  int tiles_x = 8, tiles_y = 8;
  int output_size = 512;
  int arg_i = 2;
  bool diverse = false;
  bool animate = false;
  bool orderly = false;
  bool no_boundary_tiles = false;
  while (arg_i < argc && argv[arg_i] && argv[arg_i][0] == '-') {
    if (std::string(argv[arg_i]) == "--tiled") tiled = true;
    else if (std::string(argv[arg_i]) == "--diverse") diverse = true;
    else if (std::string(argv[arg_i]) == "--animate") animate = true;
    else if (std::string(argv[arg_i]) == "--orderly") orderly = true;
    else if (std::string(argv[arg_i]) == "--no-boundary-tiles") no_boundary_tiles = true;
    ++arg_i;
  }
  int num_count = 0;
  int v1 = 0, v2 = 0, v3 = 0;
  for (int i = arg_i; i < argc && argv[i] && argv[i][0] != '-'; ++i) {
    int v = std::atoi(argv[i]);
    if (v > 0) {
      if (num_count == 0) v1 = v;
      else if (num_count == 1) v2 = v;
      else if (num_count == 2) v3 = v;
      ++num_count;
    }
  }
  if (num_count == 1) {
    output_size = v1;
  } else if (num_count == 2) {
    tiles_x = tiles_y = v1;
    output_size = v2;
  } else if (num_count >= 3) {
    tiles_x = v1;
    tiles_y = v2;
    output_size = v3;
  }

  std::string out_dir = make_output_dir();
  std::cout << "WFC Debug: " << sample << " ("
            << (tiled ? "tiled" : "overlapping") << ")\n";
  std::cout << "  Output: " << out_dir << "\n";

  auto src_opt = load_image(sample);
  if (!src_opt || src_opt->empty()) {
    std::cerr << "Failed to load image\n";
    return 1;
  }

  Bitmap work = tiled ? std::move(*src_opt) : maybe_downscale(std::move(*src_opt));
  if (!tiled)
    std::cout << "  Work size: " << work.width << "x" << work.height << "\n";

  TilesetExtract ext;
  int grid_h = 0, grid_w = 0;
  int pattern_size = 0;
  bool overlapping = !tiled;

  if (tiled) {
    if (tiles_x > work.width || tiles_y > work.height) {
      std::cerr << "  Image " << work.width << "x" << work.height
                << " too small for " << tiles_x << "x" << tiles_y << " tiles\n";
      return 1;
    }
    int tile_w = work.width / tiles_x;
    int tile_h = work.height / tiles_y;
    if (tile_w < 1) tile_w = 1;
    if (tile_h < 1) tile_h = 1;
    ext = extract_tileset(work, tile_w, tile_h);
    if (no_boundary_tiles)
      ext = filter_remove_boundary_only_patterns(ext);
    grid_w = tiles_x;
    grid_h = tiles_y;
    pattern_size = (tile_w > tile_h) ? tile_w : tile_h;
  } else {
    pattern_size = pick_pattern_size(work.width, work.height);
    grid_h = grid_w = 24;
    ext = extract_overlapping_patterns(work, pattern_size);
  }

  if (ext.tiles.empty()) {
    std::cerr << "  Extraction failed\n";
    return 1;
  }
  std::cout << "  Patterns: " << ext.tiles.size();
  if (tiled && !ext.tiles.empty())
    std::cout << " (tile " << ext.tiles[0].width << "x" << ext.tiles[0].height << " px)";
  std::cout << "\n";

  auto tiles_encoded =
      encode_edges_on_tiles(ext.tiles, ext.propagator,
                            overlapping ? EdgeEncodingMode::overlapping
                                        : EdgeEncodingMode::tiled,
                            pattern_size);

  std::string prop_json = out_dir + "/propagator.json";
  if (dump_propagator_json(prop_json, ext.propagator))
    std::cout << "  Dumped: " << prop_json << "\n";
  else
    std::cerr << "  Failed to dump propagator\n";

  GraphWFCCallbacks cbs;
  cbs.on_progress = [](double p) {
    int pc = static_cast<int>(p * 100);
    if (pc % 20 == 0 || pc == 100)
      std::cout << "      WFC: " << pc << "%\r" << std::flush;
  };

  std::vector<double> flat(ext.frequencies.size());
  double sum = 0;
  const double floor_w = 0.15;
  for (size_t i = 0; i < ext.frequencies.size(); ++i) {
    double fq = ext.frequencies[i] + 1e-9;
    flat[i] = std::sqrt(fq) + floor_w;
    sum += flat[i];
  }
  for (auto &f : flat) f /= sum;

  Graph g = make_rectangular_lattice(grid_h, grid_w, true);
  WFCRunOptions opts;
  opts.max_restarts = tiled ? 1000 : 200;  // more attempts when using diversity seed
  opts.max_entropy_probability = 0.5;
  opts.diversity_penalty = 0.3;
  opts.hub_penalty_factor = 0.5;
  opts.rarity_boost = 1.0;
  opts.diversity_seed_center = diverse;  // --diverse: seed center with less-connected pattern
  opts.orderly_collapse = orderly;       // --orderly: fill from corner (no jumping)

  const unsigned undecided_sentinel = static_cast<unsigned>(ext.propagator.size());
  const std::uint32_t undecided_color = Bitmap::rgba(200, 50, 50);  // red for undecided

  int animate_frame = 0;  // must outlive opts.on_step lambda
  if (animate) {
    opts.max_restarts = tiled ? 500 : 100;  // more restarts for difficult tilesets
    opts.on_step = [&](const std::vector<unsigned> &state) {
      std::ostringstream path;
      path << out_dir << "/step_" << std::setfill('0') << std::setw(5)
           << animate_frame++ << ".png";
      Bitmap img;
      if (overlapping) {
        img = result_to_overlapping_image_stitched_with_undecided(
            state, grid_h, grid_w, tiles_encoded, pattern_size, undecided_sentinel,
            undecided_color);
        img = scale_bitmap(img, 512, 512);
      } else {
        int rt = output_size / grid_h;
        if (rt < 1) rt = 1;
        std::vector<Bitmap> scaled(tiles_encoded.size());
        for (size_t i = 0; i < tiles_encoded.size(); ++i)
          scaled[i] = scale_bitmap(tiles_encoded[i], rt, rt);
        img = result_to_tileset_image_with_undecided(
            state, grid_h, grid_w, scaled, rt, rt, undecided_sentinel, undecided_color);
      }
      save_png(img, path.str());
    };
  }

  auto out = run_wfc(g, flat, ext.propagator, 12345u, cbs, opts);

  if (!out.has_value()) {
    std::cerr << "  WFC failed (no valid result)\n";
    return 1;
  }

  const std::vector<unsigned> &ids = out->pattern_ids();

  std::string result_json = out_dir + "/result.json";
  if (dump_result_json(result_json, grid_h, grid_w, ids))
    std::cout << "  Dumped: " << result_json << "\n";

  if (overlapping) {
    auto stitched = result_to_overlapping_image_stitched(
        ids, grid_h, grid_w, tiles_encoded, pattern_size);
    auto img = scale_bitmap(stitched, 512, 512);
    std::string path = out_dir + "/wfc_debug.png";
    if (save_png(img, path))
      std::cout << "  Saved: " << path << "\n";
    save_png(stitched, out_dir + "/wfc_debug_raw.png");
  } else {
    int render_tile = output_size / grid_h;
    if (render_tile < 1) render_tile = 1;
    std::vector<Bitmap> scaled(tiles_encoded.size());
    for (size_t i = 0; i < tiles_encoded.size(); ++i)
      scaled[i] = scale_bitmap(tiles_encoded[i], render_tile, render_tile);
    auto img =
        result_to_tileset_image(ids, grid_h, grid_w, scaled, render_tile, render_tile);
    std::string path = out_dir + "/wfc_debug.png";
    if (save_png(img, path))
      std::cout << "  Saved: " << path << "\n";
  }

  auto tiles_grid = tiles_to_grid_image(tiles_encoded);
  save_png(tiles_grid, out_dir + "/wfc_debug_tiles.png");
  std::cout << "  Saved: " << out_dir << "/wfc_debug_tiles.png\n";

  std::cout << "\n  Run: python scripts/verify_wfc_result.py " << prop_json
            << " " << result_json << "\n";
  std::cout << "Done.\n";
  return 0;
}
