#pragma once

#include <random>
#include <vector>

/**
 * Memoisation for entropy: p'(pattern) is patterns_frequencies[pattern] if
 * wave.get(cell, pattern) is true, else 0.
 */
struct EntropyMemoisation {
  std::vector<double> plogp_sum;
  std::vector<double> sum;
  std::vector<double> log_sum;
  std::vector<unsigned> nb_patterns;
  std::vector<double> entropy;
};

/**
 * Wave state: pattern possibilities per vertex (cell).
 * Vertex-indexed; topology-agnostic.
 */
class Wave {
private:
  const std::vector<double> patterns_frequencies;
  const std::vector<double> plogp_patterns_frequencies;
  const double min_abs_half_plogp;
  EntropyMemoisation memoisation;
  bool is_impossible;
  const size_t nb_patterns;
  std::vector<uint8_t> data;  // data[cell * nb_patterns + pattern], 1 = allowed

  size_t idx(unsigned cell, unsigned pattern) const noexcept {
    return static_cast<size_t>(cell) * nb_patterns + pattern;
  }

public:
  const unsigned size;  // num vertices (cells)

  Wave(unsigned num_vertices, const std::vector<double> &patterns_frequencies) noexcept;

  bool is_decided(unsigned index) const noexcept {
    return memoisation.nb_patterns[index] == 1;
  }

  bool get(unsigned index, unsigned pattern) const noexcept {
    return data[idx(index, pattern)];
  }

  void set(unsigned index, unsigned pattern, bool value) noexcept;

  /** Lowest-entropy undecided cell, or -1 if all decided, -2 if contradiction. */
  int get_min_entropy(std::minstd_rand &gen) const noexcept;
};
