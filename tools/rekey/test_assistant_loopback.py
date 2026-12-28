"""Run only the disposable CI Qt probe against a synthetic loopback daemon."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json, os, pathlib, subprocess, sys, threading
MODEL = "rekey-synthetic:fixture"
TERM = "東日本テスト拠点"
DEVICE = "DEV-0017"
MASKED = "【REKEYAA】の機器 【REKEYAB】 を【REKEYAC】台確認しました"
posts = []
errors = []
class Handler(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass
    def send_json(self, value):
        payload = json.dumps(value, ensure_ascii=False).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)
    def do_GET(self):
        if self.path == "/api/status":
            self.send_json({"cloud": {"disabled": True}})
        elif self.path == "/api/tags":
            self.send_json({"models": [{"name": MODEL, "model": MODEL, "size": 1048576,
                                       "digest": "a"*64, "details": {"format": "gguf"}}]})
        else:
            self.send_error(404)
    def do_POST(self):
        try:
            assert self.path == "/api/chat"
            length = int(self.headers["Content-Length"])
            assert 0 < length < 16384
            raw = self.rfile.read(length)
            body = json.loads(raw)
            text = body["messages"][-1]["content"]
            assert body["model"] == MODEL and body["stream"] is False
            assert text == MASKED and TERM.encode() not in raw and DEVICE.encode() not in raw
            posts.append(text)
            assert len(posts) <= 2
            response = MASKED + "。" + ("【REKEYAA】" if len(posts) == 2 else "")
            self.send_json({"model": MODEL, "done": True, "done_reason": "stop",
                            "message": {"role": "assistant", "content": response}})
        except Exception as exc:
            errors.append(type(exc).__name__)
            self.send_error(400)
def main():
    executable = pathlib.Path(sys.argv[1]).resolve(strict=True)
    # Fail closed on a busy port; never talk to an existing local model.
    server = ThreadingHTTPServer(("127.0.0.1", 11434), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        subprocess.run([str(executable)], check=True, timeout=90)
        if errors or posts != [MASKED, MASKED]:
            raise RuntimeError(f"unexpected synthetic boundary result: {len(posts)} posts, {errors}")
        print("PASS exactly two masked synthetic requests; no selected literal or identifier on wire")
    finally:
        server.shutdown()
        server.server_close()
        thread.join(5)
if __name__ == "__main__":
    main()
