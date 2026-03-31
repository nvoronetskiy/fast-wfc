#!/usr/bin/env python3
"""
Sensitivity analysis for WFC diversity parameters. Fixed seed, one-parameter-at-a-time (OAT).
Outputs: score + per-metric breakdown (unique, entropy, adj_variation, avg_run, dominance)
to understand which params affect what, in what ranges.

Usage:
  python scripts/sensitivity_diversity.py [image] [--tiled] [--tiles SRC_X SRC_Y OUT_X OUT_Y]
  python scripts/sensitivity_diversity.py samples/ref-0.png --tiled --tiles 24 24 48 48

Output: stdout table, sensitivity.csv, summary.txt (human-readable interpretation)
"""

import argparse
import csv
import json
import math
import os
import sys
from datetime import datetime
from pathlib import Path
from subprocess import TimeoutExpired

# Import from tune_diversity to reuse WFC runner
from tune_diversity import load_result, run_wfc


def diversity_metrics(
    grid_h: int, grid_w: int, pattern_ids: list[int], num_patterns: int
) -> dict:
    """
    Full breakdown of diversity metrics. Returns dict with:
    score, unique, unique_frac, entropy, entropy_norm, adj_variation,
    avg_run, run_score, max_pattern_count, dominance_frac
    """
    n = len(pattern_ids)
    if n == 0:
        return {
            "score": 0.0,
            "unique": 0,
            "unique_frac": 0.0,
            "entropy": 0.0,
            "entropy_norm": 0.0,
            "adj_variation": 0.0,
            "avg_run": 1.0,
            "run_score": 0.5,
            "max_pattern_count": 0,
            "dominance_frac": 0.0,
        }

    unique = len(set(pattern_ids))
    unique_frac = unique / max(1, num_patterns)

    counts: dict[int, int] = {}
    for p in pattern_ids:
        counts[p] = counts.get(p, 0) + 1

    entropy = 0.0
    for c in counts.values():
        p = c / n
        entropy -= p * math.log2(p + 1e-300)
    max_entropy = math.log2(min(unique, n) + 1)
    entropy_norm = entropy / max_entropy if max_entropy > 0 else 0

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

    max_pattern_count = max(counts.values()) if counts else 0
    dominance_frac = max_pattern_count / n if n > 0 else 0.0

    score = 0.15 * unique_frac + 0.2 * entropy_norm + 0.45 * adj_variation + 0.2 * run_score

    return {
        "score": score,
        "unique": unique,
        "unique_frac": unique_frac,
        "entropy": entropy,
        "entropy_norm": entropy_norm,
        "adj_variation": adj_variation,
        "avg_run": avg_run,
        "run_score": run_score,
        "max_pattern_count": max_pattern_count,
        "dominance_frac": dominance_frac,
    }


# Baseline and param sweeps (OAT: one at a time)
BASELINE = {
    "div_penalty": 0.4,
    "max_entropy_prob": 0.6,
    "diverse": False,
    "mid_entropy": False,
    "freq_uniform": False,
}

PARAM_SWEEPS: dict[str, list] = {
    "div_penalty": [0.2, 0.4, 0.6, 0.8, 1.0, 1.2],
    "max_entropy_prob": [0.4, 0.5, 0.6, 0.7, 0.85, 0.95],
    "diverse": [False, True],
    "mid_entropy": [False, True],
    "freq_uniform": [False, True],
}

PARAM_SWEEPS_QUICK: dict[str, list] = {
    "div_penalty": [0.2, 0.6, 1.2],
    "hub_penalty": [0.5, 2.0, 10.0],
    "rarity_boost": [2.0, 10.0, 30.0],
    "max_entropy_prob": [0.4, 0.6, 0.95],
    "diverse": [False, True],
    "mid_entropy": [False, True],
    "freq_uniform": [False, True],
}

METRIC_NAMES = [
    "score",
    "unique",
    "unique_frac",
    "entropy",
    "entropy_norm",
    "adj_variation",
    "avg_run",
    "run_score",
    "max_pattern_count",
    "dominance_frac",
    "entropy_diff",
    "entropy_match",
]


def compute_summary(rows: list[dict]) -> list[str]:
    """Human-readable interpretation of which params affect which metrics."""
    lines: list[str] = []
    lines.append("=" * 60)
    lines.append("SUMMARY: Parameter influence on diversity metrics")
    lines.append("=" * 60)
    lines.append("")
    lines.append("Metrics: unique=distinct patterns used, adj_var=neighbors differ,")
    lines.append("  avg_run=avg same-pattern run length, dominance=frac of most-used pattern")
    lines.append("  entropy_diff=output_entropy_norm - source_entropy_norm (goal: near 0)")
    lines.append("  entropy_match=1-|entropy_diff| (goal: maximize, 1=perfect match)")
    lines.append("")

    # Group by param
    by_param: dict[str, list[dict]] = {}
    for r in rows:
        p = r["param"]
        if p not in by_param:
            by_param[p] = []
        by_param[p].append(r)

    for param, param_rows in by_param.items():
        if not param_rows:
            continue
        lines.append(f"--- {param} ---")
        scores = [r["score"] for r in param_rows]
        score_min, score_max = min(scores), max(scores)
        score_delta = score_max - score_min

        # Effect strength
        if score_delta < 0.001:
            effect = "negligible"
        elif score_delta < 0.005:
            effect = "weak"
        elif score_delta < 0.02:
            effect = "moderate"
        else:
            effect = "strong"
        lines.append(f"  effect: {effect} (score delta={score_delta:.4f})")
        lines.append(f"  score: {score_min:.4f} .. {score_max:.4f}")

        best_row = max(param_rows, key=lambda r: r["score"])
        lines.append(f"  best value: {best_row['value']} (score={best_row['score']:.4f})")

        # Best for entropy_match (closest to source)
        if "entropy_match" in param_rows[0] and not math.isnan(param_rows[0].get("entropy_match", float("nan"))):
            best_ent = max(param_rows, key=lambda r: r.get("entropy_match", -1))
            lines.append(f"  best for entropy_match: {best_ent['value']} (ent_match={best_ent.get('entropy_match', 0):.4f}, ent_diff={best_ent.get('entropy_diff', 0):+.4f})")

        for m in ["unique", "adj_variation", "dominance_frac", "avg_run", "entropy_diff", "entropy_match"]:
            vals = [r.get(m) for r in param_rows if m in r]
            if not vals:
                continue
            valid = [v for v in vals if isinstance(v, (int, float)) and not math.isnan(v)]
            if not valid:
                continue
            if isinstance(valid[0], float):
                d = max(valid) - min(valid)
                lines.append(f"  {m}: {min(valid):.4f} .. {max(valid):.4f} (delta={d:.4f})")
            else:
                lines.append(f"  {m}: {min(valid)} .. {max(valid)}")
        lines.append("")

    return lines


def main() -> int:
    ap = argparse.ArgumentParser(
        description="Sensitivity analysis: which WFC params affect diversity (fixed seed, OAT)"
    )
    ap.add_argument("image", nargs="?", default="samples/ref-0.png")
    ap.add_argument("--tiled", action="store_true")
    ap.add_argument(
        "--tiles",
        type=int,
        nargs=4,
        default=[24, 24, 48, 48],
        metavar=("SRC_X", "SRC_Y", "OUT_X", "OUT_Y"),
    )
    ap.add_argument("--seed", type=int, default=12345, help="Fixed seed for reproducibility")
    ap.add_argument("--wfc-exe", default=None)
    ap.add_argument(
        "--output-dir",
        default=None,
        help="Session dir (default: _output/sensitivity/YYYYMMDD_HHMMSS)",
    )
    ap.add_argument(
        "--params",
        nargs="+",
        default=None,
        help="Params to sweep (default: all). E.g. div_penalty rarity_boost",
    )
    ap.add_argument(
        "--quick",
        action="store_true",
        help="Fewer values per param (3 instead of 6) for faster run",
    )
    ap.add_argument(
        "--timeout",
        type=int,
        default=180,
        help="Seconds per WFC run (diverse mode can be slow, default 180)",
    )
    args = ap.parse_args()

    script_dir = Path(__file__).resolve().parent
    repo = script_dir.parent
    if args.wfc_exe:
        wfc_exe = args.wfc_exe
    else:
        candidates = [
            repo / "build" / "bin" / "Debug" / "wfc_debug.exe",
            repo / "build" / "bin" / "Release" / "wfc_debug.exe",
            repo / "build" / "bin" / "wfc_debug.exe",
        ]
        wfc_exe = None
        for c in candidates:
            if c.is_file():
                wfc_exe = str(c)
                break
        if not wfc_exe:
            print("wfc_debug not found. Build first or pass --wfc-exe")
            return 1

    image_path = repo / args.image if not os.path.isabs(args.image) else args.image
    if not image_path.is_file():
        print(f"Image not found: {image_path}")
        return 1

    if args.output_dir:
        session_dir = Path(args.output_dir).resolve()
    else:
        stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        session_dir = (repo / "_output" / "sensitivity" / stamp).resolve()
    session_dir.mkdir(parents=True, exist_ok=True)

    out_tiles_x, out_tiles_y = args.tiles[2], args.tiles[3]
    tiles = (args.tiles[0], args.tiles[1], out_tiles_x, out_tiles_y)

    params_to_sweep = args.params or list(PARAM_SWEEPS.keys())
    sweeps = PARAM_SWEEPS_QUICK if args.quick else PARAM_SWEEPS
    for p in params_to_sweep:
        if p not in sweeps:
            print(f"Unknown param: {p}. Available: {list(sweeps.keys())}")
            return 1

    print(f"Sensitivity analysis (seed={args.seed} fixed, quick={args.quick})")
    print(f"Session: {session_dir}")
    print(f"Params: {params_to_sweep}")
    print("")

    rows: list[dict] = []
    run_idx = 0
    source_entropy_norm: float | None = None  # Reference from source image

    for param in params_to_sweep:
        values = sweeps[param]
        print(f"  {param}: ", end="", flush=True)
        for val in values:
            run_idx += 1
            pass_dir = session_dir / "runs" / f"{run_idx:03d}_{param}_{val}"
            pass_dir.mkdir(parents=True, exist_ok=True)

            params = BASELINE.copy()
            params[param] = val

            try:
                ok, result_path = run_wfc(
                    wfc_exe,
                    str(image_path),
                    str(pass_dir),
                    args.tiled,
                    tiles,
                    params["div_penalty"],
                    params["max_entropy_prob"],
                    params["diverse"],
                    params["mid_entropy"],
                    False,  # animate
                    args.seed,
                    params["freq_uniform"],
                    3,
                    timeout=args.timeout,
                )
            except TimeoutExpired:
                ok, result_path = False, None
            if not ok or not result_path:
                print("x", end="", flush=True)
                rows.append(
                    {
                        "param": param,
                        "value": val,
                        "score": -1.0,
                        "unique": -1,
                        "unique_frac": -1.0,
                        "entropy": -1.0,
                        "entropy_norm": -1.0,
                        "adj_variation": -1.0,
                        "avg_run": -1.0,
                        "run_score": -1.0,
                        "max_pattern_count": -1,
                        "dominance_frac": -1.0,
                        "entropy_diff": float("nan"),
                        "entropy_match": float("nan"),
                    }
                )
                continue

            grid_h, grid_w, pattern_ids = load_result(result_path)
            prop_path = pass_dir / "propagator.json"
            src_metrics_path = pass_dir / "source_metrics.json"
            num_patterns = max(pattern_ids) + 1
            if prop_path.is_file():
                with open(prop_path, encoding="utf-8") as f:
                    prop = json.load(f)
                num_patterns = len(prop["propagator"])
            else:
                num_patterns = max(pattern_ids) + 1

            if source_entropy_norm is None and src_metrics_path.is_file():
                with open(src_metrics_path, encoding="utf-8") as f:
                    sm = json.load(f)
                source_entropy_norm = sm.get("source_entropy_norm")
                if source_entropy_norm is not None:
                    print(f"\n  [ref: src_ent_norm={source_entropy_norm:.3f}] ", end="", flush=True)

            m = diversity_metrics(grid_h, grid_w, pattern_ids, num_patterns)
            m["param"] = param
            m["value"] = val
            if source_entropy_norm is not None:
                m["entropy_diff"] = m["entropy_norm"] - source_entropy_norm
                m["entropy_match"] = 1.0 - abs(m["entropy_diff"])
            else:
                m["entropy_diff"] = float("nan")
                m["entropy_match"] = float("nan")
            rows.append(m)
            print(f"{m['score']:.3f}", end=" ", flush=True)
        print("")

    # Table
    has_ref = source_entropy_norm is not None
    print("")
    hdr = "Full table (param, value, score, entropy_norm, entropy_diff, unique, adj_var, dominance)"
    if has_ref:
        print(f"Reference: source_entropy_norm={source_entropy_norm:.4f}")
    print(hdr)
    print("-" * 90)
    for r in rows:
        if r["score"] < 0:
            print(f"  {r['param']:20} {str(r['value']):10} FAILED")
        else:
            ed = r.get("entropy_diff", float("nan"))
            ed_str = f"{ed:+.4f}" if not math.isnan(ed) else "n/a"
            print(
                f"  {r['param']:20} {str(r['value']):10} "
                f"score={r['score']:.4f} ent_norm={r['entropy_norm']:.4f} ent_diff={ed_str} "
                f"unique={r['unique']:4} adj_var={r['adj_variation']:.4f} "
                f"dominance={r['dominance_frac']:.4f}"
            )

    # CSV
    csv_path = session_dir / "sensitivity.csv"
    with open(csv_path, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=["param", "value"] + METRIC_NAMES)
        w.writeheader()
        for r in rows:
            v = r["value"]
            row_out = {"param": r["param"], "value": str(v).lower() if isinstance(v, bool) else v}
            for k in METRIC_NAMES:
                row_out[k] = r.get(k, "")
            w.writerow(row_out)
    print(f"\nSaved: {csv_path}")

    # Summary
    summary_lines = compute_summary([r for r in rows if r["score"] >= 0])
    summary_path = session_dir / "summary.txt"
    summary_path.write_text("\n".join(summary_lines), encoding="utf-8")
    print(f"Saved: {summary_path}")
    print("")
    for line in summary_lines:
        print(line)

    return 0


if __name__ == "__main__":
    sys.exit(main())
