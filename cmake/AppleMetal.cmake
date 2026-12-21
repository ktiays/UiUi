# Created by ktiays on 2026/9/19.
# Copyright (c) 2026 ktiays. All rights reserved.

enable_language(OBJC OBJCXX)
set(CMAKE_OBJCXX_STANDARD 20)
file(GLOB_RECURSE UIUI_METAL_SOURCES CONFIGURE_DEPENDS "${UIUI_IPR_SOURCE_DIR}/Source/Platform/Metal/*.mm")
add_library(UiUiIPRMetal STATIC ${UIUI_METAL_SOURCES}
    "${UIUI_IPR_SOURCE_DIR}/Source/Platform/Metal/NSBundle+IPRModule.m")
target_include_directories(UiUiIPRMetal PUBLIC "${UIUI_IPR_SOURCE_DIR}/Source/Platform")
target_link_libraries(UiUiIPRMetal PUBLIC IPRCore "-framework Metal" "-framework QuartzCore" "-framework Foundation")
target_compile_options(UiUiIPRMetal PRIVATE -fobjc-arc)
target_link_options(UiUiIPRMetal INTERFACE -ObjC)

# Resolve the actual Metal toolchain, avoiding Xcode's placeholder compiler.
execute_process(COMMAND xcrun --find metallib OUTPUT_VARIABLE UIUI_METALLIB OUTPUT_STRIP_TRAILING_WHITESPACE)
get_filename_component(UIUI_METAL_BIN "${UIUI_METALLIB}" DIRECTORY)
set(UIUI_METAL_COMPILER "${UIUI_METAL_BIN}/metal" CACHE FILEPATH "Metal compiler")
if(NOT EXISTS "${UIUI_METAL_COMPILER}" OR NOT EXISTS "${UIUI_METALLIB}")
    message(FATAL_ERROR "Install Xcode's Metal Toolchain or set UIUI_METAL_COMPILER")
endif()
execute_process(COMMAND xcrun --sdk ${UIUI_METAL_SDK} --show-sdk-path OUTPUT_VARIABLE UIUI_APPLE_SDK OUTPUT_STRIP_TRAILING_WHITESPACE)
file(GLOB UIUI_SHADER_SOURCES CONFIGURE_DEPENDS "${UIUI_IPR_SOURCE_DIR}/Source/Platform/Metal/Shaders/*.metal")
file(GLOB UIUI_SHADER_HEADERS CONFIGURE_DEPENDS "${UIUI_IPR_SOURCE_DIR}/Source/Platform/Metal/Shaders/*.h")
set(UIUI_AIR_FILES "")
foreach(shader IN LISTS UIUI_SHADER_SOURCES)
    get_filename_component(name "${shader}" NAME_WE)
    set(air "${CMAKE_CURRENT_BINARY_DIR}/Shaders/${name}.air")
    add_custom_command(OUTPUT "${air}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/Shaders"
        COMMAND "${UIUI_METAL_COMPILER}" -isysroot "${UIUI_APPLE_SDK}" ${UIUI_METAL_TARGET_FLAGS} "-fmodules-cache-path=${CMAKE_CURRENT_BINARY_DIR}/MetalModuleCache" -c "${shader}" -o "${air}"
        DEPENDS "${shader}" ${UIUI_SHADER_HEADERS} VERBATIM)
    list(APPEND UIUI_AIR_FILES "${air}")
endforeach()
set(UIUI_SHADER_LIBRARY "${CMAKE_CURRENT_BINARY_DIR}/default.metallib")
add_custom_command(OUTPUT "${UIUI_SHADER_LIBRARY}" COMMAND "${UIUI_METALLIB}" ${UIUI_AIR_FILES} -o "${UIUI_SHADER_LIBRARY}" DEPENDS ${UIUI_AIR_FILES} VERBATIM)
add_custom_target(UiUiShaders DEPENDS "${UIUI_SHADER_LIBRARY}")

