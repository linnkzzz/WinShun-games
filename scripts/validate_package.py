#!/usr/bin/env python3
"""Validate a .wsplugin with the official WinShun plugin library checker."""

from __future__ import annotations

import argparse
import json
import sys
import zipfile
from pathlib import Path

EXPECTED_FILES = {
    "plugin.json",
    "steam-games.exe",
    "icon.png",
    "icon.dark.png",
    "README.md",
    "LICENSE",
    "assets/search-preview.png",
}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", help=".wsplugin file to validate")
    parser.add_argument("tools", help="WinShun-plugins/tools directory")
    args = parser.parse_args()
    package = Path(args.package)

    with zipfile.ZipFile(package) as archive:
        names = set(archive.namelist())
        manifest = json.loads(archive.read("plugin.json").decode("utf-8-sig"))
    extra = sorted(names - EXPECTED_FILES)
    missing = sorted(EXPECTED_FILES - names)
    if extra or missing:
        if extra:
            print("unexpected package files: " + ", ".join(extra), file=sys.stderr)
        if missing:
            print("missing package files: " + ", ".join(missing), file=sys.stderr)
        return 1

    data = package.read_bytes()
    sys.path.insert(0, str(Path(args.tools).resolve()))
    import check  # type: ignore  # provided by WinShun-plugins/tools

    result = check.check_package(
        data,
        manifest["id"],
        manifest["version"],
        package.name,
        unreviewed_native=True,
    )
    for warning in result.warnings:
        print("warning: " + warning)
    for error in result.errors:
        print("error: " + error, file=sys.stderr)
    if result.errors:
        return 1
    print(f"validated {package.name}: {len(names)} files, {len(data)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
