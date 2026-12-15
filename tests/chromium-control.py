"""Run the same extension popup as BrowserTest in a disposable Chromium profile."""
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile

folder = Path(__file__).resolve().parent / "extension"
# Chromium assigns a stable unpacked extension ID from its canonical Linux path.
digest = sha256(bytes(folder)).hexdigest()[:32]
extension = "".join(chr(ord("a") + int(x, 16)) for x in digest)
with tempfile.TemporaryDirectory() as profile:
    result = subprocess.run([
        "chromium", "--headless", "--disable-gpu", "--no-first-run",
        "--disable-background-networking", f"--user-data-dir={profile}",
        f"--disable-extensions-except={folder}", f"--load-extension={folder}",
        "--virtual-time-budget=2000", "--dump-dom",
        f"chrome-extension://{extension}/popup.html",
    ], capture_output=True, text=True, timeout=30)
    start = result.stdout.find("<title>")
    title = result.stdout[start + 7:result.stdout.find("</title>")] if start >= 0 else ""
    print(title or result.stderr[-500:])
    if result.returncode or not title.startswith("Tabs returned: "):
        raise SystemExit("No successful tab query in Chromium")
