#!/usr/bin/env python3
"""Local C++20 kana-candidate microbenchmark. Reads only the synthetic set."""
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
    cxx = os.environ.get("CXX", "g++")
    print(platform.platform(),
          subprocess.check_output([cxx, "--version"], text=True).splitlines()[0],
          flush=True)
    legacy_coverage()
    with tempfile.TemporaryDirectory() as temp:
        binary = Path(temp) / "kana_eval"
        subprocess.run([cxx, "-std=c++20", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-I", SRC, SRC / "rewriter/rekey_kana.cc",
                        HERE / "bench.cc", "-o", binary], check=True)
        subprocess.run([binary, SRC / "data/dictionary_oss", CASES], check=True)


if __name__ == "__main__":
    main()
