//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/View/View.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Views/View/LayoutStatistics.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "UiUi/Controllers/ViewController.h"
#include "UiUi/Interactions/Interaction.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Application/Application.h"
#include "Source/Traits/Internal/FallbackEnvironment.h"
#include <tuple>
#include <array>
#include "UiUi/Text/StringLayout/StringLayout.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <typeinfo>

namespace uiui {

LayoutStatistics &layoutStatistics() {
    thread_local LayoutStatistics statistics;
    return statistics;
}

namespace {

bool &layoutVerificationState() {
    thread_local bool enabled = [] {
        const char *value = std::getenv("UIUI_LAYOUT_VERIFY");
        return value && std::strcmp(value, "1") == 0;
    }();
    return enabled;
}

// Bumped by every change of an input of any view's safe area or margins; the cached query results
// are valid while it is unchanged.
uint64_t &layoutEnvironmentGeneration() {
    thread_local uint64_t generation = 1;
    return generation;
}

void invalidateLayoutEnvironmentCaches() {
    ++layoutEnvironmentGeneration();
}

} // namespace

bool layoutVerificationEnabled() {
    return layoutVerificationState();
}

void setLayoutVerificationEnabled(bool enabled) {
    layoutVerificationState() = enabled;
}

View::View() : layer_(std::make_shared<ipr::Layer>()), observedBounds_(layer_->bounds()) {
    inheritedTraitCollection_ = detail::currentFallbackTraitCollection();
    traitCollection_ = inheritedTraitCollection_;
    shouldReverseLayoutDirection_ =
        Application::userInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    observedEnvironmentGeometry_ = {
        layer_->position(), layer_->anchorPoint(), layer_->bounds(), layer_->flipsHorizontalAxis()
    };
    // IPR delivers a change of an unobserved sublayer, and a redraw request, to the nearest observed
    // ancestor as a layout change, so the geometry is compared rather than inferred from the kind.
    layer_->addChangeObserver(this, [this](ipr::LayerChange change) {
        const auto lifetime = weak_from_this().lock();
        if (!lifetime) {
            return;
        }
        if (change == ipr::LayerChange::Hierarchy) {
            invalidateSubviewSnapshot();
        }
        if (updatingBacking_) {
            return;
        }
        const bool boundsChanged = observedBounds_ != layer_->bounds();
        if (boundsChanged) {
            synchronizeBacking(true);
        }
        updateEnvironmentGeometry();
    });
}

View::~View() {
    const auto animations = std::move(propertyAnimations_);

    for (const auto &animation : animations) {
        try {
            animation->stop(false);
        } catch (...) {
            // A completion must not unwind through View destruction.
        }
    }
    const auto interactions = std::move(interactions_);

    for (const auto &interaction : interactions) {
        interaction->detachAfterViewDestruction();
    }
    removeAllGestureRecognizers();
    layer_->removeChangeObserver(this);

    if (multiLayer_) {
        multiLayer_->removeChangeObserver(this);
    }
    auto children = subviews_;
    children.insert(children.end(), privateSubviews_.begin(), privateSubviews_.end());

    if (auto maskView = std::move(retainedMaskView_)) {
        maskView->traitOverrides_.vibrancy = UserInterfaceVibrancy::Unspecified;
        maskView->traitOverrides_.userInterfaceRenderingMode = UserInterfaceRenderingMode::Unspecified;
        maskView->traitCollectionNeedsUpdate_ = true;
        maskView->shouldAdaptToMaterials_ = true;
        maskView->isMaskingIntermediateLayer_ = false;
        children.insert(children.begin(), std::move(maskView));
    }

    for (const auto &child : children) {
        if (std::find(privateSubviews_.begin(), privateSubviews_.end(), child) != privateSubviews_.end()) {
            child->removePrivateSubviewClipping(layer_);
        }
        child->superview_.reset();
        ++child->attachmentRevision_;
        child->outermostLayer()->removeFromSuperlayer();
        // As removeFromSuperview: the child's safe area and margins no longer come from this view.
        child->setEnvironmentNeedsUpdate(false);
        try {
            child->notifyWindowChange();
        } catch (...) {
            // A didMoveToWindow override must not unwind through View destruction.
        }
    }
}

bool View::isInExclusiveTouchSubviewTree() const {
    for (auto view = std::const_pointer_cast<View>(shared_from_this()); view; view = view->superview()) {
        if (view->appliesExclusiveTouchToSubviewTree() && view->isExclusiveTouch()) {
            return true;
        }
    }
    return false;
}

bool View::shouldApplyExclusiveTouch() const {
    return isExclusiveTouch() || isInExclusiveTouchSubviewTree();
}

bool View::isDescendantOfView(const std::shared_ptr<View> &view) const {
    if (!view) {
        return false;
    }
    if (view.get() == this) {
        return true;
    }
    for (auto current = superview(); current; current = current->superview()) {
        if (current == view) {
            return true;
        }
    }
    return false;
}

// The wrapper's weak reference while the hasMaskView flag is set, which -_setMaskView: sets exactly when
// it stores a view.
std::shared_ptr<View> View::mask() const {
    return maskView_.lock();
}

void View::setMask(std::shared_ptr<View> mask) {
    const auto lifetime = shared_from_this();
    const auto previous = maskView_.lock();
    if (previous == mask) {
        return;
    }
    // Reject re-entrant mask updates triggered while applying the previous mask change.
    if (settingMask_) {
        throw std::logic_error(
            "Attempted to set a new mask before the view's previous mask had been applied"
        );
    }
    // UIKit raises in -addSubview: below, after the previous mask view has left; UiUi checks the views
    // addSubview rejects before changing anything.
    if (mask && (std::dynamic_pointer_cast<Window>(mask) || isDescendantOfView(mask))) {
        throw std::invalid_argument("A view cannot be masked by itself, an ancestor or a window");
    }
    settingMask_ = true;
    try {
        if (previous) {
            const auto installed = outermostLayer()->mask();
            if (installed && (installed == previous->layer_ || installed == previous->outermostLayer())) {
                previous->removeFromSuperview();
                // _setOverrideVibrancyTrait:-1 and _setOverrideUserInterfaceRenderingMode:0 remove the
                // overrides the mask set. UIKit keeps them in the view's internal trait overrides; UiUi
                // has only the view's trait overrides.
                auto overrides = previous->traitOverrides_;
                overrides.vibrancy = UserInterfaceVibrancy::Unspecified;
                overrides.userInterfaceRenderingMode = UserInterfaceRenderingMode::Unspecified;
                previous->setTraitOverrides(overrides);
                // UIKit then moves a view that still caches a window out of it
                // (-_recursivelyUpdateCachedWindowForMoveToWindow:, -_didMoveFromWindow:toWindow:); UiUi
                // derives the window from the superview chain, and removeFromSuperview has sent the move.
                previous->shouldAdaptToMaterials_ = true;
                previous->isMaskingIntermediateLayer_ = false;
            }
        }
        if (mask) {
            // _setOverrideVibrancyTrait:0 and _setOverrideUserInterfaceRenderingMode:1: the mask's colors do
            // not resolve to materials.
            auto overrides = mask->traitOverrides_;
            overrides.vibrancy = UserInterfaceVibrancy::None;
            overrides.userInterfaceRenderingMode = UserInterfaceRenderingMode::Standard;
            mask->setTraitOverrides(overrides);
            mask->shouldAdaptToMaterials_ = false;
            addSubview(mask);
            // UIKit sets [maskView layer]. UiUi sets the mask view's outermost layer, which is that layer
            // unless the mask view is already wrapped in a MultiLayer; a mask view wrapped later moves the
            // mask to its MultiLayer, as UIKit does.
            outermostLayer()->setMask(mask->outermostLayer());
            // UIKit derives -subviews from the layer's sublayers, which the mask layer has left; UiUi
            // lists its subviews and retains the mask view in their place.
            std::erase(subviews_, mask);
            retainedMaskView_ = mask;
            invalidateSubviewSnapshot();
            // A view with a MultiLayer (_viewBackingAux) is masked in the MultiLayer's space: the mask
            // view sets its frame again through -_backing_setFrame:.
            if (multiLayer_) {
                mask->isMaskingIntermediateLayer_ = true;
                mask->intermediateLayerMaskFrameOrigin_ = mask->outermostLayerFrameOrigin();
                mask->applyIntermediateLayerMaskFrameOrigin();
            }
        }
        maskView_ = mask;
    } catch (...) {
        settingMask_ = false;
        throw;
    }
    settingMask_ = false;
}

ipr::Point View::outermostLayerFrameOrigin() const {
    const auto outer = outermostLayer();
    const auto size = outer->bounds().size;
    const auto anchor = outer->anchorPoint();
    const auto position = outer->position();
    return {position.x - size.width * anchor.x, position.y - size.height * anchor.y};
}

void View::applyIntermediateLayerMaskFrameOrigin() {
    ipr::Point offset;
    if (const auto parent = superview(); parent && isMaskingIntermediateLayer_) {
        offset = parent->bounds().origin;
    }
    const auto outer = outermostLayer();
    const auto size = outer->bounds().size;
    const auto anchor = outer->anchorPoint();
    outer->setPosition(
        {intermediateLayerMaskFrameOrigin_.x - offset.x + size.width * anchor.x,
         intermediateLayerMaskFrameOrigin_.y - offset.y + size.height * anchor.y}
    );
}

void View::addSubview(std::shared_ptr<View> view) {
    attachSubview(std::move(view), false, subviews_.size());
}

void View::removeFromSuperview() {
    const auto parent = superview();

    if (!parent) {
        return;
    }
    const auto lifetime = shared_from_this();
    const auto previousWindow = eventWindow();
    if (previousWindow) {
        subtreeWillMoveToWindow(nullptr, nullptr);
    }
    if (superview() != parent) {
        return;
    }

    if (std::find(parent->privateSubviews_.begin(), parent->privateSubviews_.end(), lifetime) !=
        parent->privateSubviews_.end()) {
        removePrivateSubviewClipping(parent->layer_);
    }
    std::erase(parent->subviews_, lifetime);

    std::erase(parent->privateSubviews_, lifetime);
    // A mask view leaves the view it masks; removing its layer below clears the mask. The masked view's
    // mask keeps it.
    if (parent->retainedMaskView_ == lifetime) {
        parent->retainedMaskView_.reset();
        isMaskingIntermediateLayer_ = false;
    }
    parent->invalidateSubviewSnapshot();

    const auto previousTint = ancestorTintColor();
    superview_.reset();

    ++attachmentRevision_;
    outermostLayer()->removeFromSuperlayer();
    setEnvironmentNeedsUpdate(false);

    parent->setNeedsLayout();

    parent->unwrapMultiLayerIfPossible();

    notifyWindowChange();
    updateTintColorAfterMove(previousTint);
    if (previousWindow) {
        subtreeDidMoveFromWindow(previousWindow, nullptr);
    }
}

std::shared_ptr<View> View::eventWindow() const {
    auto top = std::const_pointer_cast<View>(shared_from_this());
    while (const auto parent = top->superview()) {
        top = parent;
    }
    if (std::dynamic_pointer_cast<Window>(top)) {
        return top;
    }
    return top->eventDispatcher_.expired() ? nullptr : top;
}

void View::privateWillMoveToWindow(const std::shared_ptr<View> &newWindow) {
    if (newWindow || !eventWindow()) {
        return;
    }
    const auto recognizers = gestureRecognizers();
    for (const auto &recognizer : recognizers) {
        recognizer->node()->abort();
    }
}

void View::willMoveToWindowWithAncestorView(
    const std::shared_ptr<View> &newWindow, const std::shared_ptr<View> &
) {
    privateWillMoveToWindow(newWindow);
}

void View::didMoveFromWindow(const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &) {
    if (!fromWindow) {
        return;
    }
    if (const auto dispatcher = fromWindow->eventDispatcher_.lock()) {
        dispatcher->clearTouchesOfView(*this);
    }
}

void View::subtreeWillMoveToWindow(
    const std::shared_ptr<View> &newWindow, const std::shared_ptr<View> &ancestorView
) {
    const auto lifetime = shared_from_this();
    if (ancestorView) {
        willMoveToWindowWithAncestorView(newWindow, ancestorView);
    } else {
        privateWillMoveToWindow(newWindow);
    }
    const auto children = orderedSubviewSnapshot();
    for (const auto &child : *children) {
        child->subtreeWillMoveToWindow(newWindow, ancestorView);
    }
}

void View::subtreeDidMoveFromWindow(
    const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow
) {
    const auto lifetime = shared_from_this();
    didMoveFromWindow(fromWindow, toWindow);
    const auto children = orderedSubviewSnapshot();
    for (const auto &child : *children) {
        child->subtreeDidMoveFromWindow(fromWindow, toWindow);
    }
}

void View::setBounds(ipr::Rect bounds) {
    const auto lifetime = shared_from_this();

    detail::ViewAnimationState::record(*this, detail::AnimatedProperty::Bounds, this->bounds(), bounds);

    layer_->setBounds(bounds);
    detail::ViewAnimationState::presentRunningAnimation(*this, detail::AnimatedProperty::Bounds);
}

void View::setFrame(ipr::Rect frame) {
    const auto lifetime = shared_from_this();

    // The model transform: an interaction's contribution does not change the frame.
    if (transform() != ipr::Transform3D{}) {
        throw std::invalid_argument("frame can only be set with an identity transform");
    }
    // A view masking its superview's MultiLayer records the frame origin and offsets the frame by the
    // superview's bounds origin, into the MultiLayer's space.
    if (const auto parent = superview(); parent && isMaskingIntermediateLayer_) {
        intermediateLayerMaskFrameOrigin_ = frame.origin;
        frame.origin.x -= parent->bounds().origin.x;
        frame.origin.y -= parent->bounds().origin.y;
    }
    const auto anchor = outermostLayer()->anchorPoint();

    // As UIView's setFrame:, the bounds keep their origin (a scroll view's content offset); only the
    // size and the center change.
    auto targetBounds = bounds();
    targetBounds.size = frame.size;
    detail::ViewAnimationState::record(*this, detail::AnimatedProperty::Bounds, bounds(), targetBounds);

    const ipr::Point position{
        frame.origin.x + frame.size.width * anchor.x, frame.origin.y + frame.size.height * anchor.y
    };
    detail::ViewAnimationState::record(*this, detail::AnimatedProperty::Center, center(), position);
    const auto outer = outermostLayer();
    auto outerBounds = outer->bounds();
    outerBounds.size = frame.size;
    outer->setBounds(outerBounds);
    outer->setPosition(position);
    detail::ViewAnimationState::presentRunningAnimation(*this, detail::AnimatedProperty::Bounds);
    detail::ViewAnimationState::presentRunningAnimation(*this, detail::AnimatedProperty::Center);
}

void View::setNeedsLayout() {
    if (!needsLayout_) {
        needsLayout_ = true;
        layer_->setNeedsRedraw();
    }
    setSuperviewsSubtreeNeedsLayout();
}

void View::setSuperviewsSubtreeNeedsLayout() {
    for (auto parent = superview(); parent; parent = parent->superview()) {
        if (parent->subtreeNeedsLayout_ || (parent->layingOut_ && !parent->visitingSubviews_)) {
            return;
        }
        parent->subtreeNeedsLayout_ = true;
    }
}

void View::invalidateLayoutEnvironment() {
    setEnvironmentNeedsUpdate();
}

void View::setEnvironmentNeedsUpdate(bool requestsRedraw) {
    invalidateLayoutEnvironmentCaches();
    if (!environmentNeedsUpdate_) {
        environmentNeedsUpdate_ = true;
        if (requestsRedraw) {
            layer_->setNeedsRedraw();
        }
    }
    setSuperviewsSubtreeNeedsLayout();
}

void View::updateEnvironmentGeometry() {
    const auto outer = outermostLayer();
    const EnvironmentGeometry geometry{
        outer->position(), outer->anchorPoint(), layer_->bounds(), layer_->flipsHorizontalAxis()
    };
    if (geometry == observedEnvironmentGeometry_) {
        return;
    }
    observedEnvironmentGeometry_ = geometry;
    // The layer change that moved the view has already asked for a redraw.
    setEnvironmentNeedsUpdate(false);
}

bool View::needsLayoutVisit(const View &superview) const {
    if (needsLayout_ || subtreeNeedsLayout_ || environmentNeedsUpdate_ || traitCollectionNeedsUpdate_) {
        return true;
    }
    if (consumedSafeAreaEnvironmentVersion_ != superview.childSafeAreaEnvironmentVersion_) {
        return true;
    }
    // A child that stopped taking the superview's margins recomputes once without them.
    return consumedMarginsEnvironmentVersion_ != superview.childMarginsEnvironmentVersion_ &&
           (consumedSuperviewMargins_ || dependsOnSuperviewMargins());
}

void View::invalidateControllerViewEnvironments() {
    const auto children = orderedSubviewSnapshot();
    for (const auto &child : *children) {
        if (child->superview().get() != this) {
            continue;
        }
        if (!child->controller_.expired()) {
            child->setEnvironmentNeedsUpdate(false);
        }
        child->invalidateControllerViewEnvironments();
    }
}

std::shared_ptr<const std::vector<std::shared_ptr<View>>> View::orderedSubviewSnapshot() const {
    if (!subviewSnapshot_) {
        subviewSnapshot_ = std::make_shared<const std::vector<std::shared_ptr<View>>>(allSubviews());
    }
    return subviewSnapshot_;
}

void View::insertSubview(std::shared_ptr<View> view, size_t index) {
    if (index > subviews_.size()) {
        throw std::out_of_range("Subview index exceeds child count");
    }
    attachSubview(std::move(view), false, index);
}

EdgeInsets View::safeAreaInsets() const {
    const auto generation = layoutEnvironmentGeneration();
    if (cachedSafeAreaGeneration_ != generation) {
        cachedSafeAreaInsets_ = safeAreaInsets(nullptr);
        cachedSafeAreaGeneration_ = generation;
    }
    return cachedSafeAreaInsets_;
}

EdgeInsets View::safeAreaInsets(const EdgeInsets *superviewInsets) const {
    ++layoutStatistics().safeAreaComputations;
    EdgeInsets result;
    const auto size = bounds().size;
    // The part of the container's safe area insets this view overlaps.
    const auto overlap = [&](EdgeInsets inherited, ipr::Rect container) {
        const auto anchor = outermostLayer()->anchorPoint();
        const auto position = centerForLayoutInsets();
        const double x = position.x - size.width * anchor.x - container.origin.x;
        const double y = position.y - size.height * anchor.y - container.origin.y;
        return EdgeInsets{
            std::clamp(inherited.top - y, 0.0, size.height),
            std::clamp(inherited.left - x, 0.0, size.width),
            std::clamp(y + size.height - container.size.height + inherited.bottom, 0.0, size.height),
            std::clamp(x + size.width - container.size.width + inherited.right, 0.0, size.width)
        };
    };
    if (auto parent = superview()) {
        auto inherited = superviewInsets ? *superviewInsets : parent->safeAreaInsets();
        const auto edges = static_cast<unsigned>(parent->edgesPropagatingSafeAreaInsetsToSubviews());
        inherited = {
            edges & static_cast<unsigned>(ScreenEdge::Top) ? inherited.top : 0,
            edges & static_cast<unsigned>(ScreenEdge::Left) ? inherited.left : 0,
            edges & static_cast<unsigned>(ScreenEdge::Bottom) ? inherited.bottom : 0,
            edges & static_cast<unsigned>(ScreenEdge::Right) ? inherited.right : 0
        };
        result = overlap(inherited, parent->bounds());
        // A view that flips its horizontal axis reports its insets in its own, mirrored space: its left
        // edge is on the superview's right.
        if (flipsHorizontalAxis()) {
            std::swap(result.left, result.right);
        }
    } else if (const auto window = dynamic_cast<const Window *>(this); window && window->windowScene()) {
        // A window takes the safe area of its scene, as a UIWindow takes its screen's.
        const auto scene = window->windowScene();
        result = overlap(scene->safeAreaInsets(), scene->layer()->bounds());
    }
    if (auto controller = controller_.lock()) {
        const auto overlay = controller->contentOverlayInsets_;
        if (controller->usesContentOverlayInsets_) {
            result = {};
        }
        const auto additional = controller->additionalSafeAreaInsets_;
        result = {
            std::max(0.0, std::max(result.top, overlay.top) + additional.top),
            std::max(0.0, std::max(result.left, overlay.left) + additional.left),
            std::max(0.0, std::max(result.bottom, overlay.bottom) + additional.bottom),
            std::max(0.0, std::max(result.right, overlay.right) + additional.right)
        };
    }
    return result;
}

void View::safeAreaInsetsDidChange() {}

double View::containerConcentricRadiusForCorner(CornerMask corner) const {
    const auto window = this->window();
    const auto scene = window ? window->windowScene() : nullptr;
    if (!scene) {
        return 0;
    }
    const double radius = scene->displayCornerRadius();
    if (radius <= 0) {
        return 0;
    }
    auto display = scene->displayFrame();
    if (display.size.width <= 0 || display.size.height <= 0) {
        display = scene->layer()->bounds();
    }
    // The provider's corner square: a radius-sized square at the display corner.
    ipr::Rect square{display.origin.x, display.origin.y, radius, radius};
    if (corner == CornerMask::MaxXMinY || corner == CornerMask::MaxXMaxY) {
        square.origin.x = display.origin.x + display.size.width - radius;
    }
    if (corner == CornerMask::MinXMaxY || corner == CornerMask::MaxXMaxY) {
        square.origin.y = display.origin.y + display.size.height - radius;
    }
    // This view's bounds in the scene's coordinates.
    const auto bounds = this->bounds();
    const auto windowLayer = window->outermostLayer();
    const auto windowBounds = windowLayer->bounds();
    const auto anchor = windowLayer->anchorPoint();
    const ipr::Point windowOrigin{
        windowLayer->position().x - windowBounds.size.width * anchor.x,
        windowLayer->position().y - windowBounds.size.height * anchor.y
    };
    double minX = std::numeric_limits<double>::infinity();
    double minY = minX;
    double maxX = -minX;
    double maxY = -minX;
    for (const ipr::Point point :
         {bounds.origin,
          ipr::Point{bounds.origin.x + bounds.size.width, bounds.origin.y},
          ipr::Point{bounds.origin.x, bounds.origin.y + bounds.size.height},
          ipr::Point{bounds.origin.x + bounds.size.width, bounds.origin.y + bounds.size.height}}) {
        const auto converted = convertPointToView(point, window);
        if (!converted) {
            return 0;
        }
        minX = std::min(minX, converted->x + windowOrigin.x - windowBounds.origin.x);
        minY = std::min(minY, converted->y + windowOrigin.y - windowBounds.origin.y);
        maxX = std::max(maxX, converted->x + windowOrigin.x - windowBounds.origin.x);
        maxY = std::max(maxY, converted->y + windowOrigin.y - windowBounds.origin.y);
    }
    // CGRectIntersection of the corner square and the converted bounds; the smaller side.
    const double width = std::min(square.origin.x + radius, maxX) - std::max(square.origin.x, minX);
    const double height = std::min(square.origin.y + radius, maxY) - std::max(square.origin.y, minY);
    if (width <= 0 || height <= 0) {
        return 0;
    }
    const double concentric = std::min(width, height);
    return std::min(concentric, std::min(bounds.size.width, bounds.size.height) / 2);
}

ScreenEdge View::edgesPropagatingSafeAreaInsetsToSubviews() const {
    return ScreenEdge::All;
}

ScreenEdge View::edgesRequiringLayoutMarginPropagationToSubviews() const {
    return ScreenEdge::None;
}

namespace {
constexpr unsigned topEdge = static_cast<unsigned>(ScreenEdge::Top);
constexpr unsigned leftEdge = static_cast<unsigned>(ScreenEdge::Left);
constexpr unsigned bottomEdge = static_cast<unsigned>(ScreenEdge::Bottom);
constexpr unsigned rightEdge = static_cast<unsigned>(ScreenEdge::Right);
constexpr unsigned allEdges = static_cast<unsigned>(ScreenEdge::All);

// The typographic width of 62 'M' in the body font, rounded up to a multiple of 8.
double readableWidth(const TraitCollection &traits) {
    static std::array<double, 13> cache{};
    auto &width = cache[static_cast<size_t>(traits.preferredContentSizeCategory)];
    if (width == 0) {
        TraitCollection category;
        category.preferredContentSizeCategory = traits.preferredContentSizeCategory;
        TextAttributes attributes;
        attributes.font = Font::preferredFont(FontTextStyle::Body, category);
        const auto layout = StringLayout::create(AttributedString(std::string(62, 'M'), attributes), {});
        width = layout ? std::ceil(layout->size().width / 8) * 8 : 672;
    }
    return width;
}
} // namespace

EdgeInsets View::layoutMargins() const {
    const auto generation = layoutEnvironmentGeneration();
    if (cachedLayoutMarginsGeneration_ != generation) {
        cachedLayoutMargins_ = computeLayoutMargins(allEdges);
        cachedLayoutMarginsGeneration_ = generation;
    }
    return cachedLayoutMargins_;
}

void View::setLayoutMargins(EdgeInsets margins) {
    for (const double value : {margins.top, margins.left, margins.bottom, margins.right}) {
        if (!std::isfinite(value)) {
            throw std::invalid_argument("Layout margins must be finite");
        }
    }
    rawMargins_[0] = margins.top;
    rawMargins_[1] = margins.left;
    rawMargins_[2] = margins.bottom;
    rawMargins_[3] = margins.right;
    setEnvironmentNeedsUpdate();
    setNeedsLayout();
}

DirectionalEdgeInsets View::directionalLayoutMargins() const {
    const auto margins = layoutMargins();
    return {margins.top, margins.left, margins.bottom, margins.right};
}

void View::setDirectionalLayoutMargins(DirectionalEdgeInsets margins) {
    setLayoutMargins({margins.top, margins.leading, margins.bottom, margins.trailing});
}

void View::setPreservesSuperviewLayoutMargins(bool preserves) {
    if (preserves == preservesSuperviewLayoutMargins_) {
        return;
    }
    preservesSuperviewLayoutMargins_ = preserves;
    setEnvironmentNeedsUpdate();
    setNeedsLayout();
}

void View::setInsetsLayoutMarginsFromSafeArea(bool insets) {
    if (insets == insetsLayoutMarginsFromSafeArea_) {
        return;
    }
    insetsLayoutMarginsFromSafeArea_ = insets;
    setEnvironmentNeedsUpdate();
    setNeedsLayout();
}

void View::setLayoutMarginsFollowReadableWidth(bool follows) {
    if (follows == layoutMarginsFollowReadableWidth_) {
        return;
    }
    layoutMarginsFollowReadableWidth_ = follows;
    setEnvironmentNeedsUpdate();
    setNeedsLayout();
}

void View::layoutMarginsDidChange() {}

bool View::dependsOnSuperviewMargins() const {
    const auto parent = superview();
    return parent && (preservesSuperviewLayoutMargins_ ||
                      parent->edgesRequiringLayoutMarginPropagationToSubviews() != ScreenEdge::None);
}

std::pair<double, double> View::readableHorizontalInsets(EdgeInsets safe, EdgeInsets resolved) const {
    // The readable column pads the margins only when the safe width exceeds the readable width by more
    // than 88 points.
    const double width = bounds().size.width;
    const double readable = readableWidth(traitCollection());
    const double left = std::max(0.0, safe.left);
    const double right = std::max(0.0, safe.right);
    const double free = width - safe.left - safe.right - readable;
    if (free > 88) {
        const double scale = traitCollection().displayScale > 0 ? traitCollection().displayScale : 1;
        const double pad = std::floor(free / 2 * scale) / scale;
        return {
            std::max(resolved.left, std::max(left, safe.left + pad)),
            std::max(resolved.right, std::max(right, safe.right + pad))
        };
    }
    return {left + resolved.left, right + resolved.right};
}

EdgeInsets View::computeLayoutMargins(
    unsigned safeEdges, const EdgeInsets *knownSafe, const EdgeInsets *knownInherited
) const {
    const auto controller = controller_.lock();
    const double unset = controller ? 0 : 8;
    EdgeInsets margins{
        rawMargins_[0].value_or(unset),
        rawMargins_[1].value_or(unset),
        rawMargins_[2].value_or(unset),
        rawMargins_[3].value_or(unset)
    };
    if (controller && controller->viewRespectsSystemMinimumLayoutMargins()) {
        const auto minimum = controller->systemMinimumLayoutMargins();
        margins.top = std::max(margins.top, minimum.top);
        margins.left = std::max(margins.left, minimum.leading);
        margins.bottom = std::max(margins.bottom, minimum.bottom);
        margins.right = std::max(margins.right, minimum.trailing);
    }
    const auto safe = knownSafe ? *knownSafe : safeAreaInsets();
    unsigned edges = insetsLayoutMarginsFromSafeArea_ ? safeEdges : 0;
    if (layoutMarginsFollowReadableWidth_) {
        const EdgeInsets horizontalSafe{
            0, edges & leftEdge ? safe.left : 0, 0, edges & rightEdge ? safe.right : 0
        };
        std::tie(margins.left, margins.right) = readableHorizontalInsets(horizontalSafe, margins);
        edges &= topEdge | bottomEdge;
    }
    margins.top += edges & topEdge ? safe.top : 0;
    margins.left += edges & leftEdge ? safe.left : 0;
    margins.bottom += edges & bottomEdge ? safe.bottom : 0;
    margins.right += edges & rightEdge ? safe.right : 0;
    const auto parent = superview();
    if (!parent) {
        return margins;
    }
    const unsigned preserved =
        (preservesSuperviewLayoutMargins_ ? allEdges : 0) |
        static_cast<unsigned>(parent->edgesRequiringLayoutMarginPropagationToSubviews());
    if (!preserved) {
        return margins;
    }
    // A scroll view passes on margins computed with only the safe area edges it propagates.
    const auto inherited = knownInherited
                               ? *knownInherited
                               : parent->computeLayoutMargins(
                                     static_cast<unsigned>(parent->edgesPropagatingSafeAreaInsetsToSubviews())
                                 );
    // The part of each margin that reaches into the view.
    const auto container = parent->bounds();
    const auto size = bounds().size;
    const auto anchor = outermostLayer()->anchorPoint();
    const auto position = centerForLayoutInsets();
    const double x = position.x - size.width * anchor.x - container.origin.x;
    const double y = position.y - size.height * anchor.y - container.origin.y;
    const auto reach = [](double margin, double distance) { return std::max(0.0, margin - distance); };
    if (preserved & topEdge) {
        margins.top = std::max(margins.top, reach(inherited.top, y));
    }
    if (preserved & leftEdge) {
        margins.left = std::max(margins.left, reach(inherited.left, x));
    }
    if (preserved & bottomEdge) {
        margins.bottom =
            std::max(margins.bottom, reach(inherited.bottom, container.size.height - y - size.height));
    }
    if (preserved & rightEdge) {
        margins.right =
            std::max(margins.right, reach(inherited.right, container.size.width - x - size.width));
    }
    return margins;
}

ipr::Rect View::readableContentFrame() const {
    // ReadableContentGuide: centered in the margins, at most the readable width.
    const auto size = bounds().size;
    const auto margins = layoutMargins();
    const double marginsWidth = std::max(0.0, size.width - margins.left - margins.right);
    const auto safe = insetsLayoutMarginsFromSafeArea_ ? safeAreaInsets() : EdgeInsets{};
    const auto controller = controller_.lock();
    const double unset = controller ? 0 : 8;
    EdgeInsets resolved{0, rawMargins_[1].value_or(unset), 0, rawMargins_[3].value_or(unset)};
    if (controller && controller->viewRespectsSystemMinimumLayoutMargins()) {
        const auto minimum = controller->systemMinimumLayoutMargins();
        resolved.left = std::max(resolved.left, minimum.leading);
        resolved.right = std::max(resolved.right, minimum.trailing);
    }
    const auto [left, right] = readableHorizontalInsets({0, safe.left, 0, safe.right}, resolved);
    const double width = std::min(marginsWidth, std::max(0.0, size.width - left - right));
    return {
        margins.left + (marginsWidth - width) / 2,
        margins.top,
        width,
        std::max(0.0, size.height - margins.top - margins.bottom)
    };
}

void View::layoutIfNeeded() {
    layoutIfNeeded(nullptr);
}

void View::layoutIfNeeded(const EdgeInsets *superviewInsets) {
    if (layingOut_) {
        return;
    }
    const auto lifetime = shared_from_this();
    auto &statistics = layoutStatistics();
    if (!superviewInsets) {
        ++statistics.entries;
    }
    ++statistics.visits;

    // Cleared before any callback, so an invalidation raised during this visit survives it.
    layingOut_ = true;
    visitingSubviews_ = false;
    subtreeNeedsLayout_ = false;
    environmentNeedsUpdate_ = false;
    // Outside the superview's pass, the superview has not recorded what it passes on as it is now:
    // no version is consumed, so its next pass visits this view again.
    const auto parent = superview();
    const bool inSuperviewPass = superviewInsets && parent && parent->visitingSubviews_;
    consumedSafeAreaEnvironmentVersion_ = inSuperviewPass ? parent->childSafeAreaEnvironmentVersion_ : 0;
    consumedMarginsEnvironmentVersion_ = inSuperviewPass ? parent->childMarginsEnvironmentVersion_ : 0;
    consumedSuperviewMargins_ = dependsOnSuperviewMargins();
    try {
        if (traitCollectionNeedsUpdate_) {
            updateTraitCollection();
        }
        // Each view of a pass derives its safe area from its superview's, instead of walking up to
        // the window for every view.
        const auto insets = safeAreaInsets(superviewInsets);
        const bool safeAreaChanged = insets != observedSafeAreaInsets_;
        if (safeAreaChanged) {
            observedSafeAreaInsets_ = insets;
            needsLayout_ = true;
            safeAreaInsetsDidChange();
            if (auto controller = controller_.lock()) {
                controller->viewSafeAreaInsetsDidChange();
            }
        }
        // Margins follow the geometry, the safe area and the superview's margins; a change reaches
        // the subviews that take this view's margins before this view is told. Within a pass the
        // superview has recorded the margins it passes on.
        const auto controller = controller_.lock();
        const EdgeInsets *inherited = inSuperviewPass && parent->propagatedLayoutMargins_
                                          ? &*parent->propagatedLayoutMargins_
                                          : nullptr;
        const auto margins = computeLayoutMargins(allEdges, &insets, inherited);
        if (margins != observedLayoutMargins_) {
            observedLayoutMargins_ = margins;
            needsLayout_ = true;
            const auto required = edgesRequiringLayoutMarginPropagationToSubviews();
            for (const auto &child : subviews_) {
                if (child->preservesSuperviewLayoutMargins_ || required != ScreenEdge::None) {
                    child->setNeedsLayout();
                }
            }
            layoutMarginsDidChange();
            if (controller) {
                controller->viewLayoutMarginsDidChange();
            }
        }
        if (controller) {
            // Child controllers take this controller's system minimum margins.
            const auto minimum = controller->systemMinimumLayoutMargins();
            if (observedMinimumMargins_ && *observedMinimumMargins_ != minimum) {
                invalidateControllerViewEnvironments();
            }
            observedMinimumMargins_ = minimum;
        }
        if (needsLayout_) {
            needsLayout_ = false;
            auto controller = controller_.lock();
            if (controller) {
                controller->viewWillLayoutSubviews();
            }
            ++statistics.layoutSubviewsCalls;
            layoutSubviews();
            if (controller) {
                controller->viewDidLayoutSubviews();
                if (controller->appearance_ == AppearanceState::Appearing &&
                    !controller->appearanceNotified_) {
                    controller->appearanceNotified_ = true;
                    controller->viewIsAppearing(controller->appearanceAnimated_);
                }
            }
        }
        // Layout may have moved this view (a controller's view resized by its own layout), so the
        // subviews take the value as it is now.
        const auto current = safeAreaInsets(superviewInsets);
        // Snapshot permits layout callbacks to remove or reparent children safely.
        const auto children = orderedSubviewSnapshot();
        // What the subviews inherit: a change sends the pass to the subviews that depend on it.
        const auto bounds = this->bounds();
        const bool boundsChanged = bounds != propagatedBounds_;
        const auto safeEdges = static_cast<unsigned>(edgesPropagatingSafeAreaInsetsToSubviews());
        if (boundsChanged || current != propagatedSafeAreaInsets_ || safeEdges != propagatedSafeAreaEdges_) {
            propagatedSafeAreaInsets_ = current;
            propagatedSafeAreaEdges_ = safeEdges;
            ++childSafeAreaEnvironmentVersion_;
        }
        const auto marginEdges = static_cast<unsigned>(edgesRequiringLayoutMarginPropagationToSubviews());
        const bool passesMargins =
            marginEdges != 0 || std::any_of(children->begin(), children->end(), [&](const auto &child) {
                return child->preservesSuperviewLayoutMargins_;
            });
        // Without a dependent subview nothing is recorded, so the next dependent one compares with
        // nothing and is visited.
        std::optional<EdgeInsets> passed;
        if (passesMargins) {
            passed = computeLayoutMargins(safeEdges, &current, inherited);
        }
        if (boundsChanged || passed != propagatedLayoutMargins_ || marginEdges != propagatedMarginEdges_ ||
            insetsLayoutMarginsFromSafeArea_ != propagatedInsetsFromSafeArea_) {
            propagatedMarginEdges_ = marginEdges;
            propagatedInsetsFromSafeArea_ = insetsLayoutMarginsFromSafeArea_;
            ++childMarginsEnvironmentVersion_;
        }
        propagatedLayoutMargins_ = passed;
        propagatedBounds_ = bounds;
        visitingSubviews_ = true;
        for (const auto &child : *children) {
            if (child->superview().get() != this) {
                continue;
            }
            if (child->needsLayoutVisit(*this)) {
                child->layoutIfNeeded(&current);
            } else {
                ++statistics.skippedSubviews;
            }
        }
    } catch (...) {
        needsLayout_ = true;
        environmentNeedsUpdate_ = true;
        subtreeNeedsLayout_ = true;
        visitingSubviews_ = false;
        layingOut_ = false;
        setSuperviewsSubtreeNeedsLayout();
        throw;
    }
    visitingSubviews_ = false;
    layingOut_ = false;
    if (!superviewInsets && layoutVerificationEnabled()) {
        verifyLayoutEnvironment();
    }
}

EdgeInsets View::uncachedSafeAreaInsets() const {
    if (const auto parent = superview()) {
        const auto inherited = parent->uncachedSafeAreaInsets();
        return safeAreaInsets(&inherited);
    }
    return safeAreaInsets(nullptr);
}

void View::verifyLayoutEnvironment() const {
    // The superview chain, from the top, computed without caches.
    std::vector<std::shared_ptr<const View>> chain;
    for (auto parent = superview(); parent; parent = parent->superview()) {
        chain.push_back(parent);
    }
    std::optional<EdgeInsets> safe;
    std::optional<EdgeInsets> passed;
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        const auto &view = **it;
        safe = view.safeAreaInsets(safe ? &*safe : nullptr);
        const auto edges = static_cast<unsigned>(view.edgesPropagatingSafeAreaInsetsToSubviews());
        passed = view.computeLayoutMargins(edges, &*safe, passed ? &*passed : nullptr);
    }
    const auto own = safeAreaInsets(safe ? &*safe : nullptr);
    verifyLayoutEnvironment(own, passed, needsLayout_ || environmentNeedsUpdate_);
}

void View::verifyLayoutEnvironment(
    const EdgeInsets &safe, const std::optional<EdgeInsets> &inherited, bool pending
) const {
    auto &statistics = layoutStatistics();
    const auto report = [&](const char *what) {
        ++statistics.verificationFailures;
        std::fprintf(
            stderr,
            "UIUI_LAYOUT_VERIFY %s differs on %s %p\n",
            what,
            typeid(*this).name(),
            static_cast<const void *>(this)
        );
    };
    const EdgeInsets *inheritedMargins = inherited ? &*inherited : nullptr;
    const auto margins = computeLayoutMargins(allEdges, &safe, inheritedMargins);
    const auto generation = layoutEnvironmentGeneration();
    if (cachedSafeAreaGeneration_ == generation && cachedSafeAreaInsets_ != safe) {
        report("cached safe area");
    }
    if (cachedLayoutMarginsGeneration_ == generation && cachedLayoutMargins_ != margins) {
        report("cached layout margins");
    }
    // A view the next pass visits anyway may still hold the values of its previous visit.
    if (!pending && observedSafeAreaInsets_ != safe) {
        report("safe area");
    }
    if (!pending && observedLayoutMargins_ != margins) {
        report("layout margins");
    }
    const auto children = allSubviews();
    if (subviewSnapshot_ && *subviewSnapshot_ != children) {
        report("subview order");
    }
    const auto edges = static_cast<unsigned>(edgesPropagatingSafeAreaInsetsToSubviews());
    const auto passed = computeLayoutMargins(edges, &safe, inheritedMargins);
    for (const auto &child : children) {
        if (child->superview().get() != this) {
            continue;
        }
        const auto childSafe = child->safeAreaInsets(&safe);
        child->verifyLayoutEnvironment(
            childSafe, passed, pending || layingOut_ || child->needsLayoutVisit(*this)
        );
    }
}

ipr::Size View::sizeThatFits(ipr::Size) const {
    return bounds().size;
}

void View::notifyWindowChange() {
    const auto lifetime = shared_from_this();

    const auto children = orderedSubviewSnapshot();

    const auto current = window();

    if (notifiedWindow_.lock() != current || notifiedWindowAttached_ != bool(current)) {
        const auto previous = notifiedWindow_.lock();
        notifiedWindow_ = current;
        notifiedWindowAttached_ = bool(current);
        const auto interactions = interactions_;
        for (const auto &interaction : interactions) {
            if (interaction->view().get() == this) {
                interaction->didMoveToWindow(previous, current);
            }
        }
        didMoveToWindow();
    }
    for (const auto &child : *children) {
        child->notifyWindowChange();
    }
}

void View::didMoveToWindow() {}

void View::setTraitOverrides(TraitCollection overrides) {
    if (!std::isfinite(overrides.displayScale) || overrides.displayScale < 0) {
        throw std::invalid_argument("A display scale must be finite and nonnegative");
    }
    if (overrides == traitOverrides_) {
        return;
    }
    traitOverrides_ = overrides;
    updateTraitCollection();
}

void View::setMinimumContentSizeCategory(ContentSizeCategory category) {
    // A minimum above the maximum takes the maximum; a change invalidates the traits
    // (_contentSizeCategoryLimitsDidChange → _invalidateTraitCollectionAsRoot).
    if (category != ContentSizeCategory::Unspecified &&
        maximumContentSizeCategory_ != ContentSizeCategory::Unspecified &&
        maximumContentSizeCategory_ < category) {
        category = maximumContentSizeCategory_;
    }
    if (category == minimumContentSizeCategory_) {
        return;
    }
    minimumContentSizeCategory_ = category;
    updateTraitCollection();
}

void View::setMaximumContentSizeCategory(ContentSizeCategory category) {
    // A new maximum below the minimum lowers the minimum to it.
    auto minimum = minimumContentSizeCategory_;
    if (category != ContentSizeCategory::Unspecified && minimum != ContentSizeCategory::Unspecified &&
        category < minimum) {
        minimum = category;
    }
    if (minimum == minimumContentSizeCategory_ && category == maximumContentSizeCategory_) {
        return;
    }
    minimumContentSizeCategory_ = minimum;
    maximumContentSizeCategory_ = category;
    updateTraitCollection();
}

ContentSizeCategory View::limitedContentSizeCategoryWithBaseValue(ContentSizeCategory base) const {
    // An unspecified category is the default, Large; it stays unspecified within the limits.
    const auto resolved = base == ContentSizeCategory::Unspecified ? ContentSizeCategory::Large : base;
    if (minimumContentSizeCategory_ != ContentSizeCategory::Unspecified &&
        minimumContentSizeCategory_ > resolved) {
        return minimumContentSizeCategory_;
    }
    if (maximumContentSizeCategory_ != ContentSizeCategory::Unspecified &&
        maximumContentSizeCategory_ < resolved) {
        return maximumContentSizeCategory_;
    }
    return base;
}

void View::setOverrideUserInterfaceStyle(UserInterfaceStyle style) {
    auto overrides = traitOverrides_;
    overrides.userInterfaceStyle = style;
    setTraitOverrides(overrides);
}

void View::setSemanticContentAttribute(SemanticContentAttribute attribute) {
    if (attribute == semanticContentAttribute_) {
        return;
    }
    semanticContentAttribute_ = attribute;
    shouldReverseLayoutDirection_ =
        effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    setNeedsLayout();
}

bool View::flipsHorizontalAxis() const {
    return layer_->flipsHorizontalAxis();
}

void View::setFlipsHorizontalAxis(bool flips) {
    if (flips == layer_->flipsHorizontalAxis()) {
        return;
    }
    layer_->setFlipsHorizontalAxis(flips);
    setEnvironmentNeedsUpdate();
    setNeedsLayout();
}

bool View::isRenderedHorizontallyFlipped() const {
    // The superview's rendered flip exclusive-or the view's own flip.
    bool flipped = flipsHorizontalAxis();
    for (auto parent = superview(); parent; parent = parent->superview()) {
        flipped = flipped != parent->flipsHorizontalAxis();
    }
    return flipped;
}

std::shared_ptr<ViewController> View::viewControllerForAncestor() const {
    for (auto view = std::const_pointer_cast<View>(shared_from_this()); view; view = view->superview()) {
        if (auto controller = view->controller_.lock()) {
            return controller;
        }
    }
    return nullptr;
}

bool View::scrollToTopFromTouchAtScreenLocation(ipr::Point) {
    return false;
}

UserInterfaceLayoutDirection View::effectiveUserInterfaceLayoutDirection() const {
    return userInterfaceLayoutDirection(semanticContentAttribute_, traitCollection_.layoutDirection);
}

UserInterfaceLayoutDirection View::userInterfaceLayoutDirection(
    SemanticContentAttribute attribute, TraitEnvironmentLayoutDirection layoutDirection
) {
    switch (attribute) {
        case SemanticContentAttribute::ForceRightToLeft:
            return UserInterfaceLayoutDirection::RightToLeft;
        case SemanticContentAttribute::Unspecified:
            switch (layoutDirection) {
                case TraitEnvironmentLayoutDirection::RightToLeft:
                    return UserInterfaceLayoutDirection::RightToLeft;
                case TraitEnvironmentLayoutDirection::LeftToRight:
                    return UserInterfaceLayoutDirection::LeftToRight;
                case TraitEnvironmentLayoutDirection::Unspecified:
                    return Application::userInterfaceLayoutDirection();
            }
            return UserInterfaceLayoutDirection::LeftToRight;
        default:
            return UserInterfaceLayoutDirection::LeftToRight;
    }
}

void View::updateTraitCollection() {
    const auto lifetime = shared_from_this();
    const auto controller = controller_.lock();
    if (const auto parent = superview()) {
        inheritedTraitCollection_ = parent->traitCollection_;
    } else if (const auto window = dynamic_cast<const Window *>(this); window && window->windowScene()) {
        inheritedTraitCollection_ = window->windowScene()->traitCollection();
    } else if (controller) {
        inheritedTraitCollection_ = controller->inheritedTraitCollection();
    }
    auto traits = inheritedTraitCollection_;
    if (controller) {
        traits = traits.applying(controller->parentTraitOverrides_).applying(controller->traitOverrides_);
        controller->updateTraitCollection(traits);
    }
    traits = traits.applying(traitOverrides_);
    traits.preferredContentSizeCategory =
        limitedContentSizeCategoryWithBaseValue(traits.preferredContentSizeCategory);
    // Unchanged traits still reach the subviews when an earlier propagation stopped at an exception.
    if (traits == traitCollection_ && !traitCollectionNeedsUpdate_) {
        return;
    }
    // Pending until every subview is updated: a throwing callback leaves the rest to the next
    // layout visit.
    traitCollectionNeedsUpdate_ = true;
    try {
        if (traits != traitCollection_) {
            applyTraitCollection(traits);
        }
        // Snapshot permits callbacks to remove or reparent children safely.
        const auto children = orderedSubviewSnapshot();
        for (const auto &child : *children) {
            if (child->superview().get() == this) {
                child->updateTraitCollection();
            }
        }
    } catch (...) {
        layer_->setNeedsRedraw();
        setSuperviewsSubtreeNeedsLayout();
        throw;
    }
    traitCollectionNeedsUpdate_ = false;
}

void View::applyTraitCollection(const TraitCollection &traits) {
    const auto previous = std::exchange(traitCollection_, traits);
    const bool animatesBackground =
        std::any_of(propertyAnimations_.begin(), propertyAnimations_.end(), [&](const auto &animation) {
            return animation->affects(*this, detail::AnimatedProperty::BackgroundColor);
        });
    // A running background animation resolves its endpoints with the new traits on its next update.
    if (backgroundColor_.isDynamic() && !animatesBackground) {
        layer_->setBackgroundColor(backgroundColor_.components(traitCollection_));
    }
    shouldReverseLayoutDirection_ =
        effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    // A new layout direction flips the view's directional layout.
    if (previous.layoutDirection != traitCollection_.layoutDirection) {
        setNeedsLayout();
    }
    // The readable width follows the content size category, and pixel rounding the display scale.
    if (previous.preferredContentSizeCategory != traitCollection_.preferredContentSizeCategory ||
        previous.displayScale != traitCollection_.displayScale) {
        setEnvironmentNeedsUpdate();
    }
    updateMonochromaticTraits(previous);
    {
        const detail::FallbackEnvironmentScope environment(this);
        traitCollectionDidChange(previous);
    }
}

void View::traitCollectionDidChange(const TraitCollection &) {}

Color View::tintColor() const {
    return normalInheritedTintColor();
}

void View::setTintColor(std::optional<Color> color) {
    if (color && *color == Color::tintColor()) {
        color.reset();
    }
    if (interactionTintColor_ == color) {
        return;
    }
    const auto lifetime = shared_from_this();
    interactionTintColor_ = std::move(color);
    dispatchTintColorVisitor();
}

void View::tintColorDidChange() {}

Color View::normalInheritedTintColor() const {
    return interactionTintColor_ ? *interactionTintColor_ : ancestorTintColor();
}

// The application's key color or systemBlue for the phone, pad and Mac idioms, and UiUi has no key color.
Color View::ancestorTintColor() const {
    if (const auto parent = superview()) {
        return parent->normalInheritedTintColor();
    }
    return Color::systemBlue();
}

void View::dispatchTintColorVisitor() {
    visitTintColorChange(true);
}

// The tracking visitor enters the view's superview, the original visited view, without notifying it,
// and then visits the moved view like any other descendant.
void View::updateTintColorAfterMove(const Color &previous) {
    if (definesTintColor() || ancestorTintColor() == previous) {
        return;
    }
    visitTintColorChange(false);
}

// For the tint color reason a visited view that inherits its tint is notified and its subviews are
// visited; one that defines its own tint ends the visit there. The original view of -setTintColor:'s
// untracked visitor is always notified and entered.
void View::visitTintColorChange(bool original) {
    const auto lifetime = shared_from_this();
    if (!original && definesTintColor()) {
        return;
    }
    {
        const detail::FallbackEnvironmentScope environment(this);
        tintColorDidChange();
    }
    const auto children = orderedSubviewSnapshot();
    for (const auto &child : *children) {
        if (child->superview().get() == this) {
            child->visitTintColorChange(false);
        }
    }
}

void View::setNeedsAnimationUpdate() {
    animationPending_ = true;
    layer_->setNeedsRedraw();
}

bool View::hasPendingAnimations() const {
    if (animationPending_ || !propertyAnimations_.empty()) {
        return true;
    }
    for (const auto &child : *orderedSubviewSnapshot()) {
        if (child->hasPendingAnimations()) {
            return true;
        }
    }
    // The mask view is no subview; UiUi advances its animations with the view it masks, as UIKit's
    // animations of a mask layer run with the layer tree.
    return retainedMaskView_ && retainedMaskView_->hasPendingAnimations();
}

void View::updateAnimations(double timestamp) {
    const auto lifetime = shared_from_this();

    const auto propertyAnimations = propertyAnimations_;
    for (const auto &animation : propertyAnimations) {
        animation->advance(timestamp);
    }
    if (animationPending_) {
        animationPending_ = false;
        animationPending_ = advanceAnimations(timestamp) || animationPending_;
    }
    const auto interactions = interactions_;
    for (const auto &interaction : interactions) {
        if (interaction->view().get() == this && interaction->animationPending_) {
            interaction->animationPending_ = false;
            const bool pending = interaction->advanceAnimations(timestamp);
            if (interaction->view().get() == this) {
                interaction->animationPending_ |= pending;
                animationPending_ |= interaction->animationPending_;
            }
        }
    }
    const auto children = orderedSubviewSnapshot();

    for (const auto &child : *children) {
        if (child->superview().get() == this) {
            child->updateAnimations(timestamp);
        }
    }
    if (const auto maskView = retainedMaskView_) {
        maskView->updateAnimations(timestamp);
    }
}

bool View::advanceAnimations(double) {
    return false;
}

void View::layoutSubviews() {}

void View::setHidden(bool hidden) {
    outermostLayer()->setCompositesInParent(!hidden);
}

namespace {

std::optional<ipr::Point> mapLayerPoint(
    const std::shared_ptr<ipr::Layer> &layer,
    const ipr::Transform3D &transform,
    ipr::Point point,
    bool inverse
) {
    if (!transform.isAffine()) {
        return std::nullopt;
    }
    const double determinant = transform.m11 * transform.m22 - transform.m12 * transform.m21;
    if (!std::isfinite(determinant) || std::abs(determinant) < 1e-12) {
        return std::nullopt;
    }
    const auto anchor = layer->anchor();

    const auto position = layer->position();

    if (inverse) {
        const double x = point.x - position.x - transform.m41;
        const double y = point.y - position.y - transform.m42;
        point = {
            (x * transform.m22 - y * transform.m21) / determinant + anchor.x,
            (y * transform.m11 - x * transform.m12) / determinant + anchor.y
        };
    } else {
        const double x = point.x - anchor.x;
        const double y = point.y - anchor.y;
        point = {
            x * transform.m11 + y * transform.m21 + transform.m41 + position.x,
            x * transform.m12 + y * transform.m22 + transform.m42 + position.y
        };
    }
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
        return std::nullopt;
    }
    return point;
}

std::optional<ipr::Point>
mapLayerPoint(const std::shared_ptr<ipr::Layer> &layer, ipr::Point point, bool inverse) {
    // The geometry transform includes the layer's horizontal flip, as CALayer's conversions do.
    return mapLayerPoint(layer, layer->geometryTransform(), point, inverse);
}

// The outermost layer holds and draws the view's transform followed by its interactions' contributions
// (View::applyInteractionTransforms). Model conversion maps through the view's transform alone, as UIKit's
// conversion does while Flex deforms a view: there Flex is an additive presentation modifier that only
// presentation layers see. UiUi tracks both transforms directly; IPR has no presentation mechanism.
ipr::Transform3D outermostGeometryTransform(const View &view, bool presented) {
    const auto outer = view.outermostLayer();
    const auto model = view.transform();
    if (presented || model == outer->transform()) {
        return outer->geometryTransform();
    }
    if (!outer->flipsHorizontalAxis()) {
        return model;
    }
    return ipr::Layer::horizontallyFlippedTransform(
        model, outer->bounds().size.width, outer->anchorPoint().x
    );
}

std::optional<ipr::Point> mapPoint(const View &view, ipr::Point point, bool inverse, bool presented) {
    const auto outer = view.outermostLayer();

    const auto client = view.layer();

    const auto parent = view.superview();

    const bool privateChild = parent && outer->superlayer() == parent->outermostLayer().get() &&
                              parent->outermostLayer() != parent->layer();
    std::optional<ipr::Point> result = point;
    if (inverse) {
        if (privateChild) {
            result = mapLayerPoint(parent->layer(), *result, false);
        }
        if (result) {
            result = mapLayerPoint(outer, outermostGeometryTransform(view, presented), *result, true);
        }
        if (result && outer != client) {
            result = mapLayerPoint(client, *result, true);
        }
    } else {
        if (outer != client) {
            result = mapLayerPoint(client, *result, false);
        }
        if (result) {
            result = mapLayerPoint(outer, outermostGeometryTransform(view, presented), *result, false);
        }
        if (result && privateChild) {
            result = mapLayerPoint(parent->layer(), *result, true);
        }
    }
    return result;
}

std::optional<ipr::Point>
convertPoint(const View &source, ipr::Point point, const std::shared_ptr<View> &view, bool presented) {
    if (!view || !std::isfinite(point.x) || !std::isfinite(point.y)) {
        return std::nullopt;
    }
    std::vector<std::shared_ptr<const View>> sources;
    for (auto current = source.shared_from_this(); current; current = current->superview()) {
        sources.push_back(current);
    }
    std::vector<std::shared_ptr<const View>> destination;
    for (std::shared_ptr<const View> current = view; current; current = current->superview()) {
        destination.push_back(current);
    }
    if (sources.back() != destination.back()) {
        return std::nullopt;
    }
    while (!sources.empty() && !destination.empty() && sources.back() == destination.back()) {
        sources.pop_back();
        destination.pop_back();
    }
    for (const auto &current : sources) {
        const auto converted = mapPoint(*current, point, false, presented);
        if (!converted) {
            return std::nullopt;
        }
        point = *converted;
    }
    for (auto it = destination.rbegin(); it != destination.rend(); ++it) {
        const auto converted = mapPoint(**it, point, true, presented);
        if (!converted) {
            return std::nullopt;
        }
        point = *converted;
    }
    return point;
}

} // namespace

std::optional<ipr::Point> View::convertPointToSuperview(ipr::Point point) const {
    return mapPoint(*this, point, false, false);
}

std::optional<ipr::Point> View::convertPointFromSuperview(ipr::Point point) const {
    return mapPoint(*this, point, true, false);
}

std::shared_ptr<Responder> View::nextResponder() const {
    if (auto controller = controller_.lock()) {
        return controller;
    }
    return superview();
}

std::shared_ptr<Window> View::window() const {
    for (auto parent = superview(); parent; parent = parent->superview()) {
        if (auto window = std::dynamic_pointer_cast<Window>(parent)) {
            return window;
        }
    }
    return nullptr;
}

std::optional<ipr::Point>
View::convertPointToView(ipr::Point point, const std::shared_ptr<View> &view) const {
    return convertPoint(*this, point, view, false);
}

std::optional<ipr::Point>
View::convertDrawnPointToView(ipr::Point point, const std::shared_ptr<View> &view) const {
    return convertPoint(*this, point, view, true);
}

bool View::pointInside(ipr::Point point) const {
    const auto rect = bounds();

    return point.x >= rect.origin.x && point.y >= rect.origin.y &&
           point.x < rect.origin.x + rect.size.width && point.y < rect.origin.y + rect.size.height;
}

std::shared_ptr<View> View::hitTest(ipr::Point point) {
    const auto lifetime = shared_from_this();

    if (isHidden() || !userInteractionEnabled_ || alpha() <= 0.01 || !pointInside(point)) {
        return nullptr;
    }
    const auto children = orderedSubviewSnapshot();

    for (auto it = children->rbegin(); it != children->rend(); ++it) {
        if ((*it)->superview() != lifetime) {
            continue;
        }
        const auto local = convertPointToView(point, *it);
        if (local) {
            if (auto hit = (*it)->hitTest(*local)) {
                return hit;
            }
        }
    }
    return lifetime;
}

bool View::handlePointerEvent(const PointerEvent &) {
    return false;
}

bool View::handleKeyEvent(const KeyEvent &) {
    return false;
}

void View::addGestureRecognizer(std::shared_ptr<GestureRecognizer> recognizer) {
    if (!recognizer) {
        throw std::invalid_argument("Cannot attach a null gesture recognizer");
    }
    const auto lifetime = shared_from_this();

    if (recognizer->view() == lifetime) {
        return;
    }
    gestures_.reserve(gestures_.size() + 1);

    if (auto previous = recognizer->view()) {
        previous->removeGestureRecognizer(recognizer);
    }
    recognizer->view_ = lifetime;
    gestures_.push_back(recognizer);
    recognizer->updateContainer();
}

void View::removeGestureRecognizer(const std::shared_ptr<GestureRecognizer> &recognizer) {
    const auto it = std::find(gestures_.begin(), gestures_.end(), recognizer);

    if (it != gestures_.end()) {
        const auto lifetime = recognizer;
        recognizer->view_.reset();
        gestures_.erase(it);
        lifetime->updateContainer();
    }
}

// Each recognizer loses its view, which fails an attached node at once with removedFromContainer, a
// terminated reason: the recognizer's touches are cancelled for it. UIKit also removes it from the gesture
// environment, which on the framework path only clears the recognizer's environment, and invalidates the
// window's recognizer cache (no UiUi counterpart).
void View::removeAllGestureRecognizers() {
    const auto recognizers = std::move(gestures_);
    for (const auto &recognizer : recognizers) {
        recognizer->view_.reset();
        try {
            recognizer->updateContainer();
        } catch (...) {
            // A recognizer's action must not unwind through View destruction.
        }
    }
}

bool View::gestureRecognizerShouldBegin(const GestureRecognizer &) {
    return true;
}

std::shared_ptr<View> View::parentGestureRecognizerContainer() const {
    return superview();
}

std::vector<std::shared_ptr<View>> View::childGestureRecognizerContainers() const {
    return subviews_;
}

int View::compareGestureRecognizerContainer(const View &other) const {
    return gestureRecognizerContainerCompare(shared_from_this(), other.shared_from_this(), false);
}

bool isDescendantOfContainer(
    const std::shared_ptr<const View> &container,
    const std::shared_ptr<const View> &ancestor,
    std::vector<std::shared_ptr<const View>> *ancestors
) {
    if (!container || !ancestor) {
        return false;
    }
    for (std::shared_ptr<const View> current = container; current;) {
        if (current == ancestor) {
            return true;
        }
        current = current->parentGestureRecognizerContainer();
        if (ancestors && current) {
            ancestors->push_back(current);
        }
    }
    return false;
}

int gestureRecognizerContainerCompare(
    const std::shared_ptr<const View> &container,
    const std::shared_ptr<const View> &otherContainer,
    bool otherIsNotView
) {
    if (container == otherContainer) {
        return 0;
    }
    const auto window = container ? container->window() : nullptr;
    const auto otherWindow = otherContainer ? otherContainer->window() : nullptr;
    if (window != otherWindow) {
        const auto scene = window ? window->windowScene() : nullptr;
        const auto otherScene = otherWindow ? otherWindow->windowScene() : nullptr;
        if (scene != otherScene || !scene) {
            return 0;
        }
        for (const auto &candidate : scene->windows()) {
            if (candidate == window) {
                return 1;
            }
            if (candidate == otherWindow) {
                return -1;
            }
        }
        return 0;
    }
    std::vector<std::shared_ptr<const View>> ancestors;
    std::vector<std::shared_ptr<const View>> otherAncestors;
    if (isDescendantOfContainer(container, otherContainer, &ancestors)) {
        return 1;
    }
    if (isDescendantOfContainer(otherContainer, container, &otherAncestors)) {
        return -1;
    }
    if (otherAncestors.empty()) {
        return 0;
    }
    std::shared_ptr<const View> child = container;
    std::shared_ptr<const View> common = child->parentGestureRecognizerContainer();
    while (common &&
           std::find(otherAncestors.begin(), otherAncestors.end(), common) == otherAncestors.end()) {
        child = common;
        common = common->parentGestureRecognizerContainer();
    }
    if (!common) {
        return 0;
    }
    std::shared_ptr<const View> otherChild = otherContainer;
    for (auto parent = otherChild->parentGestureRecognizerContainer(); parent && parent != common;
         parent = parent->parentGestureRecognizerContainer()) {
        otherChild = parent;
    }
    const auto children = common->childGestureRecognizerContainers();
    const auto index =
        static_cast<size_t>(std::find(children.begin(), children.end(), child) - children.begin());
    const auto otherIndex =
        static_cast<size_t>(std::find(children.begin(), children.end(), otherChild) - children.begin());
    return otherIsNotView != (index < otherIndex) ? 1 : -1;
}

void View::setTextShouldRenderWithTintColor(bool renders) {
    if (textShouldRenderWithTintColor_ == renders) {
        return;
    }
    textShouldRenderWithTintColor_ = renders;
    const auto notifySubtree = [](auto &self, const std::shared_ptr<View> &node) -> void {
        node->ancestorVisualEffectTintModeDidChange();
        if (node->stopsVisualEffectSubviewTintPropagation()) {
            return;
        }
        for (const auto &child : node->subviews()) {
            self(self, child);
        }
    };
    for (const auto &child : subviews_) {
        notifySubtree(notifySubtree, child);
    }
}

void View::ancestorVisualEffectTintModeDidChange() {}

} // namespace uiui

namespace {
// The compatibility handlePointerEvent receives each touch's sample in the receiver's coordinates; the
// touches it does not consume continue along the responder chain.
uiui::Touches unhandledTouches(uiui::View &view, const uiui::Touches &touches, const uiui::Event &event) {
    uiui::Touches unhandled;
    for (const auto &touch : touches) {
        const auto sample = event.pointerEventForView(&view, *touch);
        if (!sample || !view.handlePointerEvent(*sample)) {
            unhandled.push_back(touch);
        }
    }
    return unhandled;
}
} // namespace

void uiui::View::touchesBegan(const Touches &touches, const Event &event) {
    if (const auto unhandled = unhandledTouches(*this, touches, event); !unhandled.empty()) {
        Responder::touchesBegan(unhandled, event);
    }
}

void uiui::View::touchesMoved(const Touches &touches, const Event &event) {
    if (const auto unhandled = unhandledTouches(*this, touches, event); !unhandled.empty()) {
        Responder::touchesMoved(unhandled, event);
    }
}

void uiui::View::touchesEnded(const Touches &touches, const Event &event) {
    if (const auto unhandled = unhandledTouches(*this, touches, event); !unhandled.empty()) {
        Responder::touchesEnded(unhandled, event);
    }
}

void uiui::View::touchesCancelled(const Touches &touches, const Event &event) {
    if (const auto unhandled = unhandledTouches(*this, touches, event); !unhandled.empty()) {
        Responder::touchesCancelled(unhandled, event);
    }
}
