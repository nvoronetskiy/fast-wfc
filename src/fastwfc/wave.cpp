#include "wave.hpp"

#include <cmath>
#include <limits>

namespace {

std::vector<double> get_plogp(const std::vector<double> &distribution) {
  std::vector<double> plogp;
  plogp.reserve(distribution.size());
  for (size_t i = 0; i < distribution.size(); ++i) {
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
  for (size_t i = 0; i < v.size(); ++i) {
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
  for (size_t i = 0; i < nb_patterns; ++i) {
    base_entropy += plogp_patterns_frequencies[i];
    base_s += patterns_frequencies[i];
  }
  double log_base_s = std::log(base_s);
  double entropy_base = log_base_s - base_entropy / base_s;
  CellEntropyState base = {base_entropy, base_s, log_base_s,
                           static_cast<unsigned>(nb_patterns), entropy_base};
  for (size_t i = 0; i < num_vertices; ++i)
    cells_[i] = base;
}

void Wave::reset() noexcept {
  double base_entropy = 0, base_s = 0;
  for (size_t i = 0; i < nb_patterns; ++i) {
    base_entropy += plogp_patterns_frequencies[i];
    base_s += patterns_frequencies[i];
  }
  double log_base_s = std::log(std::max(base_s, 1e-300));
  double entropy_base = log_base_s - base_entropy / std::max(base_s, 1e-300);
  CellEntropyState base = {base_entropy, base_s, log_base_s,
                           static_cast<unsigned>(nb_patterns), entropy_base};
  for (unsigned i = 0; i < size; ++i) cells_[i] = base;
  std::fill(data.begin(), data.end(), true);
  is_impossible = false;
  entropy_heap_.clear();
}

void Wave::set(VertexId cell, PatternId pattern, bool value) noexcept {
  unsigned idx_c = static_cast<unsigned>(cell.value);
  unsigned idx_p = static_cast<unsigned>(pattern.value);
  assert(idx_c < size && idx_p < nb_patterns);
  bool old_value = data[idx(idx_c, idx_p)];
  if (old_value == value) return;
  data[idx(idx_c, idx_p)] = value;
  auto &c = cells_[idx_c];
  if (value) {
    c.plogp_sum += plogp_patterns_frequencies[idx_p];
    c.sum += patterns_frequencies[idx_p];
    c.nb_patterns++;
    is_impossible = false;
  } else {
    c.plogp_sum -= plogp_patterns_frequencies[idx_p];
    c.sum -= patterns_frequencies[idx_p];
    c.nb_patterns--;
    if (c.nb_patterns == 0) is_impossible = true;
  }
  c.sum = std::max(c.sum, 1e-300);
  c.log_sum = std::log(c.sum);
  c.entropy = c.log_sum - c.plogp_sum / c.sum;
  if (!is_decided(cell))
    entropy_heap_.emplace_back(c.entropy, idx_c);
}


int Wave::get_min_entropy(std::minstd_rand &gen) const noexcept {
  if (is_impossible)
    return WAVE_CONTRADICTION;

  auto heap_greater = [](const std::pair<double, unsigned> &a,
                        const std::pair<double, unsigned> &b) {
    return a.first > b.first;
  };

  if (entropy_heap_.empty()) {
    for (unsigned i = 0; i < size; ++i) {
      if (!is_decided(VertexId(static_cast<int>(i))))
        entropy_heap_.emplace_back(cells_[i].entropy, i);
    }
    if (entropy_heap_.empty()) return WAVE_ALL_DECIDED;
    std::make_heap(entropy_heap_.begin(), entropy_heap_.end(), heap_greater);
  }

  const double noise_max = (min_abs_half_plogp > 0 && std::isfinite(min_abs_half_plogp))
                               ? min_abs_half_plogp
                               : 0.0;
  std::uniform_real_distribution<> dis(0, noise_max);

  std::vector<unsigned> candidates;
  double min_entropy = std::numeric_limits<double>::infinity();

  while (!entropy_heap_.empty()) {
    std::pop_heap(entropy_heap_.begin(), entropy_heap_.end(), heap_greater);
    double e = entropy_heap_.back().first;
    unsigned i = entropy_heap_.back().second;
    entropy_heap_.pop_back();

    if (is_decided(VertexId(static_cast<int>(i)))) continue;
    double curr = cells_[i].entropy;
    if (curr != e) continue;

    if (candidates.empty()) {
      min_entropy = e;
      candidates.push_back(i);
    } else if (e <= min_entropy) {
      if (e < min_entropy) {
        for (unsigned c : candidates)
          entropy_heap_.emplace_back(cells_[c].entropy, c);
        std::make_heap(entropy_heap_.begin(), entropy_heap_.end(), heap_greater);
        candidates.clear();
        min_entropy = e;
      }
      candidates.push_back(i);
    } else {
      entropy_heap_.emplace_back(e, i);
      std::push_heap(entropy_heap_.begin(), entropy_heap_.end(), heap_greater);
      break;
    }
  }

  if (candidates.empty()) return WAVE_ALL_DECIDED;

  int argmin = static_cast<int>(candidates[0]);
  double min_noisy = min_entropy + dis(gen);
  for (unsigned c : candidates) {
    double noisy = cells_[c].entropy + dis(gen);
    if (noisy < min_noisy) {
      min_noisy = noisy;
      argmin = static_cast<int>(c);
    }
  }

  for (unsigned c : candidates) {
    if (static_cast<unsigned>(argmin) != c)
      entropy_heap_.emplace_back(cells_[c].entropy, c);
  }
  std::make_heap(entropy_heap_.begin(), entropy_heap_.end(), heap_greater);

  return argmin;
}

int Wave::get_max_entropy(std::minstd_rand &gen) const noexcept {
  if (is_impossible) return WAVE_CONTRADICTION;
  std::vector<unsigned> candidates;
  double max_entropy = -std::numeric_limits<double>::infinity();
  for (unsigned i = 0; i < size; ++i) {
    if (is_decided(VertexId(static_cast<int>(i)))) continue;
    double e = cells_[i].entropy;
    if (candidates.empty() || e > max_entropy) {
      candidates.clear();
      max_entropy = e;
      candidates.push_back(i);
    } else if (e == max_entropy) {
      candidates.push_back(i);
    }
  }
  if (candidates.empty()) return WAVE_ALL_DECIDED;
  std::uniform_int_distribution<unsigned> dis(0, static_cast<unsigned>(candidates.size() - 1));
  return static_cast<int>(candidates[dis(gen)]);
}

int Wave::get_mid_entropy(std::minstd_rand &gen) const noexcept {
  if (is_impossible) return WAVE_CONTRADICTION;
  std::vector<std::pair<double, unsigned>> undecided;
  undecided.reserve(size);
  for (unsigned i = 0; i < size; ++i) {
    if (is_decided(VertexId(static_cast<int>(i)))) continue;
    undecided.emplace_back(cells_[i].entropy, i);
  }
  if (undecided.empty()) return WAVE_ALL_DECIDED;
  if (undecided.size() == 1u) return static_cast<int>(undecided[0].second);
  std::sort(undecided.begin(), undecided.end(),
            [](const auto &a, const auto &b) { return a.first < b.first; });
  size_t mid = undecided.size() / 2;
  size_t band = std::max(size_t(1), undecided.size() / 4);
  size_t lo = (mid >= band) ? mid - band : 0;
  size_t hi = std::min(mid + band, undecided.size() - 1);
  std::uniform_int_distribution<size_t> dis(lo, hi);
  return static_cast<int>(undecided[dis(gen)].second);
}

int Wave::get_first_undecided_in_order() const noexcept {
  if (is_impossible) return WAVE_CONTRADICTION;
  for (unsigned i = 0; i < size; ++i) {
    if (!is_decided(VertexId(static_cast<int>(i)))) return static_cast<int>(i);
  }
  return WAVE_ALL_DECIDED;
}

int Wave::get_random_undecided(std::minstd_rand &gen) const noexcept {
  if (is_impossible) return WAVE_CONTRADICTION;
  std::vector<unsigned> undecided;
  undecided.reserve(size);
  for (unsigned i = 0; i < size; ++i) {
    if (!is_decided(VertexId(static_cast<int>(i)))) undecided.push_back(i);
  }
  if (undecided.empty()) return WAVE_ALL_DECIDED;
  std::uniform_int_distribution<size_t> dis(0, undecided.size() - 1);
  return static_cast<int>(undecided[dis(gen)]);
}

void Wave::copy_to(std::vector<CellEntropyState> &cells_out, std::vector<bool> &data_out,
                   bool &is_impossible_out) const noexcept {
  cells_out = cells_;
  data_out = data;
  is_impossible_out = is_impossible;
}

void Wave::restore_from(const std::vector<CellEntropyState> &cells_in,
                        const std::vector<bool> &data_in, bool is_impossible_in) noexcept {
  if (cells_in.size() == cells_.size() && data_in.size() == data.size()) {
    cells_ = cells_in;
    data = data_in;
    is_impossible = is_impossible_in;
    entropy_heap_.clear();
  }
}
