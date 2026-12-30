#!/usr/bin/env python3
"""Actual Windows SessionHandler synthetic key-code matrix, not desktop TSF."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

# Reuse the mandatory exact dictionary pin of the existing Windows gate.
from check_windows_typing_preview import verify_dataset

MARKS = {"period": "。", "question": "？"}
SCENARIOS = {
    "retained_enter": (False, False, True),
    "retained_escape": (False, False, True),
    "direct_immediate": (True, False, True),
    "direct_after_preview": (True, False, True),
    "auto_enter": (False, True, False),
    "auto_escape": (False, True, False),
}
CORRECTED = "読んでいただけますか"
GREETING = "よろしくお願いします"


def verify_punctuation_trace(stdout):
    """Return observed counts; never treat a native fallback as corrected."""
    lines = stdout.splitlines()
    if not lines or lines[0] != "rekey-session-v1\tmax":
        raise ValueError("Unexpected punctuation probe mode")
    configs, rows = {}, {}
    for line in lines[1:]:
        f = line.split("\t")
        if f[0] == "punctuation-config":
            if len(f) != 6 or f[1] in configs or any(x not in ("0", "1") for x in f[2:]):
                raise ValueError("Malformed or duplicate punctuation config")
            configs[f[1]] = tuple(x == "1" for x in f[2:])
        elif f[0] == "punctuation":
            if len(f) != 10 or (f[1], f[2]) in rows or any(x not in ("0", "1") for x in f[6:]):
                raise ValueError("Malformed or duplicate punctuation event")
            rows[f[1], f[2]] = (*f[3:6], *(x == "1" for x in f[6:]))
        else:
            raise ValueError(f"Unexpected punctuation evidence: {f[0]}")
    expected_configs, expected_rows = set(), set()
    counts = dict(retained_corrected=0, retained_native=0, direct=0,
                  auto=0, auto_repair_candidate=0)
    def event(case, stage):
        expected_rows.add((case, stage))
        try:
            return rows[case, stage]
        except KeyError as e:
            raise ValueError(f"Missing {case}/{stage}") from e
    def exact_mark(text, mark):
        # Do not accept duplicated, replaced, lost, or ASCII-converted marks.
        return bool(text) and text.endswith(mark) and text.count(mark) == 1 and all(
            x not in text for x in MARKS.values() if x != mark)
    for name, mark in MARKS.items():
        for scenario, (direct, auto, live) in SCENARIOS.items():
            case = f"{scenario}_{name}"
            expected_configs.add(case)
            cfg = configs.get(case)
            if cfg is None or cfg[:3] != (direct, auto, live) or (direct and not cfg[3]):
                raise ValueError(f"Wrong effective punctuation mode: {case}")
            before = event(case, "before")
            typed = event(case, "mark")
            if not before[0] or before[1]:
                raise ValueError(f"Lost or prematurely committed typing: {case}")
            if scenario == "direct_after_preview" and before[0] != GREETING:
                raise ValueError(f"Prior visible preview not witnessed: {case}")
            if direct:
                if typed[0] or not exact_mark(typed[1], mark) or not typed[6]:
                    raise ValueError(f"Direct punctuation did not produce one exact commit: {case}")
                after = event(case, "after")
                if after[1] or after[0]:
                    raise ValueError(f"Double commit after direct punctuation: {case}")
                counts["direct"] += 1
                continue
            if typed[1] or not exact_mark(typed[0], mark) or not typed[6]:
                raise ValueError(f"Early commit or lost punctuation: {case}")
            ready = event(case, "ready")
            if ready[1] or not exact_mark(ready[0], mark):
                raise ValueError(f"Invalid ready composition: {case}")
            action = event(case, "action")
            if scenario.endswith("escape"):
                if action[1]:
                    raise ValueError(f"Escape committed text: {case}")
            else:
                if action[0] or not exact_mark(action[1], mark) or not action[6]:
                    raise ValueError(f"Enter did not accept once: {case}")
            if auto:
                # Explicit auto-conversion is not a live preview. It may expose
                # a Rekey alternative if actual segmentation qualifies.
                if typed[3] or ready[3] or not typed[4] or not ready[4]:
                    raise ValueError(f"Auto-conversion was not a separate candidate route: {case}")
                counts["auto"] += 1
                counts["auto_repair_candidate"] += int(ready[5])
            else:
                if ready[0] == CORRECTED + mark:
                    if ready[4] or (not scenario.endswith("escape") and action[1] != ready[0]):
                        raise ValueError(f"Corrected visible composition was not preserved: {case}")
                    counts["retained_corrected"] += 1
                else:
                    if not scenario.endswith("escape") and action[1] == CORRECTED + mark:
                        raise ValueError(f"Correction committed without matching visible text: {case}")
                    counts["retained_native"] += 1
    if set(configs) != expected_configs or set(rows) != expected_rows:
        raise ValueError("Unexpected/missing punctuation scenarios")
    return counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", required=True, type=Path)
    parser.add_argument("--dataset", required=True, type=Path)
    args = parser.parse_args()
    if os.name != "nt":
        parser.error("Windows runner required; not desktop TSF")
    probe = args.probe.resolve(strict=True)
    data = args.dataset.resolve(strict=True)
    if not probe.is_file() or probe.suffix.lower() != ".exe":
        parser.error("Expected actual Windows probe executable")
    digest = verify_dataset(data)
    with tempfile.TemporaryDirectory(prefix="rekey-punctuation-ci-") as work:
        for delay in (0, 228):
            env = {**os.environ, "TEMP": work, "TMP": work}
            run = subprocess.run([
                str(probe), f"--probe_dataset={data}", "--probe_punctuation_matrix",
                "--probe_mode=max", "--probe_greeting_live",
                f"--probe_preview_delay={delay}",
            ], cwd=work, env=env, capture_output=True, text=True,
                encoding="utf-8", errors="strict", timeout=60, check=False)
            if run.returncode:
                raise ValueError(f"Punctuation SessionHandler failed at {delay}ms: {run.stderr}\n{run.stdout}")
            counts = verify_punctuation_trace(run.stdout)
            print(f"Windows synthetic key-code modes {delay}ms: {counts}; dictionary SHA-256 {digest}")
    print("No desktop TSF or physical keyboard layout claim. Retained native fallback remains distinct.")


if __name__ == "__main__":
    main()
