"""Compare all five 64x64 RGBA8 files from PortableSceneTest.

Each test executable independently checks the CPU color oracle. This script
adds pairwise cross-backend error reporting; samples immediately adjacent to
triangle and nearest-sampling boundaries are reported but not hard-gated.
"""
import argparse
import itertools
from pathlib import Path

WIDTH, HEIGHT = 64, 64
BACKENDS = ("d3d11", "d3d12", "vulkan", "webgpu", "opengl")


def near(x, scale):
    n = x * scale
    return abs(n - round(n)) < 0.04


def ambiguous_uv(u, v):
    return near(u, 3) or near(v, 5) or near(u + 1.15, 3) or near(v - 0.20, 5)


def stable(x, y):
    if not (10 <= x < 52 and 7 <= y < 56):
        return True
    nx = 2 * (x + 0.5 - 8) / 48 - 1
    ny = 1 - 2 * (y + 0.5 - 4) / 56
    if ambiguous_uv((nx + 1) * 0.5, (1 - ny) * 0.5):
        return False
    for ox, oy, sx, sy in ((-0.50, 0.30, 0.27, 0.27), (0.35, -0.35, 0.30, 0.25)):
        lx, ly = (nx - ox) / sx, (ny - oy) / sy
        if abs(abs(lx) - 1) < 0.10 or abs(abs(ly) - 1) < 0.10:
            return False
        if abs(lx) < 1 and abs(ly) < 1 and ambiguous_uv((lx + 1) * 0.5, (1 - ly) * 0.5):
            return False
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for backend in BACKENDS:
        parser.add_argument(f"--{backend}", required=True, type=Path)
    args = parser.parse_args()
    data = {backend: getattr(args, backend).read_bytes() for backend in BACKENDS}
    for backend, pixels in data.items():
        if len(pixels) != WIDTH * HEIGHT * 4:
            parser.error(f"{backend}: wrong raw RGBA8 length {len(pixels)}")
    mask = [stable(i % WIDTH, i // WIDTH) for i in range(WIDTH * HEIGHT)]
    failed = False
    for (a, p), (b, q) in itertools.combinations(data.items(), 2):
        errors = [max(abs(p[i + k] - q[i + k]) for k in range(4))
                  for i in range(0, len(p), 4)]
        stable_errors = [err for err, use in zip(errors, mask) if use]
        different = sum(err > 0 for err in errors)
        outliers = sum(err > 3 for err in stable_errors)
        print(f"{a:7s} vs {b:7s}: whole max={max(errors):3d}, "
              f"whole differing={different:4d}/{len(errors)}, "
              f"stable max={max(stable_errors):3d}, stable outliers (>3)={outliers}/{len(stable_errors)}")
        failed |= bool(outliers)
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
