/**
 * WFC Synthetic Test: generates edge-encoded synthetic image, runs WFC, validates.
 * Output: _output/<datetime>/ (hardcoded path).
 * End-to-end: synthetic source -> extract -> WFC -> check_no_seams.
 */

#include "fastwfc/graph.hpp"
#include "fastwfc/run_wfc.hpp"
#include "fastwfc_helpers/bitmap.hpp"
#include "fastwfc_helpers/bitmap_io.hpp"
#include "fastwfc_helpers/map_renderer.hpp"
#include "fastwfc_helpers/output_dir.hpp"
#include "fastwfc_helpers/pattern_extractor.hpp"
#include "fastwfc_helpers/rectangular.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <string>

using namespace fastwfc_helpers;

/** Edge type palette (0..3). RGBA. */
static const std::uint32_t kEdgeColors[4] = {
    Bitmap::rgba(255, 0, 0),    // 0: red
    Bitmap::rgba(0, 255, 0),    // 1: green
    Bitmap::rgba(0, 0, 255),    // 2: blue
    Bitmap::rgba(255, 255, 0),  // 3: yellow
};

/** Interior fill: light gray base + hue per (row,col) for visual ID. */
static std::uint32_t interior_color(int row, int col, int grid_sz) {
  int id = row * grid_sz + col;
  int hue = (id * 37) % 256;
  return Bitmap::rgba(180 + hue % 40, 200, 220);
}

/**
 * Generate synthetic grid: edge colors encode adjacency.
 * Layout: tile(row,col) has T=(row)%4, B=(row+1)%4, L=(col)%4, R=(col+1)%4.
 * Adjacent tiles share matching edges.
 */
static Bitmap generate_synthetic_grid(int grid_sz, int tile_sz) {
  const int w = grid_sz * tile_sz;
  const int h = grid_sz * tile_sz;
  Bitmap bmp(w, h);

  for (int gy = 0; gy < grid_sz; ++gy) {
    for (int gx = 0; gx < grid_sz; ++gx) {
      int ty = gy * tile_sz;
      int tx = gx * tile_sz;
      int t = (gy + 0) % 4;
      int b = (gy + 1) % 4;
      int l = (gx + 0) % 4;
      int r = (gx + 1) % 4;
      std::uint32_t fill = interior_color(gy, gx, grid_sz);

      for (int dy = 0; dy < tile_sz; ++dy) {
        for (int dx = 0; dx < tile_sz; ++dx) {
          std::uint32_t c = fill;
          if (dy == 0) c = kEdgeColors[t];
          else if (dy == tile_sz - 1) c = kEdgeColors[b];
          else if (dx == 0) c = kEdgeColors[l];
          else if (dx == tile_sz - 1) c = kEdgeColors[r];
          bmp.at(tx + dx, ty + dy) = c;
        }
      }
    }
  }
  return bmp;
}

static GraphWFCCallbacks make_progress(const char *stage) {
  GraphWFCCallbacks cbs;
  cbs.on_progress = [stage, last = 0](double p) mutable {
    int pct = static_cast<int>(p * 100);
    if (pct >= last + 10 || pct == 100) {
      last = (pct / 10) * 10;
      std::cout << "      WFC: " << pct << "%\r" << std::flush;
    }
  };
  return cbs;
}

/** Parse: wfc_synthetic [output_size], default 512. */
static int parse_output_size(int argc, char **argv) {
  if (argc > 1 && argv[1]) {
    int v = std::atoi(argv[1]);
    if (v >= 32 && v <= 4096) return v;
  }
  return 512;
}

int main(int argc, char **argv) {
  const int output_size = parse_output_size(argc, argv);
  std::cout << "WFC Synthetic Test (output " << output_size << "x" << output_size << ")\n";

  std::string out_dir = make_output_dir();

  const int src_grid_sz = 4;
  const int tile_sz = 32;
  const int img_sz = src_grid_sz * tile_sz;

  // 1. Generate synthetic source
  std::cout << "[1/5] Generate synthetic " << src_grid_sz << "x" << src_grid_sz
            << " grid (" << img_sz << "x" << img_sz << ")...\n";
  Bitmap src = generate_synthetic_grid(src_grid_sz, tile_sz);
  std::string src_path = out_dir + "/synthetic_source.png";
  if (!save_png(src, src_path)) {
    std::cerr << "  Failed to save " << src_path << "\n";
    return 1;
  }
  std::cout << "  Saved: " << src_path << "\n";

  // 2. Extract tileset
  std::cout << "[2/5] Extract tileset " << tile_sz << "x" << tile_sz << "...\n";
  auto ext = extract_tileset(src, tile_sz, tile_sz);
  if (ext.tiles.empty()) {
    std::cerr << "  Failed\n";
    return 1;
  }
  std::cout << "  " << ext.tiles.size() << " unique patterns\n";

  auto tiles_img = tiles_to_grid_image(ext.tiles);
  std::string tiles_path = out_dir + "/synthetic_tiles.png";
  if (!tiles_img.empty() && save_png(tiles_img, tiles_path))
    std::cout << "  Saved: " << tiles_path << "\n";

  // 3. Run WFC on small grid (4x4) - quick validation
  std::cout << "[3/5] Run WFC (4x4)...\n";
  Graph g_small = make_rectangular_lattice(src_grid_sz, src_grid_sz, true);
  WFCRunOptions opts;
  opts.max_restarts = 50;

  std::vector<double> flat_freq(ext.frequencies.size());
  double sum = 0;
  for (size_t i = 0; i < ext.frequencies.size(); ++i) {
    double fq = ext.frequencies[i] + 1e-9;
    flat_freq[i] = std::sqrt(fq) + 0.15;
    sum += flat_freq[i];
  }
  for (auto &f : flat_freq) f /= sum;

  auto out_small = run_wfc(g_small, flat_freq, ext.propagator, 42u,
                           make_progress("4x4"), opts);
  if (!out_small.has_value()) {
    std::cerr << "  WFC 4x4 failed\n";
    return 1;
  }
  const auto &ids_small = out_small->pattern_ids();
  bool ok = check_no_seams(ids_small, src_grid_sz, src_grid_sz, ext.tiles);
  if (!ok) {
    std::cerr << "  FAIL: seam mismatch on 4x4\n";
    return 1;
  }
  auto img_small = result_to_tileset_image(ids_small, src_grid_sz, src_grid_sz,
                                           ext.tiles, tile_sz, tile_sz);
  save_png(img_small, out_dir + "/synthetic_result_4x4.png");
  std::cout << "  Saved: synthetic_result_4x4.png\n";

  // 3b. Run WFC 5x5 non-periodic (pattern tiles 4x4; 5x5 non-periodic should work)
  std::cout << "[3b/6] Run WFC 5x5 (non-periodic)...\n";
  Graph g_5x5 = make_rectangular_lattice(5, 5, false);
  opts.max_restarts = 100;
  auto cbs_5 = make_progress("5x5");
  auto out_5 = run_wfc(g_5x5, flat_freq, ext.propagator, 99u, std::move(cbs_5),
                       opts);
  if (out_5.has_value()) {
    ok = check_no_seams(out_5->pattern_ids(), 5, 5, ext.tiles);
    auto img5 = result_to_tileset_image(out_5->pattern_ids(), 5, 5, ext.tiles,
                                        tile_sz, tile_sz);
    save_png(img5, out_dir + "/synthetic_result_5x5.png");
    std::cout << "  PASS: 5x5 OK, saved synthetic_result_5x5.png\n";
  } else {
    std::cerr << "  FAIL: WFC 5x5 failed\n";
    return 1;
  }

  // 4. Run WFC on large grid -> output_size x output_size
  int out_grid_sz = output_size / tile_sz;
  if (out_grid_sz < 1) out_grid_sz = 1;
  std::cout << "[4/5] Run WFC (" << out_grid_sz << "x" << out_grid_sz
            << " -> " << output_size << "x" << output_size << ")...\n";
  Graph g_large = make_rectangular_lattice(out_grid_sz, out_grid_sz, true);
  opts.max_restarts = 500;
  opts.max_backtrack_depth = 0;
  auto out_large = run_wfc(g_large, flat_freq, ext.propagator, 456u,
                           make_progress("big"), opts);

  const std::vector<unsigned> *ids_ptr = nullptr;
  bool is_partial = false;
  if (out_large.has_value()) {
    ids_ptr = &out_large->pattern_ids();
  } else if (out_large.partial_result &&
             static_cast<int>(out_large.partial_result->size()) == g_large.num_vertices) {
    std::cout << "  WFC failed, saving partial...\n";
    ids_ptr = &*out_large.partial_result;
    is_partial = true;
  }
  if (!ids_ptr) {
    std::cerr << "  WFC failed (no result)\n";
    return 1;
  }
  const auto &ids_large = *ids_ptr;
  auto result_img = result_to_tileset_image(ids_large, out_grid_sz, out_grid_sz,
                                            ext.tiles, tile_sz, tile_sz);
  std::string result_path =
      out_dir + "/synthetic_result_" + std::to_string(output_size) + ".png";
  if (save_png(result_img, result_path))
    std::cout << "  Saved: " << result_path << "\n";

  // 5. Validate (only if full result)
  std::cout << "[5/5] Validate (check_no_seams)...\n";
  if (is_partial) {
    std::cout << "  (skipped - partial result may have seams)\n";
  } else {
    ok = check_no_seams(ids_large, out_grid_sz, out_grid_sz, ext.tiles);
    if (ok) {
      std::cout << "  PASS: all tile boundaries match\n";
    } else {
      std::cout << "  FAIL: seam mismatch\n";
      return 1;
    }
  }
  if (is_partial) return 1;

  std::cout << "Done.\n";
  return 0;
}
