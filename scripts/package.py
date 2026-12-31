#!/usr/bin/env python3
"""Build a compact, compressed WinShun .wsplugin from runtime and docs files."""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PACKAGE_FILES = (
    "plugin.json",
    "steam-games.exe",
    "icon.png",
    "icon.dark.png",
    "README.md",
    "LICENSE",
    "assets/search-preview.png",
)
FIXED_TIME = (2020, 1, 1, 0, 0, 0)


def display_name(value) -> str:
    if isinstance(value, str):
        return " ".join(value.split())
    if isinstance(value, dict):
        for language in ("zh", "en"):
            text = value.get(language)
            if isinstance(text, str) and text.strip():
                return " ".join(text.split())
    return ""


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", default="dist", help="output directory")
    parser.add_argument("--github-output", help="append build metadata to this GitHub output file")
    args = parser.parse_args()

    manifest = json.loads((ROOT / "plugin.json").read_text(encoding="utf-8-sig"))
    plugin_id = manifest["id"]
    version = manifest["version"]
    target = Path(args.out) / f"{plugin_id}-{version}.wsplugin"

    missing = [name for name in PACKAGE_FILES if not (ROOT / name).is_file()]
    if missing:
        print("missing runtime files: " + ", ".join(missing), file=sys.stderr)
        return 1

    target.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(target, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for name in PACKAGE_FILES:
            info = zipfile.ZipInfo(name, FIXED_TIME)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            archive.writestr(info, (ROOT / name).read_bytes(), compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)

    data = target.read_bytes()
    fields = {
        "id": plugin_id,
        "version": version,
        "file": target.name,
        "sha256": hashlib.sha256(data).hexdigest(),
        "size": len(data),
        "name": display_name(manifest.get("name")) or plugin_id,
    }
    if args.github_output:
        with open(args.github_output, "a", encoding="utf-8", newline="\n") as stream:
            for key, value in fields.items():
                stream.write(f"{key}={value}\n")
    print(f"built {target} ({fields['size']} bytes, sha256 {fields['sha256']})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
