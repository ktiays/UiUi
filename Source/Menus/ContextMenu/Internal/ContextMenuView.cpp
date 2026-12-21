//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenu/Internal/ContextMenuView.h"
#include "Source/Animation/ViewAnimation/InProcessAnimationHost.h"
#include "Source/Menus/ContextMenu/Internal/ActionScrubbingHandoffGestureRecognizer/ActionScrubbingHandoffGestureRecognizer.h"
#include "Source/Menus/ContextMenu/Internal/ContextMenuFlocker/ContextMenuFlocker.h"
#include "Source/Menus/ContextMenu/Internal/ContextMenuPanController/ContextMenuPanController.h"
#include "Source/Menus/ContextMenu/Internal/LiquidMorph/LiquidMorphAnimationContext/LiquidMorphAnimationContext.h"
#include "Source/Menus/ContextMenu/Internal/LiquidMorph/MorphAnimationContainerView/MorphAnimationContainerView.h"
#include "Source/Menus/ContextMenu/Internal/LiquidMorph/ReparentingView/ReparentingView.h"
#include "Source/Menus/ContextMenu/Internal/SelectionDelayGestureRecognizer.h"
#include "Source/Menus/ContextMenuInteraction/Internal/MorphingPlatterView/MorphingPlatterView.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/Touch.h"
#include "UiUi/Gestures/ContinuousSelectionGestureRecognizer/ContinuousSelectionGestureRecognizer.h"
#include "UiUi/Gestures/HoverGestureRecognizer/HoverGestureRecognizer.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include "Source/Interactions/PassthroughScrollInteraction/PassthroughScrollInteraction.h"
#include "UiUi/Interactions/FlexInteraction/FlexInteraction.h"
#include "UiUi/Menus/Action/Action.h"
#include "Scene/PortalLayer.h"
#include "UiUi/Views/VisualEffectView/VisualEffectView.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace uiui::detail::contextMenu {
namespace {
constexpr double scrollingSelectionAllowableMovement = 10;
constexpr double autoNavigationDelay = 0.5;
constexpr double unhighlightDelay = 0.1;
// Stacked submenus: the springs navigateDown and navigateUp build.
const Spring submenuSpring = Spring::fromResponse(0.4, 0.85);
const Spring submenuReturnSpring = Spring::fromResponse(0.4, 1.0);
// The submenu title's expansion: plain UIKit springs, without AnimationKit's speed.
const Spring submenuTitleSpring = Spring::fromResponse(0.2, 1.0);
const Spring submenuTitleReturnSpring = Spring::fromResponse(0.5, 1.0);
// The parent shrinks to 0.97 about its attachment corner.
constexpr double parentScale = 0.97;
constexpr double minimumContainerInset = 8;

double lerp(double a, double b, double t) {
    return a + (b - a) * t;
}

ipr::Point lerp(ipr::Point a, ipr::Point b, double t) {
    return {lerp(a.x, b.x, t), lerp(a.y, b.y, t)};
}

ipr::Point rectCenter(ipr::Rect rect) {
    return {rect.origin.x + rect.size.width / 2, rect.origin.y + rect.size.height / 2};
}

bool contains(ipr::Rect rect, ipr::Point point) {
    return point.x >= rect.origin.x && point.y >= rect.origin.y &&
           point.x < rect.origin.x + rect.size.width && point.y < rect.origin.y + rect.size.height;
}

ipr::Transform3D scaleTransform(double scale, ipr::Point translation = {}) {
    ipr::Transform3D transform;
    transform.m11 = scale;
    transform.m22 = scale;
    transform.m41 = translation.x;
    transform.m42 = translation.y;
    return transform;
}

// The frame a view presents under its transform, which scales about its centre: what
// CAMatchMoveAnimation (appliesScale) gives the glass's SDF element matching the list.
ipr::Rect presentedFrame(const View &view) {
    const auto &m = view.outermostLayer()->transform();
    const auto size = view.bounds().size;
    const auto center = view.center();
    return {
        center.x + m.m41 - size.width * m.m11 / 2,
        center.y + m.m42 - size.height * m.m22 / 2,
        size.width * m.m11,
        size.height * m.m22
    };
}

double presentedScale(const View &view) {
    const auto &m = view.outermostLayer()->transform();
    return std::min(m.m11, m.m22);
}

struct FluidSpring {
    double dampingRatio = 0;
    double response = 0;
};

FluidSpring fluidSpring(int type) {
    switch (type) {
        case 0:
            return {0.8, 0.32};
        case 1:
            return {0.85, 0.35};
        case 2:
            // targetSmoothing 0.15 and projectionDeceleration 0.996 are not modelled.
            return {0.85, 0.4};
        default:
            return {0, 0};
    }
}

// Only the fields that differ are written, in the order anchor point, bounds, centre, transform, alpha
// (alpha within 2.2e-16). The setters record view animations inside an animation scope.
void contextMenuItemLayoutApply(const auto &layout, View &view) {
    const auto layer = view.outermostLayer();
    if (layer->anchorPoint() != layout.anchorPoint) {
        layer->setAnchorPoint(layout.anchorPoint);
    }
    if (view.bounds() != layout.bounds) {
        view.setBounds(layout.bounds);
    }
    if (view.center() != layout.center) {
        view.setCenter(layout.center);
    }
    if (view.transform() != layout.transform) {
        view.setTransform(layout.transform);
    }
    if (std::abs(view.alpha() - layout.alpha) > std::numeric_limits<double>::epsilon()) {
        view.setAlpha(layout.alpha);
    }
}

// Clamp glass material opacities at 0 while letting radii and amounts follow spring undershoot.
glass::ResolvedGlass clampedOpacities(glass::ResolvedGlass glass) {
    for (auto member :
         {&glass::ResolvedGlass::outerRefractionOpacity,
          &glass::ResolvedGlass::blurOpacity0,
          &glass::ResolvedGlass::blurOpacity1,
          &glass::ResolvedGlass::blurOpacity2,
          &glass::ResolvedGlass::blurOpacity3,
          &glass::ResolvedGlass::blurFillDarkenOpacity,
          &glass::ResolvedGlass::blurFillLightenOpacity,
          &glass::ResolvedGlass::blurFillNormalOpacity,
          &glass::ResolvedGlass::faceFillOpacity,
          &glass::ResolvedGlass::faceOpacity,
          &glass::ResolvedGlass::bleedOpacity,
          &glass::ResolvedGlass::ringShadowOpacity,
          &glass::ResolvedGlass::shadowOpacity}) {
        glass.*member = std::max(0.0, glass.*member);
    }
    return glass;
}

class MenuFlexDelegate final : public FlexInteractionDelegate {
    public:
    std::function<bool(const FlexInteraction &, ipr::Point)> shouldBegin_;
    std::function<void()> didUpdate_;

    bool shouldBeginAtPoint(const FlexInteraction &interaction, ipr::Point point) override {
        return shouldBegin_ && shouldBegin_(interaction, point);
    }

    void didIssueUpdate(const FlexInteraction &, const FlexUpdate &) override {
        if (didUpdate_) {
            didUpdate_();
        }
    }
};

class ClipView final : public View {
    public:
    void setCornerRadius(double radius) {
        layer()->setCornerRadius(radius);
    }

    std::shared_ptr<View> hitTest(ipr::Point point) override {
        auto result = View::hitTest(point);
        return result.get() == this ? nullptr : result;
    }
};

// A replay of another view's rendering (AnimationKit's InProcessAnimatablePortalLayer).
class PortalView final : public View {
    public:
    PortalView() {
        setUserInteractionEnabled(false);
        portal_ = std::make_shared<ipr::PortalLayer>();
        layer()->addSublayer(portal_);
    }

    // Replays `source` (a view's whole composition: its outermost layer) with `origin` of its
    // coordinates at the receiver's origin.
    void setSource(const std::shared_ptr<ipr::Layer> &source, ipr::Point origin, bool hidesSource) {
        portal_->setSourceLayer(source);
        portal_->setHidesSourceLayer(hidesSource);
        if (source) {
            const auto size = source->bounds().size;
            portal_->setFrame({-origin.x, -origin.y, size.width, size.height});
        }
    }

    private:
    std::shared_ptr<ipr::PortalLayer> portal_;
};
} // namespace

bool SpringChannel::advance(const Spring &spring, double delta) {
    if (delta > 0) {
        spring.update(value, velocity, target, delta);
    }
    if (isSettled()) {
        value = target;
        velocity = 0;
        return false;
    }
    return true;
}

bool SpringChannel::isSettled(double tolerance) const {
    return std::abs(value - target) < tolerance && std::abs(velocity) < tolerance * 10;
}

class ContextMenuView::PanDelegate final : public ContextMenuPanControllerDelegate {
    public:
    explicit PanDelegate(ContextMenuView &owner) : owner_(&owner) {}

    bool panControllerShouldBeginAtLocation(ipr::Point locationInContainer, bool allowSwipeDown) override {
        if (!owner_ || owner_->dismissing_ || owner_->dismissed_) {
            return false;
        }
        if (!allowSwipeDown) {
            // While the initial long-press continuation touch is still held, allow gentle rubberbanding
            // simultaneously with action scrubbing handoff.
            return true;
        }
        if (owner_->isInsideMenu(locationInContainer)) {
            const auto list = owner_->currentListView();
            return !list || !list->scrollsContent();
        }
        return true;
    }

    double panControllerRestingPlatterHeight() const override {
        return owner_ ? owner_->layoutResult_.previewFrame.size.height : 0.0;
    }

    void panControllerDidUpdate() override {
        if (owner_) {
            owner_->updatePreviewTransition();
            owner_->setNeedsAnimationUpdate();
        }
    }

    void panControllerDidRequestDismiss(double verticalVelocity) override {
        if (owner_) {
            owner_->dismissFromPan(verticalVelocity);
        }
    }

    ContextMenuView *owner_ = nullptr;
};

ContextMenuView::ContextMenuView(std::shared_ptr<Menu> menu, ContextMenuSource source)
    : menu_(std::move(menu)), source_(std::move(source)),
      morphContext_(std::make_shared<LiquidMorphAnimationContext>()), morph_(morphContext_),
      isRichPresentation_(source_.isRichPresentation || source_.preview.has_value()) {
    layer()->setName("ContextMenuContainer");
}

void ContextMenuView::buildHierarchy() {
    if (!lists_.empty()) {
        return;
    }
    const auto self = std::static_pointer_cast<ContextMenuView>(shared_from_this());
    // The menu view holds the menu's glass and content, so touches on a list's scroll view reach its
    // recognizers too.
    menuView_ = std::make_shared<View>();
    menuView_->layer()->setName("ContextMenuView");
    if (isRichPresentation_) {
        dimmingView_ = std::make_shared<VisualEffectView>();
        dimmingView_->setBackgroundColor(Color::withWhite(0, 0.2));
        addSubview(dimmingView_);
        platterTransition_ = std::make_shared<View>();
        platterTransition_->layer()->setName("ContextMenuPlatterTransitionView");
        addSubview(platterTransition_);

        if (source_.handedOffPlatter) {
            source_.handedOffPlatter->removeFromSuperview();
            previewPlatter_ = std::move(source_.handedOffPlatter);
            hasPreviewContent_ = true;
        } else if (source_.preview) {
            if (const auto preview = source_.preview->lock()) {
                previewPlatter_ = MorphingPlatterView::createForPresentation(preview);
                hasPreviewContent_ = previewPlatter_ != nullptr;
            }
        }
        if (previewPlatter_) {
            previewPlatter_->setUserInteractionEnabled(true);
            platterTransition_->addSubview(previewPlatter_);
            previewTap_ = std::make_shared<TapGestureRecognizer>();
            previewTap_->addTarget(self, &ContextMenuView::handlePreviewTap);
            previewPlatter_->addGestureRecognizer(previewTap_);

            if (!source_.secondaryPlatters.empty()) {
                flocker_ = ContextMenuFlocker::create(
                    std::move(source_.secondaryPlatters), platterTransition_, previewPlatter_
                );
            }
        }
        platterTransition_->addSubview(menuView_);
    } else {
        addSubview(menuView_);
    }
    glass_ = std::make_shared<glass::GlassGroupView>();
    menuView_->addSubview(glass_);
    // AnimationKit installs its views in the shared container's kick view: the lensing layer, above the
    // container's glass group.
    morphContext_->sharedAnimationContainerView()->kickView()->layer()->addSublayer(morph_.layer());
    contentHost_ = std::make_shared<View>();
    contentHost_->layer()->setName("ContextMenuContent");
    contentHost_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    contentClip_ = std::make_shared<ClipView>();
    contentClip_->setClipsToBounds(true);
    contentHost_->addSubview(contentClip_);
    menuView_->addSubview(contentHost_);
    sourceConcealer_ = std::make_shared<PortalView>();
    sourceConcealer_->layer()->setOpacity(0);
    menuView_->addSubview(sourceConcealer_);
    Level root;
    root.list = std::make_shared<ListView>(menu_, false, source_.rightToLeft);
    root.host = contentHost_;
    root.clip = contentClip_;
    root.glass = glass_;
    root.scale.reset(1);
    root.opacity.reset(1);
    contentClip_->addSubview(root.list);
    root.list->setDeferredElementHandler(relayout());
    installFlex(root);
    lists_.push_back(std::move(root));

    const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuView>(shared_from_this()));
    selection_ = std::make_shared<ContinuousSelectionGestureRecognizer>();
    selection_->setCancelsTouchesInView(false);
    selection_->setShouldReceive([weak](const PointerEvent &event) {
        const auto self = weak.lock();
        if (!self || self->dismissing_) {
            return false;
        }
        const auto window = self->window();
        const auto point = window ? window->convertPointToView(event.location, self) : std::nullopt;
        return point && self->isInsideMenu(*point);
    });
    selection_->setSimultaneousRecognition([weak](std::shared_ptr<GestureRecognizer> other) {
        const auto self = weak.lock();
        for (auto view = other ? other->view() : nullptr; view && self; view = view->superview()) {
            if (view == self) {
                return true;
            }
        }
        return false;
    });
    selection_->addTarget(weak.lock(), &ContextMenuView::handleSelectionGesture);
    menuView_->addGestureRecognizer(selection_);
    selectionDelay_ = std::make_shared<SelectionDelayGestureRecognizer>();
    selectionDelay_->setCancelsTouchesInView(false);
    selectionDelay_->setDelaysTouchesEnded(false);
    selectionDelay_->setShouldReceive([weak](const PointerEvent &event) {
        const auto self = weak.lock();
        if (!self || self->dismissing_) {
            return false;
        }
        const auto window = self->window();
        const auto point = window ? window->convertPointToView(event.location, self) : std::nullopt;
        return point && self->isInsideMenu(*point);
    });
    selectionDelay_->setSimultaneousRecognition([](std::shared_ptr<GestureRecognizer>) { return true; });
    menuView_->addGestureRecognizer(selectionDelay_);
    selection_->requireFailureOf(selectionDelay_);
    if (isRichPresentation_) {
        auto dismissTap = std::make_shared<TapGestureRecognizer>();
        dismissTap->addTarget(weak.lock(), &ContextMenuView::dismissFromBackground);
        dimmingView_->addGestureRecognizer(dismissTap);
        if (hasPreviewContent_) {
            panDelegate_ = std::make_unique<PanDelegate>(*this);
            panController_ = ContextMenuPanController::create(self, panDelegate_.get());
        }
    } else {
        // Phone glass menus pass background contacts through. A tap outside dismisses and is eaten; a drag
        // outside dismisses once it moves 10 points and continues in the content behind.
        passthrough_ = std::make_shared<detail::PassthroughScrollInteraction>();
        passthrough_->setShouldInteract([weak](ipr::Point windowPoint) {
            const auto self = weak.lock();
            const auto window = self ? self->window() : nullptr;
            if (!window || self->dismissing_) {
                return false;
            }
            window->hitTest(windowPoint);
            return self->lastHitTestPassedThrough_;
        });
        passthrough_->setDidRecognize([weak](detail::PassthroughEndReason, ipr::Point) {
            if (const auto self = weak.lock()) {
                self->dismiss(DismissalReason::OutsideTap, true);
            }
            return true;
        });
        addInteraction(passthrough_);
    }
    hover_ = std::make_shared<HoverGestureRecognizer>();
    hover_->addTarget(weak.lock(), &ContextMenuView::handleHoverGesture);
    menuView_->addGestureRecognizer(hover_);
    // PresentationTransitionWillBegin adds the handoff to the container when the menu view's scrubbing is
    // enabled (always for UiUi's menus) outside the Vision idiom, with a hysteresis of 0 when the style
    // allows immediate selection.
    handoff_ = std::make_shared<ActionScrubbingHandoffGestureRecognizer>();
    if (source_.allowsImmediateSelection) {
        handoff_->setHysteresis(0);
    }
    handoff_->addTarget(weak.lock(), &ContextMenuView::handleActionHandoffGesture);
    addGestureRecognizer(handoff_);
}

void ContextMenuView::installFlex(Level &level) {
    if (!flexDelegate_) {
        const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuView>(shared_from_this()));
        auto delegate = std::make_shared<MenuFlexDelegate>();
        delegate->shouldBegin_ = [weak](const FlexInteraction &interaction, ipr::Point point) {
            const auto self = weak.lock();
            if (!self || self->dismissing_) {
                return false;
            }
            for (const auto &level : self->lists_) {
                if (level.flex.get() == &interaction) {
                    const auto bounds = level.host->bounds();
                    return !level.closing && level.list->isUserInteractionEnabled() &&
                           point.x >= bounds.origin.x && point.y >= bounds.origin.y &&
                           point.x <= bounds.origin.x + bounds.size.width &&
                           point.y <= bounds.origin.y + bounds.size.height;
                }
            }
            return false;
        };
        delegate->didUpdate_ = [weak] {
            if (const auto self = weak.lock()) {
                self->updateGlass();
                self->updateSubmenus();
            }
        };
        flexDelegate_ = delegate;
    }
    const auto viewGlass = glass::ViewGlass::contextMenu();
    if (!viewGlass.flexible) {
        return;
    }
    level.flex = std::make_shared<FlexInteraction>();
    level.flex->setPreferredVariant(viewGlass.flexVariant);
    level.flex->setPreferredFlexSources(FlexSources::All);
    level.flex->setDelegate(flexDelegate_);
    level.host->addInteraction(level.flex);
}

std::function<void()> ContextMenuView::relayout() {
    const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuView>(shared_from_this()));
    return [weak] {
        if (auto self = weak.lock()) {
            self->setNeedsLayout();
            self->setNeedsAnimationUpdate();
        }
    };
}

// A menu released before its dismissal finished stops hiding its source group's glass and releases platters.
ContextMenuView::~ContextMenuView() {
    if (panDelegate_) {
        panDelegate_->owner_ = nullptr;
    }
    if (panController_) {
        panController_->detach();
        panController_.reset();
    }
    if (flocker_) {
        flocker_->tearDown();
        flocker_.reset();
    }
    if (previewPlatter_) {
        previewPlatter_->tearDown();
        previewPlatter_.reset();
    }
    if (source_.handedOffPlatter) {
        source_.handedOffPlatter->tearDown();
        source_.handedOffPlatter.reset();
    }
    for (auto &secondary : source_.secondaryPlatters) {
        if (secondary.platter) {
            secondary.platter->tearDown();
        }
    }
    if (hidesSourceGlass_ && source_.setGlassHidden) {
        source_.setGlassHidden(false);
    }
}

double ContextMenuView::presentationProgress() const {
    if (usesBasicMorph()) {
        return previewTransition_.value;
    }
    return morphing_ ? morph_.progress() : (dismissed_ ? 0 : 1);
}

double ContextMenuView::actionsViewWidth() const {
    // The default width, whatever the titles. At accessibility sizes, the container less its horizontal
    // content margin on each side; the Glass accessibilityMenuMaximumWidthProvider gives the same for the
    // screen, and the smaller wins.
    if (!isAccessibilityCategory(traitCollection().preferredContentSizeCategory)) {
        return metrics::defaultMenuWidth;
    }
    const auto size = bounds().size;
    const auto safe = safeAreaInsets();
    // +_horizontalContentMarginForViewWidth:safeAreaInsets:traitCollection:: 16 points up to the 402 point
    // wide phone or with insets on both sides, 20 otherwise.
    const double width = size.width - safe.left - safe.right;
    const double margin = width <= 402 || (safe.left > 0 && safe.right > 0) ? 16 : 20;
    return std::max(0.0, size.width - 2 * margin);
}

void ContextMenuView::computeMenuFrame() {
    const auto size = bounds().size;
    const auto safe = safeAreaInsets();
    const double top = std::max(minimumContainerInset, safe.top);
    const double left = std::max(minimumContainerInset, safe.left);
    const double bottom = std::max(minimumContainerInset, safe.bottom);
    const double right = std::max(minimumContainerInset, safe.right);
    const ipr::Rect content{
        left, top, std::max(0.0, size.width - left - right), std::max(0.0, size.height - top - bottom)
    };
    const auto list = lists_.front().list;
    auto menuSize = list->preferredSize(std::min(actionsViewWidth(), content.size.width));
    menuSize.height = std::min(menuSize.height, content.size.height);
    const auto style = traitCollection().userInterfaceStyle;
    const double displayScale = traitCollection().displayScale;
    if (usesBasicMorph()) {
        if (dimmingView_) {
            dimmingView_->setFrame(bounds());
        }
        if (platterTransition_) {
            platterTransition_->setFrame(bounds());
        }
        ContextMenuLayoutInput input;
        input.containerSize = size;
        input.safeAreaInsets = safe;
        input.regularHorizontalSizeClass =
            traitCollection().horizontalSizeClass == UserInterfaceSizeClass::Regular;
        input.rightToLeft = source_.rightToLeft;
        input.isCompact = !isRichPresentation_;
        input.hasPreview = hasPreviewContent_;
        input.hasCustomPreview = hasPreviewContent_ && source_.expandedPreview != nullptr;
        input.attachmentPoint = source_.attachmentPoint.value_or(rectCenter(source_.groupRect));
        input.sourcePreviewRect = source_.groupRect;
        input.menuWidth = actionsViewWidth();
        input.menuPreferredHeight = menuSize.height;
        if (input.hasCustomPreview) {
            const auto existing = source_.expandedPreview->bounds().size;
            if (existing.width > 0 && existing.height > 0) {
                input.customPreviewPreferredSize = existing;
            } else {
                input.customPreviewPreferredSize = source_.expandedPreview->sizeThatFits(
                    {std::min(content.size.width, ContextMenuLayoutArbiter::customPreviewMaxWidth),
                     std::min(content.size.height * 0.75, ContextMenuLayoutArbiter::customPreviewMaxHeight)}
                );
            }
        }
        layoutResult_ = ContextMenuLayoutArbiter::computeLayout(input);
        menuFrame_ = layoutResult_.menuFrame;
        anchor_ = layoutResult_.menuAnchorPoint.x;
        verticalAnchor_ = layoutResult_.menuAnchorPoint.y;
        hangsDown_ = layoutResult_.hangsDown;
        if (layoutResult_.alignedCenter) {
            source_.alignment = MenuAlignment::Center;
        } else {
            source_.alignment =
                layoutResult_.alignedLeading ? MenuAlignment::Leading : MenuAlignment::Trailing;
        }
        previewFrame_ = layoutResult_.previewFrame;
        previewCenter_ = rectCenter(layoutResult_.previewFrame);
        previewScale_ = layoutResult_.previewScale;
        if (previewPlatter_ && source_.expandedPreview && !expandedPreviewInstalled_) {
            expandedPreviewInstalled_ = true;
            previewPlatter_->setExpandedPreview(source_.expandedPreview, layoutResult_.previewBoundsSize);
        }
        menuGlass_ = glass::ViewGlass::contextMenu().resolve(menuFrame_.size, style, displayScale);
        sourceGlass_ = menuGlass_;
        return;
    }
    // The layout arbiter places the menu against the group as presented when the menu was requested, flex
    // included; that rect never changes afterwards.
    const auto &group =
        source_.presentedGroupRect.size.width > 0 ? source_.presentedGroupRect : source_.groupRect;
    hangsDown_ = rectCenter(group).y <= size.height / 2;
    double y = hangsDown_ ? group.origin.y : group.origin.y + group.size.height - menuSize.height;
    const double offset = rectCenter(source_.itemRect).x - size.width / 2;
    const double deadZone = std::max(size.width * 0.05, 2.0);
    double x = group.origin.x + (group.size.width - menuSize.width) / 2;
    if (offset > deadZone) {
        source_.alignment = source_.rightToLeft ? MenuAlignment::Leading : MenuAlignment::Trailing;
        x = group.origin.x + group.size.width - menuSize.width - source_.backButtonOffset;
        anchor_ = 1;
    } else if (offset < -deadZone) {
        source_.alignment = source_.rightToLeft ? MenuAlignment::Trailing : MenuAlignment::Leading;
        x = group.origin.x + source_.backButtonOffset;
        anchor_ = 0;
    } else {
        source_.alignment = MenuAlignment::Center;
        anchor_ = 0.5;
    }
    x = std::clamp(
        x,
        content.origin.x,
        std::max(content.origin.x, content.origin.x + content.size.width - menuSize.width)
    );
    y = std::clamp(
        y,
        content.origin.y,
        std::max(content.origin.y, content.origin.y + content.size.height - menuSize.height)
    );
    menuFrame_ = {x, y, menuSize.width, menuSize.height};
    menuGlass_ = glass::ViewGlass::contextMenu().resolve(menuSize, style, displayScale);
    // The bar's glass group is regular glass resolved for the group's shape.
    sourceGlass_ = glass::GlassMaterialProvider::resolve(
        {glass::GlassVariant::Regular, source_.groupRect.size, style, std::nullopt, displayScale}
    );
}

void ContextMenuView::startMorph(bool expanding) {
    // The source group morphs into the menu through the tapped item. Each item is replayed by a portal
    // that hides it. The presentation's group blob starts from the group's model size about its presented
    // centre, at its presented (flex) scale. Once the menu has begun to dismiss, the group is back at its
    // layout frame.
    animationKit::MorphItem collapsed;
    const bool fromPresentedGroup = !dismissalStarted_ && source_.presentedGroupRect.size.width > 0;
    const auto &presented = fromPresentedGroup ? source_.presentedGroupRect : source_.groupRect;
    const auto presentedCenter = rectCenter(presented);
    collapsed.frame = {
        presentedCenter.x - source_.groupRect.size.width / 2,
        presentedCenter.y - source_.groupRect.size.height / 2,
        source_.groupRect.size.width,
        source_.groupRect.size.height
    };
    collapsed.scale = fromPresentedGroup && source_.groupRect.size.width > 0
                          ? presented.size.width / source_.groupRect.size.width
                          : 1;
    collapsed.cornerRadius = std::min(source_.groupRect.size.width, source_.groupRect.size.height) / 2;
    if (const auto group = source_.groupContent.lock()) {
        // The view's outermost layer, which also holds the flex glow FlexInteraction adds as a private
        // subview.
        collapsed.content = {
            group->outermostLayer(),
            {source_.groupContentOrigin.x,
             source_.groupContentOrigin.y,
             source_.groupRect.size.width,
             source_.groupRect.size.height},
            true
        };
        collapsed.coordinator = std::make_shared<MorphableCoordinator>(
            group, group->superview(), source_.groupReparentingContainer
        );
    }
    animationKit::MorphItem expanded;
    expanded.frame = menuFrame_;
    expanded.cornerRadius = metrics::cornerRadius;
    expanded.anchorY = hangsDown_ ? 0 : 1;
    expanded.content = {contentHost_->layer(), {0, 0, menuFrame_.size.width, menuFrame_.size.height}, true};
    expanded.coordinator = std::make_shared<MorphableCoordinator>(contentHost_, menuView_);
    animationKit::MorphPivot pivot;
    pivot.frame = source_.itemRect;
    pivot.coordinator = collapsed.coordinator;
    // The pivot only shapes the morph: neither pivot portal has a source, so the item is seen only
    // through the group's portal.
    morph_.setContainerSize(bounds().size);
    morph_.setPointScale(traitCollection().displayScale);
    // Run the morph using the presentation spring when expanding and dismissal spring when collapsing.
    const auto host = fluidSpring(expanding ? 0 : 1);
    morph_.morph(
        collapsed,
        expanded,
        pivot,
        expanding,
        animationKit::SpringParameters{host.dampingRatio, host.response}
    );
    morphing_ = true;
    // Every reparenting view's user interaction follows !isDismiss.
    morphContext_->setReparentingViewsUserInteractionEnabled(expanding);
}

void ContextMenuView::animateUsingFluidSpringWithType(
    FluidSpringType type, const std::function<void()> &animations
) {
    const auto spring = fluidSpring(static_cast<int>(type));
    animateUsingSpringWithDampingRatio(
        spring.dampingRatio, spring.response, type == FluidSpringType::Presentation, animations
    );
}

ContextMenuView::ContextMenuItemLayout ContextMenuView::presentedMenuLayout() const {
    const auto size = bounds().size;
    const auto item = rectCenter(source_.itemRect);
    const ipr::Point attachment{
        std::clamp(item.x, menuFrame_.origin.x, menuFrame_.origin.x + menuFrame_.size.width),
        std::clamp(item.y, menuFrame_.origin.y, menuFrame_.origin.y + menuFrame_.size.height)
    };
    ContextMenuItemLayout layout;
    if (usesBasicMorph()) {
        layout.bounds = {0, 0, menuFrame_.size.width, menuFrame_.size.height};
        layout.anchorPoint = {anchor_, verticalAnchor_};
        layout.center = {
            menuFrame_.origin.x + anchor_ * menuFrame_.size.width,
            menuFrame_.origin.y + verticalAnchor_ * menuFrame_.size.height
        };
        return layout;
    }
    layout.bounds = {0, 0, size.width, size.height};
    layout.anchorPoint = {
        size.width > 0 ? attachment.x / size.width : 0.5, size.height > 0 ? attachment.y / size.height : 0.5
    };
    layout.center = attachment;
    return layout;
}

ContextMenuView::ContextMenuItemLayout ContextMenuView::dismissedMenuLayout() const {
    auto layout = presentedMenuLayout();
    if (usesBasicMorph()) {
        layout.bounds.size.height = std::min(layout.bounds.size.height, 110.0);
        if (previewPlatter_) {
            const auto preview =
                previewPlatter_
                    ->currentSourceFrameInView(
                        std::const_pointer_cast<ContextMenuView>(
                            std::static_pointer_cast<const ContextMenuView>(shared_from_this())
                        )
                    )
                    .value_or(source_.groupRect);
            layout.center.x =
                std::clamp(layout.center.x, preview.origin.x, preview.origin.x + preview.size.width);
            layout.center.y =
                std::clamp(layout.center.y, preview.origin.y, preview.origin.y + preview.size.height);
        }
    }
    layout.transform = scaleTransform(0.2);
    layout.alpha = 0;
    return layout;
}

void ContextMenuView::hideSourcePreview() {
    if (const auto group = source_.groupContent.lock()) {
        std::static_pointer_cast<PortalView>(sourceConcealer_)
            ->setSource(group->outermostLayer(), source_.groupContentOrigin, true);
    }
}

void ContextMenuView::endSourcePreviewHidingIfNeeded() {
    // Released at the start of the dismissal (live); AnimationKit's own content hiding keeps the group
    // hidden through its portal until the dismissal morph completes.
    std::static_pointer_cast<PortalView>(sourceConcealer_)->setSource(nullptr, {}, false);
}

std::shared_ptr<glass::GlassGroupView> ContextMenuView::morphGlassView() const {
    return morphContext_->sharedAnimationContainerView()->glassView();
}

void ContextMenuView::retargetDismissingMenuToPreview() {
    if (!dismissing_ || !morphing_) {
        return;
    }
    const auto views = morphContext_->reparentingViews();
    animateUsingSpringBehavior({1.0, 0.2}, false, [&] {
        for (const auto &view : views) {
            view->setAlpha(0);
        }
    });
}

void ContextMenuView::present(bool animated) {
    buildHierarchy();
    setFrame(superview() ? superview()->bounds() : bounds());
    computeMenuFrame();
    elapsed_ = 0;
    timestamp_ = -1;
    presented_ = !animated;
    // Hide the whole source glass group while its menu is shown.
    if (source_.setGlassHidden && !hidesSourceGlass_) {
        hidesSourceGlass_ = true;
        source_.setGlassHidden(true);
    }
    // The group's whole composition is replayed and hidden through its outermost layer, which must
    // stay the same layer while the menu holds it, even when the flex glow comes or goes.
    if (const auto group = source_.groupContent.lock(); group && !groupMultiLayerAssertion_) {
        groupMultiLayerAssertion_ = group->takeMultiLayerAssertion();
    }
    hideSourcePreview();
    // prepareTransitionToView: (inside +performWithoutAnimation:) applies presentedLayout.menu to the
    // menu view.
    View::performWithoutAnimation([&] { contextMenuItemLayoutApply(presentedMenuLayout(), *menuView_); });
    glassMaterial_.reset(0);
    if (usesBasicMorph()) {
        previewTransition_.reset(animated ? 0 : 1);
        previewTransition_.target = 1;
        if (previewPlatter_) {
            const auto &handoff = source_.handedOffPlatterState;
            previewScaleChannel_.reset(animated && hasPreviewContent_ ? handoff.scale : previewScale_);
            previewScaleChannel_.velocity = animated && hasPreviewContent_ ? handoff.scaleVelocity : 0;
            previewScaleChannel_.target = previewScale_;
            previewShadowChannel_.reset(
                animated && hasPreviewContent_
                    ? handoff.shadowOpacity
                    : (hasPreviewContent_ ? MorphingPlatterView::shadowMaxOpacity : 0.0)
            );
            previewShadowChannel_.velocity = animated && hasPreviewContent_ ? handoff.shadowVelocity : 0;
            previewShadowChannel_.target = hasPreviewContent_ ? MorphingPlatterView::shadowMaxOpacity : 0.0;
            previewRadiusChannel_.reset(
                animated && hasPreviewContent_ ? handoff.radiusProgress : (hasPreviewContent_ ? 1.0 : 0.0)
            );
            previewRadiusChannel_.velocity = animated && hasPreviewContent_ ? handoff.radiusVelocity : 0;
            previewRadiusChannel_.target = hasPreviewContent_ ? 1.0 : 0.0;
        }
        if (flocker_) {
            flocker_->flock(animated);
        }
        updatePreviewTransition();
    } else if (animated) {
        startMorph(true);
    }
    becomeFirstResponder();
    setNeedsLayout();
    setNeedsAnimationUpdate();
    // Once the transition has prepared its views (UiUi: laid out the menu), the presentation's
    // customViewForTouchContinuation, when it is in a window, takes the touches still down.
    if (const auto window = this->window()) {
        layoutIfNeeded();
        window->performTouchContinuation(shared_from_this());
        if (const auto dispatcher = EventDispatcher::eventDispatcherForView(*this)) {
            dispatcher->runTouchContinuationActions();
        }
        if (panController_) {
            panController_->setWaitingForInitialTouchEnd(handoff_->hasActiveEvents());
        }
    }
}

void ContextMenuView::dismiss(DismissalReason, bool animated, std::function<void()> alongside) {
    if (dismissing_) {
        if (!animated && usesBasicMorph()) {
            finishDismissal();
        }
        if (alongside) {
            alongside();
            retargetDismissalToSourceLayout();
        }
        return;
    }
    dismissing_ = true;
    dismissalStarted_ = true;
    if (willDismiss_) {
        const auto handler = willDismiss_;
        handler();
    }
    autoNavigateAt_ = -1;
    unhighlightAt_ = -1;
    highlight(nullptr, false);
    // DismissalTransitionWillBegin unhighlights every list at once: a chosen row's highlight disappears
    // without a fade.
    for (auto &level : lists_) {
        level.list->clearHighlightImmediately();
    }
    resignFirstResponder();
    setUserInteractionEnabled(false);
    // The dismissal morph takes the content through a portal of its layer; the flex, its
    // transform and its glow end with the menu.
    for (auto &level : lists_) {
        if (level.flex) {
            level.host->removeInteraction(level.flex);
            level.flex.reset();
        }
    }
    endSourcePreviewHidingIfNeeded();
    if (panController_) {
        panController_->prepareForDismissal();
    }
    if (usesBasicMorph()) {
        previewTransition_.target = 0;
        if (pendingDismissVelocity_ > 0) {
            const double normalizedVelocity = std::clamp(pendingDismissVelocity_ / 300.0, 0.5, 10.0);
            previewTransition_.velocity = std::min(previewTransition_.velocity, -normalizedVelocity);
            pendingDismissVelocity_ = 0;
        }
        if (previewPlatter_) {
            previewScaleChannel_.target = 1.0;
            previewShadowChannel_.target = 0.0;
            previewRadiusChannel_.target = 0.0;
        }
        if (flocker_) {
            flocker_->unflock(animated);
        }
    } else if (animated) {
        // Dismissal ends at the center of the whole group; a running presentation reverses in place.
        for (size_t index = 1; index < lists_.size(); ++index) {
            lists_[index].opacity.target = 0;
        }
        targetedPreviewForDismissalAnimation();
        startMorph(false);
        animateUsingFluidSpringWithType(FluidSpringType::Dismissal, [&] {
            contextMenuItemLayoutApply(dismissedMenuLayout(), *menuView_);
        });
        // Animate the morph glass back to the source group's material in the same spring block.
        const auto spring = fluidSpring(static_cast<int>(FluidSpringType::Dismissal));
        glassMaterial_.setTarget(1, spring.dampingRatio, spring.response);
    }
    if (alongside) {
        alongside();
        if (animated) {
            retargetDismissalToSourceLayout();
        }
    }
    if (!animated) {
        finishDismissal();
        return;
    }
    setNeedsLayout();
    setNeedsAnimationUpdate();
}

bool ContextMenuView::targetedPreviewForDismissalAnimation() {
    // Without a source in a window UIKit dismisses to a 10 × 10 view at the menu's centre; UiUi's
    // sources always answer while the menu is shown, and an absent one keeps the presented rects.
    const auto layout = source_.resolveLayout ? source_.resolveLayout() : std::nullopt;
    if (!layout) {
        return false;
    }
    const bool changed = layout->groupRect != source_.groupRect || layout->itemRect != source_.itemRect;
    source_.groupRect = layout->groupRect;
    source_.itemRect = layout->itemRect;
    return changed;
}

void ContextMenuView::retargetDismissalToSourceLayout() {
    if (!dismissing_ || dismissed_ || !morphing_) {
        return;
    }
    if (targetedPreviewForDismissalAnimation()) {
        startMorph(false);
        setNeedsLayout();
    }
}

void ContextMenuView::collapseSubmenusImmediately() {
    autoNavigateAt_ = -1;
    unhighlightAt_ = -1;
    unselectableElement_.reset();
    while (lists_.size() > 1) {
        lists_.back().glass->removeFromSuperview();
        lists_.back().host->removeFromSuperview();
        lists_.pop_back();
    }
    if (!lists_.empty()) {
        auto &root = lists_.front();
        root.scale.reset(1);
        root.opacity.reset(1);
        root.list->setConcealedElement(nullptr);
        root.list->setEmphasized(true);
        root.list->setUserInteractionEnabled(true);
        root.list->setContentAlpha(1);
    }
}

void ContextMenuView::replaceMenu(std::shared_ptr<Menu> menu) {
    // Replaces the root menu in place and clears any open submenus.
    if (!menu || dismissing_ || dismissed_) {
        return;
    }
    menu_ = std::move(menu);
    if (lists_.empty()) {
        return;
    }
    collapseSubmenusImmediately();
    lists_.front().list->setMenu(menu_);
    setNeedsLayout();
    setNeedsAnimationUpdate();
}

bool ContextMenuView::resumePresentation(std::shared_ptr<Menu> menu) {
    if (!dismissing_ || dismissed_ || (!morphing_ && !usesBasicMorph())) {
        return false;
    }
    if (menu) {
        menu_ = std::move(menu);
    }
    dismissing_ = false;
    setUserInteractionEnabled(true);
    collapseSubmenusImmediately();
    lists_.front().list->setMenu(menu_);
    for (auto &level : lists_) {
        if (!level.flex) {
            installFlex(level);
        }
    }
    if (usesBasicMorph()) {
        computeMenuFrame();
        previewTransition_.target = 1;
        if (previewPlatter_) {
            previewScaleChannel_.target = previewScale_;
            previewShadowChannel_.target = hasPreviewContent_ ? MorphingPlatterView::shadowMaxOpacity : 0.0;
            previewRadiusChannel_.target = hasPreviewContent_ ? 1.0 : 0.0;
        }
        if (flocker_) {
            flocker_->flock(true);
        }
        if (panController_) {
            panController_->setEnabled(true);
        }
        updatePreviewTransition();
    } else {
        targetedPreviewForDismissalAnimation();
        source_.presentedGroupRect = source_.groupRect;
        computeMenuFrame();
        // A presentation that adopts the dismissing morph (initWithUIController:previousAnimation:) prepares
        // in +performWithoutAnimation:, which applies presentedLayout.menu to the menu view at once, and
        // continues active touches into the container.
        hideSourcePreview();
        View::performWithoutAnimation([&] { contextMenuItemLayoutApply(presentedMenuLayout(), *menuView_); });
        const auto spring = fluidSpring(static_cast<int>(FluidSpringType::Presentation));
        glassMaterial_.setTarget(0, spring.dampingRatio, spring.response);
        startMorph(true);
    }
    becomeFirstResponder();
    setNeedsLayout();
    setNeedsAnimationUpdate();
    if (const auto window = this->window()) {
        layoutIfNeeded();
        window->performTouchContinuation(shared_from_this());
        if (const auto dispatcher = EventDispatcher::eventDispatcherForView(*this)) {
            dispatcher->runTouchContinuationActions();
        }
        if (panController_) {
            panController_->setWaitingForInitialTouchEnd(handoff_->hasActiveEvents());
        }
    }
    return true;
}

void ContextMenuView::finishDismissal() {
    if (dismissed_) {
        return;
    }
    dismissed_ = true;
    if (panController_) {
        panController_->detach();
        panController_.reset();
    }
    if (flocker_) {
        flocker_->tearDown();
        flocker_.reset();
    }
    if (previewPlatter_) {
        previewPlatter_->tearDown();
        previewPlatter_.reset();
    }
    morph_.finish();
    morphing_ = false;
    // Teardown was hit at the end of the dismissal (live); which AnimationKit call reaches it is.
    morphContext_->teardown();
    endSourcePreviewHidingIfNeeded();
    groupMultiLayerAssertion_.reset();
    if (source_.setGlassHidden && hidesSourceGlass_) {
        hidesSourceGlass_ = false;
        source_.setGlassHidden(false);
    }
    const auto lifetime = shared_from_this();
    removeFromSuperview();
    if (auto handler = std::move(didDismiss_)) {
        handler();
    }
}

void ContextMenuView::layoutSubviews() {
    if (lists_.empty()) {
        return;
    }
    if (auto parent = superview()) {
        if (bounds().size != parent->bounds().size) {
            setFrame(parent->bounds());
        }
    }
    const auto previous = menuFrame_;
    computeMenuFrame();
    if (previous.size != menuFrame_.size && lists_.size() > 1) {
        for (size_t index = 1; index < lists_.size(); ++index) {
            lists_[index].frame[0].reset(menuFrame_.origin.x);
            lists_[index].frame[2].reset(menuFrame_.size.width);
        }
    }
    if (morphing_ && previous != menuFrame_) {
        // The menu's size changed during the morph (a deferred element); the morph retargets.
        startMorph(!dismissing_);
    }
    morph_.setContainerSize(bounds().size);
    if (const auto &container = morphContext_->sharedAnimationContainerView(); container->superview()) {
        container->setFrame(container->superview()->bounds());
    }
    if (usesBasicMorph()) {
        if (previewPlatter_) {
            previewScaleChannel_.target = dismissing_ ? 1.0 : previewScale_;
        }
        updatePreviewTransition();
    } else if (!dismissing_) {
        contextMenuItemLayoutApply(presentedMenuLayout(), *menuView_);
    }
    updateGlass();
    updateSubmenus();
}

void ContextMenuView::updatePreviewTransition() {
    const auto t = previewTransition_.value;
    const auto panState = panController_ ? panController_->visualState() : PanVisualState{};
    const auto start = dismissedMenuLayout();
    auto layout = presentedMenuLayout();
    const double collapse = panState.menuCollapseProgress;
    const double menuVisibility = std::clamp(t, 0.0, 1.0) * (1.0 - collapse);
    layout.bounds.size.height =
        std::max(1.0, std::lerp(start.bounds.size.height, layout.bounds.size.height, t));
    layout.center = {
        std::lerp(start.center.x, layout.center.x, t) + panState.platterOffset.x,
        std::lerp(start.center.y, layout.center.y, t) + panState.platterOffset.y
    };
    const double baseScale = std::max(0.01, std::lerp(0.2, 1.0, t));
    const double collapsedScale = std::lerp(1.0, 0.2, collapse);
    layout.transform = scaleTransform(std::max(0.01, baseScale * collapsedScale));
    layout.alpha = std::clamp(menuVisibility, 0.0, 1.0);
    contextMenuItemLayoutApply(layout, *menuView_);
    if (dimmingView_) {
        dimmingView_->setAlpha(std::clamp(t * (1.0 - 0.35 * collapse), 0.0, 1.0));
    }
    if (previewPlatter_) {
        const auto self = std::static_pointer_cast<ContextMenuView>(shared_from_this());
        const auto liveSourceRect =
            previewPlatter_->currentSourceFrameInView(self).value_or(source_.groupRect);
        const auto origin = rectCenter(liveSourceRect);
        const ipr::Point platterCenter{
            std::lerp(origin.x, previewCenter_.x, t) + panState.platterOffset.x,
            std::lerp(origin.y, previewCenter_.y, t) + panState.platterOffset.y
        };
        const double platterScale =
            std::max(0.01, previewScaleChannel_.value * panState.platterScaleMultiplier);
        if (previewPlatter_->hasExpandedPreview()) {
            const auto collapsedSize = previewPlatter_->collapsedSize();
            const auto expandedSize = layoutResult_.previewBoundsSize;
            const ipr::Size morphedSize{
                std::max(1.0, std::lerp(collapsedSize.width, expandedSize.width, t)),
                std::max(1.0, std::lerp(collapsedSize.height, expandedSize.height, t))
            };
            previewPlatter_->setBounds({0, 0, morphedSize.width, morphedSize.height});
            previewPlatter_->setCenter(platterCenter);
            previewPlatter_->setTransform(scaleTransform(platterScale));
            previewPlatter_->setPresentationAppearance(
                previewShadowChannel_.value, previewRadiusChannel_.value, t
            );
        } else {
            previewPlatter_->setBounds(
                {0, 0, layoutResult_.previewBoundsSize.width, layoutResult_.previewBoundsSize.height}
            );
            previewPlatter_->setCenter(platterCenter);
            previewPlatter_->setTransform(scaleTransform(platterScale));
            previewPlatter_->setPresentationAppearance(
                previewShadowChannel_.value, previewRadiusChannel_.value, 0.0
            );
        }
        if (flocker_) {
            const auto platterBounds = previewPlatter_->bounds().size;
            flocker_->updateFlockLocation(
                platterCenter,
                {platterBounds.width * platterScale, platterBounds.height * platterScale},
                platterScale
            );
        }
    }
}

void ContextMenuView::updateGlass() {
    if (lists_.empty() || menuFrame_.size.width <= 0) {
        return;
    }
    const auto &root = lists_.front();
    // The resting content, scaled about its attachment corner while a submenu covers it.
    const double levelScale = root.scale.value;
    const bool basicMorph = usesBasicMorph();
    const double displayedHeight =
        basicMorph ? std::max(1.0, menuView_->bounds().size.height) : menuFrame_.size.height;
    const double displayedRadius =
        std::min(metrics::cornerRadius, std::min(menuFrame_.size.width, displayedHeight) / 2);
    const ipr::Point corner{menuFrame_.origin.x + menuFrame_.size.width * anchor_, menuFrame_.origin.y};
    const auto origin = basicMorph ? menuFrame_.origin : ipr::Point{};
    contentHost_->setBounds({0, 0, menuFrame_.size.width, displayedHeight});
    contentHost_->setCenter(
        {corner.x - origin.x + (menuFrame_.origin.x + menuFrame_.size.width / 2 - corner.x) * levelScale,
         corner.y - origin.y + (menuFrame_.origin.y + displayedHeight / 2 - corner.y) * levelScale}
    );
    contentHost_->setTransform(scaleTransform(levelScale));
    contentClip_->setFrame({0, 0, menuFrame_.size.width, displayedHeight});
    std::static_pointer_cast<ClipView>(contentClip_)->setCornerRadius(displayedRadius);
    // The flex glow clips to its host's corners, as UIKit's clips to the glass shape.
    contentHost_->layer()->setCornerRadius(displayedRadius);
    const double listOffsetY =
        basicMorph ? -verticalAnchor_ * (menuFrame_.size.height - displayedHeight) : 0.0;
    root.list->setFrame({0, listOffsetY, menuFrame_.size.width, menuFrame_.size.height});
    glass_->setFrame(menuView_->bounds());
    glass_->setHidden(morphing_);
    updateMorphGlass();
    // The glass matches the content under its level scale and flex.
    glass_->setGaussianRadius(0);
    glass_->setShapes({{presentedFrame(*contentHost_), displayedRadius * presentedScale(*contentHost_)}});
    glass_->setResolvedGlass(menuGlass_);
}

void ContextMenuView::updateMorphGlass() {
    if (!morphing_) {
        return;
    }
    // The morph's SDF elements join the container's glass group (smoothness 0, 20 pt gaussian until union).
    const auto glass = morphGlassView();
    const auto shapes = morph_.shapes();
    glass->setGaussianRadius(morph_.unionGaussianRadius());
    glass->setShapes({{shapes[0].rect, shapes[0].cornerRadius}, {shapes[1].rect, shapes[1].cornerRadius}});
    glass->setResolvedGlass(clampedOpacities(
        glass::ResolvedGlass::interpolated(menuGlass_, sourceGlass_, glassMaterial_.presented())
    ));
}

bool ContextMenuView::advanceAnimations(double timestamp) {
    const double delta = timestamp_ < 0 ? 0 : std::clamp(timestamp - timestamp_, 0.0, 0.1);
    timestamp_ = timestamp;
    elapsed_ += delta;
    bool pending = false;
    if (usesBasicMorph()) {
        const auto parameters = fluidSpring(dismissing_ ? 1 : 0);
        const auto spring = Spring::fromResponse(parameters.response, parameters.dampingRatio);
        pending |= previewTransition_.advance(spring, delta);
        if (previewPlatter_) {
            pending |= previewScaleChannel_.advance(spring, delta);
            pending |= previewShadowChannel_.advance(spring, delta);
            pending |= previewRadiusChannel_.advance(spring, delta);
        }
        if (panController_) {
            pending |= panController_->advance(delta);
        }
        if (flocker_) {
            pending |= flocker_->advance(delta);
        }
        updatePreviewTransition();
        presented_ = !dismissing_ && !pending;
    }
    if (morphing_) {
        pending |= morph_.advance(delta);
        pending |= glassMaterial_.advance(delta, 0.001 * 0.001);
    }
    for (size_t index = 0; index < lists_.size(); ++index) {
        auto &level = lists_[index];
        const bool covered = index + 1 < lists_.size() && !lists_[index + 1].closing;
        level.scale.target = covered ? parentScale : 1;
        pending |= level.scale.advance(covered ? submenuSpring : submenuReturnSpring, delta);
        if (index > 0) {
            for (auto &value : level.frame) {
                pending |= value.advance(level.closing ? submenuReturnSpring : submenuSpring, delta);
            }
            // The submenu's glass group fades alongside its geometry.
            pending |= level.opacity.advance(level.closing ? submenuReturnSpring : submenuSpring, delta);
            level.title.target = level.closing ? 0 : 1;
            pending |=
                level.title.advance(level.closing ? submenuTitleReturnSpring : submenuTitleSpring, delta);
        }
    }
    // Remove submenus whose collapse finished.
    while (lists_.size() > 1 && lists_.back().closing && lists_.back().frame[3].isSettled(0.5) &&
           lists_.back().opacity.isSettled(0.01)) {
        lists_.back().glass->removeFromSuperview();
        lists_.back().host->removeFromSuperview();
        lists_.pop_back();
        lists_.back().list->setConcealedElement(nullptr);
        lists_.back().list->setEmphasized(true);
        lists_.back().list->setUserInteractionEnabled(true);
    }
    if (unhighlightAt_ >= 0) {
        pending = true;
        if (elapsed_ >= unhighlightAt_) {
            unhighlightAt_ = -1;
            highlight(nullptr, false);
        }
    }
    if (autoNavigateAt_ >= 0) {
        pending = true;
        if (elapsed_ >= autoNavigateAt_) {
            autoNavigateAt_ = -1;
            // The timer block selects the element (_handleSelectionForElement:), then marks the element's
            // row in the list now shown unselectable (setUnselectableIndexPath:): the submenu's title row
            // after opening it, the parent's submenu row after returning.
            const auto menu = autoNavigateMenu_.lock();
            if (menu && currentListView() && currentListView()->highlightedElement() == menu) {
                selectElement(menu);
                unselectableElement_ = menu;
            }
        }
    }
    if (morphing_ && !dismissing_ && !morph_.advance(0)) {
        // Remove the morph views once presentation settles, then flash the scroll indicator if scrollable.
        morph_.finish();
        morphContext_->removeFromHierarchyAtRest();
        morphing_ = false;
        presented_ = true;
        lists_.front().list->flashScrollIndicators();
    }
    updateGlass();
    updateSubmenus();
    if (dismissing_ && !pending) {
        finishDismissal();
        return false;
    }
    if (!pending) {
        timestamp_ = -1;
    }
    return pending;
}

void ContextMenuView::updateSubmenus() {
    for (size_t index = 1; index < lists_.size(); ++index) {
        auto &level = lists_[index];
        const ipr::Rect frame{
            level.frame[0].value,
            level.frame[1].value,
            std::max(0.0, level.frame[2].value),
            std::max(0.0, level.frame[3].value)
        };
        const double opacity = std::clamp(level.opacity.value, 0.0, 1.0);
        const double radius =
            std::min(metrics::cornerRadius, std::min(frame.size.width, frame.size.height) / 2);
        level.host->setBounds({0, 0, frame.size.width, frame.size.height});
        const auto origin = usesBasicMorph() ? menuFrame_.origin : ipr::Point{};
        level.host->setCenter(
            {frame.origin.x - origin.x + frame.size.width / 2,
             frame.origin.y - origin.y + frame.size.height / 2}
        );
        level.glass->setFrame(menuView_->bounds());
        level.glass->setShapes({{presentedFrame(*level.host), radius * presentedScale(*level.host)}});
        level.glass->setResolvedGlass(
            glass::ViewGlass::contextMenu().resolve(
                frame.size, traitCollection().userInterfaceStyle, traitCollection().displayScale
            )
        );
        level.glass->setAlpha(opacity);
        std::static_pointer_cast<ClipView>(level.clip)->setCornerRadius(radius);
        level.host->layer()->setCornerRadius(radius);
        level.clip->setFrame({0, 0, frame.size.width, frame.size.height});
        // Expand from the parent's row: keep the menu's horizontal position, start the title centered on
        // the parent row, and settle it at the top of the list.
        const double span = level.restRect.size.height - level.rowRect.size.height;
        const double expansion =
            span > 0 ? std::clamp((frame.size.height - level.rowRect.size.height) / span, 0.0, 1.0) : 1;
        const auto size = level.list->preferredSize(menuFrame_.size.width);
        level.list->setFrame(
            {level.restRect.origin.x - frame.origin.x,
             -metrics::sectionInset * (1 - expansion),
             menuFrame_.size.width,
             std::min(size.height, bounds().size.height)}
        );
        level.list->setTitleExpansion(level.title.value, level.closing);
    }
    for (auto &level : lists_) {
        const double covered = std::clamp((1 - level.scale.value) / (1 - parentScale), 0.0, 1.0);
        level.list->setContentAlpha(1 - 0.5 * covered);
    }
}

void ContextMenuView::pushSubmenu(const std::shared_ptr<Menu> &menu) {
    autoNavigateAt_ = -1;
    auto &parent = lists_.back();
    const auto row = parent.list->rectForElement(*menu);
    if (!row) {
        return;
    }
    Level level;
    level.list = std::make_shared<ListView>(menu, true, source_.rightToLeft);
    // The title expands from the parent's row, with that row's margins and image column.
    if (const auto leading = parent.list->rowLeading(*menu)) {
        level.list->setExpansionSource(*leading);
    }
    level.glass = std::make_shared<glass::GlassGroupView>();
    level.host = std::make_shared<View>();
    level.host->layer()->setName("ContextMenuSubmenuContent");
    level.host->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    level.clip = std::make_shared<ClipView>();
    level.clip->setClipsToBounds(true);
    level.host->addSubview(level.clip);
    level.clip->addSubview(level.list);
    level.list->setDeferredElementHandler(relayout());
    menuView_->addSubview(level.glass);
    menuView_->addSubview(level.host);
    installFlex(level);
    // Row rectangles are in the parent list; convert through its host and scale.
    const auto origin = parent.list->convertPointToView({row->origin.x, row->origin.y}, shared_from_this());
    const double parentLevelScale = parent.scale.value;
    ipr::Rect start{
        (origin ? origin->x : menuFrame_.origin.x) + metrics::highlightInset,
        origin ? origin->y : menuFrame_.origin.y,
        (row->size.width - 2 * metrics::highlightInset) * parentLevelScale,
        row->size.height * parentLevelScale
    };
    // The submenu keeps the menu's width and puts its title row where the
    // shrunken parent row ends up; its top section inset sits above the row.
    const double anchorY = menuFrame_.origin.y;
    const double rowTop = anchorY + (start.origin.y - anchorY) * parentScale / parentLevelScale;
    const auto size = level.list->preferredSize(menuFrame_.size.width);
    const double top = std::max(minimumContainerInset, rowTop - metrics::sectionInset);
    const double height = std::min(size.height, bounds().size.height - top - minimumContainerInset);
    const std::array<double, 4> starts{start.origin.x, start.origin.y, start.size.width, start.size.height};
    const std::array<double, 4> targets{menuFrame_.origin.x, top, menuFrame_.size.width, height};
    for (size_t index = 0; index < 4; ++index) {
        level.frame[index].reset(starts[index]);
        level.frame[index].target = targets[index];
    }
    level.rowRect = start;
    level.restRect = {targets[0], targets[1], targets[2], targets[3]};
    level.opacity.reset(0);
    level.opacity.target = 1;
    level.scale.reset(1);
    parent.list->setHighlightedElement(nullptr);
    parent.list->setConcealedElement(menu);
    parent.list->setEmphasized(false);
    parent.list->setUserInteractionEnabled(false);
    lists_.push_back(std::move(level));
    updateSubmenus();
    setNeedsAnimationUpdate();
    continueTouchesIntoMenuViewIfSelecting();
}

void ContextMenuView::continueTouchesIntoMenuViewIfSelecting() {
    if (!selection_->isActive()) {
        return;
    }
    if (const auto window = this->window()) {
        window->performTouchContinuation(menuView_);
    }
}

void ContextMenuView::popSubmenu() {
    if (lists_.size() < 2 || lists_.back().closing) {
        return;
    }
    autoNavigateAt_ = -1;
    auto &level = lists_.back();
    auto &parent = lists_[lists_.size() - 2];
    level.closing = true;
    level.list->setUserInteractionEnabled(false);
    level.list->setHighlightedElement(nullptr);
    if (const auto row = parent.list->rectForElement(*level.list->menu())) {
        const auto origin =
            parent.list->convertPointToView({row->origin.x, row->origin.y}, shared_from_this());
        if (origin) {
            level.frame[0].target = origin->x + metrics::highlightInset;
            level.frame[1].target =
                menuFrame_.origin.y + (origin->y - menuFrame_.origin.y) / parent.scale.value;
            level.frame[2].target = row->size.width - 2 * metrics::highlightInset;
            level.frame[3].target = row->size.height;
            level.rowRect = {
                level.frame[0].target, level.frame[1].target, level.frame[2].target, level.frame[3].target
            };
        }
    }
    level.opacity.target = 0;
    parent.list->setEmphasized(true);
    setNeedsAnimationUpdate();
    continueTouchesIntoMenuViewIfSelecting();
}

void ContextMenuView::selectElement(const std::shared_ptr<MenuElement> &element) {
    if (!element || dismissing_ || !element->canBeHighlighted()) {
        return;
    }
    autoNavigateAt_ = -1;
    if (lists_.size() > 1 && element == lists_.back().list->menu()) {
        popSubmenu();
        return;
    }
    if (auto menu = std::dynamic_pointer_cast<Menu>(element)) {
        pushSubmenu(menu);
        return;
    }
    auto action = std::dynamic_pointer_cast<Action>(element);
    if (!action) {
        return;
    }
    const auto sender = std::dynamic_pointer_cast<Responder>(source_.sender.lock());
    if (action->keepsMenuPresented()) {
        action->performWithSender(sender);
        for (const auto &level : lists_) {
            level.list->reloadData();
        }
        highlight(action, false);
        unhighlightAt_ = elapsed_ + unhighlightDelay;
        setNeedsLayout();
        setNeedsAnimationUpdate();
        return;
    }
    const auto weak = std::weak_ptr(action);
    dismiss(DismissalReason::Selection, true, [weak, sender] {
        if (auto current = weak.lock()) {
            current->performWithSender(sender);
        }
    });
}

std::shared_ptr<MenuElement> ContextMenuView::elementAt(ipr::Point point) const {
    if (lists_.empty()) {
        return nullptr;
    }
    const auto &level = lists_.back();
    if (level.closing) {
        return nullptr;
    }
    const auto self = std::const_pointer_cast<ContextMenuView>(
        std::static_pointer_cast<const ContextMenuView>(shared_from_this())
    );
    const auto local = self->convertPointToView(point, level.list);
    return local ? level.list->elementAtPoint(*local) : nullptr;
}

bool ContextMenuView::isInsideMenu(ipr::Point point) const {
    const auto self = std::const_pointer_cast<ContextMenuView>(
        std::static_pointer_cast<const ContextMenuView>(shared_from_this())
    );
    for (const auto &level : lists_) {
        const auto local = self->convertPointToView(point, level.list);
        if (local && contains(level.list->bounds(), *local)) {
            return true;
        }
    }
    return false;
}

void ContextMenuView::highlight(const std::shared_ptr<MenuElement> &element, bool fromTouch) {
    if (lists_.empty()) {
        return;
    }
    auto &level = lists_.back();
    // Nothing changes unless the selection gained or lost its touches since the last call
    // (hasTrackingTouch), or the row is neither the highlighted one nor the unselectable one; otherwise
    // the tracking state is recorded, the auto-navigation timer and the unselectable row are cleared, and
    // the row is highlighted.
    const bool tracking = selection_->numberOfTouches() != 0;
    const auto unselectable = unselectableElement_.lock();
    if (tracking == hasTrackingTouch_ &&
        (level.list->highlightedElement() == element || (element && element == unselectable))) {
        return;
    }
    hasTrackingTouch_ = tracking;
    unselectableElement_.reset();
    level.list->setHighlightedElement(element);
    autoNavigateAt_ = -1;
    const auto menu = std::dynamic_pointer_cast<Menu>(element);
    if (fromTouch && menu) {
        autoNavigateMenu_ = menu;
        autoNavigateAt_ = elapsed_ + autoNavigationDelay;
        setNeedsAnimationUpdate();
    }
}

void ContextMenuView::handleSelectionGesture() {
    const auto state = selection_->state();
    const auto location = selection_->locationInView(shared_from_this());
    if (state == GestureState::Began) {
        unhighlightAt_ = -1;
        // Scrolling lists give the touch to the scroll view after 10 points.
        const auto list = currentListView();
        const double movement = list && list->scrollsContent() ? scrollingSelectionAllowableMovement : 0;
        selection_->setAllowableMovement({0, movement});
    }
    if (state == GestureState::Began || state == GestureState::Changed) {
        highlight(location ? elementAt(*location) : nullptr, true);
        return;
    }
    const auto list = currentListView();
    const auto highlighted = list ? list->highlightedElement() : nullptr;
    if (state == GestureState::Ended && highlighted) {
        selectElement(highlighted);
        if (!dismissing_ && unhighlightAt_ < 0) {
            highlight(nullptr, false);
        }
        return;
    }
    // Ending or cancelling over a list other than the current one (the topmost list containing the
    // location, reverseEnumerateNodes:) returns to the parent menu (_performActionForElement: with the
    // previous node's menu); the unselectable row is cleared.
    if (location && lists_.size() > 1) {
        std::shared_ptr<ListView> containing;
        for (auto level = lists_.rbegin(); level != lists_.rend() && !containing; ++level) {
            const auto local = convertPointToView(*location, level->list);
            if (!level->closing && local && contains(level->list->bounds(), *local)) {
                containing = level->list;
            }
        }
        if (containing && containing != list) {
            popSubmenu();
        }
    }
    unselectableElement_.reset();
    if (currentListView() == list) {
        highlight(nullptr, false);
    }
}

void ContextMenuView::handleHoverGesture() {
    // A pointer highlights the row under it and clears it when it leaves.
    if (dismissing_ || selection_->numberOfTouches() > 0) {
        return;
    }
    const auto state = hover_->state();
    if (state == GestureState::Began || state == GestureState::Changed) {
        const auto location = hover_->locationInView(shared_from_this());
        highlight(location ? elementAt(*location) : nullptr, false);
    } else {
        highlight(nullptr, false);
    }
}

void ContextMenuView::moveHighlight(int direction) {
    const auto list = currentListView();
    if (!list) {
        return;
    }
    const auto elements = list->highlightableElements();
    if (elements.empty()) {
        return;
    }
    const auto current = list->highlightedElement();
    auto it = std::find(elements.begin(), elements.end(), current);
    size_t index = 0;
    if (it == elements.end()) {
        index = direction > 0 ? 0 : elements.size() - 1;
    } else {
        const auto position = static_cast<size_t>(it - elements.begin());
        index =
            direction > 0 ? std::min(position + 1, elements.size() - 1) : (position > 0 ? position - 1 : 0);
    }
    highlight(elements[index], false);
    list->scrollToElement(*elements[index]);
}

bool ContextMenuView::handleKeyEvent(const KeyEvent &event) {
    if (!event.pressed || dismissing_) {
        return View::handleKeyEvent(event);
    }
    const auto list = currentListView();
    const auto highlighted = list ? list->highlightedElement() : nullptr;
    switch (event.key) {
        case Key::Escape:
            dismiss(DismissalReason::Cancel, true);
            return true;
        case Key::Left:
            if (lists_.size() > 1) {
                popSubmenu();
            }
            return true;
        case Key::Right:
            if (auto menu = std::dynamic_pointer_cast<Menu>(highlighted);
                menu && !(lists_.size() > 1 && menu == list->menu())) {
                pushSubmenu(menu);
            }
            return true;
        case Key::Up:
            moveHighlight(-1);
            return true;
        case Key::Down:
            moveHighlight(1);
            return true;
        case Key::Return:
        case Key::Space:
            if (highlighted) {
                selectElement(highlighted);
            }
            return true;
        default:
            return View::handleKeyEvent(event);
    }
}

bool ContextMenuView::scrollToTopFromTouchAtScreenLocation(ipr::Point) {
    return true;
}

void ContextMenuView::didMoveToWindow() {
    View::didMoveToWindow();
    if (const auto window = this->window()) {
        window->registerScrollToTopView(shared_from_this());
    }
}

void ContextMenuView::dismissFromBackground() {
    dismiss(DismissalReason::OutsideTap, true);
}

void ContextMenuView::handlePreviewTap() {
    if (dismissing_ || dismissed_) {
        return;
    }
    const auto action = source_.onPreviewAction;
    dismiss(DismissalReason::Selection, true, action);
}

void ContextMenuView::dismissFromPan(double verticalVelocity) {
    if (dismissing_ || dismissed_) {
        return;
    }
    pendingDismissVelocity_ = verticalVelocity;
    dismiss(DismissalReason::Cancel, true);
}

std::shared_ptr<View> ContextMenuView::hitTest(ipr::Point point) {
    lastHitTestPassedThrough_ = false;
    if (dismissing_ || isHidden()) {
        return nullptr;
    }
    // Check menu first (topmost visual layer).
    if (isInsideMenu(point)) {
        // Rows are passive; a scrolling list keeps its own pan. Everything else is the menu view.
        auto result = View::hitTest(point);
        for (auto view = result; view; view = view->superview()) {
            if (auto scroll = std::dynamic_pointer_cast<ScrollView>(view)) {
                return scroll;
            }
        }
        return menuView_;
    }
    // Next check the preview platter so tapping commits preview action and dragging pans the platter.
    if (previewPlatter_ && hasPreviewContent_ && !previewPlatter_->isHidden()) {
        const auto local = convertPointToView(point, previewPlatter_);
        if (local && contains(previewPlatter_->bounds(), *local)) {
            return previewPlatter_;
        }
    }
    // Outside both menu and preview: dimming view consumes taps for rich presentations; compact and bar
    // menus pass contacts through to the content behind.
    if (dimmingView_) {
        return dimmingView_;
    }
    lastHitTestPassedThrough_ = true;
    return nullptr;
}

void ContextMenuView::handleActionHandoffGesture() {
    const auto state = handoff_->state();
    if (state == GestureState::Ended || state == GestureState::Cancelled || state == GestureState::Failed) {
        if (panController_) {
            panController_->setWaitingForInitialTouchEnd(false);
        }
        return;
    }
    if (state != GestureState::Began && state != GestureState::Changed) {
        return;
    }
    const auto location = handoff_->locationInView(shared_from_this());
    if (location && isInsideMenu(*location) && kickstartActionScrubbingWithGesture(*handoff_)) {
        handoff_->setEnabled(false);
        handoff_->setEnabled(true);
    }
}

bool ContextMenuView::kickstartActionScrubbingWithGesture(ActionScrubbingHandoffGestureRecognizer &handoff) {
    if (handoff.hasActiveEvents() && selection_->state() == GestureState::Possible) {
        const auto handoffView = handoff.view();
        const auto selectionView = selection_->view();
        const auto handoffDispatcher =
            handoffView ? EventDispatcher::eventDispatcherForView(*handoffView) : nullptr;
        const auto selectionDispatcher =
            selectionView ? EventDispatcher::eventDispatcherForView(*selectionView) : nullptr;
        // UIKit logs a fault ("Menu is attempting to transfer touches across scenes") and transfers
        // nothing when the touches events differ.
        if (handoffDispatcher && handoffDispatcher == selectionDispatcher) {
            selection_->transferTouchesFromGestureRecognizer(
                std::static_pointer_cast<GestureRecognizer>(handoff.shared_from_this())
            );
            handoffDispatcher->runTouchContinuationActions();
        }
    }
    return selection_->state() != GestureState::Possible;
}
} // namespace uiui::detail::contextMenu
