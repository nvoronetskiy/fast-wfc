#!/usr/bin/env python3
"""
Тюнинг WFC + анимация. Результаты в _output/tune/YYYYMMDD_HHMMSS/.
Usage:
  python scripts/tune_and_animate.py [image] [--max-iter N] [--diverse]
"""

import argparse
import subprocess
import sys
from datetime import datetime
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    print("pip install Pillow")
    sys.exit(1)


def main() -> int:
    ap = argparse.ArgumentParser(description="Tune WFC + animated GIF, source 64x64 tiles, output 64x64 tiles")
    ap.add_argument("image", nargs="?", default="samples/ref-0.png")
    ap.add_argument("--max-iter", type=int, default=5)
    ap.add_argument("--diverse", action="store_true", help="Seed 3 rare tiles to reduce dominant-tile")
    args = ap.parse_args()

    repo = Path(__file__).resolve().parent.parent
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    session_dir = (repo / "_output" / "tune" / stamp).resolve()
    session_dir.mkdir(parents=True, exist_ok=True)

    tune_cmd = [
        sys.executable,
        str(repo / "scripts" / "tune_diversity.py"),
        args.image,
        "--tiled",
        "--tiles", "64", "64", "64", "64",
        "--tile-grids", "64",
        "--animate",
        "--output-dir", str(session_dir),
        "--max-iter", str(args.max_iter),
    ]
    if args.diverse:
        tune_cmd.append("--diverse")

    print("Tuning (64x64 source -> 64x64 output, with animation)...", flush=True)
    r = subprocess.run(tune_cmd, cwd=str(repo))
    if r.returncode != 0:
        return r.returncode

    best_dir = session_dir / "best"
    steps = sorted(best_dir.glob("step_*.png"))
    if not steps:
        print("No step_*.png in best/ (animation not saved)")
        return 1

    frames = [Image.open(p).convert("RGB") for p in steps]
    gif_path = session_dir / "wfc_anim.gif"
    frames[0].save(
        gif_path,
        save_all=True,
        append_images=frames[1:],
        duration=60,
        loop=0,
    )
    print("\nSaved:", gif_path)
    print("Session:", session_dir)
    print("  best/wfc_debug.png, best/step_*.png, wfc_anim.gif")

    if sys.platform == "win32":
        subprocess.run(["start", "", str(gif_path)], shell=True, check=False)

    return 0


if __name__ == "__main__":
    sys.exit(main())
