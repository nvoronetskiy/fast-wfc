/**
 * WFC Demo: processes input image with WFC, saves to PNG.
 * Output: _output/<YYYYMMDD_HHMMSS>/ (hardcoded, repo root).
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
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

using namespace fastwfc_helpers;

/** Progress callback: log every 10%. */
static GraphWFCCallbacks make_progress_callbacks(const char *stage) {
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


/** Parse args: wfc_demo image.png [tile_size] [output_size]
 *  tile_size: step by tile (non-overlapping), e.g. 64 -> 64x64 blocks
 *  output_size: output image side, e.g. 2500 -> 2500x2500 */
static void parse_args(int argc, char **argv, std::string &sample, int &tile_size,
                      int &output_size) {
  sample = (argc > 1 && argv[1] && argv[1][0]) ? argv[1] : "samples/Knot.png";
  tile_size = 64;
  output_size = 2500;
  if (argc > 2 && argv[2]) {
    int v = std::atoi(argv[2]);
    if (v > 0) tile_size = v;
  }
  if (argc > 3 && argv[3]) {
    int v = std::atoi(argv[3]);
    if (v > 0) output_size = v;
  }
}

/** Max input dimension before downscale (overlapping model only).
 * Tiled model uses full image - stepping by tile gives few positions. */
static constexpr int kMaxInputDim = 64;

/** Downscale src if larger than kMaxInputDim. Preserves aspect. */
static Bitmap maybe_downscale(Bitmap src) {
  const int maxd = kMaxInputDim;
  if (src.width <= maxd && src.height <= maxd) return src;
  int new_w = src.width, new_h = src.height;
  if (src.width > maxd || src.height > maxd) {
    if (src.width >= src.height) {
      new_w = maxd;
      new_h = (src.height * maxd) / src.width;
      if (new_h < 2) new_h = 2;
    } else {
      new_h = maxd;
      new_w = (src.width * maxd) / src.height;
      if (new_w < 2) new_w = 2;
    }
    src = scale_bitmap(src, new_w, new_h);
  }
  return src;
}

/** Pick overlapping pattern size N. Capped at 6 - larger N gives too many
 * unique patterns (O(n²) propagator), causes OOM/crash on big images. */
static int pick_pattern_size(int width, int height) {
  const int min_dim = (width < height) ? width : height;
  if (min_dim <= 12) return 2;
  if (min_dim <= 32) return 3;
  if (min_dim <= 64) return 4;
  if (min_dim <= 128) return 5;
  return 6;  // max: propagator is O(unique²), 6 keeps it tractable
}

int main(int argc, char **argv) {
  std::string sample;
  int tile_size_arg, output_size_arg;
  parse_args(argc, argv, sample, tile_size_arg, output_size_arg);

  std::string out_dir = make_output_dir();
  std::cout << "WFC Demo: sample=" << sample << "\n";

  // --- 1. Overlapping model (24x24 → stitched, scaled to 512) ---
  {
    const int grid_sz = 24;
    std::cout << "[1/3] Overlapping (" << grid_sz << "x" << grid_sz << ")...\n";
    std::cout << "  load " << sample << "... ";
    auto src = load_image(sample);
    if (!src || src->empty()) {
      std::cerr << "failed\nUsage: wfc_demo [sample.png]\n";
    } else {
      const int orig_w = src->width, orig_h = src->height;
      Bitmap work = maybe_downscale(std::move(*src));
      if (work.width != orig_w || work.height != orig_h)
        std::cout << "  downscaled " << orig_w << "x" << orig_h << " -> ";
      std::cout << work.width << "x" << work.height << ", ";
      const int N = pick_pattern_size(work.width, work.height);
      std::cout << "extract " << N << "x" << N << " patterns... ";
      auto ext = extract_overlapping_patterns(work, N);
      if (ext.tiles.empty()) {
        std::cerr << "failed (image too large or too many patterns?)\n";
      } else {
        std::cout << ext.tiles.size() << " patterns\n";
        std::cout << "  run WFC (" << grid_sz << "x" << grid_sz << ")...\n";
        Graph g = make_rectangular_lattice(grid_sz, grid_sz, true);
        WFCRunOptions opts;
        opts.max_restarts = 200;
        opts.max_entropy_probability = 0.35;
        std::vector<double> flat(ext.frequencies.size());
        double s = 0;
        for (size_t i = 0; i < ext.frequencies.size(); ++i) {
          double fq = ext.frequencies[i] + 1e-9;
          flat[i] = std::sqrt(fq) + 0.15;
          s += flat[i];
        }
        for (auto& f : flat) f /= s;
        auto out = run_wfc(g, flat, ext.propagator, 456u,
                          make_progress_callbacks("sample"), opts);
        if (out.has_value()) {
          std::cout << "\n  render, save... ";
          auto stitched = result_to_overlapping_image_stitched(out->pattern_ids(),
                                                              grid_sz, grid_sz, ext.tiles, N);
          save_png(stitched, out_dir + "/wfc_from_sample_stitched_raw.png");
          auto img = scale_bitmap(stitched, 512, 512);
          std::string path = out_dir + "/wfc_from_sample.png";
          if (save_png(img, path))
            std::cout << "Saved: " << path << "\n";
          else
            std::cerr << "Failed\n";
        } else {
          std::cout << "\n  WFC failed\n";
        }
      }
    }
  }

  // --- 2b. 512x512 from sample (64x64 grid → stitched ~67x67, scaled to 512) ---
  {
    std::cout << "[2/3] Overlapping 512x512...\n";
    auto src = load_image(sample);
    if (src && !src->empty()) {
      Bitmap work = maybe_downscale(std::move(*src));
      const int N = pick_pattern_size(work.width, work.height);
      const int grid_size = 32;
      std::cout << "  extract " << N << "x" << N << " (" << work.width << "x"
                << work.height << ") patterns... ";
      auto ext = extract_overlapping_patterns(work, N);
      if (ext.tiles.empty()) {
        std::cerr << "failed (image too large or too many patterns?)\n";
      } else {
        std::cout << ext.tiles.size() << " patterns\n";
        std::cout << "  run WFC (" << grid_size << "x" << grid_size << ")...\n";
        Graph g = make_rectangular_lattice(grid_size, grid_size, true);
        WFCRunOptions opts;
        opts.max_restarts = 100;
        opts.max_entropy_probability = 0.35;
        std::vector<double> flat_freq(ext.frequencies.size());
        double sum = 0;
        for (size_t i = 0; i < ext.frequencies.size(); ++i) {
          double fq = ext.frequencies[i] + 1e-9;
          flat_freq[i] = std::sqrt(fq) + 0.15;
          sum += flat_freq[i];
        }
        for (auto& f : flat_freq) f /= sum;
        auto out = run_wfc(g, flat_freq, ext.propagator, 789u,
                          make_progress_callbacks("512"), opts);
        if (out.has_value()) {
          std::cout << "\n  render, save... ";
          auto stitched = result_to_overlapping_image_stitched(out->pattern_ids(),
                                                              grid_size, grid_size,
                                                              ext.tiles, N);
          save_png(stitched, out_dir + "/wfc_512_stitched_raw.png");
          auto img = scale_bitmap(stitched, 512, 512);
          std::string path = out_dir + "/wfc_512.png";
          if (save_png(img, path))
            std::cout << "Saved: " << path << "\n";
          else
            std::cerr << "Failed\n";
        } else {
          std::cout << "\n  WFC failed\n";
        }
      }
    }
  }

  // --- 2c. Tiled (non-overlapping): step by tile size, big output ---
  {
    std::cout << "[3/3] Tiled (step by " << tile_size_arg << "px, out "
              << output_size_arg << "x" << output_size_arg << ")...\n";
    auto src = load_image(sample);
    if (src && !src->empty()) {
      const int tw = tile_size_arg, th = tile_size_arg;
      const int out_sz = output_size_arg;
      if (tw <= 0 || th <= 0 || src->width < tw || src->height < th) {
        std::cerr << "  image " << src->width << "x" << src->height
                  << " too small for tile " << tw << "x" << th << "\n";
      } else {
        std::cout << "  extract non-overlapping " << tw << "x" << th
                  << " tiles (full " << src->width << "x" << src->height
                  << ")... ";
        auto ext = extract_tileset(*src, tw, th);
        if (ext.tiles.empty()) {
          std::cerr << "failed\n";
        } else {
          std::cout << "save tileset... ";
          auto tiles_img = tiles_to_grid_image(ext.tiles);
          if (!tiles_img.empty() &&
              save_png(tiles_img, out_dir + "/wfc_tiles.png"))
            std::cout << "wfc_tiles.png, ";
          int grid_sz = out_sz / tw;
          if (grid_sz < 1) grid_sz = 1;
          const int render_tile = out_sz / grid_sz;
          std::cout << ext.tiles.size() << " patterns\n";
          std::cout << "  run WFC (" << grid_sz << "x" << grid_sz << ")... ";
          Graph g = make_rectangular_lattice(grid_sz, grid_sz, true);
          WFCRunOptions opts;
          opts.max_restarts = 500;
          opts.max_entropy_probability = 0.35;
          std::vector<double> flat_freq(ext.frequencies.size());
          double sum = 0;
          for (size_t i = 0; i < ext.frequencies.size(); ++i) {
            double fq = ext.frequencies[i] + 1e-9;
            flat_freq[i] = std::sqrt(fq) + 0.15;
            sum += flat_freq[i];
          }
          for (auto& f : flat_freq) f /= sum;
          auto out = run_wfc(g, flat_freq, ext.propagator, 999u,
                            make_progress_callbacks("tiled"), opts);
          const std::vector<unsigned> *ids = nullptr;
          if (out.has_value()) {
            ids = &out->pattern_ids();
          } else if (out.partial_result && static_cast<int>(out.partial_result->size()) == g.num_vertices) {
            std::cout << "\n  WFC failed, saving partial result... ";
            ids = &*out.partial_result;
          }
          if (ids) {
            std::vector<Bitmap> scaled(ext.tiles.size());
            for (size_t i = 0; i < ext.tiles.size(); ++i)
              scaled[i] = scale_bitmap(ext.tiles[i], render_tile, render_tile);
            std::cout << "\n  render " << grid_sz << "x" << grid_sz << " @ "
                      << render_tile << "px/tile... ";
            auto img = result_to_tileset_image(*ids, grid_sz,
                                               grid_sz, scaled, render_tile,
                                               render_tile);
            std::string path = out_dir + "/wfc_tiled.png";
            if (save_png(img, path))
              std::cout << "Saved: " << path << " (" << img.width << "x"
                        << img.height << ")\n";
            else
              std::cerr << "Failed\n";
          } else {
            std::cout << "\n  WFC failed\n";
          }
        }
      }
    }
  }

  std::cout << "Done.\n";

  return 0;
}
