#!/usr/bin/env python3
"""
Analyze WFC output: entropy_match, unique patterns, diversity score, dominance.

Usage:
  python scripts/analyze_output.py <output_dir>
  python scripts/analyze_output.py _output/20260228_162709

Expects: result.json, propagator.json, source_metrics.json (optional).
"""

import json
import math
import sys
from pathlib import Path


def load_result(path: str) -> tuple[int, int, list[int]]:
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    return data["grid_h"], data["grid_w"], data["pattern_ids"]


def entropy_norm(grid_h: int, grid_w: int, pattern_ids: list[int], num_patterns: int) -> float:
    n = len(pattern_ids)
    if n == 0:
        return 0.0
    counts: dict[int, int] = {}
    for p in pattern_ids:
        counts[p] = counts.get(p, 0) + 1
    unique = len(counts)
    entropy = 0.0
    for c in counts.values():
        p_val = c / n
        entropy -= p_val * math.log2(p_val + 1e-300)
    max_ent = math.log2(min(unique, n) + 1)
    return entropy / max_ent if max_ent > 0 else 0.0


def diversity_score(grid_h: int, grid_w: int, pattern_ids: list[int], num_patterns: int) -> float:
    n = len(pattern_ids)
    if n == 0:
        return 0.0
    unique = len(set(pattern_ids))
    unique_frac = unique / max(1, num_patterns)
    counts: dict[int, int] = {}
    for p in pattern_ids:
        counts[p] = counts.get(p, 0) + 1
    entropy = 0.0
    for c in counts.values():
        p_val = c / n
        entropy -= p_val * math.log2(p_val + 1e-300)
    max_ent = math.log2(min(unique, n) + 1)
    entropy_norm_val = entropy / max_ent if max_ent > 0 else 0
    same_count = 0
    total_pairs = 0
    for row in range(grid_h):
        for col in range(grid_w):
            idx = row * grid_w + col
            p = pattern_ids[idx]
            if col + 1 < grid_w:
                total_pairs += 1
                if pattern_ids[idx + 1] == p:
                    same_count += 1
            if row + 1 < grid_h:
                total_pairs += 1
                if pattern_ids[idx + grid_w] == p:
                    same_count += 1
    adj_variation = 1.0 - (same_count / total_pairs) if total_pairs > 0 else 0
    run_lengths: list[int] = []
    for row in range(grid_h):
        col = 0
        while col < grid_w:
            idx = row * grid_w + col
            p = pattern_ids[idx]
            run = 1
            while col + run < grid_w and pattern_ids[idx + run] == p:
                run += 1
            run_lengths.append(run)
            col += run
    for col in range(grid_w):
        row = 0
        while row < grid_h:
            idx = row * grid_w + col
            p = pattern_ids[idx]
            run = 1
            while row + run < grid_h and pattern_ids[(row + run) * grid_w + col] == p:
                run += 1
            run_lengths.append(run)
            row += run
    avg_run = sum(run_lengths) / len(run_lengths) if run_lengths else 1.0
    run_score = 1.0 / (1.0 + avg_run)
    return 0.15 * unique_frac + 0.2 * entropy_norm_val + 0.45 * adj_variation + 0.2 * run_score


def main() -> int:
    if len(sys.argv) < 2:
        print("Usage: analyze_output.py <output_dir>")
        return 1
    out_dir = Path(sys.argv[1])
    if not out_dir.is_dir():
        print(f"Not a directory: {out_dir}")
        return 1
    result_path = out_dir / "result.json"
    prop_path = out_dir / "propagator.json"
    src_path = out_dir / "source_metrics.json"
    if not result_path.is_file():
        print(f"Missing: {result_path}")
        return 1
    if not prop_path.is_file():
        print(f"Missing: {prop_path}")
        return 1

    grid_h, grid_w, pattern_ids = load_result(str(result_path))
    with open(prop_path, encoding="utf-8") as f:
        prop = json.load(f)
    num_patterns = len(prop["propagator"])

    unique = len(set(pattern_ids))
    counts: dict[int, int] = {}
    for p in pattern_ids:
        counts[p] = counts.get(p, 0) + 1
    dominance_frac = max(counts.values()) / len(pattern_ids) if pattern_ids else 0
    out_ent_norm = entropy_norm(grid_h, grid_w, pattern_ids, num_patterns)
    score = diversity_score(grid_h, grid_w, pattern_ids, num_patterns)

    source_ent_norm = None
    if src_path.is_file():
        with open(src_path, encoding="utf-8") as f:
            sm = json.load(f)
        source_ent_norm = sm.get("source_entropy_norm")

    print("--- Analysis ---")
    print(f"  unique:     {unique}/{num_patterns}")
    print(f"  dominance:  {dominance_frac:.4f}")
    print(f"  ent_norm:   {out_ent_norm:.4f}")
    print(f"  div_score:  {score:.4f}")
    if source_ent_norm is not None:
        diff = out_ent_norm - source_ent_norm
        match = 1.0 - abs(diff)
        print(f"  src_ent:    {source_ent_norm:.4f}")
        print(f"  ent_diff:   {diff:+.4f}")
        print(f"  ent_match:  {match:.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
