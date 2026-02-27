#ifndef FAST_WFC_GRAPH_HPP_
#define FAST_WFC_GRAPH_HPP_

#include "types.hpp"
#include <vector>

/**
 * Graph with flat storage (CSR-style) for cache-efficient neighbor iteration.
 * Copyable value type, no pointers.
 *
 * Graph concept (formal requirements for WFC):
 * - num_vertices: int, number of vertices
 * - vertex_offset[v]: start index of v's edges in edge arrays
 * - degree(v): vertex_offset[v+1] - vertex_offset[v]
 * - max_degree(): max over degree(v) for all v
 * - For each edge i from v: edge_target[i]=u, edge_direction[i]=local dir at v,
 *   edge_neighbor_direction[i]=local dir at u, edge_reverse[i]=index of reverse edge
 * - validate_graph_consistency(g): edge_reverse must be involutory (rev(rev(i))=i)
 */
struct Graph {
  int num_vertices = 0;
  std::vector<int> edge_target;
  std::vector<int> edge_reverse;
  std::vector<int> edge_direction;
  std::vector<int> edge_neighbor_direction;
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
};

/** Check edge_reverse and edge_neighbor_direction consistency. */
inline bool validate_graph_consistency(const Graph &g) noexcept {
  if (g.num_vertices <= 0) return true;
  if (g.vertex_offset.size() != static_cast<size_t>(g.num_vertices + 1))
    return false;
  const size_t n = g.edge_target.size();
  if (g.edge_reverse.size() != n || g.edge_direction.size() != n ||
      g.edge_neighbor_direction.size() != n)
    return false;
  for (size_t i = 0; i < n; ++i) {
    int rev = g.edge_reverse[i];
    if (rev < 0 || rev >= static_cast<int>(n)) return false;
    if (g.edge_reverse[static_cast<size_t>(rev)] != static_cast<int>(i))
      return false;
  }
  return true;
}

/** Edge record for GraphBuilder. */
struct GraphBuilderEdge {
  int from, to, dir_from, dir_to;
};

/**
 * Step-by-step graph builder for arbitrary graphs.
 * Add vertices, then edges. build() produces a Graph with CSR layout.
 */
class GraphBuilder {
  int num_vertices_ = 0;
  std::vector<GraphBuilderEdge> edges_;

public:
  GraphBuilder() = default;

  VertexId add_vertex() { return VertexId(num_vertices_++); }

  /** Add bidirectional edge v-u. dir_v = direction from v, dir_u = from u. */
  GraphBuilder &add_edge(VertexId v, VertexId u, EdgeIndex dir_v, EdgeIndex dir_u) {
    edges_.push_back({v.value, u.value, dir_v.value, dir_u.value});
    return *this;
  }

  Graph build() {
    Graph g;
    g.num_vertices = num_vertices_;
    if (num_vertices_ == 0) return g;

    std::vector<std::vector<int>> out_edges(num_vertices_);
    for (const auto &e : edges_) {
      if (e.from < 0 || e.from >= num_vertices_ || e.to < 0 || e.to >= num_vertices_) continue;
      int idx = static_cast<int>(g.edge_target.size());
      g.edge_target.push_back(e.to);
      g.edge_direction.push_back(e.dir_from);
      g.edge_neighbor_direction.push_back(e.dir_to);
      g.edge_reverse.push_back(idx + 1);

      g.edge_target.push_back(e.from);
      g.edge_direction.push_back(e.dir_to);
      g.edge_neighbor_direction.push_back(e.dir_from);
      g.edge_reverse.push_back(idx);

      out_edges[static_cast<size_t>(e.from)].push_back(idx);
      out_edges[static_cast<size_t>(e.to)].push_back(idx + 1);
    }

    g.vertex_offset.resize(static_cast<size_t>(num_vertices_ + 1));
    int pos = 0;
    for (int v = 0; v < num_vertices_; ++v) {
      g.vertex_offset[static_cast<size_t>(v)] = pos;
      pos += static_cast<int>(out_edges[static_cast<size_t>(v)].size());
    }
    g.vertex_offset[static_cast<size_t>(num_vertices_)] = pos;

    std::vector<int> perm(static_cast<size_t>(pos));
    pos = 0;
    for (int v = 0; v < num_vertices_; ++v) {
      for (int loc : out_edges[static_cast<size_t>(v)])
        perm[static_cast<size_t>(pos++)] = loc;
    }

    std::vector<int> inv_perm(perm.size());
    for (size_t i = 0; i < perm.size(); ++i)
      inv_perm[static_cast<size_t>(perm[i])] = static_cast<int>(i);

    Graph g2;
    g2.num_vertices = num_vertices_;
    g2.vertex_offset = g.vertex_offset;
    g2.edge_target.resize(perm.size());
    g2.edge_reverse.resize(perm.size());
    g2.edge_direction.resize(perm.size());
    g2.edge_neighbor_direction.resize(perm.size());
    for (size_t i = 0; i < perm.size(); ++i) {
      int loc = perm[i];
      g2.edge_target[i] = g.edge_target[static_cast<size_t>(loc)];
      g2.edge_direction[i] = g.edge_direction[static_cast<size_t>(loc)];
      g2.edge_neighbor_direction[i] = g.edge_neighbor_direction[static_cast<size_t>(loc)];
      int r = g.edge_reverse[static_cast<size_t>(loc)];
      g2.edge_reverse[i] = inv_perm[static_cast<size_t>(r)];
    }
    return g2;
  }
};

/**
 * Create rectangular 2D lattice (quad grid).
 * Vertices row-major: (y,x) = y * width + x.
 * Edge order: up(0), left(1), right(2), down(3).
 */
inline Graph make_rectangular_lattice(int height, int width, bool periodic) {
  Graph g;
  g.num_vertices = height * width;
  const int dx[] = {0, -1, 1, 0};
  const int dy[] = {-1, 0, 0, 1};
  g.vertex_offset.resize(g.num_vertices + 1);
  std::vector<int> edge_from;

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      int v = y * width + x;
      g.vertex_offset[v] = static_cast<int>(g.edge_target.size());
      for (int d = 0; d < 4; ++d) {
        int y2 = y + dy[d], x2 = x + dx[d];
        if (periodic) {
          y2 = (y2 + height) % height;
          x2 = (x2 + width) % width;
        } else {
          if (y2 < 0 || y2 >= height || x2 < 0 || x2 >= width) continue;
        }
        int u = y2 * width + x2;
        g.edge_target.push_back(u);
        g.edge_reverse.push_back(-1);
        g.edge_direction.push_back(d);
        g.edge_neighbor_direction.push_back(3 - d);
        edge_from.push_back(v);
      }
    }
  }
  g.vertex_offset[g.num_vertices] = static_cast<int>(g.edge_target.size());

  for (size_t i = 0; i < g.edge_target.size(); ++i) {
    int v = edge_from[i], u = g.edge_target[i];
    int d = g.edge_direction[i], rev_d = 3 - d;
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

#endif // FAST_WFC_GRAPH_HPP_
