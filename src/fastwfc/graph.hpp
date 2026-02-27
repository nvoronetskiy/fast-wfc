#ifndef FAST_WFC_GRAPH_HPP_
#define FAST_WFC_GRAPH_HPP_

#include <vector>

/**
 * Graph with flat storage (CSR-style) for cache-efficient neighbor iteration.
 * Copyable value type, no pointers.
 */
struct Graph {
  int num_vertices = 0;
  /** edge_target[i] = target vertex of i-th edge */
  std::vector<int> edge_target;
  /** edge_reverse[i] = index of reverse edge at target vertex */
  std::vector<int> edge_reverse;
  /** edge_direction[i] = direction index for propagator (0=up,1=left,2=right,3=down for quad) */
  std::vector<int> edge_direction;
  /** vertex_offset[v]..vertex_offset[v+1) = edge indices for vertex v */
  std::vector<int> vertex_offset;

  Graph() = default;
  Graph(const Graph &) = default;
  Graph &operator=(const Graph &) = default;
  Graph(Graph &&) = default;
  Graph &operator=(Graph &&) = default;

  int degree(int v) const noexcept {
    return vertex_offset[v + 1] - vertex_offset[v];
  }

  int max_degree() const noexcept {
    int m = 0;
    for (int v = 0; v < num_vertices; ++v) {
      int d = degree(v);
      if (d > m) m = d;
    }
    return m;
  }

  /** Iterate neighbors of v: for (int i = offset(v); i < offset(v+1); ++i) { u = edge_target[i]; rev = edge_reverse[i]; } */
};

/**
 * Create a rectangular 2D lattice (quad grid) on the plane.
 * Vertices are ordered row-major: vertex (y,x) = y * width + x.
 * Edge order per vertex: up(0), left(1), right(2), down(3) — same as direction.hpp.
 */
inline Graph make_rectangular_lattice(int height, int width, bool periodic) {
  Graph g;
  g.num_vertices = height * width;

  const int dx[] = {0, -1, 1, 0};
  const int dy[] = {-1, 0, 0, 1};

  g.vertex_offset.resize(g.num_vertices + 1);
  int edge_count = 0;

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      int v = y * width + x;
      g.vertex_offset[v] = edge_count;
      for (int d = 0; d < 4; ++d) {
        int y2 = y + dy[d];
        int x2 = x + dx[d];
        if (periodic) {
          y2 = (y2 + height) % height;
          x2 = (x2 + width) % width;
        } else {
          if (y2 < 0 || y2 >= height || x2 < 0 || x2 >= width) continue;
        }
        int u = y2 * width + x2;
        int rev = 3 - d;
        g.edge_target.push_back(u);
        g.edge_reverse.push_back(rev);
        g.edge_direction.push_back(d);
        ++edge_count;
      }
    }
  }
  g.vertex_offset[g.num_vertices] = edge_count;
  return g;
}

#endif // FAST_WFC_GRAPH_HPP_
