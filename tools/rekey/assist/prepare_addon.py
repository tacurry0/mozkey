"""Build one or both developer add-ons entirely from local files. Never installs."""
from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys

from check_workers import SPEECH, WRITER, verify

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parents[1]


def stage(kind: str, archive: Path, model: Path, output: Path):
    destination = "q3.gguf" if kind == "writer" else "ggml-small-q5_1.bin"
    digest = WRITER if kind == "writer" else SPEECH
    verify(model, digest)
    build = output / ("build-" + kind)
    target = "rekey-" + kind
    stage_dir = output / "staging"
    subprocess.run([
        "cmake", "-S", HERE, "-B", build, "-A", "x64",
        "-DBACKEND=" + kind, "-DARCHIVE=" + str(archive.resolve()),
    ], check=True)
    subprocess.run([
        "cmake", "--build", build, "--target", target, "--config", "Release",
        "--parallel", "3",
    ], check=True)
    subprocess.run([
        "cmake", "--install", build, "--config", "Release", "--prefix", stage_dir,
    ], check=True)
    exe = stage_dir / (target + ".exe")
    # Never use the fallback "scan whatever happened to be in bazel-bin".
    for audit in ("check_no_network_imports.py", "check_no_network_strings.py"):
        subprocess.run([sys.executable, TOOLS / audit, exe], check=True)
    with exe.open("rb") as f:
        actual = hashlib.file_digest(f, "sha256").hexdigest()
    exe.with_suffix(".exe.sha256").write_text(actual, encoding="ascii")
    shutil.copyfile(model, stage_dir / destination)
    verify(stage_dir / destination, digest)
    subprocess.run([sys.executable, HERE / "check_workers.py", "--" + kind, exe],
                   cwd=stage_dir, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--writer", nargs=2, type=Path, metavar=("LLAMA_TGZ", "GGUF"))
    parser.add_argument("--speech", nargs=2, type=Path, metavar=("WHISPER_TGZ", "BIN"))
    parser.add_argument("--output", required=True, type=Path, help="New scratch directory")
    args = parser.parse_args()
    if os.name != "nt" or not (args.writer or args.speech):
        parser.error("Use Windows x64 and specify --writer or --speech or both")
    root = args.output.resolve()
    if root.is_relative_to(HERE.parents[2]):
        parser.error("Staging must be outside the source tree")
    root.mkdir(parents=True, exist_ok=False)
    for kind in ("writer", "speech"):
        files = getattr(args, kind)
        if files:
            stage(kind, *files, root)
    (root / "staging").rename(root / "Assist")
    print("Local-only development pack staged, not signed or installed. Do not redistribute.")


if __name__ == "__main__":
    main()
