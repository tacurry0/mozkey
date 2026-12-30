#!/usr/bin/env python3
"""Read-only check of recorded Rekey release evidence; never builds or publishes.

A pass checks artifact identity and that the required records were supplied.
It cannot attest that a person actually performed the recorded test.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import re
import sys

WINDOWS = {
    "windows_clean_install", "v01_upgrade_and_data", "reinstall",
    "mozkey_coexistence_both_orders", "uninstall_preserves_other_ime",
    "rollback_to_known_good", "normal_input_app_matrix", "private_input",
    "focus_change_no_stale_apply", "clipboard_exclusions", "dpi_theme_vertical",
    "runtime_no_external_io",
}
OTHER = {
    "windows_x64_build", "native_regression", "offline_binary_scan",
    "model_licenses_and_notices", "candidate_quality", "latency_and_memory",
    "msi_identity", "release_notes_and_recovery",
}
COMMIT_RE = re.compile(r"[0-9a-f]{40}")
SHA_RE = re.compile(r"[0-9a-f]{64}")
VERSION_RE = re.compile(r"(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)")
MSI_PREFIX = bytes.fromhex("d0cf11e0a1b11ae1")


def sha256_file(filename: pathlib.Path) -> str:
    with filename.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def file_sha_reaches(root: pathlib.Path, entry: dict, kind: str) -> None:
    path = entry.get("path")
    sha = entry.get("sha256")
    if not isinstance(path, str) or not isinstance(sha, str) or not SHA_RE.fullmatch(sha):
        raise ValueError(f"{kind}: relative path and lowercase sha256 required")
    rel = pathlib.Path(path)
    if rel.is_absolute() or ".." in rel.parts or "\\" in path:
        raise ValueError(f"{kind}: evidence must stay in the evidence directory")
    file = (root / rel).resolve(strict=True)
    if not file.is_relative_to(root) or not file.is_file() or not file.stat().st_size:
        raise ValueError(f"{kind}: missing, empty, or outside evidence directory")
    if sha256_file(file) != sha:
        raise ValueError(f"{kind}: recorded artifact hash differs")


def check(document: dict, root: pathlib.Path, msi: pathlib.Path, expected_source: str) -> list[str]:
    if not COMMIT_RE.fullmatch(expected_source) or document.get("schema_version") != 1:
        return ["expected a full lowercase source SHA and manifest schema 1"]
    if document.get("source_sha") != expected_source:
        return ["manifest source does not match the requested Git SHA"]
    candidate = document["candidate"]
    version = candidate.get("version", "")
    if not isinstance(version, str) or not VERSION_RE.fullmatch(version):
        raise ValueError("candidate version must be canonical X.Y.Z")
    if candidate.get("signature") not in ("verified_rekey_signature", "explicitly_unsigned"):
        raise ValueError("record the candidate's verified Rekey signature or explicitly unsigned status")
    if candidate.get("sha256") != sha256_file(msi):
        raise ValueError("candidate MSI SHA-256 differs")
    with msi.open("rb") as source:
        if source.read(8) != MSI_PREFIX:
            raise ValueError("not an MSI compound-file container")
    if msi.suffix.lower() != ".msi" or candidate.get("architecture") != "x64":
        raise ValueError("record a Windows x64 MSI")
    baseline = document["baseline"]
    if baseline.get("product") != "Rekey" or not re.fullmatch(r"0\.1(?:\.[0-9]+)?", baseline.get("version", "")):
        raise ValueError("a known Rekey v0.1 installer is required")
    baseline_sha = baseline.get("sha256", "")
    if not SHA_RE.fullmatch(baseline_sha) or baseline_sha == candidate["sha256"]:
        raise ValueError("baseline needs an independently identified v0.1 MSI hash")
    if not isinstance(baseline.get("provenance"), str) or not baseline["provenance"].strip():
        raise ValueError("record baseline MSI provenance")
    rows = document["checks"]
    if not isinstance(rows, list):
        raise ValueError("checks must be a list")
    errors, seen = [], set()
    for row in rows:
        name = row["id"]
        if name in seen:
            errors.append(f"{name}: duplicate record")
        seen.add(name)
        if name not in WINDOWS | OTHER:
            continue
        if row.get("result") != "pass":
            errors.append(f"{name}: not passed")
            continue
        if row.get("source_sha") != expected_source or row.get("candidate_sha256") != candidate["sha256"]:
            errors.append(f"{name}: results do not identify this exact candidate")
            continue
        if name in WINDOWS and not (
            row.get("environment") == "isolated_windows_11_x64"
            and isinstance(row.get("windows_build"), int) and row["windows_build"] >= 22000
        ):
            errors.append(f"{name}: needs isolated Windows 11 x64 runtime evidence")
            continue
        if name in {"v01_upgrade_and_data", "rollback_to_known_good"} and row.get("baseline_sha256") != baseline_sha:
            errors.append(f"{name}: results do not identify the known v0.1 installer")
            continue
        try:
            file_sha_reaches(root, row["evidence"], name)
        except (ValueError, OSError, KeyError, TypeError) as exc:
            errors.append(str(exc))
    return errors + [f"{name}: missing" for name in sorted((WINDOWS | OTHER) - seen)]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=pathlib.Path, required=True)
    parser.add_argument("--msi", type=pathlib.Path, required=True)
    parser.add_argument("--source-sha", required=True)
    args = parser.parse_args()
    try:
        manifest = args.manifest.resolve(strict=True)
        doc = json.loads(manifest.read_text(encoding="utf-8"))
        failures = check(doc, manifest.parent, args.msi, args.source_sha)
    except (ValueError, OSError, KeyError, TypeError, AttributeError) as exc:
        failures = [str(exc)]
    if failures:
        for message in failures:
            print(f"HOLD {message}", file=sys.stderr)
        return 1
    print("REKEY_RELEASE_RECORDS=PASS (identity and record completeness only)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
