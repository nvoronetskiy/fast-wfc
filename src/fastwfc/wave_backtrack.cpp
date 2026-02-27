#include "wave_backtrack.hpp"

BacktrackSnapshot make_backtrack_snapshot(const Wave &wave,
                                         const GraphPropagator &propagator) {
  BacktrackSnapshot snap;
  std::vector<CellEntropyState> cells;
  std::vector<bool> data;
  bool is_imp = false;
  wave.copy_to(cells, data, is_imp);

  std::vector<std::uint16_t> compat;
  propagator.copy_compatible_to(compat);

  snap.cells = immer::vector<CellEntropyState>(cells.begin(), cells.end());
  snap.data = immer::flex_vector<bool>(data.begin(), data.end());
  snap.is_impossible = is_imp;
  snap.compatible = immer::vector<std::uint16_t>(compat.begin(), compat.end());
  return snap;
}

void restore_backtrack_snapshot(Wave &wave, GraphPropagator &propagator,
                               const BacktrackSnapshot &snapshot) {
  if (snapshot.empty()) return;
  std::vector<CellEntropyState> cells(snapshot.cells.begin(), snapshot.cells.end());
  std::vector<bool> data(snapshot.data.begin(), snapshot.data.end());
  wave.restore_from(cells, data, snapshot.is_impossible);

  std::vector<std::uint16_t> compat(snapshot.compatible.begin(),
                                    snapshot.compatible.end());
  propagator.restore_compatible_from(compat);
}
