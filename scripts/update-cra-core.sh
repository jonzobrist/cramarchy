#!/usr/bin/env bash
# Refresh the explicit allowlist from a reviewed commit, never a working tree.
set -euo pipefail
cd "$(dirname "$0")/.."
dest=third_party/cra
if [[ ${1:-} == --check ]]; then
  (cd "$dest" && sha256sum --check --quiet SHA256SUMS)
  diff -u <(cut -c67- "$dest/SHA256SUMS") <(cd "$dest" && find . -type f ! -name SHA256SUMS | LC_ALL=C sort)
  exit
fi
if [[ $# != 2 || ! $2 =~ ^[0-9a-f]{40}$ ]]; then
  echo "Usage: $0 --check | /path/to/cra FULL_COMMIT_SHA" >&2
  exit 2
fi
source_dir=$1
revision=$2
git -C "$source_dir" cat-file -e "$revision^{commit}"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
copy() {
  mkdir -p "$stage/$(dirname "$1")"
  git -C "$source_dir" show "$revision:$1" >"$stage/$1"
}
copy LICENSE
copy Packages/CraCore/Package.swift
while read -r module; do
  [[ "$module" =~ ^[A-Za-z0-9_]+$ ]]
  copy "Packages/CraCore/Sources/CraCore/$module.swift"
  copy "Packages/CraCore/Tests/CraCoreTests/${module}Tests.swift"
done <core/sources.txt
for module in SidebarModel LittleAddress SidebarAddressEdit; do
  copy "Packages/CraCore/Sources/CraCore/$module.swift"
done
for fixture in Arc ArcStubContainer; do
  copy "Tests/Fixtures/$fixture/StorableSidebar.json"
done
printf '%s\n' "$revision" > "$stage/REVISION"
(cd "$stage" && find . -type f | LC_ALL=C sort | xargs sha256sum) > "$stage.manifest"
mv "$stage.manifest" "$stage/SHA256SUMS"
if [[ -f "$dest/SHA256SUMS" ]]; then
  "$0" --check
  git diff --quiet HEAD -- "$dest" || { echo "Commit local vendor changes first" >&2; exit 1; }
fi
mkdir -p "$dest"
cp -R "$stage"/. "$dest/"
"$0" --check
echo "Review the vendor diff, license and Swift test filters before committing."
