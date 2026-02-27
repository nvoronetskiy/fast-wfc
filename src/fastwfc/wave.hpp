#pragma once

#include <cassert>
#include <random>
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

  size_t idx(unsigned cell, unsigned pattern) const noexcept {
    assert(nb_patterns > 0);
    return static_cast<size_t>(cell) * nb_patterns + pattern;
  }

public:
  const unsigned size;  // num vertices (cells)

  Wave(unsigned num_vertices, const std::vector<double> &patterns_frequencies);

  bool is_decided(unsigned index) const noexcept {
    return cells_[index].nb_patterns == 1;
  }

  bool get(unsigned index, unsigned pattern) const noexcept {
    return data[idx(index, pattern)];
  }

  void set(unsigned index, unsigned pattern, bool value) noexcept;

  /** Lowest-entropy undecided cell, or WAVE_ALL_DECIDED, or WAVE_CONTRADICTION. */
  int get_min_entropy(std::minstd_rand &gen) const noexcept;
};
