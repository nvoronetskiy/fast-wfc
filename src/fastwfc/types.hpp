#ifndef FAST_WFC_TYPES_HPP_
#define FAST_WFC_TYPES_HPP_

#include <cstddef>

/** Strong type for vertex index. */
struct VertexId {
  int value;
  constexpr explicit VertexId(int v = 0) noexcept : value(v) {}
  constexpr operator int() const noexcept { return value; }
};

/** Strong type for pattern index. */
struct PatternId {
  unsigned value;
  constexpr explicit PatternId(unsigned p = 0) noexcept : value(p) {}
  constexpr operator unsigned() const noexcept { return value; }
};

/** Strong type for edge direction index (local to vertex). */
struct EdgeIndex {
  int value;
  constexpr explicit EdgeIndex(int e = 0) noexcept : value(e) {}
  constexpr operator int() const noexcept { return value; }
};

#endif // FAST_WFC_TYPES_HPP_
