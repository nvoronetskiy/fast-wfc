#pragma once

#include "types.hpp"
#include <cassert>
#include <stdexcept>
#include <vector>

/** Cache sentinel: not yet computed. */
constexpr int GRAPH_CACHE_NOT_COMPUTED = -2;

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

  mutable int cached_max_degree_ = GRAPH_CACHE_NOT_COMPUTED;
  mutable int cached_max_edge_direction_ = GRAPH_CACHE_NOT_COMPUTED;

  Graph() = default;
  Graph(const Graph &) = default;
  Graph &operator=(const Graph &) = default;
  Graph(Graph &&) = default;
  Graph &operator=(Graph &&) = default;

  int degree(VertexId v) const noexcept {
    assert(v.value >= 0 && v.value < num_vertices);
    return vertex_offset[static_cast<size_t>(v.value) + 1] -
           vertex_offset[static_cast<size_t>(v.value)];
  }
  /** Overload for int (delegates to degree(VertexId)). */
  int degree(int v) const noexcept { return degree(VertexId(v)); }

  int max_degree() const noexcept {
    if (cached_max_degree_ >= -1) return cached_max_degree_;
    int m = 0;
    for (int v = 0; v < num_vertices; ++v) {
      int d = degree(VertexId(v));
      if (d > m) m = d;
    }
    cached_max_degree_ = m;
    return m;
  }

  /** Max direction index used in edge_direction (propagator needs this many slots). */
  int max_edge_direction() const noexcept {
    if (cached_max_edge_direction_ >= -1) return cached_max_edge_direction_;
    int m = -1;
    for (int d : edge_direction)
      if (d > m) m = d;
    cached_max_edge_direction_ = m;
    return m;
  }

  /** Invalidate cached values after modifying graph fields. Do not modify Graph during WFC run. */
  void invalidate_cache() const noexcept {
    cached_max_degree_ = GRAPH_CACHE_NOT_COMPUTED;
    cached_max_edge_direction_ = GRAPH_CACHE_NOT_COMPUTED;
  }
};

/** Check edge_reverse, edge_neighbor_direction, and vertex_offset consistency. */
inline bool validate_graph_consistency(const Graph &g) noexcept {
  if (g.num_vertices <= 0) return true;
  if (g.vertex_offset.size() != static_cast<size_t>(g.num_vertices + 1))
    return false;
  const size_t n = g.edge_target.size();
  if (g.vertex_offset[static_cast<size_t>(g.num_vertices)] != static_cast<int>(n))
    return false;
  for (int v = 0; v < g.num_vertices; ++v) {
    if (g.vertex_offset[static_cast<size_t>(v)] > g.vertex_offset[static_cast<size_t>(v) + 1])
      return false;
  }
  if (g.edge_reverse.size() != n || g.edge_direction.size() != n ||
      g.edge_neighbor_direction.size() != n)
    return false;
  for (size_t i = 0; i < n; ++i) {
    int t = g.edge_target[i];
    if (t < 0 || t >= g.num_vertices) return false;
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
    if (num_vertices_ == 0) {
      g.vertex_offset = {0};
      return g;
    }
    if (edges_.empty()) {
      g.vertex_offset.resize(static_cast<size_t>(num_vertices_ + 1), 0);
      return g;
    }

    const size_t num_edges = edges_.size() * 2;
    g.edge_target.reserve(num_edges);
    g.edge_reverse.reserve(num_edges);
    g.edge_direction.reserve(num_edges);
    g.edge_neighbor_direction.reserve(num_edges);

    std::vector<std::vector<int>> out_edges(num_vertices_);
    for (const auto &e : edges_) {
      if (e.from < 0 || e.from >= num_vertices_ || e.to < 0 || e.to >= num_vertices_)
        throw std::invalid_argument("GraphBuilder::build: edge has invalid vertex index");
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

    {
      std::vector<int> out(perm.size());
      for (size_t i = 0; i < perm.size(); ++i)
        out[i] = g.edge_target[static_cast<size_t>(perm[i])];
      g.edge_target = std::move(out);
    }
    {
      std::vector<int> out(perm.size());
      for (size_t i = 0; i < perm.size(); ++i)
        out[i] = g.edge_direction[static_cast<size_t>(perm[i])];
      g.edge_direction = std::move(out);
    }
    {
      std::vector<int> out(perm.size());
      for (size_t i = 0; i < perm.size(); ++i)
        out[i] = g.edge_neighbor_direction[static_cast<size_t>(perm[i])];
      g.edge_neighbor_direction = std::move(out);
    }
    {
      std::vector<int> out(perm.size());
      for (size_t i = 0; i < perm.size(); ++i)
        out[i] = inv_perm[static_cast<size_t>(g.edge_reverse[static_cast<size_t>(perm[i])])];
      g.edge_reverse = std::move(out);
    }
    return g;
  }
};
