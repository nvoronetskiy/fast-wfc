#ifndef FAST_WFC_UTILS_ARRAY2D_HPP_
#define FAST_WFC_UTILS_ARRAY2D_HPP_

#include "assert.h"
#include <vector>

/**
 * Represent a 2D array.
 * The 2D array is stored in a single array, to improve cache usage.
 */
template <typename T> class Array2D {

public:
  /**
   * Height and width of the 2D array.
   */
  std::size_t height;
  std::size_t width;

  /**
   * The array containing the data of the 2D array.
   */
  std::vector<T> data;

  /**
   * Build a 2D array given its height and width.
   * All the array elements are initialized to default value.
   */
  Array2D(std::size_t height, std::size_t width) noexcept
      : height(height), width(width), data(width * height) {}

  /**
   * Build a 2D array given its height and width.
   * All the array elements are initialized to value.
   */
  Array2D(std::size_t height, std::size_t width, T value) noexcept
      : height(height), width(width), data(width * height, value) {}

  /**
   * Return a const reference to the element in the i-th line and j-th column.
   * i must be lower than height and j lower than width.
   */
  const T &get(std::size_t i, std::size_t j) const noexcept {
    assert(i < height && j < width);
    return data[j + i * width];
  }

  /**
   * Return a reference to the element in the i-th line and j-th column.
   * i must be lower than height and j lower than width.
   */
  T &get(std::size_t i, std::size_t j) noexcept {
    assert(i < height && j < width);
    return data[j + i * width];
  }

  /**
   * Check if two 2D arrays are equals.
   */
  bool operator==(const Array2D<T> &a) const noexcept {
    if (height != a.height || width != a.width) {
      return false;
    }

    for (std::size_t i = 0; i < data.size(); i++) {
      if (a.data[i] != data[i]) {
        return false;
      }
    }
    return true;
  }
};

#endif // FAST_WFC_UTILS_ARRAY2D_HPP_
