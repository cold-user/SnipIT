"""Run a Linux CPU and parity benchmark with extracted SnipIT 1.6.0 source."""
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

base = Path(__file__).resolve().parents[1]
if len(sys.argv) != 2 or not sys.argv[1]:
    raise SystemExit("Pass BASELINE=/path/to/extracted/SnipIT-1.6.0/SnipIT")
source = Path(sys.argv[1]) / "src"
try:
    crop = (source / "crop.hpp").read_text()
    visual = (source / "visual.hpp").read_text()
except OSError as exc:
    raise SystemExit(f"Could not read the baseline's crop.hpp and visual.hpp: {exc}")
if "std::vector<std::uint32_t> pixels" not in crop or "const std::uint32_t samples[]" not in visual:
    raise SystemExit("Use the earlier SnipIT 1.6.0 sources as the baseline.")
with tempfile.TemporaryDirectory() as work:
    staging = Path(work)
    (staging / "reference-crop-1.6.hpp").write_text(crop)
    (staging / "reference-visual-1.6.hpp").write_text(
        visual.replace('"crop.hpp"', '"reference-crop-1.6.hpp"')
    )
    output = staging / "benchmark"
    subprocess.run([
        *shlex.split(os.environ.get("CXX", "g++")), "-std=c++17", "-Os",
        "-I", work, str(base / "tests/performance.cpp"), "-o", str(output)
    ], check=True)
    subprocess.run([str(output)], check=True)
