# Created by ktiays on 2026/9/25.
# Copyright (c) 2026 ktiays. All rights reserved.

# Resource archives: the built-in archive compiled into UiUi and UiUi.resources, the separately
# shipped system resources. Manifests and every file they list are build dependencies; binaries
# never read the source checkout at runtime.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(UIUI_RESOURCE_COMPILER "${CMAKE_CURRENT_SOURCE_DIR}/script/resources/build_resources.py")

# Sets `outVariable` to the files `manifest` compiles; editing the manifest reconfigures. Extra
# arguments are passed to the resource compiler (--symbols, --images-only).
function(uiui_resource_inputs manifest outVariable)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${UIUI_RESOURCE_COMPILER}" "${manifest}" --list-inputs ${ARGN}
        OUTPUT_VARIABLE inputs
        ERROR_VARIABLE error
        RESULT_VARIABLE result
    )
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Invalid resource manifest ${manifest}: ${error}")
    endif()
    set(${outVariable} "${inputs}" PARENT_SCOPE)
endfunction()

set(UIUI_BUILTIN_RESOURCE_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/Resources/BuiltIn.json")
uiui_resource_inputs("${UIUI_BUILTIN_RESOURCE_MANIFEST}" UIUI_BUILTIN_RESOURCE_INPUTS)
set(UIUI_BUILTIN_RESOURCE_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/Resources/BuiltInResources.cpp")
add_custom_command(OUTPUT "${UIUI_BUILTIN_RESOURCE_SOURCE}"
    COMMAND "${Python3_EXECUTABLE}" "${UIUI_RESOURCE_COMPILER}" "${UIUI_BUILTIN_RESOURCE_MANIFEST}"
        --embed "${UIUI_BUILTIN_RESOURCE_SOURCE}"
    DEPENDS "${UIUI_BUILTIN_RESOURCE_MANIFEST}" ${UIUI_BUILTIN_RESOURCE_INPUTS} "${UIUI_RESOURCE_COMPILER}"
    VERBATIM)
target_sources(UiUi PRIVATE "${UIUI_BUILTIN_RESOURCE_SOURCE}")

# Without the system resources, Image::systemNamed returns null and icons fall back to text.
# Defaults to ON on macOS hosts (where symbols are collected locally) and OFF elsewhere unless
# UIUI_SYSTEM_SYMBOLS_DIR is supplied.
option(UIUI_BUILD_SYSTEM_RESOURCES "Build and ship UiUi.resources (system symbols)" ${CMAKE_HOST_APPLE})
# Plain executables in this directory find the archive beside themselves.
set(UIUI_SYSTEM_RESOURCES "${CMAKE_CURRENT_BINARY_DIR}/UiUi.resources")
# The symbol outlines are Apple's and never enter the source tree. A deployment that collected
# them elsewhere (script/resources/import_system_symbols.sh) names their directory here; when it
# is empty, a macOS host collects them from its own system symbols into the build directory.
set(UIUI_SYSTEM_SYMBOLS_DIR "" CACHE PATH
    "Directory of collected system symbol outlines (<name>.json); empty collects them at build time on macOS")
if(UIUI_BUILD_SYSTEM_RESOURCES)
    set(UIUI_SYSTEM_RESOURCE_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/Resources/System.json")
    if(UIUI_SYSTEM_SYMBOLS_DIR)
        set(UIUI_SYSTEM_SYMBOLS "${UIUI_SYSTEM_SYMBOLS_DIR}")
        uiui_resource_inputs("${UIUI_SYSTEM_RESOURCE_MANIFEST}" UIUI_SYSTEM_RESOURCE_INPUTS
            --symbols "${UIUI_SYSTEM_SYMBOLS}")
    elseif(CMAKE_HOST_APPLE)
        set(UIUI_SYSTEM_SYMBOLS "${CMAKE_CURRENT_BINARY_DIR}/Resources/SystemSymbols")
        set(UIUI_SYSTEM_SYMBOL_IMPORTER "${CMAKE_CURRENT_SOURCE_DIR}/script/resources/import_system_symbols.sh")
        add_custom_command(OUTPUT "${UIUI_SYSTEM_SYMBOLS}/Import.json"
            COMMAND "${UIUI_SYSTEM_SYMBOL_IMPORTER}" "${UIUI_SYSTEM_SYMBOLS}" "${UIUI_SYSTEM_RESOURCE_MANIFEST}"
            DEPENDS "${UIUI_SYSTEM_RESOURCE_MANIFEST}" "${UIUI_SYSTEM_SYMBOL_IMPORTER}"
                "${CMAKE_CURRENT_SOURCE_DIR}/script/resources/SymbolImporter/main.mm"
            COMMENT "Collecting system symbols from this Mac"
            VERBATIM)
        uiui_resource_inputs("${UIUI_SYSTEM_RESOURCE_MANIFEST}" UIUI_SYSTEM_RESOURCE_INPUTS --images-only)
        list(APPEND UIUI_SYSTEM_RESOURCE_INPUTS "${UIUI_SYSTEM_SYMBOLS}/Import.json")
    else()
        message(FATAL_ERROR
            "UiUi.resources needs the system symbol outlines, which are collected on macOS. Set "
            "UIUI_SYSTEM_SYMBOLS_DIR to a directory collected by script/resources/import_system_symbols.sh, "
            "or configure with -DUIUI_BUILD_SYSTEM_RESOURCES=OFF.")
    endif()
    add_custom_command(OUTPUT "${UIUI_SYSTEM_RESOURCES}"
        COMMAND "${Python3_EXECUTABLE}" "${UIUI_RESOURCE_COMPILER}" "${UIUI_SYSTEM_RESOURCE_MANIFEST}"
            --symbols "${UIUI_SYSTEM_SYMBOLS}" --output "${UIUI_SYSTEM_RESOURCES}"
        DEPENDS "${UIUI_SYSTEM_RESOURCE_MANIFEST}" ${UIUI_SYSTEM_RESOURCE_INPUTS} "${UIUI_RESOURCE_COMPILER}"
        VERBATIM)
    add_custom_target(UiUiSystemResources ALL DEPENDS "${UIUI_SYSTEM_RESOURCES}")
    if(EMSCRIPTEN)
        # The browser build compiles only the symbols referenced by UiUi and KitGallery, at the three
        # weights they request, directly into static storage (ResourceArchive::vectorGlyph falls back to
        # the nearest weight for any other weight), avoiding an emulated file system and runtime copies.
        set(UIUI_WEB_SYMBOL_SCAN_DIRS
            "${CMAKE_CURRENT_SOURCE_DIR}/Source"
            "${CMAKE_CURRENT_SOURCE_DIR}/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Web"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Web"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGallery"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGalleryIOS/Gallery"
        )
        file(GLOB_RECURSE UIUI_WEB_SYMBOL_SCAN_SOURCES CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Web/*.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Web/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Web/*.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Web/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGallery/*.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGallery/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGalleryIOS/Gallery/*.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGalleryIOS/Gallery/*.h"
        )
        set(UIUI_WEB_SYSTEM_RESOURCES_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/Resources/WebSystemResources.cpp")
        add_custom_command(OUTPUT "${UIUI_WEB_SYSTEM_RESOURCES_SOURCE}"
            COMMAND "${Python3_EXECUTABLE}" "${UIUI_RESOURCE_COMPILER}" "${UIUI_SYSTEM_RESOURCE_MANIFEST}"
                --symbols "${UIUI_SYSTEM_SYMBOLS}"
                --weights regular,medium,semibold
                --referenced-by ${UIUI_WEB_SYMBOL_SCAN_DIRS}
                --symbol webSystemResourceArchive
                --embed "${UIUI_WEB_SYSTEM_RESOURCES_SOURCE}"
            DEPENDS "${UIUI_SYSTEM_RESOURCE_MANIFEST}" ${UIUI_SYSTEM_RESOURCE_INPUTS}
                ${UIUI_WEB_SYMBOL_SCAN_SOURCES} "${UIUI_RESOURCE_COMPILER}"
            VERBATIM)
        target_sources(UiUi PRIVATE "${UIUI_WEB_SYSTEM_RESOURCES_SOURCE}")
        target_compile_definitions(UiUi PRIVATE UIUI_WEB_SYSTEM_RESOURCES=1)
    elseif(ANDROID)
        # Android embeds the symbols referenced by UiUi and KitGallery directly into static storage,
        # avoiding APK asset decompression and runtime copies.
        set(UIUI_ANDROID_SYMBOL_SCAN_DIRS
            "${CMAKE_CURRENT_SOURCE_DIR}/Source"
            "${CMAKE_CURRENT_SOURCE_DIR}/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Android"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Android/Drawing"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Android/jni"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGallery"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGalleryIOS/Gallery"
        )
        file(GLOB_RECURSE UIUI_ANDROID_SYMBOL_SCAN_SOURCES CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Android/*.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Android/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Android/Drawing/*.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Android/Drawing/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Android/jni/*.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Android/jni/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGallery/*.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGallery/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGalleryIOS/Gallery/*.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Darwin/KitGalleryIOS/Gallery/*.h"
        )
        set(UIUI_ANDROID_SYSTEM_RESOURCES_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/Resources/AndroidSystemResources.cpp")
        add_custom_command(OUTPUT "${UIUI_ANDROID_SYSTEM_RESOURCES_SOURCE}"
            COMMAND "${Python3_EXECUTABLE}" "${UIUI_RESOURCE_COMPILER}" "${UIUI_SYSTEM_RESOURCE_MANIFEST}"
                --symbols "${UIUI_SYSTEM_SYMBOLS}"
                --weights regular,medium,semibold
                --referenced-by ${UIUI_ANDROID_SYMBOL_SCAN_DIRS}
                --symbol androidSystemResourceArchive
                --embed "${UIUI_ANDROID_SYSTEM_RESOURCES_SOURCE}"
            DEPENDS "${UIUI_SYSTEM_RESOURCE_MANIFEST}" ${UIUI_SYSTEM_RESOURCE_INPUTS}
                ${UIUI_ANDROID_SYMBOL_SCAN_SOURCES} "${UIUI_RESOURCE_COMPILER}"
            VERBATIM)
        target_sources(UiUi PRIVATE "${UIUI_ANDROID_SYSTEM_RESOURCES_SOURCE}")
        target_compile_definitions(UiUi PRIVATE UIUI_ANDROID_SYSTEM_RESOURCES=1)
    endif()
else()
    # A stale archive from an earlier configuration would otherwise still be found.
    file(REMOVE "${UIUI_SYSTEM_RESOURCES}")
    add_custom_target(UiUiSystemResources)
endif()

# Adds UiUi.resources to an application bundle's Resources directory.
function(uiui_add_system_resources target)
    if(UIUI_BUILD_SYSTEM_RESOURCES)
        add_dependencies(${target} UiUiSystemResources)
        target_sources(${target} PRIVATE "${UIUI_SYSTEM_RESOURCES}")
        set_source_files_properties("${UIUI_SYSTEM_RESOURCES}" PROPERTIES GENERATED TRUE MACOSX_PACKAGE_LOCATION Resources)
    endif()
endfunction()

# KitGallery's wallpaper archive, separate from UiUi.resources so non-gallery binaries stay lean.
# Wallpaper assets under KitGallery/Resources/KitGallery/ are optional and ignored by git; when absent,
# an empty archive is emitted and GalleryWallpaperView falls back to solid colors.
set(UIUI_GALLERY_RESOURCES "${CMAKE_CURRENT_BINARY_DIR}/KitGallery.resources")
set(UIUI_GALLERY_RESOURCE_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Resources/KitGallery.json")
uiui_resource_inputs("${UIUI_GALLERY_RESOURCE_MANIFEST}" UIUI_GALLERY_RESOURCE_INPUTS --allow-missing-images)
add_custom_command(OUTPUT "${UIUI_GALLERY_RESOURCES}"
    COMMAND "${Python3_EXECUTABLE}" "${UIUI_RESOURCE_COMPILER}" "${UIUI_GALLERY_RESOURCE_MANIFEST}"
        --allow-missing-images
        --output "${UIUI_GALLERY_RESOURCES}"
    DEPENDS "${UIUI_GALLERY_RESOURCE_MANIFEST}" ${UIUI_GALLERY_RESOURCE_INPUTS} "${UIUI_RESOURCE_COMPILER}"
    VERBATIM)
add_custom_target(UiUiGalleryResources DEPENDS "${UIUI_GALLERY_RESOURCES}")

# Adds KitGallery.resources to a gallery application bundle's Resources directory.
function(uiui_add_gallery_resources target)
    add_dependencies(${target} UiUiGalleryResources)
    target_sources(${target} PRIVATE "${UIUI_GALLERY_RESOURCES}")
    set_source_files_properties("${UIUI_GALLERY_RESOURCES}" PROPERTIES GENERATED TRUE MACOSX_PACKAGE_LOCATION Resources)
endfunction()
