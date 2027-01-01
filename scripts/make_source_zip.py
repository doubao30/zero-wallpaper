#!/usr/bin/env python3
"""Zip the tracked project sources for a release asset."""
from pathlib import Path
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
version = sys.argv[1] if len(sys.argv) > 1 else "1.0.0"
out = ROOT / "dist" / f"ZeroWallpaper_v{version}_Source.zip"
out.parent.mkdir(exist_ok=True)
skip_dirs = {".git", ".build", "build", "dist", "__pycache__", ".pytest_cache"}
skip_suffixes = {".pyc", ".pyo", ".log"}
count = 0
with zipfile.ZipFile(out, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for path in sorted(ROOT.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(ROOT)
        if any(part in skip_dirs for part in rel.parts):
            continue
        if path.suffix in skip_suffixes:
            continue
        z.write(path, rel.as_posix())
        count += 1
print(f"wrote {out} ({out.stat().st_size} bytes, {count} files)")
