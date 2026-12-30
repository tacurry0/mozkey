#!/usr/bin/env python3
"""Compare two compiled Rekey synthetic evaluators, not a live user profile."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import pathlib
import platform
import statistics
import subprocess
import tempfile


def read_all(stdout: str) -> tuple[dict, dict, list[float]]:
    lines = stdout.splitlines()
    if len(lines) < 4 or not lines[0].startswith("#cohort\t") or not lines[-1].startswith("#aggregate\t"):
        raise ValueError("missing evaluator header/footer")
    header = lines[0].split("\t")
    meta = {"cohort": header[1], **dict(col.split("=", 1) for col in header[2:])}
    header_cols = ["scenario", "pass", "top_candidate", "first_ms",
                   "warm_p50_ms", "warm_p95_ms", "warm_max_ms"]
    if lines[1].split("\t") != header_cols:
        raise ValueError("wrong evaluator columns")
    data = {}
    for line in lines[2:-1]:
        token = line.split("\t")
        if len(token) != 7 or token[0] in data or token[1] not in ("yes", "no"):
            raise ValueError("malformed or duplicated scenario")
        times = [float(t) for t in token[3:]]
        if not all(math.isfinite(t) and t >= 0 for t in times):
            raise ValueError("invalid timing")
        data[token[0]] = dict(zip(header_cols[1:3], token[1:3]))
    agg = [float(t) for t in lines[-1].split("\t")[1:]]
    if len(agg) != 3 or len(data) != int(meta["rows"]) or not data:
        raise ValueError("mismatch in number of aggregate values or source scenarios")
    if not all(math.isfinite(t) and t >= 0 for t in [*agg, float(meta["engine_init_ms"])]):
        raise ValueError("invalid aggregate timing")
    return meta, data, agg


def key_changes(old: dict, new: dict) -> dict:
    if old.keys() != new.keys():
        raise ValueError("different synthetic scenario sets")
    return {
        "old_passed": sum(v["pass"] == "yes" for v in old.values()),
        "new_passed": sum(v["pass"] == "yes" for v in new.values()),
        "improved": [k for k in old if old[k]["pass"] == "no" and new[k]["pass"] == "yes"],
        "regressed": [k for k in old if old[k]["pass"] == "yes" and new[k]["pass"] == "no"],
        "top_candidate_changed": [k for k in old if old[k]["top_candidate"] != new[k]["top_candidate"]],
    }


def main() -> int:
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("--baseline", type=pathlib.Path, required=True)
    args.add_argument("--candidate", type=pathlib.Path, required=True)
    args.add_argument("--out", type=pathlib.Path, required=True)
    args.add_argument("--cohorts", nargs="+", default=["normal", "feature", "private"],
                      choices=["normal", "feature", "private"])
    args.add_argument("--runs", type=int, default=3, choices=range(1, 11))
    ns = args.parse_args()
    corpus = pathlib.Path(__file__).resolve().parents[2] / "src/tools/rekey_eval/synthetic.tsv"
    files = {k: getattr(ns, k).resolve(strict=True) for k in ("baseline", "candidate")}
    ns.out.mkdir(parents=True, exist_ok=True)
    report = {
        "platform": platform.platform(), "corpus_sha256": hashlib.sha256(corpus.read_bytes()).hexdigest(),
        "note": "Converter/OSS data; Zenz and learning disabled. No Windows IME or UI latency claim.",
        "groups": {},
    }
    for cohort in ns.cohorts:
        results = {key: [] for key in files}
        for i in range(ns.runs):
            for label in (list(files) if i % 2 == 0 else list(reversed(files))):
                binary = files[label]
                with tempfile.TemporaryDirectory(prefix="rekey-eval-") as working:
                    proc = subprocess.run(
                        [str(binary), "--cohort=" + cohort, "--corpus=" + str(corpus), "--repeats=8"],
                        capture_output=True, text=True, encoding="utf-8", cwd=working,
                        timeout=180, check=False,
                    )
                stem = ns.out / f"{cohort}-{label}-{i + 1}"
                stem.with_suffix(".tsv").write_text(proc.stdout, encoding="utf-8")
                stem.with_suffix(".log").write_text(proc.stderr, encoding="utf-8")
                proc.check_returncode()
                results[label].append(read_all(proc.stdout))
        group = key_changes(results["baseline"][0][1], results["candidate"][0][1])
        for label, samples in results.items():
            if any(item[1] != samples[0][1] for item in samples[1:]):
                raise ValueError(f"{cohort} {label}: unstable output across process runs")
            group[label] = {
                "engine_init_ms_median": statistics.median(float(item[0]["engine_init_ms"]) for item in samples),
                "warm_p50_ms_median_of_runs": statistics.median(item[2][0] for item in samples),
                "warm_p95_ms_median_of_runs": statistics.median(item[2][1] for item in samples),
                "warm_max_ms": max(item[2][2] for item in samples),
            }
        report["groups"][cohort] = group
    (ns.out / "summary.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
