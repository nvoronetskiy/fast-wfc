/**
 * WFC Debug: extract → encode edges with colors → dump propagator JSON →
 * run WFC → dump result JSON → render with encoded tiles.
 * Use verify_wfc_result.py to validate the output against propagator.
 *
 * Usage: wfc_debug image.png [--tiled] [tile_size] [output_size]
 *   Default: overlapping mode, 24x24 grid.
 *   --tiled: use tiled extraction; tile_size (e.g. 64), output_size (e.g. 512).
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
#include <iostream>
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
  int tile_size = 64, output_size = 512;
  int arg_i = 2;
  if (arg_i < argc && std::string(argv[arg_i]) == "--tiled") {
    tiled = true;
    ++arg_i;
  }
  if (arg_i < argc && argv[arg_i]) {
    int v = std::atoi(argv[arg_i++]);
    if (v > 0) tile_size = v;
  }
  if (arg_i < argc && argv[arg_i]) {
    int v = std::atoi(argv[arg_i]);
    if (v > 0) output_size = v;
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
    if (work.width < tile_size || work.height < tile_size) {
      std::cerr << "  Image too small for tile " << tile_size << "x" << tile_size
                << "\n";
      return 1;
    }
    ext = extract_tileset(work, tile_size, tile_size);
    grid_w = output_size / tile_size;
    grid_h = output_size / tile_size;
    if (grid_w < 1) grid_w = 1;
    if (grid_h < 1) grid_h = 1;
    pattern_size = tile_size;
  } else {
    pattern_size = pick_pattern_size(work.width, work.height);
    grid_h = grid_w = 24;
    ext = extract_overlapping_patterns(work, pattern_size);
  }

  if (ext.tiles.empty()) {
    std::cerr << "  Extraction failed\n";
    return 1;
  }
  std::cout << "  Patterns: " << ext.tiles.size() << "\n";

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
  opts.max_restarts = tiled ? 500 : 200;

  auto out = run_wfc(g, flat, ext.propagator, 12345u, cbs, opts);

  if (!out.has_value()) {
    std::cerr << "  WFC failed\n";
    if (out.partial_result && static_cast<int>(out.partial_result->size()) == g.num_vertices) {
      std::cout << "  Saving partial result...\n";
    } else {
      return 1;
    }
  }

  const std::vector<unsigned> *ids = out.has_value()
                                         ? &out->pattern_ids()
                                         : &*out.partial_result;

  std::string result_json = out_dir + "/result.json";
  if (dump_result_json(result_json, grid_h, grid_w, *ids))
    std::cout << "  Dumped: " << result_json << "\n";

  if (overlapping) {
    auto stitched = result_to_overlapping_image_stitched(
        *ids, grid_h, grid_w, tiles_encoded, pattern_size);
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
        result_to_tileset_image(*ids, grid_h, grid_w, scaled, render_tile, render_tile);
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
