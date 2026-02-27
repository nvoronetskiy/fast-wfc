#pragma once

#include "fastwfc/graph.hpp"
#include "fastwfc/graph_propagator.hpp"
#include "fastwfc/propagator_builder.hpp"
#include "fastwfc/types.hpp"
#include <vector>

namespace fastwfc_helpers {

/**
 * Create hexagonal lattice (flat-top, odd-r offset).
 * Rows and cols; vertex index = row * cols + col.
 * Directions: 0=E, 1=NE, 2=NW, 3=W, 4=SW, 5=SE (clockwise from East).
 */
Graph make_hexagonal_lattice(int rows, int cols, bool periodic);

/** Hex chess: 2 patterns, alternating (each only next to the other). */
GraphPropagator::PropagatorState make_hex_chess_propagator();

/** Hex fully connected: every pattern allows every pattern. */
GraphPropagator::PropagatorState make_hex_fully_connected_propagator(unsigned n);

} // namespace fastwfc_helpers
