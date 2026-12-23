//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/AnimationKit/LiquidMorphAnimation/LiquidMorphAnimation.h"
#include "Source/Application/Internal/GlobalState.h"
#include "Source/Glass/GlassGroupView/GlassGroupView.h"
#include "Source/Glass/ViewGlass/ViewGlass.h"
#include "Source/Menus/ContextMenu/Internal/ContextMenuLayoutArbiter/ContextMenuLayoutArbiter.h"
#include "Source/Menus/ContextMenu/Internal/ListView.h"
#include "Source/Menus/ContextMenuInteraction/Internal/GravityWellEffect/GravityWellEffect.h"
#include "UiUi/Animation/Spring.h"
#include <functional>
#include <optional>
#include <vector>

namespace uiui {
namespace detail {
class PassthroughScrollInteraction;
}
class ContinuousSelectionGestureRecognizer;
class FlexInteraction;
class FlexInteractionDelegate;
class HoverGestureRecognizer;
class TapGestureRecognizer;
} // namespace uiui

namespace uiui::detail::contextMenu {
class ActionScrubbingHandoffGestureRecognizer;
class ContextMenuFlocker;
class ContextMenuPanController;
class LiquidMorphAnimationContext;
class MorphingPlatterView;
class SelectionDelayGestureRecognizer;

// The menu edge aligned with the source.
enum class MenuAlignment { Leading, Center, Trailing };

enum class DismissalReason { OutsideTap, Selection, Cancel, Programmatic };

// The glass group a menu grows out of, in window coordinates.
// The source's group and tapped item as laid out now, in the window.
struct ContextMenuSourceLayout {
    ipr::Rect groupRect;
    ipr::Rect itemRect;
};

struct ContextMenuSource {
    // The whole glass group's layout frame, which the menu hides while it is shown. A dismissal
    // replaces it with the group's frame at that time (resolveLayout).
    ipr::Rect groupRect;
    // The group as presented when the menu was requested, with its flex scale: the menu is placed
    // against it, and the morph's group blob starts from it (resolvedSourcePreview, captured once).
    ipr::Rect presentedGroupRect;
    // The tapped item's bounds: the pivot the morph passes through. Its height sets the circle
    // the menu grows out of.
    ipr::Rect itemRect;
    // The horizontal offset of a back button's menu from the group's leading edge; 0 for other items.
    double backButtonOffset = 0;
    // The view that draws the group's content, and the group's origin in its coordinates. The
    // morph shows it through a portal that hides it in place, as AnimationKit's portal of the
    // group's glass interaction view does.
    std::weak_ptr<View> groupContent;
    ipr::Point groupContentOrigin;
    // The tapped item's view: the pivot the group morphs into and the menu grows out of.
    std::weak_ptr<View> itemContent;
    std::weak_ptr<View> groupReparentingContainer;
    MenuAlignment alignment = MenuAlignment::Trailing;
    bool rightToLeft = false;
    std::weak_ptr<Responder> sender;
    // Hides the group's glass while the menu is shown.
    std::function<void(bool)> setGlassHidden;
    // Lays the source out and answers its current group and item frames; empty when the source has
    // left its window. Dismissal morphs back to these resolved frames.
    std::function<std::optional<ContextMenuSourceLayout>()> resolveLayout;
    bool allowsImmediateSelection = false;
    // The menu's attachment point in the window, for a compact menu attached at a location without a
    // preview. The menu then has no source group: groupRect and itemRect are the point, and no group
    // content is morphed or hidden.
    std::optional<ipr::Point> attachmentPoint;
    // True for rich long-press presentations (preview + menu, with dimming and platter transition).
    bool isRichPresentation = false;
    // A rich presentation on the collection background has a point target and an empty preview.
    std::optional<std::weak_ptr<View>> preview;
    // Live MorphingPlatterView handed off directly from GravityWellEffect (reused without recreating
    // portals).
    std::shared_ptr<MorphingPlatterView> handedOffPlatter;
    PlatterHandoffState handedOffPlatterState;
    // Live secondary MorphingPlatterViews handed off from GravityWellEffect for multi-selection flocking.
    std::vector<SecondaryPlatterHandoff> secondaryPlatters;
    // Optional custom expanded preview view supplied by ContextMenuConfiguration::previewProvider().
    std::shared_ptr<View> expandedPreview;
    // Invoked when the user taps the preview platter (willPerformPreviewActionForMenu).
    std::function<void()> onPreviewAction;
};

// A value advanced by a spring, retaining velocity across target changes.
struct SpringChannel {
    double value = 0;
    double velocity = 0;
    double target = 0;

    void reset(double position) {
        value = target = position;
        velocity = 0;
    }

    bool advance(const Spring &spring, double delta);

    bool isSettled(double tolerance = 0.001) const;
};

// It hands the source group, the tapped item and the menu to AnimationKit's liquid morph, draws the glass
// group the morph's SDF elements join, and runs stacked submenus, selection, hover, keyboard navigation
// and dismissal. The touch that presented the menu continues into the receiver (it carries the action
// scrubbing handoff recognizer, not the menu view's selection recognizers) and reaches the selection
// recognizer by transfer.
class ContextMenuView final : public View {
    public:
    ContextMenuView(std::shared_ptr<Menu> menu, ContextMenuSource source);

    ~ContextMenuView() override;

    // The receiver must be a subview of the source window, covering its bounds.
    void present(bool animated);

    const std::shared_ptr<Menu> &menu() const {
        return menu_;
    }

    // Updates the displayed root menu in place.
    void replaceMenu(std::shared_ptr<Menu> menu);

    // Performs alongside the start of the dismissal; didDismiss runs when it completes.
    void dismiss(DismissalReason reason, bool animated, std::function<void()> alongside = {});

    bool isDismissing() const {
        return dismissing_;
    }

    // Presents again during an animated dismissal: adopts the current menu at the root level and reverses
    // the morph from where it is. Returns false once the dismissal has finished.
    bool resumePresentation(std::shared_ptr<Menu> menu = nullptr);

    // The view of the item the menu was presented from.
    std::shared_ptr<View> sourceItem() const {
        return source_.itemContent.lock();
    }

    // Whether the presentation finished and the morph views are gone.
    bool isPresented() const {
        return presented_;
    }

    void setDidDismiss(std::function<void()> handler) {
        didDismiss_ = std::move(handler);
    }

    // Runs each time a dismissal begins.
    void setWillDismiss(std::function<void()> handler) {
        willDismiss_ = std::move(handler);
    }

    // The menu view's continuous selection recognizer and the container's action scrubbing handoff
    // recognizer, for inspection.
    std::shared_ptr<ContinuousSelectionGestureRecognizer> selectionGestureRecognizer() const {
        return selection_;
    }

    std::shared_ptr<ActionScrubbingHandoffGestureRecognizer> actionScrubbingHandoffGestureRecognizer() const {
        return handoff_;
    }

    std::shared_ptr<View> menuView() const {
        return menuView_;
    }

    std::shared_ptr<MorphingPlatterView> previewPlatterView() const {
        return previewPlatter_;
    }

    const std::shared_ptr<ContextMenuPanController> &panController() const {
        return panController_;
    }

    const std::shared_ptr<ContextMenuFlocker> &flocker() const {
        return flocker_;
    }

    const ContextMenuLayoutResult &layoutResult() const {
        return layoutResult_;
    }

    // The menu's resting frame in the receiver.
    ipr::Rect menuFrame() const {
        return menuFrame_;
    }

    // The displayed menu glass, for inspection. Hidden while the morph animation runs.
    std::shared_ptr<glass::GlassGroupView> glassView() const {
        return glass_;
    }

    // The morph's glass group, in the context's shared animation container.
    std::shared_ptr<glass::GlassGroupView> morphGlassView() const;

    const std::shared_ptr<LiquidMorphAnimationContext> &morphContext() const {
        return morphContext_;
    }

    void retargetDismissingMenuToPreview();

    std::shared_ptr<ListView> rootListView() const {
        return lists_.empty() ? nullptr : lists_.front().list;
    }

    std::shared_ptr<ListView> currentListView() const {
        return lists_.empty() ? nullptr : lists_.back().list;
    }

    size_t submenuDepth() const {
        return lists_.empty() ? 0 : lists_.size() - 1;
    }

    // Morph progress: 0 collapsed into the source, 1 presented; may overshoot.
    double presentationProgress() const;

    // Selects an element as a completed tap does: performs leaves, pushes submenus.
    void selectElement(const std::shared_ptr<MenuElement> &element);

    // Returns to the parent menu of a pushed submenu.
    void popSubmenu();

    std::shared_ptr<View> hitTest(ipr::Point point) override;

    // A status bar tap while the menu shows is taken and scrolls nothing.
    bool scrollToTopFromTouchAtScreenLocation(ipr::Point location) override;

    bool canBecomeFirstResponder() const override {
        return !dismissing_;
    }

    bool handleKeyEvent(const KeyEvent &event) override;

    protected:
    void layoutSubviews() override;

    // The menu registers with its window for the status bar's scroll to top.
    void didMoveToWindow() override;

    bool advanceAnimations(double timestamp) override;

    private:
    struct Level {
        std::shared_ptr<ListView> list;
        std::shared_ptr<View> host;
        std::shared_ptr<View> clip;
        std::shared_ptr<glass::GlassGroupView> glass;
        std::shared_ptr<FlexInteraction> flex;
        // Submenu geometry springs: x, y, width and height, in resting window coordinates.
        std::array<SpringChannel, 4> frame;
        // The parent row's highlight rectangle the submenu expands from, and its resting frame.
        ipr::Rect rowRect;
        ipr::Rect restRect;
        SpringChannel opacity;
        // The title's expansion from the parent's row, on its own spring.
        SpringChannel title;
        // Parent emphasis: scale about the attachment corner.
        SpringChannel scale;
        bool closing = false;
    };

    struct ContextMenuItemLayout {
        ipr::Rect bounds;
        ipr::Point center;
        ipr::Point anchorPoint{0.5, 0.5};
        ipr::Transform3D transform;
        double alpha = 1;
    };

    enum class FluidSpringType { Presentation = 0, Dismissal = 1, Type2 = 2 };

    static void
    animateUsingFluidSpringWithType(FluidSpringType type, const std::function<void()> &animations);

    void buildHierarchy();

    // presentedLayout.menu for the menu view: UiUi's menu view covers the container, so its layout
    // keeps the container's bounds with the anchor at the menu's attachment point.
    ContextMenuItemLayout presentedMenuLayout() const;

    ContextMenuItemLayout dismissedMenuLayout() const;

    void hideSourcePreview();

    void endSourcePreviewHidingIfNeeded();

    // Updates the morph's glass group in the shared animation container (SDF elements, union radius, and
    // material).
    void updateMorphGlass();

    // Installs the menu flex on a level's content; its glass follows the content's transform.
    void installFlex(Level &level);

    // The source group, the menu and the tapped item as AnimationKit morph items.
    void startMorph(bool expanding);

    // A menu whose source preview morphs into it stashes the source item, as laid out now, as the
    // dismissal pivot and dismisses to the group resolved again from its model state, not to the group
    // captured at presentation. Updates the source's group and item rects; true when either changed.
    bool targetedPreviewForDismissalAnimation();

    // Moves a running dismissal to the source's layout after the selected action changed it (a
    // pop-up item's new title resizes its group).
    void retargetDismissalToSourceLayout();

    bool usesBasicMorph() const {
        return isRichPresentation_ || source_.attachmentPoint.has_value();
    }

    void handlePreviewTap();

    void dismissFromPan(double verticalVelocity);

    class PanDelegate;
    friend class PanDelegate;

    std::function<void()> relayout();

    void updatePreviewTransition();

    void updateGlass();

    void updateSubmenus();

    // Resolves the menu's glass and the source group's for their shapes.
    void resolveGlass();

    static ipr::Rect displayedFrame(const Level &level);

    void updateSubmenuGlass(const Level &level);

    // Shows a new glass tint amount in the menu, its morph and its submenus as they are now.
    void refreshGlassMaterials();

    void computeMenuFrame();

    // The menu's width for the traits.
    double actionsViewWidth() const;

    std::shared_ptr<MenuElement> elementAt(ipr::Point point) const;

    bool isInsideMenu(ipr::Point point) const;

    void highlight(const std::shared_ptr<MenuElement> &element, bool fromTouch);

    void handleSelectionGesture();

    // While the handoff is Began or Changed and its location lies within any active menu list,
    // transfers its touches to the selection recognizer; when that succeeds, toggles the handoff
    // disabled and re-enabled to reset it.
    void handleActionHandoffGesture();

    // When the handoff has an active event, the selection recognizer is Possible, and both share one
    // touches event, transfers the handoff's touches to the selection recognizer and returns whether
    // selection has left Possible.
    bool kickstartActionScrubbingWithGesture(ActionScrubbingHandoffGestureRecognizer &handoff);

    void handleHoverGesture();

    void dismissFromBackground();

    void finishDismissal();

    void collapseSubmenusImmediately();

    void pushSubmenu(const std::shared_ptr<Menu> &menu);

    void continueTouchesIntoMenuViewIfSelecting();

    void moveHighlight(int direction);

    std::shared_ptr<Menu> menu_;
    ContextMenuSource source_;
    std::shared_ptr<glass::GlassGroupView> glass_;
    std::vector<Level> lists_;
    std::shared_ptr<LiquidMorphAnimationContext> morphContext_;
    animationKit::LiquidMorphAnimation morph_;
    // The resting menu content; shown through the morph while it runs.
    std::shared_ptr<View> contentHost_;
    std::shared_ptr<FlexInteractionDelegate> flexDelegate_;
    std::shared_ptr<View> contentClip_;
    // hideSourcePreview's alpha override on the group's glass interaction view: a replay that hides its
    // source in place so portals of that view ignore its own opacity.
    std::shared_ptr<View> sourceConcealer_;
    // Keeps the group's outermost layer, the replayed and hidden one, stable while the menu shows it.
    std::shared_ptr<MultiLayerAssertion> groupMultiLayerAssertion_;
    std::shared_ptr<View> dimmingView_;
    std::shared_ptr<View> platterTransition_;
    std::shared_ptr<MorphingPlatterView> previewPlatter_;
    std::shared_ptr<TapGestureRecognizer> previewTap_;
    std::unique_ptr<PanDelegate> panDelegate_;
    std::shared_ptr<ContextMenuPanController> panController_;
    std::shared_ptr<ContextMenuFlocker> flocker_;
    ContextMenuLayoutResult layoutResult_;
    bool isRichPresentation_ = false;
    bool hasPreviewContent_ = false;
    bool expandedPreviewInstalled_ = false;
    SpringChannel previewTransition_;
    SpringChannel previewScaleChannel_;
    SpringChannel previewShadowChannel_;
    SpringChannel previewRadiusChannel_;
    ipr::Rect previewFrame_;
    ipr::Point previewCenter_;
    double previewScale_ = 1;
    double pendingDismissVelocity_ = 0;
    std::shared_ptr<View> menuView_;
    std::shared_ptr<ActionScrubbingHandoffGestureRecognizer> handoff_;
    std::shared_ptr<ContinuousSelectionGestureRecognizer> selection_;
    std::shared_ptr<SelectionDelayGestureRecognizer> selectionDelay_;
    std::shared_ptr<HoverGestureRecognizer> hover_;
    ipr::Rect menuFrame_;
    // The menu's glass and the source group's, resolved for their shapes.
    glass::ResolvedGlass menuGlass_;
    glass::ResolvedGlass sourceGlass_;
    Subscription glassTintSubscription_;
    // The morph glass's material progress from the menu's (0) to the group's (1), animated by the
    // enclosing fluid spring block.
    animationKit::SpringAnimationState glassMaterial_;
    double elapsed_ = 0;
    double timestamp_ = -1;
    double unhighlightAt_ = -1;
    double autoNavigateAt_ = -1;
    std::weak_ptr<Menu> autoNavigateMenu_;
    // Row selected by auto-navigation in the newly shown list; touches ignore it until touch count
    // changes or another row is targeted.
    std::weak_ptr<MenuElement> unselectableElement_;
    // Whether the selection recognizer had active touches on the last highlight request.
    bool hasTrackingTouch_ = false;
    bool morphing_ = false;
    bool presented_ = false;
    bool dismissing_ = false;
    bool dismissed_ = false;
    // Whether the menu hides its source group's glass (source_.setGlassHidden), from its presentation to
    // the end of its dismissal.
    bool hidesSourceGlass_ = false;
    // The horizontal and vertical attachment fractions of the menu view.
    double anchor_ = 1;
    double verticalAnchor_ = 0;
    // Whether the menu hangs down from its source (vertical anchor 0) rather than rising from it.
    bool hangsDown_ = true;
    // A dismissal has begun at least once; later morphs start from the group's layout frame.
    bool dismissalStarted_ = false;
    std::shared_ptr<detail::PassthroughScrollInteraction> passthrough_;
    bool lastHitTestPassedThrough_ = false;
    std::function<void()> didDismiss_;
    std::function<void()> willDismiss_;
};
} // namespace uiui::detail::contextMenu
