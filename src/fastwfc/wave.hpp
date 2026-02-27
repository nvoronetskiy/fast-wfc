#ifndef FAST_WFC_WAVE_HPP_
#define FAST_WFC_WAVE_HPP_

#include <random>
#include <vector>

/**
 * Struct containing the values needed to compute the entropy of all the cells.
 * This struct is updated every time the wave is changed.
 * p'(pattern) is equal to patterns_frequencies[pattern] if wave.get(cell,
 * pattern) is set to true, otherwise 0.
 */
struct EntropyMemoisation {
  std::vector<double> plogp_sum; // The sum of p'(pattern) * log(p'(pattern)).
  std::vector<double> sum;       // The sum of p'(pattern).
  std::vector<double> log_sum;   // The log of sum.
  std::vector<unsigned> nb_patterns; // The number of patterns present
  std::vector<double> entropy;       // The entropy of the cell.
};

/**
 * Contains the pattern possibilities in every cell.
 * Also contains information about cell entropy.
 */
class Wave {
private:
  const std::vector<double> patterns_frequencies;
  const std::vector<double> plogp_patterns_frequencies;
  const double min_abs_half_plogp;
  EntropyMemoisation memoisation;
  bool is_impossible;
  const size_t nb_patterns;

  /** Wave: data[cell * nb_patterns + pattern], 1 = allowed */
  std::vector<uint8_t> data;

  size_t idx(unsigned cell, unsigned pattern) const noexcept {
    return static_cast<size_t>(cell) * nb_patterns + pattern;
  }

public:
  /**
   * The size of the wave.
   */
  const unsigned width;
  const unsigned height;
  const unsigned size;

  /**
   * Initialize the wave with every cell being able to have every pattern.
   */
  Wave(unsigned height, unsigned width,
       const std::vector<double> &patterns_frequencies) noexcept;

  /** Return true if cell has exactly one pattern (collapsed). */
  bool is_decided(unsigned index) const noexcept {
    return memoisation.nb_patterns[index] == 1;
  }

  /** Return true if pattern can be placed in cell index. */
  bool get(unsigned index, unsigned pattern) const noexcept {
    return data[idx(index, pattern)];
  }

  /**
   * Return true if pattern can be placed in cell (i,j)
   */
  bool get(unsigned i, unsigned j, unsigned pattern) const noexcept {
    return get(i * width + j, pattern);
  }

  /**
   * Set the value of pattern in cell index.
   */
  void set(unsigned index, unsigned pattern, bool value) noexcept;

  /**
   * Set the value of pattern in cell (i,j).
   */
  void set(unsigned i, unsigned j, unsigned pattern, bool value) noexcept {
    set(i * width + j, pattern, value);
  }

  /**
   * Return the index of the cell with lowest entropy different of 0.
   * If there is a contradiction in the wave, return -2.
   * If every cell is decided, return -1.
   */
  int get_min_entropy(std::minstd_rand &gen) const noexcept;

};

#endif // FAST_WFC_WAVE_HPP_
