#!/usr/bin/env python3
"""Read-only Rekey identity migration inventory (not a release approval)."""
from __future__ import annotations

import argparse
import json
import pathlib
import re
import subprocess

RULES = {
    "msi": (
        r"UpgradeCode|DD94B570-B5E2-4100-9D42-61930C611D8A|"
        r"Component\s+[^>]*Guid=|Package Name=|Manufacturer=",
        ("src/win32/installer/", "tools/release/"),
    ),
    "tsf": (
        r"kMozcTextService|kMozcProfile|kMozcTipClsid|"
        r"GetTextServiceGuid|GetProfileGuid",
        ("src/win32/", "src/base/"),
    ),
    "runtime": (
        r"kProductPrefix|kProductNameInEnglish|kCompanyNameInEnglish|"
        r"kIPCPrefix|kMutexPathPrefix|kEventPathPrefix|kMozcRegKey|"
        r"kMozcCacheServiceName|kElevatedProcessDisabledKey|"
        r"moz(?:c|key)[_.-](?:server|broker|renderer|zenz|cache|tool|tip)",
        ("src/base/", "src/ipc/", "src/win32/", "src/session/",
         "src/server/", "src/client/"),
    ),
    "data_and_install": (
        r'JoinPath\([^,]+,\s*"(?:Mozc|Mozkey|mozkey)"\)|'
        r'Software\\+Mozc|Mozc Project|Mozkey Project|'
        r'AppData|ProgramFiles|GetUserProfileDirectory|GetServerDirectory',
        ("src/base/", "src/win32/", "src/ipc/", "src/session/"),
    ),
}

EXTENSIONS = {".cc", ".h", ".py", ".wxs", ".bzl", ".bazel", ".rc", ".ps1"}


def tracked_paths(repo: pathlib.Path) -> list[str]:
    result = subprocess.run(
        ["git", "-C", str(repo), "ls-files", "-z"],
        check=True, capture_output=True,
    )
    return result.stdout.decode("utf-8").split("\0")


def inventory(repo: pathlib.Path) -> dict:
    matches = {name: [] for name in RULES}
    patterns = {name: re.compile(rule[0]) for name, rule in RULES.items()}
    for rel in sorted(set(tracked_paths(repo)) - {""}):
        path = repo / rel
        if path.suffix not in EXTENSIONS:
            continue
        if not any(rel.startswith(rule[1]) for rule in RULES.values()):
            continue
        if path.is_symlink() or not path.is_file():
            continue
        # Strict decoding: missing or invalid text is an audit error, not a pass.
        for number, line in enumerate(path.read_text(encoding="utf-8-sig").splitlines(), 1):
            for name, (_, prefixes) in RULES.items():
                if rel.startswith(prefixes) and patterns[name].search(line):
                    matches[name].append({"file": rel, "line": number, "text": line.strip()})
    return {
        "purpose": "migration inventory only; cannot establish coexistence",
        "counts": {name: len(items) for name, items in matches.items()},
        "matches": matches,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=pathlib.Path,
                        default=pathlib.Path(__file__).resolve().parents[2])
    parser.add_argument("--output", type=pathlib.Path)
    args = parser.parse_args()
    report = json.dumps(inventory(args.repo.resolve()), ensure_ascii=False, indent=2) + "\n"
    if args.output:
        args.output.write_text(report, encoding="utf-8")
    else:
        print(report, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
