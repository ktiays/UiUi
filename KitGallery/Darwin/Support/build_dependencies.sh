#!/bin/bash
# Created by ktiays on 2026/9/22.
# Copyright (c) 2026 ktiays. All rights reserved.
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
UIUI_ROOT="$(cd "$SRCROOT/../.." && pwd)"
UIUI_IPR_SOURCE_DIR="$(python3 -c 'import os, sys; print(os.path.normpath(sys.argv[1]))' "${UIUI_IPR_SOURCE_DIR:-$UIUI_ROOT/External/IPR}")"
if [[ ! -f "$UIUI_IPR_SOURCE_DIR/CMakeLists.txt" && "$UIUI_IPR_SOURCE_DIR" == "$UIUI_ROOT/External/IPR" ]]; then
    python3 "$UIUI_ROOT/script/fetch_ipr.py" --dest "$UIUI_IPR_SOURCE_DIR"
fi
# The CMake build type of UiUi and IPR; keyed per build type and platform so trees stay isolated.
UIUI_BUILD_TYPE="${UIUI_DEPENDENCIES_BUILD_TYPE:-$CONFIGURATION}"
UIUI_CMAKE_DIR="$PROJECT_TEMP_DIR/UiUiDependencies/$UIUI_BUILD_TYPE-$PLATFORM_NAME"
UIUI_METALLIB="$(xcrun --find metallib)"
# The UIUI_SYSTEM_RESOURCES build setting (YES by default) ships UiUi.resources, the system
# symbols, in the app. With NO, icons fall back to text and the app is smaller.
if [[ "${UIUI_SYSTEM_RESOURCES:-YES}" == YES ]]; then
    UIUI_SYSTEM_RESOURCES_OPTION=ON
else
    UIUI_SYSTEM_RESOURCES_OPTION=OFF
fi
if [[ "$PLATFORM_NAME" == iphone* ]]; then
    UIUI_EXTRA_LIBRARIES="libUiUiUIKit.a libUiUiGallery.a"
    UIUI_PLATFORM_ARGS=(-DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT="$SDKROOT"
        -DCMAKE_OSX_DEPLOYMENT_TARGET="$IPHONEOS_DEPLOYMENT_TARGET"
        -DUIUI_BUILD_APPKIT=OFF -DUIUI_BUILD_UIKIT=ON)
    UIUI_TARGETS=(UiUiUIKit UiUiGallery UiUiShaders)
else
    UIUI_EXTRA_LIBRARIES="libUiUiAppKit.a"
    UIUI_PLATFORM_ARGS=(-DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOSX_DEPLOYMENT_TARGET"
        -DUIUI_BUILD_APPKIT=ON -DUIUI_BUILD_UIKIT=OFF)
    UIUI_TARGETS=(UiUiAppKit UiUiShaders)
fi
cmake -S "$UIUI_ROOT" -B "$UIUI_CMAKE_DIR" \
    -DUIUI_METAL_COMPILER="$(dirname "$UIUI_METALLIB")/metal" \
    -DCMAKE_BUILD_TYPE="$UIUI_BUILD_TYPE" "${UIUI_PLATFORM_ARGS[@]}" \
    -DCMAKE_OSX_ARCHITECTURES="${ARCHS// /;}" \
    -DUIUI_IPR_SOURCE_DIR="$UIUI_IPR_SOURCE_DIR" -DUIUI_BUILD_TESTS=OFF \
    -DUIUI_BUILD_SYSTEM_RESOURCES="$UIUI_SYSTEM_RESOURCES_OPTION"
cmake --build "$UIUI_CMAKE_DIR" --target "${UIUI_TARGETS[@]}" UiUiSystemResources UiUiGalleryResources --parallel 8
mkdir -p "$BUILT_PRODUCTS_DIR/UiUiLibraries" "$TARGET_BUILD_DIR/$UNLOCALIZED_RESOURCES_FOLDER_PATH"
for library in libUiUi.a $UIUI_EXTRA_LIBRARIES \
    libUiUiIPRMetal.a Typeset/libTypeset.a IPR/libIPRCore.a IPR/libIPRClipper2.a; do
    cp "$UIUI_CMAKE_DIR/$library" "$BUILT_PRODUCTS_DIR/UiUiLibraries/"
done
cp "$UIUI_CMAKE_DIR/default.metallib" "$TARGET_BUILD_DIR/$UNLOCALIZED_RESOURCES_FOLDER_PATH/"
cp "$UIUI_CMAKE_DIR/KitGallery.resources" "$TARGET_BUILD_DIR/$UNLOCALIZED_RESOURCES_FOLDER_PATH/"
if [[ "$UIUI_SYSTEM_RESOURCES_OPTION" == ON ]]; then
    cp "$UIUI_CMAKE_DIR/UiUi.resources" "$TARGET_BUILD_DIR/$UNLOCALIZED_RESOURCES_FOLDER_PATH/"
else
    rm -f "$TARGET_BUILD_DIR/$UNLOCALIZED_RESOURCES_FOLDER_PATH/UiUi.resources"
fi
