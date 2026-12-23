#!/usr/bin/env bash
# Capture the same narrow window with synthetic palettes and disposable profiles.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
out=$(mktemp -d "$PWD/build/messages-XXXXXX")
export HOME="$out/home"
theme="$HOME/.local/state/omarchy/current/theme"
mkdir -p "$theme"
for skin in cyberpunk dark light; do
    unset CRAMARCHY_MESSAGE_DESKTOP
    if [[ $skin != cyberpunk ]]; then
        export CRAMARCHY_MESSAGE_DESKTOP=1
    fi
    if [[ $skin == light ]]; then
        printf '%s\n' 'background = "#fafafa"' 'foreground = "#20222b"' 'accent = "#2457b5"' >"$theme/colors.toml"
    else
        printf '%s\n' 'background = "#181822"' 'foreground = "#eeeeff"' 'accent = "#e7be69"' >"$theme/colors.toml"
    fi
    for scale in 1 1.25 1.5 2; do
        export QT_SCALE_FACTOR="$scale" CRAMARCHY_MESSAGE_SHOTS="$out/$skin-$scale"
        bin/test-headless --browser messageSurfaces
    done
done
echo "Message captures saved under $out"
