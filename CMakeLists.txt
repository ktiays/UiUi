# Created by ktiays on 2026/9/19.
# Copyright (c) 2026 ktiays. All rights reserved.

cmake_minimum_required(VERSION 3.20)
project(UiUi VERSION 0.1.0 LANGUAGES CXX)

# Sources contain UTF-8 string literals (tests and UI text): MSVC must read and encode them as UTF-8.
if(MSVC)
    add_compile_options(/utf-8)
endif()

set(UIUI_IPR_DEFAULT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/External/IPR")
set(UIUI_IPR_SOURCE_DIR "${UIUI_IPR_DEFAULT_DIR}" CACHE PATH
    "IPR source checkout (defaults to External/IPR, fetched automatically)")
set(UIUI_IPR_GIT_REPOSITORY "https://github.com/ktiays/IPR.git" CACHE STRING
    "Git repository used to fetch IPR")
set(UIUI_IPR_GIT_TAG "main" CACHE STRING "Git branch, tag, or commit used to fetch IPR")
option(UIUI_FETCH_IPR "Automatically fetch IPR into External/IPR when absent" ON)

if(NOT UIUI_IPR_SOURCE_DIR)
    set(UIUI_IPR_SOURCE_DIR "${UIUI_IPR_DEFAULT_DIR}")
endif()

if(NOT TARGET IPRCore)
    get_filename_component(UIUI_IPR_SOURCE_ABS "${UIUI_IPR_SOURCE_DIR}" ABSOLUTE)
    get_filename_component(UIUI_IPR_DEFAULT_ABS "${UIUI_IPR_DEFAULT_DIR}" ABSOLUTE)
    if(NOT EXISTS "${UIUI_IPR_SOURCE_ABS}/CMakeLists.txt")
        if(UIUI_FETCH_IPR AND UIUI_IPR_SOURCE_ABS STREQUAL UIUI_IPR_DEFAULT_ABS)
            find_package(Python3 REQUIRED COMPONENTS Interpreter)
            message(STATUS "Fetching IPR (${UIUI_IPR_GIT_TAG}) into ${UIUI_IPR_SOURCE_ABS}...")
            execute_process(
                COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/script/fetch_ipr.py"
                    --dest "${UIUI_IPR_SOURCE_ABS}"
                    --repo "${UIUI_IPR_GIT_REPOSITORY}"
                    --ref "${UIUI_IPR_GIT_TAG}"
                RESULT_VARIABLE UIUI_FETCH_IPR_RESULT
            )
            if(NOT UIUI_FETCH_IPR_RESULT EQUAL 0)
                message(FATAL_ERROR
                    "Failed to fetch IPR from ${UIUI_IPR_GIT_REPOSITORY} (${UIUI_IPR_GIT_TAG}). "
                    "Set UIUI_IPR_SOURCE_DIR to an existing IPR checkout or check network access.")
            endif()
        else()
            message(FATAL_ERROR
                "IPR checkout not found at ${UIUI_IPR_SOURCE_ABS}. "
                "Run `python3 script/fetch_ipr.py` or set UIUI_IPR_SOURCE_DIR to an existing IPR checkout.")
        endif()
    endif()
    # IPR is a dependency here and is excluded from the default build, so its test executables
    # would be listed by CTest without being built. IPR's tests run from IPR's own build tree.
    set(BUILD_TESTING OFF)
    add_subdirectory("${UIUI_IPR_SOURCE_ABS}" "${CMAKE_CURRENT_BINARY_DIR}/IPR" EXCLUDE_FROM_ALL)
    unset(BUILD_TESTING)
elseif(NOT EXISTS "${UIUI_IPR_SOURCE_DIR}/CMakeLists.txt")
    get_target_property(UIUI_EXISTING_IPR_SOURCE_DIR IPRCore SOURCE_DIR)
    if(UIUI_EXISTING_IPR_SOURCE_DIR)
        set(UIUI_IPR_SOURCE_DIR "${UIUI_EXISTING_IPR_SOURCE_DIR}")
    endif()
endif()

# The tests are native executables; the browser build has none.
set(UIUI_TESTS_DEFAULT ON)
if(EMSCRIPTEN)
    set(UIUI_TESTS_DEFAULT OFF)
endif()

# Typeset is UiUi's text engine, a separate module with no UI dependency.
if(NOT TARGET Typeset)
    option(UIUI_BUILD_TESTS "Build UiUi tests" ${UIUI_TESTS_DEFAULT})
    set(TYPESET_BUILD_TESTS ${UIUI_BUILD_TESTS} CACHE BOOL "Build Typeset tests" FORCE)
    add_subdirectory(Typeset)
endif()

add_library(UiUi
    Source/Colors/Color.cpp
    Source/Colors/Internal/ControlColors.cpp
    Source/Colors/Internal/SystemColors.cpp
    Source/Traits/TraitCollection.cpp
    Source/Traits/Internal/FallbackEnvironment.cpp
    Source/Text/Font/Font.cpp
    Source/Text/Font/Internal/TextStyleTable.cpp
    Source/Text/AttributedString/AttributedString.cpp
    Source/Text/StringLayout/StringLayout.cpp
    Source/Configuration/BehaviorSettings/BehaviorSettings.cpp
    Source/Images/Image.cpp
    Source/Images/ImageConfiguration.cpp
    Source/Images/Internal/SymbolImage.cpp
    Source/Images/Internal/TintedImageSource.cpp
    Source/Images/Internal/HorizontallyFlippedImageSource.cpp
    Source/Images/Internal/VectorGlyphImageSource.cpp
    Source/Resources/ResourceBundle.cpp
    Source/Resources/Internal/ResourceArchive.cpp
    Source/Views/EncodedContentView/EncodedContentView.cpp
    Source/Views/ImageView/ImageView.cpp
    Source/Views/ImageView/Internal/ImageContentLayout.cpp
    Source/Views/Label/Label.cpp
    Source/Views/BackgroundConfiguration/BackgroundConfiguration.cpp
    Source/Views/BackgroundConfiguration/Internal/SystemBackgroundView.cpp
    Source/Views/CollectionViewList/Internal/ListLayoutSection.cpp
    Source/Views/CollectionViewList/Internal/ListBackgroundView.cpp
    Source/Views/CollectionViewList/Internal/ListSeparatorView.cpp
    Source/Views/ListContent/ListContentConfiguration.cpp
    Source/Views/ListContent/ListContentView.cpp
    Source/Views/CollectionViewListCell/CellAccessory.cpp
    Source/Views/CollectionViewListCell/CollectionViewListCell.cpp
    Source/Views/CollectionViewListCell/Internal/AccessoryView.cpp
    Source/Application/Application.cpp
    Source/Application/Internal/GlobalState.cpp
    Source/Application/Window.cpp
    Source/Application/WindowScene.cpp
    Source/Events/Responder.cpp
    Source/Events/Event.cpp
    Source/Events/EventDispatcher.cpp
    Source/Events/Internal/TouchesEvent/TouchesEvent.cpp
    Source/Events/Internal/HoverEvent/HoverEvent.cpp
    Source/Events/Internal/ScrollEvent/ScrollEvent.cpp
    Source/Events/Internal/TransformEvent/TransformEvent.cpp
    Source/Events/Timer/Timer.cpp
    Source/Gestures/HoverGestureRecognizer/HoverGestureRecognizer.cpp
    Source/Gestures/ScreenEdgePanGestureRecognizer/ScreenEdgePanGestureRecognizer.cpp
    Source/Gestures/ScreenEdgePanGestureRecognizer/Internal/GestureFeature.cpp
    Source/Gestures/GestureRecognizer.cpp
    Source/Gestures/TapGestureRecognizer/TapGestureRecognizer.cpp
    Source/Gestures/SwipeGestureRecognizer/SwipeGestureRecognizer.cpp
    Source/Gestures/PanGestureRecognizer/PanGestureRecognizer.cpp
    Source/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.cpp
    Source/Gestures/PinchGestureRecognizer/PinchGestureRecognizer.cpp
    Source/Gestures/RotationGestureRecognizer/RotationGestureRecognizer.cpp
    Source/Gestures/ContinuousSelectionGestureRecognizer/ContinuousSelectionGestureRecognizer.cpp
    Source/Gestures/Internal/GestureEnvironment.cpp
    Source/Gestures/Internal/GestureDelayedEventComponentDispatcher/GestureDelayedEventComponentDispatcher.cpp
    Source/Gestures/Internal/GestureNode/GestureNode.cpp
    Source/Gestures/Internal/GestureNodeCoordinator/GestureNodeCoordinator.cpp
    Source/Animation/ViewAnimation/ViewAnimation.cpp
    Source/Animation/Spring.cpp
    Source/Interactions/Interaction.cpp
    Source/Feedback/FeedbackGenerator/FeedbackGenerator.cpp
    Source/Feedback/ImpactFeedbackGenerator/ImpactFeedbackGenerator.cpp
    Source/Feedback/SelectionFeedbackGenerator/SelectionFeedbackGenerator.cpp
    Source/Feedback/NotificationFeedbackGenerator/NotificationFeedbackGenerator.cpp
    Source/Feedback/CanvasFeedbackGenerator/CanvasFeedbackGenerator.cpp
    Source/Feedback/ClickFeedbackGenerator/ClickFeedbackGenerator.cpp
    Source/Interactions/FlexInteraction/FlexInteraction.cpp
    Source/Interactions/FlexInteraction/FlexPanGestureRecognizer.cpp
    Source/Animation/VelocityIntegrator/VelocityIntegrator.cpp
    Source/Interactions/FlexInteraction/FlexAnimation.cpp
    Source/Controllers/ViewController/ViewController.cpp
    Source/Controllers/ViewController/ViewControllerTransition.cpp
    Source/Controllers/Transition/TransitionContext.cpp
    Source/Controllers/Transition/TransitionCoordinator.cpp
    Source/Controllers/Transition/PercentDrivenInteractiveTransition.cpp
    Source/Controllers/Transition/Internal/TransitionView.cpp
    Source/Controllers/Transition/Internal/DefaultTransitionAnimator.cpp
    Source/Controllers/Presentation/PresentationController.cpp
    Source/Controllers/Presentation/SheetPresentationController.cpp
    Source/Controllers/Presentation/Internal/SheetLayout.cpp
    Source/Controllers/AlertController/AlertController.cpp
    Source/Controllers/CollectionViewController/CollectionViewController.cpp
    Source/Controllers/NavigationController/NavigationController.cpp
    Source/Controllers/SplitViewController/SplitViewController.cpp
    Source/Controllers/NavigationController/Internal/NavigationTransitionAnimator.cpp
    Source/Controllers/NavigationController/Internal/ParallaxDimmingView.cpp
    Source/Controllers/NavigationController/Internal/ParallaxTransitionCardView.cpp
    Source/Controllers/NavigationController/Internal/VisualEffectBackdropView.cpp
    Source/Controllers/NavigationController/Internal/LargeTitleView.cpp
    Source/Controllers/NavigationController/Internal/NavigationInteractionController.cpp
    Source/Controllers/NavigationController/Internal/NavigationPopGestureRecognizer.cpp
    Source/Controllers/NavigationController/Internal/NavigationContentPopGestureRecognizer.cpp
    Source/Animation/Morph/MorphAnimationSettings/MorphAnimationSettings.cpp
    Source/Animation/Morph/MagicMorphLayer/MagicMorphLayer.cpp
    Source/Animation/Morph/LiquidMorphAnimation/LiquidMorphAnimation.cpp
    Source/Glass/GlassMaterialProvider/GlassMaterialProvider.cpp
    Source/Interactions/PassthroughScrollInteraction/PassthroughScrollGestureRecognizer.cpp
    Source/Interactions/PassthroughScrollInteraction/PassthroughGateGestureRecognizer.cpp
    Source/Interactions/PassthroughScrollInteraction/PassthroughScrollInteraction.cpp
    Source/Interactions/TargetedPreview/TargetedPreview.cpp
    Source/Interactions/PointerInteraction/PointerShape.cpp
    Source/Interactions/PointerInteraction/PointerEffect.cpp
    Source/Interactions/PointerInteraction/PointerStyle.cpp
    Source/Interactions/PointerInteraction/PointerRegion.cpp
    Source/Interactions/PointerInteraction/PointerInteraction.cpp
    Source/Interactions/PointerInteraction/Internal/PointerInteractionHoverDriver/PointerInteractionHoverDriver.cpp
    Source/Interactions/PointerInteraction/Internal/PointerInteractionHoverGestureRecognizer/PointerInteractionHoverGestureRecognizer.cpp
    Source/Interactions/PointerInteraction/Internal/PointerInteractionPressGestureRecognizer/PointerInteractionPressGestureRecognizer.cpp
    Source/Interactions/PointerInteraction/Internal/ContentEffectManager/ContentEffectManager.cpp
    Source/Interactions/PointerInteraction/Internal/PointerContentEffect/PointerContentEffect.cpp
    Source/Interactions/PointerInteraction/Internal/PointerEffectPlatterView/PointerEffectPlatterView.cpp
    Source/Interactions/PointerInteraction/Internal/PointerArbiter/PointerArbiter.cpp
    Source/Interactions/PointerInteraction/Internal/DrawnPointerView/DrawnPointerView.cpp
    Source/Glass/GlassLayers/GlassLayers.cpp
    Source/Glass/GlassGroupView/GlassGroupView.cpp
    Source/Menus/MenuElement/MenuElement.cpp
    Source/Menus/Action/Action.cpp
    Source/Menus/Menu/Menu.cpp
    Source/Menus/DeferredMenuElement/DeferredMenuElement.cpp
    Source/Menus/ContextMenu/Internal/ListView.cpp
    Source/Menus/ContextMenu/Internal/SymbolFallback.cpp
    Source/Menus/ContextMenu/Internal/ContextMenuFlocker/ContextMenuFlocker.cpp
    Source/Menus/ContextMenu/Internal/ContextMenuLayoutArbiter/ContextMenuLayoutArbiter.cpp
    Source/Menus/ContextMenu/Internal/ContextMenuPanController/ContextMenuPanController.cpp
    Source/Menus/ContextMenu/Internal/ContextMenuView.cpp
    Source/Menus/ContextMenu/Internal/LiquidMorph/LiquidMorphAnimationContext/LiquidMorphAnimationContext.cpp
    Source/Menus/ContextMenu/Internal/LiquidMorph/MorphAnimationContainerView/MorphAnimationContainerView.cpp
    Source/Menus/ContextMenu/Internal/LiquidMorph/ReparentingView/ReparentingView.cpp
    Source/Menus/ContextMenu/Internal/SelectionDelayGestureRecognizer.cpp
    Source/Menus/ContextMenu/Internal/ActionScrubbingHandoffGestureRecognizer/ActionScrubbingHandoffGestureRecognizer.cpp
    Source/Menus/ContextMenuConfiguration/ContextMenuConfiguration.cpp
    Source/Menus/ContextMenuInteraction/Internal/GravityWellEffect/GravityWellEffect.cpp
    Source/Menus/ContextMenuInteraction/Internal/LongPressTimeoutClickInteractionDriver/LongPressTimeoutClickInteractionDriver.cpp
    Source/Menus/ContextMenuInteraction/Internal/MorphingPlatterView/MorphingPlatterView.cpp
    Source/Menus/ContextMenuInteraction/Internal/TouchDurationObservingGestureRecognizer/TouchDurationObservingGestureRecognizer.cpp
    Source/Menus/ContextMenuInteraction/ContextMenuInteraction.cpp
    Source/Menus/ContextMenuInteraction/Internal/ClickPresentationInteraction/ClickPresentationInteraction.cpp
    Source/Menus/ContextMenuInteraction/Internal/ContextualMenuGestureRecognizer/ContextualMenuGestureRecognizer.cpp
    Source/Menus/ContextMenuInteraction/Internal/SecondaryClickDriverGestureRecognizer/SecondaryClickDriverGestureRecognizer.cpp
    Source/Menus/ContextMenuInteraction/Internal/SecondaryClickClickInteractionDriver/SecondaryClickClickInteractionDriver.cpp
    Source/Menus/ContextMenuInteraction/Internal/VariableGestureContextMenuInteraction/VariableGestureContextMenuInteraction.cpp
    Source/Views/BarButtonItem/BarButtonItem.cpp
    Source/Views/NavigationItem/NavigationItem.cpp
    Source/Views/NavigationBar/NavigationBar.cpp
    Source/Views/NavigationBar/Internal/ContentView.cpp
    Source/Views/NavigationBar/Internal/PlatterContainerView.cpp
    Source/Views/NavigationBar/Internal/PlatformGlassInteractionView.cpp
    Source/Views/NavigationBar/Internal/GlassContainerResolver.cpp
    Source/Views/NavigationBar/Internal/GlassItemID.cpp
    Source/Views/NavigationBar/Internal/LargeTitlePresentation.cpp
    Source/Views/NavigationBar/Internal/ItemButton.cpp
    Source/Views/View/View.cpp
    Source/Views/View/MultiLayer.cpp
    Source/Views/View/MonochromaticTreatment.cpp
    Source/Views/Control/Control.cpp
    Source/Views/Button/Button.cpp
    Source/Views/Button/Internal/Text.cpp
    Source/Views/Button/Internal/ContentTransition.cpp
    Source/Views/TabBar/TabBar.cpp
    Source/Views/TabBar/Internal/ContentView.cpp
    Source/Views/TabBar/Internal/ItemView.cpp
    Source/Views/ScrollView/ScrollView.cpp
    Source/Views/ScrollView/ScrollEdgeEffect.cpp
    Source/Views/ScrollView/Internal/ScrollPhysics.cpp
    Source/Views/ScrollView/Internal/ScrollViewPanGestureRecognizer.cpp
    Source/Views/ScrollView/Internal/ScrollViewDelayedTouchesBeganGestureRecognizer.cpp
    Source/Views/ScrollView/Internal/ScrollViewKnobLongPressGestureRecognizer.cpp
    Source/Views/ScrollView/Internal/ScrollIndicatorView.cpp
    Source/Views/ScrollView/Internal/ScrollEdgeEffectView.cpp
    Source/Views/ScrollView/Internal/ScrollPocketMaskImage.cpp
    Source/Views/CollectionViewList/Internal/SwipeActionButtonView/SwipeActionButtonView.cpp
    Source/Views/CollectionViewList/Internal/SwipeActionController/SwipeActionController.cpp
    Source/Views/CollectionViewList/Internal/SwipeActionPanGestureRecognizer/SwipeActionPanGestureRecognizer.cpp
    Source/Views/CollectionViewList/Internal/SwipeDismissalGestureRecognizer/SwipeDismissalGestureRecognizer.cpp
    Source/Views/CollectionView/Internal/CollectionViewContextMenuInteraction/CollectionViewContextMenuInteraction.cpp
    Source/Views/CollectionView/CollectionView.cpp
    Source/Views/CollectionView/CollectionViewUpdates.cpp
    Source/Views/CollectionView/CollectionViewSelection.cpp
    Source/Views/CollectionView/CollectionViewPrefetching.cpp
    Source/Views/CollectionView/CollectionViewTransitions.cpp
    Source/Views/CollectionView/CollectionViewLayout.cpp
    Source/Views/CollectionView/CollectionViewLayoutAttributes.cpp
    Source/Views/CollectionView/CollectionReusableView.cpp
    Source/Views/CollectionView/CollectionViewCell.cpp
    Source/Views/CollectionView/Internal/CollectionViewData.cpp
    Source/Views/CollectionView/Internal/CollectionViewUpdate.cpp
    Source/Views/CollectionView/Internal/SubviewManager.cpp
    Source/Views/CollectionView/Internal/OrthogonalScrollerSectionController.cpp
    Source/Views/CollectionViewCompositionalLayout/CollectionLayoutModel.cpp
    Source/Views/CollectionViewCompositionalLayout/CollectionViewCompositionalLayout.cpp
    Source/Views/CollectionViewCompositionalLayout/Internal/CompositionalLayoutSolver.cpp
    Source/Views/CollectionViewCompositionalLayout/Internal/ItemSolver.cpp
    Source/Views/CollectionViewDiffableDataSource/DiffableDataSourceState.cpp
    Source/Views/CollectionViewDiffableDataSource/DiffableDataSourceImpl.cpp
    Source/Views/CollectionViewFlowLayout/CollectionViewFlowLayout.cpp
    Source/Views/CollectionViewFlowLayout/Internal/FlowLayoutInfo.cpp
    Source/Views/Switch/Switch.cpp
    Source/Views/Switch/Internal/SwitchModernVisualElement.cpp
    Source/Views/Switch/Internal/SwitchMVEGestureTrackingSession.cpp
    Source/Views/SegmentedControl/SegmentedControl.cpp
    Source/Views/SegmentedControl/Internal/ContentView.cpp
    Source/Views/SegmentedControl/Internal/SegmentLabel.cpp
    Source/Views/SegmentedControl/Internal/SegmentView.cpp
    Source/Views/LiquidLens/LiquidLensView.cpp
    Source/Views/LiquidLens/Internal/MaterialView.cpp
    Source/Views/LiquidLens/Internal/MaterialUtilities.cpp
    Source/Views/TabBar/Internal/MaterialUtilities.cpp
    Source/VisualEffects/BlurEffect.cpp
    Source/VisualEffects/VibrancyEffect.cpp
    Source/VisualEffects/GlassEffect.cpp
    Source/VisualEffects/GlassContainerEffect.cpp
    Source/Views/VisualEffectView/VisualEffectView.cpp
    Source/Views/Slider/Slider.cpp
    Source/Views/Slider/Internal/SliderGlassVisualElement.cpp
    Source/Views/ProgressView/ProgressView.cpp
    Source/Views/ActivityIndicatorView/ActivityIndicatorView.cpp
    Source/Views/PickerView/PickerView.cpp
    Source/Views/PickerView/Internal/PickerWheel.cpp
    Source/Views/Stepper/Stepper.cpp
    Source/Views/Stepper/Internal/StepperHorizontalVisualElement.cpp
    Source/Views/PageControl/PageControl.cpp
    Source/Views/HomeGrabber/LumaDodgePillView.cpp
    Source/Views/HomeGrabber/HomeGrabberView.cpp
)
include(cmake/Resources.cmake)
if(APPLE)
    enable_language(OBJCXX)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        target_link_libraries(UiUi PRIVATE "-framework UIKit")
    else()
        target_link_libraries(UiUi PRIVATE "-framework AppKit")
    endif()
    target_sources(UiUi PRIVATE
        Platform/Apple/Application/DefaultWritingDirection.mm
        Platform/Apple/Images/ImageDecoder.mm
        Platform/Apple/Images/PathRasterizer.mm
        Platform/Apple/Resources/ResourceLocation.mm
    )
    set_source_files_properties(Platform/Apple/Application/DefaultWritingDirection.mm Platform/Apple/Images/PathRasterizer.mm Platform/Apple/Resources/ResourceLocation.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    set_source_files_properties(Platform/Apple/Images/ImageDecoder.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(UiUi PRIVATE "-framework Foundation" "-framework CoreGraphics" "-framework ImageIO")
elseif(ANDROID)
    target_sources(UiUi PRIVATE
        Platform/Android/Internal/AndroidGraphicsBridge.cpp
        Platform/Android/Application/DefaultWritingDirection.cpp
        Platform/Android/Images/ImageDecoder.cpp
        Platform/Android/Images/PathRasterizer.cpp
        Platform/Android/Resources/ResourceLocation.cpp
    )
    target_link_libraries(UiUi PRIVATE android dl jnigraphics)
elseif(EMSCRIPTEN)
    # The browser build (cmake/Web.cmake): vector glyphs through the 2D canvas, images through the
    # Emscripten SDK's stb_image, resources from the module's file system.
    target_sources(UiUi PRIVATE
        Source/Application/Internal/UnsupportedDefaultWritingDirection.cpp
        Platform/Web/Images/ImageDecoder.cpp
        Platform/Web/Images/PathRasterizer.cpp
        Platform/Web/Resources/ResourceLocation.cpp
    )
    set_source_files_properties(Platform/Web/Images/ImageDecoder.cpp PROPERTIES
        INCLUDE_DIRECTORIES "${EMSCRIPTEN_ROOT_PATH}/third_party"
        COMPILE_OPTIONS "$<$<NOT:$<CONFIG:Debug>>:-O2>")
elseif(WIN32)
    # The Windows build: images through the vendored stb_image, vector glyphs through the software
    # rasterizer, resources beside the executable (or compiled in by cmake/Windows.cmake).
    target_sources(UiUi PRIVATE
        Platform/Windows/Application/DefaultWritingDirection.cpp
        Platform/Windows/Images/ImageDecoder.cpp
        Platform/Windows/Images/PathRasterizer.cpp
        Platform/Windows/Resources/ResourceLocation.cpp
    )
else()
    target_sources(UiUi PRIVATE
        Source/Application/Internal/UnsupportedDefaultWritingDirection.cpp
        Source/Images/Internal/UnsupportedImageDecoder.cpp
        Source/Images/Internal/UnsupportedPathRasterizer.cpp
        Source/Resources/Internal/UnsupportedResourceLocation.cpp
    )
endif()

# Preserve scalar floating-point evaluation order in Spring, ViewAnimation, ScrollPhysics, and
# ScrollPocketMaskImage so expressions are not contracted into fused multiply-add instructions.
set_source_files_properties(Source/Animation/Spring.cpp Source/Animation/ViewAnimation/ViewAnimation.cpp Source/Views/ScrollView/Internal/ScrollPhysics.cpp Source/Views/ScrollView/Internal/ScrollPocketMaskImage.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:Clang,AppleClang,GNU>:-ffp-contract=off>"
)
add_library(UiUi::UiUi ALIAS UiUi)
target_compile_features(UiUi PUBLIC cxx_std_20)
target_include_directories(UiUi PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include" PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(UiUi PUBLIC IPRCore Typeset::Typeset)
if(EMSCRIPTEN)
    set(UIUI_POSITION_INDEPENDENT_CODE OFF)
else()
    set(UIUI_POSITION_INDEPENDENT_CODE ON)
endif()
set_target_properties(UiUi PROPERTIES
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ${UIUI_POSITION_INDEPENDENT_CODE}
)

option(UIUI_BUILD_TESTS "Build UiUi tests" ${UIUI_TESTS_DEFAULT})
if(UIUI_BUILD_TESTS)
    enable_testing()
    add_executable(UiUiViewAnimationTests Tests/Animation/ViewAnimation/ViewAnimationTests.cpp)
    target_link_libraries(UiUiViewAnimationTests PRIVATE UiUi::UiUi)
    target_include_directories(UiUiViewAnimationTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME UiUiViewAnimationTests COMMAND UiUiViewAnimationTests)
    if(APPLE)
        add_executable(UiUiTextTests Tests/Text/TextTests.cpp)
        target_link_libraries(UiUiTextTests PRIVATE UiUi::UiUi)
        target_include_directories(UiUiTextTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        add_test(NAME UiUiTextTests COMMAND UiUiTextTests)
        add_executable(UiUiImageTests Tests/Images/ImageTests.cpp)
        target_link_libraries(UiUiImageTests PRIVATE UiUi::UiUi)
        target_include_directories(UiUiImageTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        add_test(NAME UiUiImageTests COMMAND UiUiImageTests)
        add_executable(UiUiSymbolImageTests Tests/Images/SymbolImageTests.cpp)
        target_link_libraries(UiUiSymbolImageTests PRIVATE UiUi::UiUi)
        target_include_directories(UiUiSymbolImageTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        target_compile_definitions(UiUiSymbolImageTests PRIVATE UIUI_TESTS_EXPECT_SYSTEM_RESOURCES=$<BOOL:${UIUI_BUILD_SYSTEM_RESOURCES}>)
        add_test(NAME UiUiSymbolImageTests COMMAND UiUiSymbolImageTests)
    endif()
    add_executable(UiUiResourceBundleTests Tests/Resources/ResourceBundleTests.cpp)
    target_link_libraries(UiUiResourceBundleTests PRIVATE UiUi::UiUi)
    target_include_directories(UiUiResourceBundleTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(UiUiResourceBundleTests PRIVATE UIUI_TESTS_EXPECT_SYSTEM_RESOURCES=$<BOOL:${UIUI_BUILD_SYSTEM_RESOURCES}>)
    add_test(NAME UiUiResourceBundleTests COMMAND UiUiResourceBundleTests)
    add_executable(UiUiVelocityIntegratorTests Tests/Animation/VelocityIntegratorTests.cpp)
    target_link_libraries(UiUiVelocityIntegratorTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiVelocityIntegratorTests COMMAND UiUiVelocityIntegratorTests)
    add_executable(UiUiUpdateLinkTests Tests/Animation/UpdateLinkTests.cpp)
    target_link_libraries(UiUiUpdateLinkTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiUpdateLinkTests COMMAND UiUiUpdateLinkTests)
    add_executable(UiUiDiffableDataSourceSnapshotTests
        Tests/Views/CollectionViewDiffableDataSource/DiffableDataSourceSnapshotTests.cpp)
    target_link_libraries(UiUiDiffableDataSourceSnapshotTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiDiffableDataSourceSnapshotTests COMMAND UiUiDiffableDataSourceSnapshotTests)
    add_executable(UiUiEncodedContentViewTests Tests/Views/EncodedContentView/EncodedContentViewTests.cpp)
    target_link_libraries(UiUiEncodedContentViewTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiEncodedContentViewTests COMMAND UiUiEncodedContentViewTests)
    add_executable(UiUiSpringTests Tests/Animation/SpringTests.cpp)
    target_link_libraries(UiUiSpringTests PRIVATE UiUi::UiUi)
    target_include_directories(UiUiSpringTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME UiUiSpringTests COMMAND UiUiSpringTests)
    add_executable(UiUiResponderTests Tests/Events/ResponderTests.cpp)
    target_link_libraries(UiUiResponderTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiResponderTests COMMAND UiUiResponderTests)
    add_executable(UiUiMultiLayerTests Tests/Views/View/MultiLayerTests.cpp)
    target_link_libraries(UiUiMultiLayerTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiMultiLayerTests COMMAND UiUiMultiLayerTests)
    add_executable(UiUiViewTests Tests/Views/View/ViewTests.cpp)
    target_link_libraries(UiUiViewTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiViewTests COMMAND UiUiViewTests)
    add_executable(UiUiMaskViewTests Tests/Views/View/MaskViewTests.cpp)
    target_link_libraries(UiUiMaskViewTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiMaskViewTests COMMAND UiUiMaskViewTests)
    add_executable(UiUiLayoutInvalidationTests Tests/Views/View/LayoutInvalidationTests.cpp)
    target_link_libraries(UiUiLayoutInvalidationTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiLayoutInvalidationTests COMMAND UiUiLayoutInvalidationTests)
    add_executable(UiUiEventTests Tests/Events/EventTests.cpp)
    target_link_libraries(UiUiEventTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiEventTests COMMAND UiUiEventTests)
    add_executable(UiUiTouchDeliveryTests Tests/Events/TouchDeliveryTests.cpp)
    target_link_libraries(UiUiTouchDeliveryTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiTouchDeliveryTests COMMAND UiUiTouchDeliveryTests)
    add_executable(UiUiTimerTests Tests/Events/TimerTests.cpp)
    target_link_libraries(UiUiTimerTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiTimerTests COMMAND UiUiTimerTests)
    add_executable(UiUiDelayedTouchDeliveryTests Tests/Events/DelayedTouchDeliveryTests.cpp)
    target_link_libraries(UiUiDelayedTouchDeliveryTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiDelayedTouchDeliveryTests COMMAND UiUiDelayedTouchDeliveryTests)
    add_executable(UiUiTouchContinuationTests Tests/Events/TouchContinuationTests.cpp)
    target_link_libraries(UiUiTouchContinuationTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiTouchContinuationTests COMMAND UiUiTouchContinuationTests)
    add_executable(UiUiTouchFrameBuilderTests Tests/Platform/TouchFrameBuilderTests.cpp)
    target_link_libraries(UiUiTouchFrameBuilderTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiTouchFrameBuilderTests COMMAND UiUiTouchFrameBuilderTests)
    add_executable(UiUiColorTests Tests/Colors/ColorTests.cpp)
    target_link_libraries(UiUiColorTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiColorTests COMMAND UiUiColorTests)
    add_executable(UiUiTraitPropagationTests Tests/Traits/TraitPropagationTests.cpp)
    target_link_libraries(UiUiTraitPropagationTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiTraitPropagationTests COMMAND UiUiTraitPropagationTests)
    add_executable(UiUiGlobalStateTests Tests/Application/GlobalStateTests.cpp)
    target_link_libraries(UiUiGlobalStateTests PRIVATE UiUi::UiUi)
    target_include_directories(UiUiGlobalStateTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME UiUiGlobalStateTests COMMAND UiUiGlobalStateTests)
    add_executable(UiUiGlassTintAmountTests Tests/Glass/GlassTintAmountTests.cpp)
    target_link_libraries(UiUiGlassTintAmountTests PRIVATE UiUi::UiUi)
    target_include_directories(UiUiGlassTintAmountTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME UiUiGlassTintAmountTests COMMAND UiUiGlassTintAmountTests)
    add_executable(UiUiGestureTests Tests/Gestures/GestureTests.cpp)
    target_link_libraries(UiUiGestureTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiGestureTests COMMAND UiUiGestureTests)
    add_executable(UiUiGestureArbitrationTests Tests/Gestures/GestureArbitrationTests.cpp)
    target_link_libraries(UiUiGestureArbitrationTests PRIVATE UiUi::UiUi)
    add_test(NAME UiUiGestureArbitrationTests COMMAND UiUiGestureArbitrationTests)
    add_executable(UiUiHoverEventTests Tests/Events/HoverEventTests.cpp)
    target_link_libraries(UiUiHoverEventTests PRIVATE UiUi::UiUi)
    target_include_directories(UiUiHoverEventTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME UiUiHoverEventTests COMMAND UiUiHoverEventTests)
    add_executable(UiUiScrollEventTests Tests/Events/ScrollEventTests.cpp)
    target_link_libraries(UiUiScrollEventTests PRIVATE UiUi::UiUi)
    target_include_directories(UiUiScrollEventTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME UiUiScrollEventTests COMMAND UiUiScrollEventTests)
    add_executable(UiUiWheelEventInterpreterTests Tests/Platform/WheelEventInterpreterTests.cpp)
    target_link_libraries(UiUiWheelEventInterpreterTests PRIVATE UiUi::UiUi)
    target_include_directories(UiUiWheelEventInterpreterTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME UiUiWheelEventInterpreterTests COMMAND UiUiWheelEventInterpreterTests)
    add_executable(UiUiAnimationFrameLoopTests Tests/Platform/AnimationFrameLoopTests.cpp)
    target_compile_features(UiUiAnimationFrameLoopTests PRIVATE cxx_std_20)
    target_include_directories(UiUiAnimationFrameLoopTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME UiUiAnimationFrameLoopTests COMMAND UiUiAnimationFrameLoopTests)
    add_executable(UiUiPointerButtonTests Tests/Gestures/PointerButtonTests.cpp)
    target_link_libraries(UiUiPointerButtonTests PRIVATE UiUi::UiUi)
    target_include_directories(UiUiPointerButtonTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME UiUiPointerButtonTests COMMAND UiUiPointerButtonTests)
endif()


if(UIUI_BUILD_TESTS)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
        add_test(
            NAME UiUiWebBuildScriptTests
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/script/web/test_build.py"
        )
    endif()
    # Every suite runs its layout passes under verification: a safe area, margin or subview order
    # that a skipped visit left stale fails the test that produced it.
    get_property(UIUI_TESTS DIRECTORY PROPERTY TESTS)
    set_property(TEST ${UIUI_TESTS} APPEND PROPERTY ENVIRONMENT "UIUI_LAYOUT_VERIFY=1")
    # The invalidation suite provokes a report on purpose and counts the reports itself.
    list(REMOVE_ITEM UIUI_TESTS UiUiLayoutInvalidationTests)
    set_property(TEST ${UIUI_TESTS} APPEND PROPERTY FAIL_REGULAR_EXPRESSION "UIUI_LAYOUT_VERIFY")
endif()

set(UIUI_APPKIT_DEFAULT OFF)
if(APPLE AND CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(UIUI_APPKIT_DEFAULT ON)
endif()
option(UIUI_BUILD_APPKIT "Build the macOS host and application" ${UIUI_APPKIT_DEFAULT})
if(UIUI_BUILD_APPKIT)
    if(NOT APPLE OR NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        message(FATAL_ERROR "UiUiAppKit requires macOS")
    endif()
    include(cmake/AppKit.cmake)
endif()

set(UIUI_WEB_DEFAULT OFF)
if(EMSCRIPTEN)
    set(UIUI_WEB_DEFAULT ON)
endif()
option(UIUI_BUILD_WEB "Build the browser host and KitGallery for the web" ${UIUI_WEB_DEFAULT})
if(UIUI_BUILD_WEB)
    if(NOT EMSCRIPTEN)
        message(FATAL_ERROR "The web host requires Emscripten; build it with script/web/build.py")
    endif()
    include(cmake/Web.cmake)
endif()

option(UIUI_BUILD_UIKIT "Build the iOS host and shared gallery scenes" OFF)
if(UIUI_BUILD_UIKIT)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        message(FATAL_ERROR "UiUiUIKit requires iOS")
    endif()
    include(cmake/UIKit.cmake)
endif()

set(UIUI_ANDROID_DEFAULT OFF)
if(ANDROID)
    set(UIUI_ANDROID_DEFAULT ON)
endif()
option(UIUI_BUILD_ANDROID "Build the Android host and KitGallery native library" ${UIUI_ANDROID_DEFAULT})
if(UIUI_BUILD_ANDROID)
    if(NOT ANDROID)
        message(FATAL_ERROR "UiUiAndroid requires Android")
    endif()
    include(cmake/Android.cmake)
endif()

set(UIUI_WIN32_DEFAULT OFF)
if(WIN32 AND NOT EMSCRIPTEN AND NOT ANDROID)
    set(UIUI_WIN32_DEFAULT ON)
endif()
option(UIUI_BUILD_WIN32 "Build the Windows (Win32) host" ${UIUI_WIN32_DEFAULT})
if(UIUI_BUILD_WIN32)
    if(NOT WIN32)
        message(FATAL_ERROR "UiUiWin32 requires Windows")
    endif()
    include(cmake/Windows.cmake)
endif()

# Tests drive contacts through the shared touch input support (Tests/Support/TouchInput.h), included
# root-relative; it builds digitizer frames with the header-only testing::TouchDigitizer.
if(UIUI_BUILD_TESTS)
    get_property(UIUI_TARGETS DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS UIUI_TARGETS)
        get_target_property(type ${target} TYPE)
        if(type STREQUAL "EXECUTABLE" AND target MATCHES "Tests$")
            target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
    endforeach()
endif()
