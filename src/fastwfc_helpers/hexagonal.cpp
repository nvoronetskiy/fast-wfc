#include "hexagonal.hpp"
#include <algorithm>
#include <vector>

namespace fastwfc_helpers {

Graph make_hexagonal_lattice(int rows, int cols, bool periodic) {
  Graph g;
  g.num_vertices = rows * cols;
  if (g.num_vertices <= 0) {
    g.vertex_offset = {0};
    return g;
  }

  auto vidx = [cols](int r, int c) { return r * cols + c; };

  const int dr[6] = {0, -1, -1, 0, 1, 1};
  const int dc_even[6] = {1, 0, -1, -1, -1, 0};
  const int dc_odd[6] = {1, 1, 0, -1, 0, 1};
  const int rev_dir[6] = {3, 4, 5, 0, 1, 2};

  g.vertex_offset.resize(g.num_vertices + 1);
  std::vector<int> edge_from;

  for (int r = 0; r < rows; ++r) {
    for (int c = 0; c < cols; ++c) {
      int v = vidx(r, c);
      g.vertex_offset[v] = static_cast<int>(g.edge_target.size());
      const int *dcol = (r % 2 == 0) ? dc_even : dc_odd;
      for (int d = 0; d < 6; ++d) {
        int r2 = r + dr[d];
        int c2 = c + dcol[d];
        if (periodic) {
          r2 = (r2 % rows + rows) % rows;
          c2 = (c2 % cols + cols) % cols;
        } else {
          if (r2 < 0 || r2 >= rows || c2 < 0 || c2 >= cols) continue;
        }
        int u = vidx(r2, c2);
        g.edge_target.push_back(u);
        g.edge_reverse.push_back(-1);
        g.edge_direction.push_back(d);
        g.edge_neighbor_direction.push_back(rev_dir[d]);
        edge_from.push_back(v);
      }
    }
  }
  g.vertex_offset[g.num_vertices] = static_cast<int>(g.edge_target.size());

  for (size_t i = 0; i < g.edge_target.size(); ++i) {
    int v = edge_from[i], u = g.edge_target[i];
    int d = g.edge_direction[i], rev_d = g.edge_neighbor_direction[i];
    for (int j = g.vertex_offset[u]; j < g.vertex_offset[u + 1]; ++j) {
      if (g.edge_target[static_cast<size_t>(j)] == v &&
          g.edge_direction[static_cast<size_t>(j)] == rev_d) {
        g.edge_reverse[i] = j;
        g.edge_reverse[static_cast<size_t>(j)] = static_cast<int>(i);
        break;
      }
    }
  }
  return g;
}

GraphPropagator::PropagatorState make_hex_chess_propagator() {
  return PropagatorBuilder(2, 6)
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(0), EdgeIndex(3))
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(1), EdgeIndex(4))
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(2), EdgeIndex(5))
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(3), EdgeIndex(0))
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(4), EdgeIndex(1))
      .add_symmetric(PatternId(0), PatternId(1), EdgeIndex(5), EdgeIndex(2))
      .build();
}

GraphPropagator::PropagatorState make_hex_fully_connected_propagator(unsigned n) {
  PropagatorBuilder b(n, 6);
  for (unsigned i = 0; i < n; ++i) {
    for (int d = 0; d < 6; ++d) {
      for (unsigned j = 0; j < n; ++j)
        b.add_rule(PatternId(i), EdgeIndex(d), PatternId(j));
    }
  }
  return b.build();
}

} // namespace fastwfc_helpers
