#include "wave.hpp"

#include <cmath>
#include <limits>

namespace {

std::vector<double> get_plogp(const std::vector<double> &distribution) {
  std::vector<double> plogp;
  plogp.reserve(distribution.size());
  for (unsigned i = 0; i < distribution.size(); i++) {
    double p = distribution[i];
    plogp.push_back((p == 0) ? 0.0 : p * std::log(p));
  }
  return plogp;
}

/**
 * Return min(v) / 2.
 */
double get_min_abs_half(const std::vector<double> &v) {
  double min_abs_half = std::numeric_limits<double>::infinity();
  for (unsigned i = 0; i < v.size(); i++) {
    min_abs_half = std::min(min_abs_half, std::abs(v[i] / 2.0));
  }
  return min_abs_half;
}

} // namespace

Wave::Wave(unsigned num_vertices, const std::vector<double> &patterns_frequencies)
  : patterns_frequencies(patterns_frequencies),
    plogp_patterns_frequencies(get_plogp(patterns_frequencies)),
    min_abs_half_plogp(get_min_abs_half(plogp_patterns_frequencies)),
    cells_(num_vertices), is_impossible(false), nb_patterns(patterns_frequencies.size()),
    data(num_vertices * patterns_frequencies.size(), true), size(num_vertices) {
  double base_entropy = 0, base_s = 0;
  for (unsigned i = 0; i < nb_patterns; i++) {
    base_entropy += plogp_patterns_frequencies[i];
    base_s += patterns_frequencies[i];
  }
  double log_base_s = std::log(base_s);
  double entropy_base = log_base_s - base_entropy / base_s;
  CellEntropyState base = {base_entropy, base_s, log_base_s,
                           static_cast<unsigned>(nb_patterns), entropy_base};
  for (unsigned i = 0; i < num_vertices; ++i)
    cells_[i] = base;
}


void Wave::set(unsigned index, unsigned pattern, bool value) noexcept {
  assert(index < size && pattern < nb_patterns);
  bool old_value = data[idx(index, pattern)];
  if (old_value == value) return;
  data[idx(index, pattern)] = value;
  auto &c = cells_[index];
  if (value) {
    c.plogp_sum += plogp_patterns_frequencies[pattern];
    c.sum += patterns_frequencies[pattern];
    c.nb_patterns++;
    is_impossible = false;
  } else {
    c.plogp_sum -= plogp_patterns_frequencies[pattern];
    c.sum -= patterns_frequencies[pattern];
    c.nb_patterns--;
    if (c.nb_patterns == 0) is_impossible = true;
  }
  c.sum = std::max(c.sum, 1e-300);
  c.log_sum = std::log(c.sum);
  c.entropy = c.log_sum - c.plogp_sum / c.sum;
}


int Wave::get_min_entropy(std::minstd_rand &gen) const noexcept {
  if (is_impossible)
    return WAVE_CONTRADICTION;

  std::uniform_real_distribution<> dis(0, min_abs_half_plogp);

  // The minimum entropy (plus a small noise)
  double min = std::numeric_limits<double>::infinity();
  int argmin = -1;

  for (unsigned i = 0; i < size; i++) {
    if (is_decided(i)) continue;
    double entropy = cells_[i].entropy;

    // We first check if the entropy is less than the minimum.
    // This is important to reduce noise computation (which is not
    // negligible).
    if (entropy <= min) {

      // Then, we add noise to decide randomly which will be chosen.
      // noise is smaller than the smallest p * log(p), so the minimum entropy
      // will always be chosen.
      double noise = dis(gen);
      if (entropy + noise < min) {
        min = entropy + noise;
        argmin = i;
      }
    }
  }

  return argmin;  // -1 = WAVE_ALL_DECIDED when none found
}
