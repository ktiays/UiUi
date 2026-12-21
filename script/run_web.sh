#!/usr/bin/env bash
# Created by ktiays on 2026/11/11.
# Copyright (c) 2026 ktiays. All rights reserved.
set -euo pipefail
UIUI_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
UIUI_WEB_ARGS=(--serve --watch)
if [[ "${UIUI_BUILD_TYPE:-Release}" == "Debug" ]]; then
    UIUI_WEB_ARGS+=(--debug)
fi
if [[ -n "${UIUI_BUILD_DIR:-}" ]]; then
    UIUI_WEB_ARGS+=(--build-dir "$UIUI_BUILD_DIR")
fi
if [[ -n "${UIUI_IPR_SOURCE_DIR:-}" ]]; then
    UIUI_WEB_ARGS+=(--ipr "$UIUI_IPR_SOURCE_DIR")
fi
if [[ -n "${UIUI_WEB_PORT:-}" ]]; then
    UIUI_WEB_ARGS+=(--port "$UIUI_WEB_PORT")
fi
exec python3 "$UIUI_ROOT/script/web/build.py" "${UIUI_WEB_ARGS[@]}" "$@"
