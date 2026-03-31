#pragma once

#include "types.hpp"
#include <algorithm>
#include <cassert>
#include <functional>
#include <random>
#include <utility>
#include <vector>

/** Per-cell entropy memo: plogp_sum, sum, log_sum, nb_patterns, entropy (AoS). */
struct CellEntropyState {
  double plogp_sum;
  double sum;
  double log_sum;
  unsigned nb_patterns;
  double entropy;
};

/** Sentinel: all cells decided. */
constexpr int WAVE_ALL_DECIDED = -1;
/** Sentinel: contradiction detected. */
constexpr int WAVE_CONTRADICTION = -2;

/**
 * Wave state: pattern possibilities per vertex (cell).
 * Vertex-indexed; topology-agnostic.
 */
class Wave {
private:
  const std::vector<double> patterns_frequencies;
  const std::vector<double> plogp_patterns_frequencies;
  const double min_abs_half_plogp;
  std::vector<CellEntropyState> cells_;
  bool is_impossible;
  const size_t nb_patterns;
  std::vector<bool> data;  // data[cell * nb_patterns + pattern], true = allowed

  /** Min-heap of (entropy, cell_index) for get_min_entropy. Lazy; may contain stale. */
  mutable std::vector<std::pair<double, unsigned>> entropy_heap_;

  size_t idx(unsigned cell, unsigned pattern) const noexcept {
    assert(nb_patterns > 0);
    return static_cast<size_t>(cell) * nb_patterns + pattern;
  }

public:
  const unsigned size;  // num vertices (cells)

  Wave(unsigned num_vertices, const std::vector<double> &patterns_frequencies);

  /** Reset to initial state (all patterns allowed everywhere). */
  void reset() noexcept;

  bool is_decided(VertexId cell) const noexcept {
    return cells_[static_cast<size_t>(cell.value)].nb_patterns == 1;
  }

  bool get(VertexId cell, PatternId pattern) const noexcept {
    return data[idx(static_cast<unsigned>(cell.value), static_cast<unsigned>(pattern.value))];
  }

  /** True if any cell has no allowed patterns. */
  bool has_contradiction() const noexcept { return is_impossible; }

  /** True if every cell has exactly one allowed pattern. */
  bool all_decided() const noexcept {
    for (unsigned i = 0; i < size; ++i)
      if (!is_decided(VertexId(static_cast<int>(i)))) return false;
    return true;
  }

  void set(VertexId cell, PatternId pattern, bool value) noexcept;

  /** Lowest-entropy undecided cell, or WAVE_ALL_DECIDED, or WAVE_CONTRADICTION. */
  int get_min_entropy(std::minstd_rand &gen) const noexcept;

  /** Highest-entropy undecided cell (more options), or WAVE_ALL_DECIDED, or WAVE_CONTRADICTION. */
  int get_max_entropy(std::minstd_rand &gen) const noexcept;

  /** Cell with entropy near median (neither most nor least constrained). */
  int get_mid_entropy(std::minstd_rand &gen) const noexcept;

  /** First undecided cell in vertex order (0,1,2,...). For rectangular = top-left corner fill. */
  int get_first_undecided_in_order() const noexcept;

  /** Random undecided cell (ignores entropy; strongly different from entropy-based strategies). */
  int get_random_undecided(std::minstd_rand &gen) const noexcept;

  /** For backtracking: copy cells, data, is_impossible to provided vectors. */
  void copy_to(std::vector<CellEntropyState> &cells_out, std::vector<bool> &data_out,
               bool &is_impossible_out) const noexcept;
  /** For backtracking: restore from snapshot data. */
  void restore_from(const std::vector<CellEntropyState> &cells_in,
                    const std::vector<bool> &data_in, bool is_impossible_in) noexcept;
};
