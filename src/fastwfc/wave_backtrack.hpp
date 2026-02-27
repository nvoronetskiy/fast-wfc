#pragma once

#include "graph_propagator.hpp"
#include "types.hpp"
#include "wave.hpp"
#include <immer/flex_vector.hpp>
#include <immer/vector.hpp>
#include <cstdint>
#include <cstddef>

/**
 * Persistent snapshot for WFC backtracking using immer.
 * Stores Wave state (cells, data) and GraphPropagator compatible counts.
 * Cheap copy via structural sharing.
 */
struct BacktrackSnapshot {
  immer::vector<CellEntropyState> cells;
  immer::flex_vector<bool> data;
  bool is_impossible = false;
  immer::vector<std::uint16_t> compatible;

  bool empty() const noexcept {
    return cells.empty();
  }
};

/** Create snapshot from current Wave and GraphPropagator state. */
BacktrackSnapshot make_backtrack_snapshot(const Wave &wave,
                                         const GraphPropagator &propagator);

/** Restore Wave and GraphPropagator from snapshot. */
void restore_backtrack_snapshot(Wave &wave, GraphPropagator &propagator,
                               const BacktrackSnapshot &snapshot);
