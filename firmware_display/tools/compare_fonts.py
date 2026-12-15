"""Generate four offline font previews using the host framebuffer and Pillow."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

from PIL import Image

from generate_font import TOOLS, generate_tables, generate_text


def main():
    display = TOOLS.parent
    repo = display.parent
    previews = display / "previews"
    scratch = repo / "tmp"
    compiler = repo / ".tools/portable-bin/cxx.cmd"
    env = os.environ.copy()
    env.setdefault("ZIG_GLOBAL_CACHE_DIR", str(scratch / "zig-global"))
    env.setdefault("ZIG_LOCAL_CACHE_DIR", str(scratch / "zig-local"))
    # Stroke is the WPF outline pen width in final pixels. Zero means fill only.
    variants = [("A", 0, 0.32), ("B", 0, 0.20), ("C", 0, 0.12), ("D", 0.25, 0.25)]
    sheet = Image.new("1", (800, 600), 1)
    with tempfile.TemporaryDirectory(dir=scratch) as temp:
        for i, (label, stroke, threshold) in enumerate(variants):
            work = Path(temp) / label
            work.mkdir()
            settings = ["-OutputDirectory", str(work), "-Threshold", str(threshold),
                        "-Supersample", "4"]
            generate_text(*settings, "-SmallStroke", str(stroke), "-LargeStroke", str(stroke),
                          extra_chars=label, fallback="")
            generate_tables(*settings, "-MeterStroke", str(stroke), "-ClockStroke", str(stroke))
            subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass",
                            "-File", str(display / "test_host.ps1"), "-Compiler", str(compiler),
                            "-FontDirectory", str(work), "-ComparisonLabel", label],
                           cwd=repo, env=env, check=True)
            with Image.open(work / "status-compare.pbm") as tile:
                sheet.paste(tile, (400 * (i % 2), 300 * (i // 2)))
            with Image.open(work / "status-idle.pbm") as idle:
                idle.save(Path(temp) / f"status-idle-{label}.png")
        sheet.save(Path(temp) / "font-compare.png")
        for png in Path(temp).glob("*.png"):
            # Keep the destination's preview-directory permissions on Windows.
            shutil.copyfile(png, previews / png.name)


if __name__ == "__main__":
    main()
