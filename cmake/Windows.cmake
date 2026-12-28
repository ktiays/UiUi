# Windows host: UiUi over IPR's WebGPU backend (Dawn, D3D12) presenting into a Win32 window.
# The host is built when UiUi is configured for Windows with -DIPR_WEBGPU=ON and Dawn available
# (-DDawn_DIR=<Dawn>/lib/cmake/Dawn).
if(NOT TARGET IPRWebGPU)
    message(FATAL_ERROR
        "UiUiWin32 needs IPR's WebGPU backend. Configure the build with -DIPR_WEBGPU=ON and Dawn "
        "found through -DDawn_DIR=<Dawn package>/lib/cmake/Dawn.")
endif()

# Dawn's shader toolchain DLLs must sit beside the executable on Windows.
set(UIUI_WIN32_DAWN_RUNTIME_DIR "" CACHE PATH
    "Directory with dxil.dll, dxcompiler.dll and d3dcompiler_47.dll (defaults to the Windows SDK bin directory)")
if(NOT UIUI_WIN32_DAWN_RUNTIME_DIR AND DEFINED ENV{WindowsSdkBinPath} AND DEFINED ENV{WindowsSDKVersion})
    set(UIUI_WIN32_DAWN_RUNTIME_DIR "$ENV{WindowsSdkBinPath}$ENV{WindowsSDKVersion}x64")
endif()
set(UIUI_WIN32_DAWN_RUNTIME_DLLS "")
if(UIUI_WIN32_DAWN_RUNTIME_DIR AND EXISTS "${UIUI_WIN32_DAWN_RUNTIME_DIR}/dxil.dll")
    set(UIUI_WIN32_DAWN_RUNTIME_DLLS dxil.dll dxcompiler.dll d3dcompiler_47.dll)
else()
    message(WARNING
        "Dawn runtime DLLs not found in '${UIUI_WIN32_DAWN_RUNTIME_DIR}'; copy dxil.dll, dxcompiler.dll "
        "and d3dcompiler_47.dll beside the executable, or set -DUIUI_WIN32_DAWN_RUNTIME_DIR.")
endif()

# Copies the Dawn runtime DLLs beside `target` after each link.
function(uiui_win32_deploy_runtime target)
    foreach(dll IN LISTS UIUI_WIN32_DAWN_RUNTIME_DLLS)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${UIUI_WIN32_DAWN_RUNTIME_DIR}/${dll}" "$<TARGET_FILE_DIR:${target}>/${dll}"
            VERBATIM)
    endforeach()
endfunction()

add_library(UiUiWin32 STATIC Platform/Windows/UiUiWin32Host.cpp)
add_library(UiUi::Win32 ALIAS UiUiWin32)
target_include_directories(UiUiWin32 PUBLIC Platform/Windows/include PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(UiUiWin32 PUBLIC UiUi::UiUi IPRWebGPU user32 gdi32)
target_compile_definitions(UiUiWin32 PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_target_properties(UiUiWin32 PROPERTIES CXX_EXTENSIONS OFF)

option(UIUI_BUILD_WIN32_SMOKE "Build the small UiUi Windows smoke-test window" OFF)
if(UIUI_BUILD_WIN32_SMOKE)
    add_executable(UiUiWin32Smoke Platform/Windows/Examples/Smoke.cpp)
    target_link_libraries(UiUiWin32Smoke PRIVATE UiUi::Win32)
    set_target_properties(UiUiWin32Smoke PROPERTIES CXX_EXTENSIONS OFF)
    uiui_win32_deploy_runtime(UiUiWin32Smoke)
endif()

option(UIUI_BUILD_WIN32_GALLERY "Build KitGallery for Windows" ON)
if(UIUI_BUILD_WIN32_GALLERY)
    # KitGallery.resources compiled into static storage (wallpapers are optional; the gallery
    # falls back to solid colours when the source images are absent).
    set(UIUI_WIN32_GALLERY_RESOURCES_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/Resources/KitGalleryResources.cpp")
    add_custom_command(OUTPUT "${UIUI_WIN32_GALLERY_RESOURCES_SOURCE}"
        COMMAND "${Python3_EXECUTABLE}" "${UIUI_RESOURCE_COMPILER}" "${UIUI_GALLERY_RESOURCE_MANIFEST}"
            --allow-missing-images
            --symbol kitGalleryResourceArchive
            --embed "${UIUI_WIN32_GALLERY_RESOURCES_SOURCE}"
        DEPENDS "${UIUI_GALLERY_RESOURCE_MANIFEST}" ${UIUI_GALLERY_RESOURCE_INPUTS} "${UIUI_RESOURCE_COMPILER}"
        VERBATIM)
    add_executable(KitGalleryWin32
        KitGallery/Windows/main.cpp
        KitGallery/Windows/Drawing/GalleryCanvas.cpp
        "${UIUI_WIN32_GALLERY_RESOURCES_SOURCE}"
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
    target_include_directories(KitGalleryWin32 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(KitGalleryWin32 PRIVATE UiUi::Win32)
    set_target_properties(KitGalleryWin32 PROPERTIES CXX_EXTENSIONS OFF OUTPUT_NAME "KitGallery")
    uiui_win32_deploy_runtime(KitGalleryWin32)
endif()
