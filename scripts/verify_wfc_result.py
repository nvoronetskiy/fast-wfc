#!/usr/bin/env python3
"""
Verify WFC result against propagator (adjacency matrix).

Usage:
  python scripts/verify_wfc_result.py <propagator.json> <result.json>

Checks: for each cell (i,j) and each neighbor direction, is the neighbor
pattern allowed by the propagator? Reports violations with position,
direction, pattern_a, pattern_b, and reason.
"""

import json
import sys
from typing import List, Set, Tuple


def load_propagator(path: str) -> List[List[List[int]]]:
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    return data["propagator"]


def load_result(path: str) -> Tuple[int, int, List[int]]:
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    return data["grid_h"], data["grid_w"], data["pattern_ids"]


DIR_NAMES = ["up", "left", "right", "down"]
# (dy, dx) for each direction: up(-1,0), left(0,-1), right(0,1), down(1,0)
DIR_DELTA = [(-1, 0), (0, -1), (0, 1), (1, 0)]


def verify(
    propagator: List[List[List[int]]], grid_h: int, grid_w: int, pattern_ids: List[int]
) -> List[dict]:
    """Return list of violations."""
    violations = []
    if len(pattern_ids) != grid_h * grid_w:
        violations.append(
            {
                "reason": "size_mismatch",
                "message": f"pattern_ids length {len(pattern_ids)} != grid_h*grid_w {grid_h * grid_w}",
            }
        )
        return violations

    num_patterns = len(propagator)
    for row in range(grid_h):
        for col in range(grid_w):
            idx = row * grid_w + col
            pat_a = pattern_ids[idx]
            if pat_a >= num_patterns:
                violations.append(
                    {
                        "position": (row, col),
                        "reason": "invalid_pattern",
                        "pattern": pat_a,
                        "message": f"pattern_id {pat_a} >= num_patterns {num_patterns}",
                    }
                )
                continue
            for d, (dy, dx) in enumerate(DIR_DELTA):
                row2 = row + dy
                col2 = col + dx
                if row2 < 0 or row2 >= grid_h or col2 < 0 or col2 >= grid_w:
                    continue
                idx2 = row2 * grid_w + col2
                pat_b = pattern_ids[idx2]
                if pat_b >= num_patterns:
                    violations.append(
                        {
                            "position": (row, col),
                            "neighbor": (row2, col2),
                            "direction": d,
                            "dir_name": DIR_NAMES[d],
                            "reason": "invalid_neighbor",
                            "pattern_a": pat_a,
                            "pattern_b": pat_b,
                            "message": f"neighbor pattern_id {pat_b} >= num_patterns {num_patterns}",
                        }
                    )
                    continue
                allowed: Set[int] = set(propagator[pat_a][d])
                if pat_b not in allowed:
                    violations.append(
                        {
                            "position": (row, col),
                            "neighbor": (row2, col2),
                            "direction": d,
                            "dir_name": DIR_NAMES[d],
                            "reason": "adjacency_violation",
                            "pattern_a": pat_a,
                            "pattern_b": pat_b,
                            "allowed_count": len(allowed),
                            "message": f"pattern {pat_a} cannot have pattern {pat_b} as {DIR_NAMES[d]} neighbor (allowed: {sorted(allowed)[:10]}{'...' if len(allowed) > 10 else ''})",
                        }
                    )
    return violations


def main() -> int:
    if len(sys.argv) < 3:
        print("Usage: verify_wfc_result.py <propagator.json> <result.json>")
        return 1
    prop_path = sys.argv[1]
    result_path = sys.argv[2]

    propagator = load_propagator(prop_path)
    grid_h, grid_w, pattern_ids = load_result(result_path)

    print(f"Propagator: {len(propagator)} patterns")
    print(f"Result: {grid_h}x{grid_w} = {len(pattern_ids)} cells")

    violations = verify(propagator, grid_h, grid_w, pattern_ids)

    if not violations:
        print("PASS: All adjacencies satisfy propagator.")
        return 0

    print(f"\nFAIL: {len(violations)} violation(s):\n")
    for i, v in enumerate(violations[:50], 1):
        print(f"  [{i}] {v.get('message', v)}")
        if "position" in v:
            print(f"      at {v['position']}", end="")
            if "neighbor" in v:
                print(f" -> {v['neighbor']} ({v.get('dir_name', '')})", end="")
            print()
    if len(violations) > 50:
        print(f"  ... and {len(violations) - 50} more")
    return 1


if __name__ == "__main__":
    sys.exit(main())
