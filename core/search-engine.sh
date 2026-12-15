#!/bin/sh
# Isolate the upstream enum from the platform-specific sidebar model.
set -eu
echo 'import Foundation'
sed -n '/^public enum SearchEngine:/,/^}/p' "$1"
