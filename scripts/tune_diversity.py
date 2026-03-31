#!/usr/bin/env python3
"""
Iteratively tune WFC parameters for diversity. Runs wfc_debug, measures result
diversity (unique patterns used, Shannon entropy, adjacent-variation), and adjusts
params until diversity score exceeds threshold or max iterations.

Usage:
  python scripts/tune_diversity.py [image] [--max-iter N] [--threshold T] [--tiled]
  Example: python scripts/tune_diversity.py samples/ref-0.png --tiled 128 64
     (split source into 128x128 tiles, output 64x64 tiles)
"""

import argparse
import json
import math
import os
import random
import shutil
import subprocess
import sys
import tempfile
from datetime import datetime
from pathlib import Path


def load_result(path: str) -> tuple[int, int, list[int]]:
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    return data["grid_h"], data["grid_w"], data["pattern_ids"]


def _entropy_norm(grid_h: int, grid_w: int, pattern_ids: list[int], num_patterns: int) -> float:
    """Shannon entropy (normalized) of pattern distribution."""
    n = len(pattern_ids)
    if n == 0:
        return 0.0
    counts: dict[int, int] = {}
    for p in pattern_ids:
        counts[p] = counts.get(p, 0) + 1
    unique = len(counts)
    entropy = 0.0
    for c in counts.values():
        p = c / n
        entropy -= p * math.log2(p + 1e-300)
    max_entropy = math.log2(min(unique, n) + 1)
    return entropy / max_entropy if max_entropy > 0 else 0.0


def diversity_score(grid_h: int, grid_w: int, pattern_ids: list[int], num_patterns: int) -> float:
    """
    Higher = more diverse. Penalizes: few unique patterns, uneven distribution,
    same neighbors (big patches), long runs of identical patterns.
    """
    n = len(pattern_ids)
    if n == 0:
        return 0.0

    # 1. Unique patterns used (fraction of available)
    unique = len(set(pattern_ids))
    unique_frac = unique / max(1, num_patterns)

    # 2. Shannon entropy of pattern distribution (normalized to [0,1])
    counts: dict[int, int] = {}
    for p in pattern_ids:
        counts[p] = counts.get(p, 0) + 1
    entropy = 0.0
    for c in counts.values():
        p = c / n
        entropy -= p * math.log2(p + 1e-300)
    max_entropy = math.log2(min(unique, n) + 1)
    entropy_norm = entropy / max_entropy if max_entropy > 0 else 0

    # 3. Adjacent variation: fraction of neighbor pairs with DIFFERENT patterns
    #    High = no big uniform patches, looks varied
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

    # 4. Run-length penalty: average length of same-pattern runs (horizontal + vertical)
    #    Long runs = uniform look. Score: 1 / (1 + avg_run) so shorter runs = higher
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
    run_score = 1.0 / (1.0 + avg_run)  # 1 for avg_run=0, decays as runs get longer

    # Combined: unique, entropy, adjacent variation, run-length
    # adj_variation and run_score = no big uniform patches
    score = 0.15 * unique_frac + 0.2 * entropy_norm + 0.45 * adj_variation + 0.2 * run_score
    return score


def run_wfc(
    wfc_exe: str,
    image: str,
    out_dir: str,
    tiled: bool,
    tiles: tuple[int, int, int, int],  # source_x, source_y, out_x, out_y
    div_penalty: float,
    max_entropy_prob: float,
    diverse: bool,
    mid_entropy: bool,
    animate: bool,
    seed: int,
    freq_uniform: bool = False,
    diverse_n: int = 3,
    timeout: int = 120,
) -> tuple[bool, str | None]:
    """Run wfc_debug, return (success, result_json_path or None)."""
    cmd = [
        wfc_exe,
        image,
        "--output-dir", out_dir,
        "--no-animate" if not animate else "--animate",
        "--diverse" if diverse else "--no-diverse",
        "--diverse-n", str(diverse_n),
        "--mid-entropy" if mid_entropy else "--no-mid-entropy",
        "--div-penalty", str(div_penalty),
        "--max-entropy-prob", str(max_entropy_prob),
        "--seed", str(seed),
    ]
    if freq_uniform:
        cmd.append("--freq-uniform")
    if tiled:
        cmd.extend(["--tiled", str(tiles[0]), str(tiles[1]), str(tiles[2]), str(tiles[3])])

    repo = Path(wfc_exe).resolve().parent.parent.parent
    result = subprocess.run(
        cmd,
        capture_output=True,
        text=True,
        cwd=str(repo),
        timeout=timeout,
    )
    if result.returncode != 0:
        if result.stderr:
            print(f"    wfc_debug stderr: {result.stderr[:500]}")
        return False, None
    result_json = os.path.join(out_dir, "result.json")
    if not os.path.isfile(result_json):
        return False, None
    return True, result_json


def main() -> int:
    ap = argparse.ArgumentParser(description="Tune WFC params for diversity")
    ap.add_argument("image", nargs="?", default="samples/ref-0.png")
    ap.add_argument("--max-iter", type=int, default=30)
    ap.add_argument("--threshold", type=float, default=0.55)
    ap.add_argument("--tiled", action="store_true")
    ap.add_argument("--tiles", type=int, nargs=4, default=[32, 32, 64, 64],
                    metavar=("SRC_X", "SRC_Y", "OUT_X", "OUT_Y"),
                    help="Source grid (split image), output grid (WFC result)")
    ap.add_argument("--tile-grids", type=int, nargs="+",
                    default=[16, 20, 24, 28, 32, 40, 48, 64, 96, 128],
                    help="Source grid sizes to try; output uses same or --out-tiles")
    ap.add_argument("--wfc-exe", default=None, help="Path to wfc_debug.exe")
    ap.add_argument("--animate", action="store_true", help="Save step frames (slower)")
    ap.add_argument("--diverse", action="store_true", help="Seed 3 rare tiles to reduce dominant-tile (may cause more failures)")
    ap.add_argument("--output-dir", default=None,
                    help="Session root (default: _output/tune/YYYYMMDD_HHMMSS)")
    ap.add_argument("--target", choices=["diversity", "entropy-match"], default="diversity",
                    help="Target: diversity (default) or entropy-match (output entropy near source)")
    args = ap.parse_args()

    # Find wfc_debug
    script_dir = Path(__file__).resolve().parent
    repo = script_dir.parent
    if args.wfc_exe:
        wfc_exe = args.wfc_exe
    else:
        # Prefer Debug: Release build may be stale and ignore --tiled (overlapping mode
        # saves fewer files: no extracted_tiles_raw, tiles_legend, extraction_report).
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
        session_dir = (repo / "_output" / "tune" / stamp).resolve()
    session_dir.mkdir(parents=True, exist_ok=True)
    passes_dir = session_dir / "passes"
    passes_dir.mkdir(exist_ok=True)
    best_dir = session_dir / "best"
    best_dir.mkdir(exist_ok=True)
    print(f"Session: {session_dir}\n")

    out_tiles_x = args.tiles[2]
    out_tiles_y = args.tiles[3]
    tile_grids = [g for g in args.tile_grids if g > 0]
    if not tile_grids:
        tile_grids = [24, 32]

    best_score = -1.0
    best_params: dict | None = None
    best_result_path: str | None = None
    num_patterns = 0

    # Initial params
    params = {
        "tiles_x": args.tiles[0],
        "tiles_y": args.tiles[1],
        "div_penalty": 0.4,
        "max_entropy_prob": 0.6,
        "diverse": False,  # True = seed 3 rare tiles to reduce dominant-tile; can cause contradiction
        "diverse_n": 3,    # when diverse: rare tiles at spread positions
        "mid_entropy": False,
        "freq_uniform": False,
    }
    if args.diverse:
        params["diverse"] = True

    best_pass_num = 0

    for i in range(args.max_iter):
            pass_dir = (passes_dir / f"{i + 1:03d}").resolve()
            pass_dir.mkdir(parents=True, exist_ok=True)
            tiles = (params["tiles_x"], params["tiles_y"], out_tiles_x, out_tiles_y)
            seed = random.randint(1, 0x7FFFFFFF)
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
                args.animate,
                seed,
                params.get("freq_uniform", False),
                params.get("diverse_n", 3),
            )
            if not ok or not result_path:
                print(f"  [{i+1}] WFC failed, retrying with perturbed params...")
                params["div_penalty"] = max(0.1, params["div_penalty"] + random.uniform(-0.1, 0.1))
                continue

            grid_h, grid_w, pattern_ids = load_result(result_path)
            prop_path = pass_dir / "propagator.json"
            src_metrics_path = pass_dir / "source_metrics.json"
            if prop_path.is_file():
                with open(str(prop_path), encoding="utf-8") as f:
                    prop = json.load(f)
                num_patterns = len(prop["propagator"])
            else:
                num_patterns = max(pattern_ids) + 1

            if args.target == "entropy-match":
                out_ent_norm = _entropy_norm(grid_h, grid_w, pattern_ids, num_patterns)
                source_ent_norm = None
                if src_metrics_path.is_file():
                    with open(src_metrics_path, encoding="utf-8") as f:
                        sm = json.load(f)
                    source_ent_norm = sm.get("source_entropy_norm")
                if source_ent_norm is not None:
                    entropy_diff = out_ent_norm - source_ent_norm
                    score = 1.0 - abs(entropy_diff)  # entropy_match: 1 = perfect
                else:
                    score = 0.0  # no reference
            else:
                score = diversity_score(grid_h, grid_w, pattern_ids, num_patterns)

            unique = len(set(pattern_ids))
            score_str = f"ent_match={score:.3f}" if args.target == "entropy-match" else f"score={score:.3f}"
            print(f"  [{i+1}] {score_str} unique={unique}/{num_patterns} "
                  f"src={params['tiles_x']}x{params['tiles_y']} out={grid_h}x{grid_w} "
                  f"div={params['div_penalty']:.2f} hub={params['hub_penalty']:.2f} "
                  f"rarity={params['rarity_boost']:.2f} max_ent={params['max_entropy_prob']:.2f}")

            if score > best_score:
                best_score = score
                best_params = params.copy()
                best_params["seed"] = seed
                best_pass_num = i + 1
                for f in pass_dir.iterdir():
                    if f.is_file():
                        shutil.copy2(f, best_dir / f.name)
                best_result_path = str(best_dir / "result.json")

            if args.target == "entropy-match":
                # entropy_match in [0,1]; threshold 0.2 = within 0.8 of source
                pass_threshold = args.threshold if args.threshold <= 1 else 0.2
            else:
                pass_threshold = args.threshold
            if score >= pass_threshold:
                print(f"\nThreshold {pass_threshold} reached. Done.")
                break

            # Perturb params; more aggressive when score is low (uniform result)
            step = 0.1 if score < 0.3 else 0.05
            params["div_penalty"] = min(1.2, params["div_penalty"] + random.uniform(step, step * 1.5))
            params["max_entropy_prob"] = min(0.95, params["max_entropy_prob"] + random.uniform(0.02, 0.08))
            # Occasionally reset to explore fresh
            if random.random() < 0.05:
                params["div_penalty"] = 0.3 + random.uniform(0, 0.5)
                params["max_entropy_prob"] = 0.5 + random.uniform(0, 0.4)
                params["freq_uniform"] = random.random() < 0.3  # try uniform weights sometimes

    if best_params is None:
        print("No successful run.")
        return 1

    print(f"\nBest score: {best_score:.3f} (pass {best_pass_num})")
    print("Best params:")
    for k, v in best_params.items():
        print(f"  {k}: {v}")
    print(f"\nSession: {session_dir}")
    print(f"  best/ - best result, passes/ - all passes")
    tx, ty = best_params["tiles_x"], best_params["tiles_y"]
    try:
        wfc_rel = Path(wfc_exe).resolve().relative_to(Path(repo).resolve())
    except ValueError:
        wfc_rel = Path(wfc_exe).name
    seed_val = best_params.get("seed")
    args_list = [
        str(wfc_rel), args.image, "--tiled", str(tx), str(ty),
        str(out_tiles_x), str(out_tiles_y),
        "--seed", str(seed_val) if seed_val is not None else "12345",
        "--div-penalty", str(best_params["div_penalty"]),
        "--max-entropy-prob", str(best_params["max_entropy_prob"]),
        "--diverse" if best_params["diverse"] else "--no-diverse",
        "--diverse-n", str(best_params.get("diverse_n", 3)),
        "--mid-entropy" if best_params["mid_entropy"] else "--no-mid-entropy",
    ]
    if best_params.get("freq_uniform"):
        args_list.append("--freq-uniform")
    if args.animate:
        args_list.append("--animate")
    cmd_str = " ".join(f'"{a}"' if " " in str(a) else str(a) for a in args_list)
    print("\nReproduce:")
    print(f"  {cmd_str}")

    bat_path = session_dir / "run_best.bat"
    bat_content = f"@echo off\ncd /d \"{repo}\"\n{cmd_str}\npause\n"
    bat_path.write_text(bat_content, encoding="utf-8")
    print(f"\nSaved: {bat_path}")

    log_lines = [
        "Tune session",
        "============",
        f"Session: {session_dir}",
        f"Best score: {best_score:.3f} (pass {best_pass_num:03d})",
        "",
        "Best params:",
    ]
    for k, v in best_params.items():
        log_lines.append(f"  {k}: {v}")
    log_lines.append("")
    rep_path = best_dir / "extraction_report.txt"
    if rep_path.is_file():
        log_lines.append("Extraction (from best run):")
        for line in rep_path.read_text(encoding="utf-8").splitlines():
            if any(k in line for k in ("Unique patterns", "Cells sharing", "Max occurrences",
                                       "Pattern types used in 2+", "Total cells")):
                log_lines.append(f"  {line.strip()}")
    else:
        log_lines.append("(extraction_report.txt not found)")
    (session_dir / "tune_log.txt").write_text("\n".join(log_lines), encoding="utf-8")
    print(f"Saved: {session_dir / 'tune_log.txt'}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
