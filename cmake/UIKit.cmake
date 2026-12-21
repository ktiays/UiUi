# Created by ktiays on 2026/9/22.
# Copyright (c) 2026 ktiays. All rights reserved.

if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator" OR CMAKE_OSX_SYSROOT STREQUAL "iphonesimulator")
    set(UIUI_METAL_SDK iphonesimulator)
    set(UIUI_METAL_TARGET_FLAGS -target air64-apple-ios15.0-simulator)
else()
    set(UIUI_METAL_SDK iphoneos)
    set(UIUI_METAL_TARGET_FLAGS -target air64-apple-ios15.0)
endif()
include(cmake/AppleMetal.cmake)
add_library(
    UiUiUIKit
    Platform/UIKit/UiUiHostView.mm
    Platform/UIKit/Internal/UIKitFeedbackPerformer.mm
    Platform/Apple/Presentation/DrawableProvider.mm
)
add_library(UiUi::UIKit ALIAS UiUiUIKit)
target_include_directories(UiUiUIKit PUBLIC Platform/UIKit/include PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" Platform/AppKit)
target_compile_options(UiUiUIKit PRIVATE -fobjc-arc)
target_link_libraries(UiUiUIKit PUBLIC UiUi::UiUi PRIVATE UiUiIPRMetal "-framework UIKit" "-framework IOSurface")

add_library(UiUiGallery STATIC
    KitGallery/Darwin/KitGallery/Gallery/GalleryScene.cpp
    KitGallery/Darwin/KitGallery/Gallery/Text/GalleryLabel.cpp
    KitGallery/Darwin/KitGallery/Gallery/Wallpaper/GalleryWallpaper.cpp
    KitGallery/Darwin/KitGallery/Components/TabBar/TabBarDemo.cpp
    KitGallery/Darwin/KitGallery/Gallery/Drawing/GalleryCanvas.mm
    KitGallery/Darwin/KitGallery/Components/SegmentedControl/SegmentedControlDemo.cpp
    KitGallery/Darwin/KitGallery/Components/PickerView/PickerViewDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Pointer/PointerDemo.cpp
    KitGallery/Darwin/KitGallery/Components/LiquidLens/LiquidLensDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Interactions/FlexDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Foundation/FoundationDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Button/ButtonDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Navigation/NavigationDemo.cpp
    KitGallery/Darwin/KitGallery/Components/CollectionView/CollectionViewDemo.cpp
    KitGallery/Darwin/KitGallery/Components/ContextMenu/ContextMenuDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Alert/AlertDemo.cpp
    KitGallery/Darwin/KitGallery/Components/ScrollView/ScrollViewDemo.cpp
    KitGallery/Darwin/KitGallery/Components/Text/TextDemo.cpp)
target_include_directories(UiUiGallery PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(UiUiGallery PRIVATE -fobjc-arc)
target_link_libraries(UiUiGallery PUBLIC UiUi::UiUi PRIVATE UiUiIPRMetal "-framework UIKit")
