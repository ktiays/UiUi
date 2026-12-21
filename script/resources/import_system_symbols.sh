#!/bin/bash
# Created by ktiays on 2026/9/25.
# Copyright (c) 2026 ktiays. All rights reserved.

# Collects the symbols listed in a manifest (Resources/System.json by default) from this Mac's
# system symbols into <output directory>: one <name>.json outline per symbol and Import.json,
# which records the OS build. The outlines are never committed; on macOS the build runs this
# script into its build directory, and a deployment can collect them once and pass the directory
# to CMake as UIUI_SYSTEM_SYMBOLS_DIR.
#
#     script/resources/import_system_symbols.sh <output directory> [manifest]
set -euo pipefail
if [[ $# -lt 1 || $# -gt 2 ]]; then
    echo "usage: $0 <output directory> [manifest]" >&2
    exit 2
fi
root="$(cd "$(dirname "$0")/../.." && pwd)"
output="$1"
manifest="${2:-$root/Resources/System.json}"
build="$(mktemp -d)"
trap 'rm -rf "$build"' EXIT
# The tool runs on this Mac whatever the build targets: an Xcode build for iOS exports SDKROOT
# and IPHONEOS_DEPLOYMENT_TARGET, which would otherwise select the iOS SDK and platform.
env -u SDKROOT -u IPHONEOS_DEPLOYMENT_TARGET -u TVOS_DEPLOYMENT_TARGET -u XROS_DEPLOYMENT_TARGET \
    xcrun --sdk macosx clang++ -std=c++20 -fobjc-arc -O2 -mmacosx-version-min=13.0 -framework AppKit \
    "$root/script/resources/SymbolImporter/main.mm" -o "$build/SymbolImporter"
"$build/SymbolImporter" "$manifest" "$output"
