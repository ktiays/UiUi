# Created by ktiays on 2026/11/18.
# Copyright (c) 2026 ktiays. All rights reserved.

# The Android host and KitGallery native library: UiUi over IPR's Vulkan backend, compiled with the
# Android NDK (KitGallery/Android/README.md).
if(NOT TARGET IPRVulkan)
    message(FATAL_ERROR "The Android build requires IPR's Vulkan backend")
endif()

add_library(UiUiAndroid STATIC
    Platform/Android/UiUiAndroidHost.cpp
)
add_library(UiUi::Android ALIAS UiUiAndroid)
target_include_directories(UiUiAndroid
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Android/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(UiUiAndroid PUBLIC UiUi::UiUi IPRVulkan IPRAndroid android log jnigraphics)
set_target_properties(UiUiAndroid PROPERTIES
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON
)

# KitGallery.resources compiled directly into static storage so the Android APK reads wallpapers
# from mapped library pages without asset decompression or runtime heap copies.
set(UIUI_ANDROID_GALLERY_RESOURCES_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/Resources/KitGalleryAndroidResources.cpp")
add_custom_command(OUTPUT "${UIUI_ANDROID_GALLERY_RESOURCES_SOURCE}"
    COMMAND "${Python3_EXECUTABLE}" "${UIUI_RESOURCE_COMPILER}" "${UIUI_GALLERY_RESOURCE_MANIFEST}"
        --allow-missing-images
        --symbol kitGalleryResourceArchive
        --embed "${UIUI_ANDROID_GALLERY_RESOURCES_SOURCE}"
    DEPENDS "${UIUI_GALLERY_RESOURCE_MANIFEST}" ${UIUI_GALLERY_RESOURCE_INPUTS} "${UIUI_RESOURCE_COMPILER}"
    VERBATIM
)

add_library(KitGalleryAndroid SHARED
    KitGallery/Android/jni/KitGalleryAndroid.cpp
    "${UIUI_ANDROID_GALLERY_RESOURCES_SOURCE}"
    KitGallery/Android/Drawing/GalleryCanvas.cpp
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
target_include_directories(KitGalleryAndroid PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(KitGalleryAndroid PRIVATE UiUi::Android)
set_target_properties(KitGalleryAndroid PROPERTIES
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON
)
# Ensure 16 KB ELF segment alignment for Android 15+ / 16 / 17 compatibility.
target_link_options(KitGalleryAndroid PRIVATE "-Wl,-z,max-page-size=16384")
