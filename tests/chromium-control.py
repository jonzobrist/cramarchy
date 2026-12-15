"""Run the same extension popup as BrowserTest in a disposable Chromium profile."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import threading
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile

folder = Path(__file__).resolve().parent / "extension"
# Chromium assigns a stable unpacked extension ID from its canonical Linux path.
digest = sha256(bytes(folder)).hexdigest()[:32]
extension = "".join(chr(ord("a") + int(x, 16)) for x in digest)


def options(profile):
    return [
        "chromium", "--headless", "--disable-gpu", "--no-first-run",
        "--disable-background-networking", f"--user-data-dir={profile}",
        f"--disable-extensions-except={folder}", f"--load-extension={folder}",
    ]

class Barrier(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/wait":
            self.server.finished.wait(8)
        elif self.path == "/done":
            self.server.finished.set()
        self.send_response(204)
        self.end_headers()


with tempfile.TemporaryDirectory() as profile:
    result = subprocess.run([
        *options(profile), "--virtual-time-budget=2000", "--dump-dom",
        f"chrome-extension://{extension}/popup.html",
    ], capture_output=True, text=True, timeout=30)
    if result.returncode or "<title>Tabs returned: 1</title>" not in result.stdout:
        raise SystemExit(result.stderr[-500:] or "Chromium extension query failed")
    print("Tabs returned: 1")

with tempfile.TemporaryDirectory() as profile, ThreadingHTTPServer(("127.0.0.1", 0), Barrier) as server:
    server.finished = threading.Event()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    result = subprocess.run([
        *options(profile), "--dump-dom",
        f"chrome-extension://{extension}/lifecycle.html#{server.server_port}",
    ], capture_output=True, text=True, timeout=30)
    server.shutdown()
    if result.returncode or "<title>Lifecycle passed</title>" not in result.stdout:
        raise SystemExit(result.stdout[:500] or result.stderr[-500:])
    print("Create, select, close and re-query passed")
