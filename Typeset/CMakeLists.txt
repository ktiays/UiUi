# Created by ktiays on 2026/9/25.
# Copyright (c) 2026 ktiays. All rights reserved.

# Typeset: fonts, attributed strings, line layout and text rasterization over the platform's text
# engine. It depends on no UI library; UiUi builds its fonts, string drawing and labels on it.
cmake_minimum_required(VERSION 3.21)
project(Typeset LANGUAGES CXX)

add_library(Typeset STATIC
    Source/AttributedString.cpp
    Source/Bitmap.cpp
)
add_library(Typeset::Typeset ALIAS Typeset)
if(APPLE)
    target_sources(Typeset PRIVATE
        Platform/Apple/Font.cpp
        Platform/Apple/TextLayout.cpp
    )
    target_link_libraries(Typeset PRIVATE "-framework CoreText" "-framework CoreGraphics" "-framework CoreFoundation")
elseif(ANDROID)
    target_sources(Typeset PRIVATE
        Platform/Android/Font.cpp
        Platform/Android/TextLayout.cpp
        Platform/Android/AndroidText.cpp
    )
    target_link_libraries(Typeset PRIVATE android jnigraphics)
elseif(EMSCRIPTEN)
    # The browser's text engine, through the 2D canvas and Intl.Segmenter.
    target_sources(Typeset PRIVATE
        Platform/Web/Font.cpp
        Platform/Web/TextLayout.cpp
        Platform/Web/CanvasText.cpp
    )
    # Fonts reject invalid sizes with exceptions, which Emscripten catches only with WebAssembly's
    # native exceptions; IPR compiles and links with the same option, and 128-bit SIMD is baseline too.
    target_compile_options(Typeset PUBLIC -fwasm-exceptions -msimd128
        $<$<NOT:$<CONFIG:Debug>>:-flto>
        $<$<NOT:$<CONFIG:Debug>>:-fvisibility=hidden>)
    target_link_options(Typeset PUBLIC -fwasm-exceptions
        $<$<NOT:$<CONFIG:Debug>>:-flto>)
elseif(WIN32)
    # The Windows text engine: DirectWrite shaping and metrics, Direct2D rasterization into a DIB.
    target_sources(Typeset PRIVATE
        Platform/Windows/Font.cpp
        Platform/Windows/TextLayout.cpp
        Platform/Windows/WinText.cpp
    )
    target_link_libraries(Typeset PRIVATE dwrite d2d1 gdi32 user32 ole32)
else()
    target_sources(Typeset PRIVATE
        Platform/Unsupported/Font.cpp
        Platform/Unsupported/TextLayout.cpp
    )
endif()
target_compile_features(Typeset PUBLIC cxx_std_20)
# Private includes are relative to the directory that contains this module.
target_include_directories(Typeset PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include" PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
if(EMSCRIPTEN)
    set(TYPESET_POSITION_INDEPENDENT_CODE OFF)
else()
    set(TYPESET_POSITION_INDEPENDENT_CODE ON)
endif()
set_target_properties(Typeset PROPERTIES
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ${TYPESET_POSITION_INDEPENDENT_CODE}
)

option(TYPESET_BUILD_TESTS "Build Typeset tests" ${PROJECT_IS_TOP_LEVEL})
if(TYPESET_BUILD_TESTS AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_testing()
    add_executable(TypesetTests Tests/TypesetTests.cpp)
    target_link_libraries(TypesetTests PRIVATE Typeset::Typeset)
    add_test(NAME TypesetTests COMMAND TypesetTests)
endif()
