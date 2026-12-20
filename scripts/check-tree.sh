#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scripts/update-cra-core.sh --check
for script in bin/* scripts/*.sh core/*.sh tests/*.sh; do bash -n "$script"; done
sh -n tests/power/init
# The historical instrumentation targets v1.3.1. Shallow CI checkouts may lack that tag.
patch=docs/reviews/1.3-benchmark.patch
git apply --stat "$patch" >/dev/null
if git rev-parse --verify -q refs/tags/v1.3.1 >/dev/null; then
    base=$(mktemp -d)
    trap 'rm -rf "$base"' EXIT
    git archive v1.3.1 src/Main.qml tests/browser.cpp | tar -x -C "$base"
    (cd "$base" && git apply --check -) <"$patch"
fi
python3 - <<'PY'
import json, re
from pathlib import Path
from xml.etree import ElementTree as ET
for file in [*Path('.').glob('*.md'), *Path('docs').rglob('*.md'), Path('core/README.md')]:
    for url in re.findall(r'\]\(([^)]+)\)',file.read_text()):
        if '://' not in url:
            assert (file.parent/url.split('#')[0]).exists(),(file,url)
for node in ET.parse('src/resources.qrc').iter('file'):
    assert (Path('src') / node.text).is_file(), node.text
ET.parse('assets/icons/cramarchy.svg')
text=Path('docs/features.html').read_text()
tables=json.loads(text.split('const data=',1)[1].split(';\nconst views',1)[0])
assert len(tables)==4 and all(tables)
assert all(len(row)==6 for table in tables for row in table)
print('Verified vendor checksums, shell syntax, patch, local links, UI resources and inventory',list(map(len,tables)))
PY
