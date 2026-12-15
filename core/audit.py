"""Measure self-contained Swift source sets without changing upstream files."""
import csv
import sys
from pathlib import Path
import re
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
if len(sys.argv) != 2:
    raise SystemExit("Usage: python3 core/audit.py /path/to/full/cra")
ROOT = Path(sys.argv[1]).resolve() / "Packages/CraCore/Sources/CraCore"
if not (ROOT / "AgentMarks.swift").is_file():
    raise SystemExit("Expected the full upstream source tree")
FILES = sorted(ROOT.rglob("*.swift"))


def probe(directory, adapt):
    remaining = []
    for source in FILES:
        text = source.read_text()
        if "import Darwin" in text:
            continue
        if "import CoreGraphics" in text:
            if adapt:
                text = text.replace("import CoreGraphics", "import Foundation")
            elif "#if canImport(CoreGraphics)" not in text:
                continue
        if (directory / source.name).exists():
            raise ValueError(f"Duplicate Swift filename {source.name}")
        (directory / source.name).write_text(text)
        remaining.append(source.name)
    while remaining:
        print(f"Checking {len(remaining)} files, Foundation substitution = {adapt}", flush=True)
        result = subprocess.run(
            ["swiftc", "-swift-version", "5", "-typecheck", "-whole-module-optimization",
             "-module-name", "CraCore", *remaining],
            cwd=directory, capture_output=True, text=True)
        if result.returncode == 0:
            return set(remaining)
        errors = set(re.findall(r"^([^\n:]+\.swift):\d+:\d+: error:", result.stderr, re.M))
        if result.returncode < 0 or not errors.intersection(remaining):
            raise RuntimeError(result.stderr)
        remaining = [name for name in remaining if name not in errors]
    raise RuntimeError("No self-contained set found")


def report(plain, foundation):
    linked = set((HERE / "sources.txt").read_text().splitlines())
    with (HERE / "portability.csv").open("w", newline="") as output:
        writer = csv.writer(output, lineterminator="\n")
        writer.writerow(["CraCore source", "In build", "Unchanged set", "Foundation experiment", "Platform import"])
        for source in FILES:
            text = source.read_text()
            platform = "Darwin" if "import Darwin" in text else (
                "CoreGraphics" if "import CoreGraphics" in text else "")
            writer.writerow([source.relative_to(ROOT), "yes" if source.stem in linked else ("SearchEngine only" if source.stem == "SidebarModel" else "no"),
                             "pass" if source.name in plain else "excluded",
                             "pass" if source.name in foundation else "excluded", platform])
    print(f"{len(plain)} unchanged, {len(foundation)} in the Foundation experiment")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as first, tempfile.TemporaryDirectory() as second:
        report(probe(Path(first), False), probe(Path(second), True))
