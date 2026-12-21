# Created by ktiays on 2026/11/10.
# Copyright (c) 2026 ktiays. All rights reserved.

# The browser host and KitGallery for the web: UiUi over IPR's WebGPU or WebGL 2 backend, compiled with
# Emscripten. script/web/build.py configures one or both builds with IPR's pinned Emscripten SDK (and Dawn
# port for WebGPU) and stages them behind KitGalleryWeb.html (KitGallery/Web/README.md).
if(TARGET IPRWebGL AND TARGET IPRWebGPU)
    message(FATAL_ERROR "Configure either -DIPR_WEBGPU=ON or -DIPR_WEBGL=ON per build directory")
elseif(TARGET IPRWebGL)
    set(UIUI_WEB_BACKEND_TARGET IPRWebGL)
    set(UIUI_WEB_OUTPUT_NAME KitGalleryWebGL)
    set(UIUI_WEB_HAS_WEBGPU "false")
    set(UIUI_WEB_HAS_WEBGL "true")
    set(UIUI_WEB_IS_WEBGL ON)
elseif(TARGET IPRWebGPU)
    set(UIUI_WEB_BACKEND_TARGET IPRWebGPU)
    set(UIUI_WEB_OUTPUT_NAME KitGalleryWebGPU)
    set(UIUI_WEB_HAS_WEBGPU "true")
    set(UIUI_WEB_HAS_WEBGL "false")
    set(UIUI_WEB_IS_WEBGL OFF)
else()
    message(FATAL_ERROR "The web build needs IPR's WebGPU or WebGL 2 backend: configure with -DIPR_WEBGPU=ON or -DIPR_WEBGL=ON (script/web/build.py does)")
endif()

add_library(UiUiWeb STATIC Platform/Web/UiUiCanvasHost.cpp)
add_library(UiUi::Web ALIAS UiUiWeb)
target_include_directories(UiUiWeb PUBLIC Platform/Web/include PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(UiUiWeb PUBLIC UiUi::UiUi ${UIUI_WEB_BACKEND_TARGET})
if(UIUI_WEB_IS_WEBGL)
    target_compile_definitions(UiUiWeb PUBLIC UIUI_WEB_WEBGL=1)
endif()
set_target_properties(UiUiWeb PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE OFF)

# KitGallery.resources compiled directly into static storage so the browser build reads wallpapers
# without Emscripten's in-memory file system or a heap copy.
set(UIUI_WEB_GALLERY_RESOURCES_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/Resources/KitGalleryResources.cpp")
add_custom_command(OUTPUT "${UIUI_WEB_GALLERY_RESOURCES_SOURCE}"
    COMMAND "${Python3_EXECUTABLE}" "${UIUI_RESOURCE_COMPILER}" "${UIUI_GALLERY_RESOURCE_MANIFEST}"
        --allow-missing-images
        --symbol kitGalleryResourceArchive
        --embed "${UIUI_WEB_GALLERY_RESOURCES_SOURCE}"
    DEPENDS "${UIUI_GALLERY_RESOURCE_MANIFEST}" ${UIUI_GALLERY_RESOURCE_INPUTS} "${UIUI_RESOURCE_COMPILER}"
    VERBATIM)

# The iOS gallery and the shared scenes its pages use; KitGallery/Web supplies the browser's canvas.
add_executable(KitGalleryWeb
    KitGallery/Web/main.cpp
    "${UIUI_WEB_GALLERY_RESOURCES_SOURCE}"
    KitGallery/Web/Drawing/GalleryCanvas.cpp
    KitGallery/Darwin/KitGalleryIOS/Gallery/GalleryListViewController.cpp
    KitGallery/Darwin/KitGalleryIOS/Gallery/GalleryListPage.cpp
    KitGallery/Darwin/KitGalleryIOS/Gallery/GalleryPages.cpp
    KitGallery/Darwin/KitGallery/Gallery/GalleryScene.cpp
    KitGallery/Darwin/KitGallery/Gallery/Text/GalleryLabel.cpp
    KitGallery/Darwin/KitGallery/Gallery/Wallpaper/GalleryWallpaper.cpp
    KitGallery/Darwin/KitGallery/Components/Button/ButtonDemo.cpp
    KitGallery/Darwin/KitGallery/Components/CollectionView/CollectionViewDemo.cpp
    KitGallery/Darwin/KitGallery/Components/ContextMenu/ContextMenuDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Alert/AlertDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Foundation/FoundationDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Navigation/NavigationDemo.cpp
    KitGallery/Darwin/KitGallery/Components/ScrollView/ScrollViewDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Text/TextDemo.cpp
    KitGallery/Darwin/KitGallery/Components/TabBar/TabBarDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Interactions/FlexDemo.cpp
    KitGallery/Darwin/KitGallery/Components/LiquidLens/LiquidLensDemo.cpp
    KitGallery/Darwin/KitGallery/Components/SegmentedControl/SegmentedControlDemo.cpp
    KitGallery/Darwin/KitGallery/Components/PickerView/PickerViewDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Pointer/PointerDemo.cpp
)
target_include_directories(KitGalleryWeb PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(KitGalleryWeb PRIVATE UiUi::Web)
set(UIUI_WEB_SHELL "${CMAKE_CURRENT_SOURCE_DIR}/KitGallery/Web/shell.html")
set(UIUI_WEB_HTML "${CMAKE_CURRENT_BINARY_DIR}/KitGalleryWeb.html")
set(UIUI_WEB_CLOSURE_EXTERNS "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Web/closure-externs.js")
# KitGalleryWebGPU.js/.wasm or KitGalleryWebGL.js/.wasm, loaded by KitGalleryWeb.html.
set_target_properties(KitGalleryWeb PROPERTIES
    OUTPUT_NAME "${UIUI_WEB_OUTPUT_NAME}"
    SUFFIX ".js"
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE OFF
)
target_link_options(KitGalleryWeb PRIVATE
    -sENVIRONMENT=web
    -sALLOW_MEMORY_GROWTH=1
    -sFILESYSTEM=0
    # UiUi's layout and event dispatch recurse through the view hierarchy; Emscripten's default
    # stack is 64 KiB.
    -sSTACK_SIZE=4MB
    # The runtime functions the EM_JS bridges call.
    -sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToUTF8
    $<$<NOT:$<CONFIG:Debug>>:-Wl,--strip-all>
)
if(NOT UIUI_WEB_IS_WEBGL)
    # Release WebGPU builds shrink and strip the generated emdawnwebgpu JS glue with Closure Compiler.
    target_link_options(KitGalleryWeb PRIVATE
        $<$<NOT:$<CONFIG:Debug>>:--closure=1>
        "$<$<NOT:$<CONFIG:Debug>>:--closure-args=--externs=${UIUI_WEB_CLOSURE_EXTERNS}>"
    )
    set_property(TARGET KitGalleryWeb APPEND PROPERTY LINK_DEPENDS "${UIUI_WEB_CLOSURE_EXTERNS}")
endif()
configure_file("${UIUI_WEB_SHELL}" "${UIUI_WEB_HTML}" @ONLY)
# Stamp content hashes (?v=...) onto the generated .js and .wasm URLs so browsers and CDNs never
# pair a cached script with a newer WebAssembly binary.
add_custom_command(TARGET KitGalleryWeb POST_BUILD
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/script/web/build.py"
        --stamp "${UIUI_WEB_HTML}"
    VERBATIM
)
