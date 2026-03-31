#include "debug_visualization.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <fstream>
#include <map>
#include <vector>

namespace fastwfc_helpers {

namespace {

std::vector<std::uint32_t> get_edge(const Bitmap &tile, int dir) {
  const int w = tile.width, h = tile.height;
  std::vector<std::uint32_t> edge;
  if (dir == 0) {
    edge.reserve(static_cast<size_t>(w));
    for (int x = 0; x < w; ++x) edge.push_back(tile.at(x, 0));
  } else if (dir == 1) {
    edge.reserve(static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) edge.push_back(tile.at(0, y));
  } else if (dir == 2) {
    edge.reserve(static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) edge.push_back(tile.at(w - 1, y));
  } else {
    edge.reserve(static_cast<size_t>(w));
    for (int x = 0; x < w; ++x) edge.push_back(tile.at(x, h - 1));
  }
  return edge;
}

std::vector<std::uint32_t> get_overlap_strip(const Bitmap &tile, int dir, int N) {
  std::vector<std::uint32_t> strip;
  if (dir == 0) {
    strip.reserve(static_cast<size_t>(N) * (N - 1));
    for (int y = 0; y < N - 1; ++y)
      for (int x = 0; x < N; ++x) strip.push_back(tile.at(x, y));
  } else if (dir == 1) {
    strip.reserve(static_cast<size_t>(N - 1) * N);
    for (int y = 0; y < N; ++y)
      for (int x = 0; x < N - 1; ++x) strip.push_back(tile.at(x, y));
  } else if (dir == 2) {
    strip.reserve(static_cast<size_t>(N - 1) * N);
    for (int y = 0; y < N; ++y)
      for (int x = 1; x < N; ++x) strip.push_back(tile.at(x, y));
  } else {
    strip.reserve(static_cast<size_t>(N) * (N - 1));
    for (int y = 1; y < N; ++y)
      for (int x = 0; x < N; ++x) strip.push_back(tile.at(x, y));
  }
  return strip;
}

std::uint32_t palette_color(size_t idx) {
  const std::uint32_t palette[] = {
      Bitmap::rgba(255, 0, 0),    Bitmap::rgba(0, 255, 0),
      Bitmap::rgba(0, 0, 255),    Bitmap::rgba(255, 255, 0),
      Bitmap::rgba(255, 0, 255),  Bitmap::rgba(0, 255, 255),
      Bitmap::rgba(255, 128, 0),  Bitmap::rgba(128, 255, 0),
      Bitmap::rgba(0, 128, 255),  Bitmap::rgba(255, 0, 128),
      Bitmap::rgba(128, 0, 255),  Bitmap::rgba(0, 255, 128),
      Bitmap::rgba(200, 50, 50),  Bitmap::rgba(50, 200, 50),
      Bitmap::rgba(50, 50, 200),  Bitmap::rgba(200, 200, 50),
  };
  constexpr size_t n = sizeof(palette) / sizeof(palette[0]);
  return palette[idx % n];
}

} // namespace

std::vector<Bitmap> encode_edges_on_tiles(
    const std::vector<Bitmap> &tiles,
    const GraphPropagator::PropagatorState &propagator,
    EdgeEncodingMode mode, int pattern_size) {
  if (tiles.empty() || propagator.empty()) return {};
  const int N = (mode == EdgeEncodingMode::overlapping && pattern_size > 0)
                    ? pattern_size
                    : tiles[0].width;

  std::map<std::vector<std::uint32_t>, size_t> sig_to_idx;
  std::vector<std::vector<size_t>> tile_edge_idx(tiles.size(),
                                                 std::vector<size_t>(4, 0));

  for (size_t p = 0; p < tiles.size(); ++p) {
    for (int d = 0; d < 4; ++d) {
      std::vector<std::uint32_t> sig =
          (mode == EdgeEncodingMode::overlapping)
              ? get_overlap_strip(tiles[p], d, N)
              : get_edge(tiles[p], d);
      auto it = sig_to_idx.find(sig);
      if (it == sig_to_idx.end()) {
        size_t idx = sig_to_idx.size();
        sig_to_idx[std::move(sig)] = idx;
        tile_edge_idx[p][static_cast<size_t>(d)] = idx;
      } else {
        tile_edge_idx[p][static_cast<size_t>(d)] = it->second;
      }
    }
  }

  const int border = 1;
  std::vector<Bitmap> out(tiles.size());
  for (size_t p = 0; p < tiles.size(); ++p) {
    const auto &t = tiles[p];
    out[p] = Bitmap(t.width, t.height);
    out[p].pixels = t.pixels;

    for (int d = 0; d < 4; ++d) {
      std::uint32_t c = palette_color(tile_edge_idx[p][static_cast<size_t>(d)]);
      if (d == 0) {
        for (int b = 0; b < border && b < t.height; ++b)
          for (int x = 0; x < t.width; ++x) out[p].at(x, b) = c;
      } else if (d == 1) {
        for (int b = 0; b < border && b < t.width; ++b)
          for (int y = 0; y < t.height; ++y) out[p].at(b, y) = c;
      } else if (d == 2) {
        for (int b = 0; b < border && b < t.width; ++b)
          for (int y = 0; y < t.height; ++y)
            out[p].at(t.width - 1 - b, y) = c;
      } else {
        for (int b = 0; b < border && b < t.height; ++b)
          for (int x = 0; x < t.width; ++x)
            out[p].at(x, t.height - 1 - b) = c;
      }
    }
  }
  return out;
}

bool dump_propagator_json(const std::string &path,
                          const GraphPropagator::PropagatorState &propagator) {
  using json = nlohmann::json;
  json j;
  j["num_patterns"] = propagator.size();
  j["directions"] = 4;
  j["direction_names"] = {"up", "left", "right", "down"};
  j["propagator"] = json::array();
  for (size_t pat = 0; pat < propagator.size(); ++pat) {
    json per_dir = json::array();
    for (int d = 0; d < 4 && d < static_cast<int>(propagator[pat].size()); ++d) {
      const auto &vec = propagator[pat][static_cast<size_t>(d)];
      per_dir.push_back(vec);
    }
    j["propagator"].push_back(per_dir);
  }
  std::ofstream f(path);
  if (!f) return false;
  f << j.dump(2);
  return f.good();
}

bool dump_result_json(const std::string &path, int grid_h, int grid_w,
                      const std::vector<unsigned> &pattern_ids) {
  nlohmann::json j;
  j["grid_h"] = grid_h;
  j["grid_w"] = grid_w;
  j["pattern_ids"] = pattern_ids;
  std::ofstream f(path);
  if (!f) return false;
  f << j.dump(2);
  return f.good();
}

bool dump_source_metrics(const std::string &path,
                         const std::vector<double> &frequencies,
                         size_t source_cells) {
  double source_entropy = 0;
  size_t unique_nonzero = 0;
  for (double f : frequencies) {
    if (f > 0) {
      source_entropy -= f * std::log2(f + 1e-300);
      ++unique_nonzero;
    }
  }
  size_t n = source_cells;
  double max_ent = std::log2(std::min(unique_nonzero, n) + 1);
  double source_entropy_norm = (max_ent > 0) ? (source_entropy / max_ent) : 0;

  nlohmann::json j;
  j["source_entropy"] = source_entropy;
  j["source_entropy_norm"] = source_entropy_norm;
  j["source_cells"] = static_cast<std::uint64_t>(source_cells);
  j["source_unique_patterns"] = static_cast<std::uint64_t>(unique_nonzero);
  std::ofstream f(path);
  if (!f) return false;
  f << j.dump(2);
  return f.good();
}

} // namespace fastwfc_helpers
