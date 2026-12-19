#!/usr/bin/env bash
# Run inside bin/test-headless's disposable Sway session.
set -euo pipefail
root=$(mktemp -d "${CRAMARCHY_TEST_DIR:?Run bin/test-headless --staged}/stage.XXXXXX")
export HOME="$root/home" XDG_DATA_HOME="$root/data" XDG_CONFIG_HOME="$root/config" XDG_CACHE_HOME="$root/cache"
mkdir -p "$HOME"
unset LD_LIBRARY_PATH LD_PRELOAD
DESTDIR="$root" cmake --install build --prefix /usr
prefix="$root/usr"
exe="$prefix/bin/cramarchy"
desktop="$prefix/share/applications/cramarchy.desktop"
version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' build/CMakeCache.txt)
[[ -n "$version" && -x "$exe" ]]
desktop-file-validate "$desktop"
for entry in 'Exec=cramarchy %U' 'Exec=cramarchy --private' 'Icon=cramarchy' 'StartupWMClass=cramarchy'; do
    grep -Fxq "$entry" "$desktop" || { echo "Missing desktop entry $entry" >&2; exit 1; }
done
for asset in icons/hicolor/scalable/apps/cramarchy.svg licenses/cramarchy/{LICENSE,LICENSE.scaffold,LICENSE.cra,LICENSE.swift-runtime} doc/cramarchy/{features.html,PARITY.md}; do
    [[ -s "$prefix/share/$asset" ]] || { echo "Missing $asset" >&2; exit 1; }
done
# Verify the loader actually selects this copy even if a system core exists.
libdir=$(sed -n 's/^CMAKE_INSTALL_LIBDIR:PATH=//p' build/CMakeCache.txt)
core="$prefix/$libdir/cramarchy/libCramarchyCore.so"
readelf -d "$exe" | grep -F '[$ORIGIN/../'"$libdir"'/cramarchy]'
resolved=$(ldd "$exe" | sed -n 's/^[[:space:]]*libCramarchyCore.so => \(.*\) (0x.*$/\1/p')
[[ -f "$core" && "$resolved" -ef "$core" ]] || { echo "Staged core lookup failed" >&2; exit 1; }
[[ $(QT_QPA_PLATFORM=invalid "$exe" --version) == "Cramarchy $version-dev" ]]
echo "PASS staged desktop files, core resolution and version $version-dev"
python3 tests/storage.py "$exe"
previous=()
if [[ -n "${CRAMARCHY_132_BINARY:-}" ]]; then
    previous=("$CRAMARCHY_132_BINARY")
fi
dbus-run-session --config-file="$PWD/tests/isolated-bus.conf" -- python3 tests/launcher.py "$exe" "$version-dev" "${previous[@]}"
