#!/usr/bin/env python3
"""
Analyze propagator (adjacency matrix) - Option 1 diagnostic.

Shows: neighbor counts per pattern, which patterns are "hubs" (most neighbors),
which are rare (few neighbors), distribution.
"""

import json
import sys
from collections import Counter


def load(path: str) -> list:
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    return data["propagator"]


def main() -> int:
    if len(sys.argv) < 2:
        print("Usage: analyze_propagator.py <propagator.json>")
        return 1
    prop = load(sys.argv[1])
    n = len(prop)
    dir_names = ["up", "left", "right", "down"]

    # Per-pattern: total unique neighbors across all directions
    total_neighbors = []
    per_dir = []
    for p in range(n):
        all_nb = set()
        dir_counts = []
        for d in range(4):
            nb = set(prop[p][d])
            dir_counts.append(len(nb))
            all_nb |= nb
        total_neighbors.append(len(all_nb))
        per_dir.append(dir_counts)

    print(f"Patterns: {n}")
    print()

    # Distribution of total neighbor count
    cnt = Counter(total_neighbors)
    print("Total unique neighbors per pattern (distribution):")
    for k in sorted(cnt.keys()):
        print(f"  {k} neighbors: {cnt[k]} patterns")
    print()

    # Top-5 "hubs" (most neighbors)
    by_total = sorted(enumerate(total_neighbors), key=lambda x: -x[1])
    print("Top 5 hubs (most unique neighbors):")
    for i, (pat, tot) in enumerate(by_total[:5]):
        d = per_dir[pat]
        print(f"  pattern {pat}: {tot} unique, per dir: {d}")
    print()

    # Bottom-5 (fewest neighbors)
    print("Bottom 5 (fewest unique neighbors):")
    for i, (pat, tot) in enumerate(by_total[-5:]):
        d = per_dir[pat]
        print(f"  pattern {pat}: {tot} unique, per dir: {d}")
    print()

    # Self-loops: can pattern be its own neighbor?
    self_compat = []
    for p in range(n):
        for d in range(4):
            if p in prop[p][d]:
                self_compat.append((p, total_neighbors[p]))
                break
    print(f"Patterns that can be their own neighbor (in at least one dir): {len(self_compat)}")
    if self_compat:
        print("  (pattern_id, neighbor_count):", sorted(self_compat, key=lambda x: -x[1])[:10])
    print()

    # Min per-direction (patterns with 0 neighbors in some direction = boundary-only)
    zero_dir = sum(1 for p in range(n) if any(len(prop[p][d]) == 0 for d in range(4)))
    print(f"Patterns with 0 allowed neighbors in some direction: {zero_dir}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
