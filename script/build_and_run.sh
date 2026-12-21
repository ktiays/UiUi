#!/usr/bin/env bash
# Created by ktiays on 2026/9/19.
# Copyright (c) 2026 ktiays. All rights reserved.
set -euo pipefail
UIUI_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
UIUI_MODE="${1:-run}"
if [[ "$UIUI_MODE" == --web ]]; then
    shift
    exec "$UIUI_ROOT/script/run_web.sh" "$@"
fi
UIUI_DERIVED_DATA="${UIUI_BUILD_DIR:-$UIUI_ROOT/.build/KitGallery}"
UIUI_BUILD_TYPE="${UIUI_BUILD_TYPE:-Release}"
pkill -x KitGallery >/dev/null 2>&1 || true
UIUI_XCODE_ARGS=()
if [[ -n "${UIUI_IPR_SOURCE_DIR:-}" ]]; then
    UIUI_XCODE_ARGS+=("UIUI_IPR_SOURCE_DIR=$UIUI_IPR_SOURCE_DIR")
fi
xcodebuild -project "$UIUI_ROOT/KitGallery/Darwin/KitGallery.xcodeproj" -scheme KitGallery \
    -configuration "$UIUI_BUILD_TYPE" -derivedDataPath "$UIUI_DERIVED_DATA" \
    "${UIUI_XCODE_ARGS[@]}" CODE_SIGNING_ALLOWED=NO build
UIUI_APP="$UIUI_DERIVED_DATA/Build/Products/$UIUI_BUILD_TYPE/KitGallery.app"
case "$UIUI_MODE" in
    run) /usr/bin/open -n "$UIUI_APP" ;;
    --verify) /usr/bin/open -n "$UIUI_APP"; sleep 1; pgrep -x KitGallery >/dev/null ;;
    --debug) lldb -- "$UIUI_APP/Contents/MacOS/KitGallery" ;;
    --logs|--telemetry) /usr/bin/open -n "$UIUI_APP"; /usr/bin/log stream --info --style compact --predicate 'process == "KitGallery"' ;;
    *) echo "usage: $0 [run|--web|--verify|--debug|--logs|--telemetry]" >&2; exit 2 ;;
esac
