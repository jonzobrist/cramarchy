#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
core=../third_party/cra/Packages/CraCore
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
mkdir -p "$temp/Sources/CraCore" "$temp/Tests/CraCoreTests/Fixtures"
cp "$core/Package.swift" "$temp/"
while read -r file; do
    cp "$core/Sources/CraCore/$file.swift" "$temp/Sources/CraCore/"
    cp "$core/Tests/CraCoreTests/${file}Tests.swift" "$temp/Tests/CraCoreTests/"
done < sources.txt
sh search-engine.sh "$core/Sources/CraCore/SidebarModel.swift" > "$temp/Sources/CraCore/SearchEngine.swift"
sed -i 's/^import CoreGraphics$/import Foundation/' "$temp"/{Sources/CraCore,Tests/CraCoreTests}/*.swift
# Only the compact layout suite is independent of AppSettings in this file.
sed -i '6,41d;56,$d' "$temp/Tests/CraCoreTests/SidebarDensityTests.swift"
# IDNDisplayTests also exercise two desktop callers. Skip the four iPhone assertions.
cp "$core"/Sources/CraCore/{LittleAddress,SidebarAddressEdit}.swift "$temp/Sources/CraCore/"
sed -i '/^[[:space:]]*#expect(MobileSuggestions\./d' "$temp/Tests/CraCoreTests/TypedURLTests.swift"
# The settings model is outside the Linux core.
sed -i '/AppSettings().chatGPTInCommandBar/d' "$temp/Tests/CraCoreTests/ChatGPTCommandBarTests.swift"
swift test --package-path "$temp" -j 4
