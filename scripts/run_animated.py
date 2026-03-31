#!/usr/bin/env python3
"""
Run wfc_debug with animation and create a GIF from step frames.
Usage:
  python scripts/run_animated.py [image] [--tiled] [tiles_x tiles_y output_size]
  Example: python scripts/run_animated.py samples/ref-0.png --tiled 16 16 256
  (16x16 is fast; 32x32 or 128x128 may take longer)
"""

import argparse
import subprocess
import sys
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    print("Install Pillow: pip install Pillow")
    sys.exit(1)


def find_wfc_debug(repo: Path) -> Path | None:
    for p in [
        repo / "build" / "bin" / "Release" / "wfc_debug.exe",
        repo / "build" / "bin" / "Debug" / "wfc_debug.exe",
        repo / "build" / "bin" / "wfc_debug.exe",
    ]:
        if p.exists():
            return p
    return None


def main() -> int:
    repo = Path(__file__).resolve().parent.parent
    ap = argparse.ArgumentParser(description="Run WFC with animation and create GIF")
    ap.add_argument("image", nargs="?", default="samples/ref-0.png", help="Input image")
    ap.add_argument("--tiled", action="store_true", help="Tiled mode")
    ap.add_argument("--wfc-exe", help="Path to wfc_debug.exe")
    ap.add_argument("extra", nargs=argparse.REMAINDER,
                    help="Passed to wfc_debug: tiles_x tiles_y output_size")
    args = ap.parse_args()

    wfc_exe = Path(args.wfc_exe) if args.wfc_exe else find_wfc_debug(repo)
    if not wfc_exe or not wfc_exe.exists():
        print("wfc_debug not found. Build first: cmake --build build --target wfc_debug")
        return 1

    out_dir = repo / "_output" / "anim"
    out_dir.mkdir(parents=True, exist_ok=True)
    out_dir = str(out_dir.resolve())

    cmd = [
        str(wfc_exe),
        str(repo / args.image) if not Path(args.image).is_absolute() else args.image,
        "--animate",
        "--output-dir",
        out_dir,
    ]
    if args.tiled:
        cmd.append("--tiled")
    cmd.extend(args.extra if args.extra else ["16", "16", "256"])

    print("Running:", " ".join(cmd))
    result = subprocess.run(cmd, cwd=str(repo))
    if result.returncode != 0:
        print("wfc_debug failed")
        return result.returncode

    step_dir = Path(out_dir)
    steps = sorted(step_dir.glob("step_*.png"))
    if not steps:
        print("No step_*.png found in", out_dir)
        return 1

    frames = [Image.open(p).convert("RGB") for p in steps]
    gif_path = step_dir / "wfc_anim.gif"
    frames[0].save(
        gif_path,
        save_all=True,
        append_images=frames[1:],
        duration=80,
        loop=0,
    )
    print("Saved:", gif_path)

    # Open on Windows
    if sys.platform == "win32":
        subprocess.run(["start", "", str(gif_path)], shell=True, check=False)

    return 0


if __name__ == "__main__":
    sys.exit(main())
