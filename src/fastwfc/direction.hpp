#ifndef FAST_WFC_DIRECTION_HPP_
#define FAST_WFC_DIRECTION_HPP_

/**
 * Direction indices 0..3 for quad grid: up, left, right, down.
 * Returns the opposite direction.
 */
constexpr unsigned get_opposite_direction(unsigned direction) noexcept {
  return 3 - direction;
}

#endif // FAST_WFC_DIRECTION_HPP_
