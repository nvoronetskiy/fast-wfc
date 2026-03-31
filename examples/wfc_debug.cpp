/**
 * WFC Debug: extract → run WFC → dump result JSON → render.
 *
 * Usage: wfc_debug image.png [options] [source_tiles] [output_tiles]
 *   --tiled: tiled extraction (default: overlapping)
 *   --cell-strategy NAME: min-entropy|max-entropy|mid-entropy|sequential|random|frontier|rarity
 *   --pattern-strategy NAME: weighted|min-usage|min-usage-low-hub|unused
 *   --propagation-strategy NAME [N]: full|limited N|none
 *   --preset NAME [N]: classic|constructive|diverse|relaxed [depth]
 *   --reflections: augment tileset with h/v flips
 *   --hub-penalty N: reduce hub influence
 *   --diverse / --diverse-n N: seed rare patterns
 */

#include "fastwfc/graph.hpp"
#include "fastwfc/run_wfc.hpp"
#include "fastwfc/wfc_strategies.hpp"
#include "fastwfc_helpers/bitmap.hpp"
#include "fastwfc_helpers/bitmap_io.hpp"
#include "fastwfc_helpers/debug_visualization.hpp"
#include "fastwfc_helpers/map_renderer.hpp"
#include "fastwfc_helpers/output_dir.hpp"
#include "fastwfc_helpers/pattern_extractor.hpp"
#include "fastwfc_helpers/rectangular.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace fastwfc_helpers;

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
  int source_tiles_x = 8, source_tiles_y = 8;
  int output_tiles_x = 64, output_tiles_y = 64;
  int arg_i = 2;
  bool diverse = false;
  int diverse_n = 3;
  bool animate = true;
  bool full_grid = false;
  bool extract_only = false;
  bool analyze = true;
  int quantize_bits = 0;
  int merge_similar = 0;
  double hub_penalty = 0.0;
  int periodic_override = -1;
  bool reflections = false;
  std::string output_dir_override;
  double div_penalty = 0.3;
  std::uint32_t rng_seed = 12345u;
  bool freq_uniform = false;

  std::string cell_strategy_name = "mid-entropy";
  std::string pattern_strategy_name = "weighted";
  std::string propagation_strategy_name = "full";
  int propagation_depth = 3;
  while (arg_i < argc && argv[arg_i] && argv[arg_i][0] == '-') {
    std::string arg(argv[arg_i]);
    if (arg == "--tiled") tiled = true;
    else if (arg == "--diverse") diverse = true;
    else if (arg == "--no-diverse") diverse = false;
    else if (arg == "--diverse-n" && arg_i + 1 < argc) {
      diverse_n = std::atoi(argv[++arg_i]);
      if (diverse_n < 1) diverse_n = 1;
      if (diverse_n > 9) diverse_n = 9;
    }
    else if (arg == "--animate") animate = true;
    else if (arg == "--no-animate") animate = false;
    else if (arg == "--full-grid") full_grid = true;
    else if (arg == "--no-full-grid") full_grid = false;
    else if (arg == "--output-dir" && arg_i + 1 < argc) {
      output_dir_override = argv[++arg_i];
    } else if (arg == "--div-penalty" && arg_i + 1 < argc) {
      div_penalty = std::atof(argv[++arg_i]);
    } else if (arg == "--seed" && arg_i + 1 < argc) {
      rng_seed = static_cast<std::uint32_t>(std::atoi(argv[++arg_i]));
    } else if (arg == "--freq-uniform") {
      freq_uniform = true;
    } else if (arg == "--extract-only") {
      extract_only = true;
    } else if (arg == "--analyze") {
      analyze = true;
    } else if (arg == "--no-analyze") {
      analyze = false;
    } else if (arg == "--quantize" && arg_i + 1 < argc) {
      quantize_bits = std::atoi(argv[++arg_i]);
      if (quantize_bits < 0 || quantize_bits > 8) quantize_bits = 0;
    } else if (arg == "--merge-similar" && arg_i + 1 < argc) {
      merge_similar = std::atoi(argv[++arg_i]);
      if (merge_similar < 0 || merge_similar > 8) merge_similar = 0;
    } else if (arg == "--no-merge-similar") {
      merge_similar = 0;
    } else if (arg == "--reflections") {
      reflections = true;
    } else if (arg == "--no-reflections") {
      reflections = false;
    } else if (arg == "--hub-penalty" && arg_i + 1 < argc) {
      hub_penalty = std::atof(argv[++arg_i]);
      if (hub_penalty < 0) hub_penalty = 0;
    } else if (arg == "--no-hub-penalty") {
      hub_penalty = 0;
    } else if (arg == "--periodic") {
      periodic_override = 1;
    } else if (arg == "--no-periodic") {
      periodic_override = 0;
    }
    // --- Strategy arguments ---
    else if (arg == "--cell-strategy" && arg_i + 1 < argc) {
      cell_strategy_name = argv[++arg_i];
    } else if (arg == "--pattern-strategy" && arg_i + 1 < argc) {
      pattern_strategy_name = argv[++arg_i];
    } else if (arg == "--propagation-strategy" && arg_i + 1 < argc) {
      propagation_strategy_name = argv[++arg_i];
      if (propagation_strategy_name == "limited" && arg_i + 1 < argc) {
        const char *next = argv[arg_i + 1];
        if (next && next[0] != '-') propagation_depth = std::atoi(argv[++arg_i]);
      }
    }
    // --- Presets (override all 3 strategies) ---
    else if (arg == "--preset" && arg_i + 1 < argc) {
      std::string preset(argv[++arg_i]);
      if (preset == "classic") {
        cell_strategy_name = "min-entropy";
        pattern_strategy_name = "weighted";
        propagation_strategy_name = "full";
      } else if (preset == "constructive") {
        cell_strategy_name = "sequential";
        pattern_strategy_name = "unused";
        propagation_strategy_name = "none";
      } else if (preset == "diverse") {
        cell_strategy_name = "max-entropy";
        pattern_strategy_name = "min-usage";
        propagation_strategy_name = "full";
      } else if (preset == "relaxed") {
        cell_strategy_name = "min-entropy";
        pattern_strategy_name = "min-usage";
        propagation_strategy_name = "limited";
        if (arg_i + 1 < argc) {
          const char *next = argv[arg_i + 1];
          if (next && next[0] != '-') propagation_depth = std::atoi(argv[++arg_i]);
        }
      } else {
        std::cerr << "Unknown preset: " << preset << "\n";
      }
    }
    // --- Backward-compatible aliases ---
    else if (arg == "--orderly") cell_strategy_name = "sequential";
    else if (arg == "--random") cell_strategy_name = "random";
    else if (arg == "--frontier") cell_strategy_name = "frontier";
    else if (arg == "--rarity-aware") cell_strategy_name = "rarity";
    else if (arg == "--mid-entropy") cell_strategy_name = "mid-entropy";
    else if (arg == "--no-mid-entropy") cell_strategy_name = "min-entropy";
    else if (arg == "--diverse-first") pattern_strategy_name = "min-usage";
    else if (arg == "--no-diverse-first") pattern_strategy_name = "weighted";
    ++arg_i;
  }
  int num_count = 0;
  int v1 = 0, v2 = 0, v3 = 0, v4 = 0;
  for (int i = arg_i; i < argc && argv[i] && argv[i][0] != '-'; ++i) {
    int v = std::atoi(argv[i]);
    if (v > 0) {
      if (num_count == 0) v1 = v;
      else if (num_count == 1) v2 = v;
      else if (num_count == 2) v3 = v;
      else if (num_count == 3) v4 = v;
      ++num_count;
    }
  }
  if (num_count == 2) {
    source_tiles_x = source_tiles_y = v1;
    output_tiles_x = output_tiles_y = v2;
  } else if (num_count == 3) {
    source_tiles_x = v1;
    source_tiles_y = v2;
    output_tiles_x = output_tiles_y = v3;
  } else if (num_count >= 4) {
    source_tiles_x = v1;
    source_tiles_y = v2;
    output_tiles_x = v3;
    output_tiles_y = v4;
  }
  // Full grid by default for 64+ divisions: border often has repeated tiles
  if (tiled && (source_tiles_x >= 64 || source_tiles_y >= 64))
    full_grid = true;

  std::string out_dir;
  if (!output_dir_override.empty()) {
    out_dir = output_dir_override;
    std::filesystem::create_directories(out_dir);
    out_dir = std::filesystem::absolute(out_dir).string();
  } else {
    out_dir = make_output_dir();
  }
  std::cout << "WFC Debug: " << sample << " ("
            << (tiled ? "tiled" : "overlapping") << ")\n";
  std::cout << "  Output: " << out_dir << "\n";

  auto src_opt = load_image(sample);
  if (!src_opt || src_opt->empty()) {
    std::cerr << "Failed to load image\n";
    return 1;
  }

  Bitmap work = std::move(*src_opt);
  if (!tiled)
    std::cout << "  Work size: " << work.width << "x" << work.height << "\n";

  TilesetExtract ext;
  int grid_h = 0, grid_w = 0;
  int pattern_size = 0;
  bool overlapping = !tiled;

  if (tiled) {
    if (source_tiles_x > work.width || source_tiles_y > work.height) {
      std::cerr << "  Image " << work.width << "x" << work.height
                << " too small for " << source_tiles_x << "x" << source_tiles_y << " tiles\n";
      return 1;
    }
    int tile_w = work.width / source_tiles_x;
    int tile_h = work.height / source_tiles_y;
    if (tile_w < 1) tile_w = 1;
    if (tile_h < 1) tile_h = 1;
    ext = extract_tileset(work, tile_w, tile_h, !full_grid, quantize_bits);
    TilesetExtract ext_merged;
    MergeStats merge_stats = merge_identical_tiles_with_stats(ext, ext_merged);
    ext = std::move(ext_merged);
    grid_w = output_tiles_x;
    grid_h = output_tiles_y;
    pattern_size = (tile_w > tile_h) ? tile_w : tile_h;

    const size_t total_cells = ext.source_layout.size();
    std::vector<size_t> usage(ext.tiles.size(), 0);
    for (unsigned id : ext.source_layout) {
      if (id < usage.size()) usage[id]++;
    }
    size_t patterns_reused = 0;
    size_t max_usage = 0;
    for (size_t u : usage) {
      if (u > 1) patterns_reused++;
      if (u > max_usage) max_usage = u;
    }
    std::cout << "  Source " << source_tiles_x << "x" << source_tiles_y
              << " tiles, output " << output_tiles_x << "x" << output_tiles_y << ": "
              << total_cells
              << " cells, " << ext.tiles.size() << " unique patterns";
    if (total_cells > ext.tiles.size())
      std::cout << " (" << (total_cells - ext.tiles.size()) << " repeats)";
    std::cout << "\n";
    std::cout << "  Reuse: " << patterns_reused << " patterns in 2+ cells, max "
              << max_usage << " same\n";

    // Histogram: count of patterns by occurrence
    std::vector<size_t> hist(max_usage + 1, 0);
    for (size_t u : usage) hist[u]++;
    std::cout << "  Histogram: ";
    for (size_t k = 1; k <= std::min(max_usage, size_t(10)); ++k)
      std::cout << "n" << k << "=" << hist[k] << " ";
    size_t n11plus = 0;
    for (size_t k = 11; k <= max_usage; ++k) n11plus += hist[k];
    if (n11plus > 0) std::cout << "n11+=" << n11plus;
    std::cout << "\n";

    std::ofstream rep(out_dir + "/extraction_report.txt");
    if (rep) {
      const unsigned unique_patterns = static_cast<unsigned>(ext.tiles.size());
      const size_t cells_shared = total_cells - unique_patterns;
      rep << "Tiled extraction report\n";
      rep << "======================\n";
      rep << "Image: " << work.width << "x" << work.height << " px\n";
      rep << "Source grid: " << source_tiles_x << "x" << source_tiles_y << " tiles\n";
      rep << "Output grid: " << output_tiles_x << "x" << output_tiles_y << " tiles\n";
      rep << "Source layout: " << ext.source_grid_w << "x" << ext.source_grid_h
          << " (full grid)\n";
      rep << "Tile size: " << tile_w << "x" << tile_h << " px\n";
      if (quantize_bits > 0)
        rep << "Quantize: " << quantize_bits << " bits/channel\n";
      rep << "\nDeduplication:\n";
      rep << "  Total cells (source): " << total_cells << "\n";
      rep << "  Unique patterns: " << unique_patterns << "\n";
      rep << "  Cells sharing patterns (repeats): " << cells_shared << "\n";
      rep << "  Pattern types used in 2+ cells: " << patterns_reused << "\n";
      rep << "  Max occurrences of one pattern: " << max_usage << "\n";
      rep << "\nHistogram (patterns by occurrence count):\n";
      for (size_t k = 1; k <= max_usage; ++k) {
        if (hist[k] > 0)
          rep << "  n=" << k << ": " << hist[k] << " patterns\n";
      }
      rep.close();
      std::cout << "  Report: " << out_dir << "/extraction_report.txt\n";
    }
  } else {
    pattern_size = pick_pattern_size(work.width, work.height);
    grid_h = grid_w = 24;
    ext = extract_overlapping_patterns(work, pattern_size);
    TilesetExtract ext_merged;
    MergeStats ov_merge = merge_identical_tiles_with_stats(ext, ext_merged);
    ext = std::move(ext_merged);
    if (ov_merge.groups_merged > 0)
      std::cout << "  Overlapping: merged " << ov_merge.groups_merged
                << " identical patterns\n";
  }

  if (ext.tiles.empty()) {
    std::cerr << "  Extraction failed\n";
    return 1;
  }

  // Merge visually similar tiles (e.g. gray that differs by 1-2 in RGB)
  if (merge_similar > 0 && merge_similar < 8) {
    size_t before = ext.tiles.size();
    TilesetExtract ext_sim = merge_similar_tiles(ext, merge_similar, "debug-70e1f2.log");
    if (ext_sim.tiles.size() < ext.tiles.size()) {
      ext = std::move(ext_sim);
      std::cout << "  Merge similar (" << merge_similar << " bits): " << before
                << " -> " << ext.tiles.size() << " patterns\n";
    }
  }

  // Augment with reflections (hflip, vflip, hvflip)
  if (reflections) {
    size_t before = ext.tiles.size();
    ext = augment_with_reflections(ext);
    std::cout << "  Reflections: " << before << " -> " << ext.tiles.size()
              << " patterns (+" << (ext.tiles.size() - before) << " reflected)\n";
  }

  const std::uint32_t red_bg = Bitmap::rgba(200, 50, 50);

  // Sort by frequency (desc): most used first for display
  std::vector<size_t> counts(ext.tiles.size(), 0);
  for (unsigned id : ext.source_layout)
    if (id < counts.size()) counts[id]++;
  std::vector<size_t> freq_order(counts.size());
  for (size_t i = 0; i < freq_order.size(); ++i) freq_order[i] = i;
  std::sort(freq_order.begin(), freq_order.end(),
            [&counts](size_t a, size_t b) { return counts[a] > counts[b]; });

  std::vector<Bitmap> tiles_by_freq(ext.tiles.size());
  std::vector<size_t> counts_by_freq(ext.tiles.size());
  for (size_t i = 0; i < freq_order.size(); ++i) {
    tiles_by_freq[i] = ext.tiles[freq_order[i]];
    counts_by_freq[i] = counts[freq_order[i]];
  }

  // Save unique tiles only (sorted by frequency), red background for empty cells
  {
    auto raw_grid = tiles_to_grid_image(tiles_by_freq, 0, red_bg);
    if (!raw_grid.empty() && save_png(raw_grid, out_dir + "/extracted_tiles_raw.png"))
      std::cout << "  Saved: " << out_dir << "/extracted_tiles_raw.png (unique tiles)\n";
  }

  if (!tiled)
    std::cout << "  Patterns: " << ext.tiles.size() << "\n";

  if (extract_only) {
    auto legend = tiles_legend_image(tiles_by_freq, counts_by_freq, 0, red_bg);
    if (!legend.empty() && save_png(legend, out_dir + "/tiles_legend.png"))
      std::cout << "  Saved: " << out_dir << "/tiles_legend.png (tile × count)\n";
    std::cout << "  Extract-only mode, done.\n";
    return 0;
  }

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

  std::string src_metrics_json = out_dir + "/source_metrics.json";
  if (dump_source_metrics(src_metrics_json, ext.frequencies, ext.source_layout.size()))
    std::cout << "  Source entropy (reference): " << src_metrics_json << "\n";

  GraphWFCCallbacks cbs;
  cbs.on_progress = [](double p) {
    int pc = static_cast<int>(p * 100);
    if (pc % 20 == 0 || pc == 100)
      std::cout << "      WFC: " << pc << "%\r" << std::flush;
  };

  // Pattern weights for WFC: favor rare patterns to raise output entropy toward source.
  // Source has many rare patterns (high entropy); WFC tends to pick hubs (low entropy).
  // Inverse weighting: weight = 1/(sqrt(freq)+eps) so rare get higher weight.
  std::vector<double> flat(ext.frequencies.size());
  if (freq_uniform) {
    double v = 1.0 / static_cast<double>(flat.size());
    for (auto &f : flat) f = v;
  } else {
    double sum = 0;
    const double eps = 0.02;
    for (size_t i = 0; i < ext.frequencies.size(); ++i) {
      double fq = ext.frequencies[i] + 1e-9;
      flat[i] = 1.0 / (std::sqrt(fq) + eps);
      sum += flat[i];
    }
    for (auto &f : flat) f /= sum;
  }

  // Tiled: source image does not wrap, so use non-periodic output.
  // Periodic would require top/bottom and left/right edges to match.
  bool periodic = (periodic_override >= 0) ? (periodic_override == 1) : overlapping;

  // Resolve hub scores once (needed for min-usage-low-hub pattern strategy)
  std::vector<double> hub_scores;
  if (hub_penalty > 0 || pattern_strategy_name == "min-usage-low-hub")
    hub_scores = detail::compute_hub_scores(ext.propagator);

  auto make_opts = [&](const Graph &graph_for_opts) {
    WFCRunOptions opts;
    opts.max_restarts = tiled ? 1000 : 200;
    opts.diversity_penalty = div_penalty;
    opts.diversity_seed_center = diverse;
    opts.diversity_seed_count = diverse_n;
    opts.hub_penalty = hub_penalty;

    if (cell_strategy_name == "min-entropy")
      opts.cell_strategy = wfc_strategy::min_entropy();
    else if (cell_strategy_name == "max-entropy")
      opts.cell_strategy = wfc_strategy::max_entropy();
    else if (cell_strategy_name == "mid-entropy")
      opts.cell_strategy = wfc_strategy::mid_entropy();
    else if (cell_strategy_name == "sequential")
      opts.cell_strategy = wfc_strategy::sequential();
    else if (cell_strategy_name == "random")
      opts.cell_strategy = wfc_strategy::random();
    else if (cell_strategy_name == "frontier")
      opts.cell_strategy = wfc_strategy::frontier(graph_for_opts);
    else if (cell_strategy_name == "rarity")
      opts.cell_strategy = wfc_strategy::rarity_aware();

    if (pattern_strategy_name == "weighted")
      opts.pattern_strategy = wfc_strategy::weighted_random();
    else if (pattern_strategy_name == "min-usage")
      opts.pattern_strategy = wfc_strategy::min_usage();
    else if (pattern_strategy_name == "min-usage-low-hub")
      opts.pattern_strategy = wfc_strategy::min_usage_low_hub(
          hub_scores, hub_penalty > 0 ? hub_penalty * 50.0 : 50.0);
    else if (pattern_strategy_name == "unused")
      opts.pattern_strategy = wfc_strategy::unused_first();

    if (propagation_strategy_name == "full")
      opts.propagation_strategy = wfc_strategy::full();
    else if (propagation_strategy_name == "limited")
      opts.propagation_strategy = wfc_strategy::limited(propagation_depth);
    else if (propagation_strategy_name == "none")
      opts.propagation_strategy = wfc_strategy::none();

    return opts;
  };

  std::cout << "  Strategies: cell=" << cell_strategy_name
            << " pattern=" << pattern_strategy_name
            << " propagation=" << propagation_strategy_name;
  if (propagation_strategy_name == "limited")
    std::cout << "(" << propagation_depth << ")";
  std::cout << "\n";

  const unsigned undecided_sentinel = static_cast<unsigned>(ext.propagator.size());
  const std::uint32_t undecided_color = Bitmap::rgba(200, 50, 50);  // red for undecided

  Graph g = make_rectangular_lattice(grid_h, grid_w, periodic);
  WFCRunOptions opts = make_opts(g);

  int animate_frame = 0;
  int animate_save_count = 0;
  if (animate) {
    opts.max_restarts = tiled ? 2000 : 200;
    opts.on_step = [&](const std::vector<unsigned> &state) {
      if (animate_frame % 10 == 0) {
        std::ostringstream path;
        path << out_dir << "/step_" << std::setfill('0') << std::setw(5)
             << animate_save_count++ << ".png";
        Bitmap img;
        if (overlapping) {
          img = result_to_overlapping_image_stitched_with_undecided(
              state, grid_h, grid_w, tiles_encoded, pattern_size, undecided_sentinel,
              undecided_color);
        } else {
          const int tw = tiles_encoded[0].width;
          const int th = tiles_encoded[0].height;
          img = result_to_tileset_image_with_undecided(
              state, grid_h, grid_w, tiles_encoded, tw, th, undecided_sentinel, undecided_color);
        }
        save_png(img, path.str());
      }
      ++animate_frame;
    };
  }

  auto out = run_wfc(g, flat, ext.propagator, rng_seed, cbs, opts);

  std::vector<unsigned> ids;
  if (!out.has_value()) {
    std::cerr << "  WFC failed (no valid result)\n";
    return 1;
  }

  ids = out->pattern_ids();

  std::string result_json = out_dir + "/result.json";
  if (dump_result_json(result_json, grid_h, grid_w, ids))
    std::cout << "  Dumped: " << result_json << "\n";

  if (overlapping) {
    auto stitched = result_to_overlapping_image_stitched(
        ids, grid_h, grid_w, tiles_encoded, pattern_size);
    std::string path = out_dir + "/wfc_debug.png";
    if (save_png(stitched, path))
      std::cout << "  Saved: " << path << "\n";
  } else {
    const int tw = tiles_encoded[0].width;
    const int th = tiles_encoded[0].height;
    auto img = result_to_tileset_image(ids, grid_h, grid_w, tiles_encoded, tw, th);
    std::string path = out_dir + "/wfc_debug.png";
    if (save_png(img, path))
      std::cout << "  Saved: " << path << "\n";
  }

  // tiles_encoded by frequency (same order as tiles_by_freq)
  std::vector<Bitmap> tiles_encoded_by_freq(tiles_encoded.size());
  for (size_t i = 0; i < freq_order.size(); ++i)
    tiles_encoded_by_freq[i] = tiles_encoded[freq_order[i]];

  auto tiles_grid = tiles_to_grid_image(tiles_encoded_by_freq, 0, red_bg);
  save_png(tiles_grid, out_dir + "/wfc_debug_tiles.png");
  std::cout << "  Saved: " << out_dir << "/wfc_debug_tiles.png\n";

  // Legend: each unique tile with count (how many times used in source), sorted by frequency
  {
    auto legend = tiles_legend_image(tiles_by_freq, counts_by_freq, 0, red_bg);
    if (!legend.empty() && save_png(legend, out_dir + "/tiles_legend.png"))
      std::cout << "  Saved: " << out_dir << "/tiles_legend.png (tile × count)\n";
  }

  std::cout << "\n  Run: python scripts/verify_wfc_result.py " << prop_json
            << " " << result_json << "\n";
  if (analyze) {
    std::string cmd = "python scripts/analyze_output.py \"" + out_dir + "\"";
    int r = std::system(cmd.c_str());
    (void)r;
  }
  std::cout << "Done.\n";
  return 0;
}
