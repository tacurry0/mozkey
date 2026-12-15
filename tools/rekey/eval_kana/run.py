#!/usr/bin/env python3
"""Local C++20 kana-candidate microbenchmark. Reads only the synthetic set."""
import argparse
from pathlib import Path
import os
import platform
import re
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[2] / "src"
CASES = HERE / "cases.tsv"


def legacy_coverage() -> None:
    source = (SRC / "converter/key_corrector.cc").read_text(encoding="utf-8")
    table = source.split("RekeyReadingRule kRules[] = {", 1)[1].split("};", 1)[0]
    rules = re.findall(r'\{"([^"]+)", "[^"]*", "[^"]+", "[^"]+"\}', table)
    if len(rules) != 20 or len(set(rules)) != 20:
        raise RuntimeError("Check whether the v0.1 exact-reading table changed.")
    rows = [s.split("\t") for s in CASES.read_text(encoding="utf-8").splitlines()
            if s and s[0] != "#"]
    typo = [s[1] for s in rows if s[0] in {"business", "daily", "technical"}]
    if len(rows) != 88 or len(typo) != 30:
        raise RuntimeError("Fixture set changed; update comparison records.")
    print(f"legacy_exact_rule_hits={sum(k in rules for k in typo)}/{len(typo)}"
          " (key coverage only, NOT surface accuracy or top rank)", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", metavar="GIT_REF",
                        help="compare the extra regression set with a prior revision")
    parser.add_argument("--holdout", action="store_true",
                        help="report held-out results at both levels without a recall gate")
    args = parser.parse_args()
    cxx = os.environ.get("CXX", "g++")
    print(platform.platform(),
          subprocess.check_output([cxx, "--version"], text=True).splitlines()[0],
          flush=True)
    legacy_coverage()
    with tempfile.TemporaryDirectory() as temp:
        binary = Path(temp) / "kana_eval"
        def build(source: Path) -> None:
            subprocess.run([cxx, "-std=c++20", "-O2", "-Wall", "-Wextra",
                            "-Werror", "-I", SRC, source, HERE / "bench.cc",
                            "-o", binary], check=True)

        if args.baseline:
            previous = Path(temp) / "previous.cc"
            previous.write_bytes(subprocess.check_output(
                ["git", "show", f"{args.baseline}:src/rewriter/rekey_kana.cc"],
                cwd=SRC.parent))
            build(previous)
            print("baseline: extra regression set", flush=True)
            baseline = subprocess.run([binary, SRC / "data/dictionary_oss",
                                       HERE / "strong.tsv"])
            if baseline.returncode not in (0, 1):
                baseline.check_returncode()

        build(SRC / "rewriter/rekey_kana.cc")
        print("candidate: original regression set", flush=True)
        subprocess.run([binary, SRC / "data/dictionary_oss", CASES], check=True)
        print("candidate: extra regression set", flush=True)
        subprocess.run([binary, SRC / "data/dictionary_oss", HERE / "strong.tsv"],
                       check=True)
        print("candidate: opt-in maximum regression set", flush=True)
        subprocess.run([binary, SRC / "data/dictionary_oss", HERE / "max.tsv"],
                       check=True)

        if args.holdout:
            fixture = HERE / "holdout.tsv"
            rows = [s.split("\t") for s in fixture.read_text(encoding="utf-8").splitlines()
                    if s and not s.startswith("#")]
            if len(rows) != 41 or any(len(r) != 7 for r in rows):
                raise RuntimeError("The frozen holdout changed.")
            for level in (3, 4):
                print(f"holdout: level={level}", flush=True)
                run = subprocess.run([binary, SRC / "data/dictionary_oss",
                                      fixture, str(level)],
                                     check=False, text=True, stdout=subprocess.PIPE)
                print(run.stdout, end="", flush=True)
                if run.returncode not in (0, 1):
                    run.check_returncode()
                probes = re.search(r"\bprobes_max=(\d+)\b", run.stdout)
                if not probes or int(probes[1]) > 16:
                    raise RuntimeError("Holdout exceeded the dictionary lookup budget.")
                if any(int(n) for n in re.findall(r"\bunwanted=(\d+)\b", run.stdout)):
                    raise RuntimeError("Holdout produced unwanted candidates.")


if __name__ == "__main__":
    main()
