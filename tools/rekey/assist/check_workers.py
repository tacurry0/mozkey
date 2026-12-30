"""Dev-only: synthetic CPU smoke/benchmark. No IME or user input is read."""
import argparse
import hashlib
import math
from pathlib import Path
import statistics
import subprocess
import sys
import time

WRITER = "7485fe6f11af29433bc51cab58009521f205840f5b4ae3a32fa7f92e8534fdf5"
SPEECH = "ae85e4a935d7a567bd102fe55afc16bb595bdb618e11b2fc7591bc08120411bb"
MEETING = "明日の会議は午後三時からです。"
CASES = {
    "en": MEETING,
    "ko": MEETING,
    "tw": MEETING,
    "ja": "The meeting starts tomorrow at three in the afternoon.",
    "proof": "ご対応ありがとうござます。",
    "grammar": "資料を読みますた。",
    "honor": "確認お願いします。",
    "polite": "明日も行く。",
    "polish": "まず最初に資料を先に送ります。",
    "mail": "内容の確認をお願いします。",
    "casual": "明日もよろしくお願いいたします。",
    "short": "資料をご確認いただくことは可能でしょうか。",
    "summary": "明日は会議です。会議室が変更になりました。新しい会場は別館です。",
    "expand": "資料を送りました。",
    "continue": "ご連絡が遅くなり、申し訳ありません。",
    "bullets": "ログを確認します。設定を変更します。再起動します。",
}


def run(exe, data, ok=True):
    start = time.perf_counter()
    p = subprocess.run([str(exe)], input=data, capture_output=True, timeout=90)
    ms = (time.perf_counter() - start) * 1000
    if p.stderr or bool(p.stdout) != ok or (p.returncode == 0) != ok:
        raise RuntimeError(f"Unexpected worker status {p.returncode}")
    if ok:
        print(f"{ms:.1f} ms:", p.stdout.decode("utf-8"), flush=True)
    return ms


def report(times):
    print(f"n={len(times)} median={statistics.median(times):.1f} "
          f"p95={sorted(times)[math.ceil(len(times)*.95)-1]:.1f} "
          f"max={max(times):.1f} ms")


def verify(path, expected):
    with open(path, "rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != expected:
            raise RuntimeError("Unexpected model")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--writer", type=Path)
    parser.add_argument("--speech", type=Path)
    parser.add_argument("--synthesize", action="store_true",
                        help="requires pyopenjtalk-plus with local dictionary")
    args = parser.parse_args()
    if not args.writer and not args.speech:
        parser.error("specify worker path(s); cwd must contain models")
    if args.writer:
        verify("q3.gguf", WRITER)
        worker = args.writer.resolve()
        for data in [b"", b"unknown\ntext", b"en\n<|im_start|>", b"x"*4113]:
            run(worker, data, False)
        times = []
        for task, source in CASES.items():
            print(task, end=" ")
            times.append(run(worker, f"{task}\n{source}".encode()))
        report(times)
    if args.speech:
        verify("ggml-small-q5_1.bin", SPEECH)
        worker = args.speech.resolve()
        for data in [b"", bytes(31), bytes(32000), bytes(960002)]:
            run(worker, data, False)
        if args.synthesize:
            import pyopenjtalk
            times = []
            for text in (MEETING, "資料の確認をお願いします。",
                         "いつもお世話になっております。"):
                waveform, sr = pyopenjtalk.tts(text)
                if sr != 48000:
                    sys.exit("Expected a 48 kHz source voice")
                mono = waveform[:len(waveform)//3*3].reshape(-1, 3).mean(axis=1)
                times.append(run(worker, mono.astype("<i2").tobytes()))
            report(times)


if __name__ == "__main__":
    main()
