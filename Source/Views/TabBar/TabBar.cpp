//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/TabBar/TabBar.h"
#include "UiUi/Animation/Spring.h"
#include "Source/Application/Internal/GlobalState.h"
#include "Source/Glass/GlassGroupView/GlassGroupView.h"
#include "Source/Glass/GlassMaterialProvider/GlassMaterialProvider.h"
#include "Source/Views/TabBar/Internal/ContentView.h"
#include "UiUi/Views/LiquidLens/LiquidLensView.h"
#include "UiUi/Application/Window.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_set>

namespace uiui {
namespace {
class SelectionDelegate : public GestureRecognizerDelegate {
    public:
    std::function<bool(const Touch &)> accepts_;

    bool shouldReceiveTouch(const GestureRecognizer &, const Touch &touch) override {
        return accepts_ && accepts_(touch);
    }
};
} // namespace

TabBar::TabBar() {
    layer()->setName("TabBar");
}

TabBar::~TabBar() {
    if (selectionGesture_) {
        if (auto owner = selectionGesture_->view()) {
            owner->removeGestureRecognizer(selectionGesture_);
        }
    }
}

void TabBar::ensureSubviews() {
    if (glassGroupView_) {
        return;
    }
    glassGroupView_ = std::make_shared<detail::glass::GlassGroupView>();
    glassGroupView_->layer()->setName("TabBarGlassGroup");
    // Configure tab bar glass smoothness.
    glassGroupView_->setSmoothness(6);
    addSubview(glassGroupView_);
    itemPlatterView_ = std::make_shared<View>();
    itemPlatterView_->layer()->setName("TabBarItemPlatterView");
    addSubview(itemPlatterView_);
    glassGroupView_->addTrackedElement(itemPlatterView_);
    contentView_ = std::make_shared<detail::tabBar::ContentView>();
    selectionLensView_ = std::make_shared<LiquidLensView>(LiquidLensStyle::Large);
    selectionLensView_->setHidden(true);
    selectionLensView_->setLiftedContent(contentView_->selectedContent());
    selectionLensView_->setContentCutoutContainer(contentView_->contentCutoutContainer());
    itemPlatterView_->addSubview(contentView_);
    itemPlatterView_->addSubview(selectionLensView_);
    flexInteraction_ = std::make_shared<FlexInteraction>();
    // Native automatic variant: 274 x 62 pt resolves liftScalePoints to 14.137931.
    flexInteraction_->setPreferredVariant(FlexVariant::Automatic);
    flexInteraction_->setPreferredActivationMode(FlexActivationMode::OnContact);
    itemPlatterView_->addInteraction(flexInteraction_);
    std::weak_ptr<TabBar> weak = std::static_pointer_cast<TabBar>(shared_from_this());
    selectionLensView_->setGeometryChanged([weak] {
        if (auto bar = weak.lock()) {
            bar->synchronizeLensContent();
        }
    });
    // Like the traits' changes, resolves the glass without a layout pass, which would set the platter's frame
    // under its Flex transform.
    glassTintSubscription_ =
        std::make_unique<detail::Subscription>(detail::GlobalState::shared().observeGlassTintAmount([weak] {
            if (auto bar = weak.lock()) {
                bar->updatePlatterGlass();
            }
        }));
}

std::optional<TabBarItem> TabBar::selectedItem() const {
    return selectedIndex_ ? std::optional(items_[*selectedIndex_]) : std::nullopt;
}

void TabBar::setItems(std::vector<TabBarItem> items) {
    const auto lifetime = shared_from_this();
    std::unordered_set<std::string> identifiers;
    for (const auto &item : items) {
        if (item.identifier.empty() || !identifiers.insert(item.identifier).second) {
            throw std::invalid_argument("Tab identifiers must be nonempty and unique");
        }
    }
    ensureSubviews();
    const auto previous = selectedItem();
    cancelSelection(false);
    if (selectionGesture_) {
        if (auto owner = selectionGesture_->view()) {
            owner->removeGestureRecognizer(selectionGesture_);
        }
        selectionGesture_.reset();
    }
    items_ = std::move(items);
    ++itemsRevision_;
    selectedIndex_.reset();
    for (size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].enabled &&
            (!selectedIndex_ || (previous && previous->identifier == items_[i].identifier))) {
            selectedIndex_ = i;
        }
    }
    contentView_->setItems(items_);
    buttons_ = contentView_->itemViews();
    configured_ = false;
    synchronizeSelection();
    setNeedsLayout();
    bindGesture();
}

void TabBar::setSelectedIndex(size_t index, bool animated) {
    if (index >= items_.size() || !items_[index].enabled) {
        throw std::invalid_argument("Selected tab must be an enabled item");
    }
    cancelSelection(animated);
    if (selectionGesture_) {
        if (auto owner = selectionGesture_->view()) {
            owner->removeGestureRecognizer(selectionGesture_);
        }
        selectionGesture_.reset();
        bindGesture();
    }
    selectedIndex_ = index;
    targetX_ = itemCenter(index);
    synchronizeSelection();
    if (!animated) {
        resetMotion();
    }
    setNeedsAnimationUpdate();
    updateMaterial();
}

void TabBar::synchronizeSelection() {
    selectionLensView_->setHidden(!selectedIndex_);
    for (size_t i = 0; i < buttons_.size(); ++i) {
        buttons_[i]->setSelected(selectedIndex_ == i);
    }
}

std::shared_ptr<View> TabBar::itemPlatterView() const {
    const_cast<TabBar *>(this)->ensureSubviews();
    return itemPlatterView_;
}

ipr::Rect TabBar::platterFrame() const {
    const auto platter = itemPlatterView();
    const auto origin = platter->outermostLayer()->layoutOrigin();
    return {origin.x, origin.y, platter->bounds().size.width, platter->bounds().size.height};
}

ipr::Point TabBar::layoutLocation(ipr::Point platterLocation) const {
    const auto origin = platterFrame().origin;
    return {platterLocation.x + origin.x, platterLocation.y + origin.y};
}

ipr::Size TabBar::sizeThatFits(ipr::Size available) const {
    if (traitCollection().userInterfaceIdiom == UserInterfaceIdiom::Phone) {
        const double width = superview() ? superview()->bounds().size.width : available.width;
        const double bottom = superview() ? superview()->safeAreaInsets().bottom : safeAreaInsets().bottom;
        return {std::max(0.0, width), 49 + bottom};
    }
    return {std::min(std::max(0.0, available.width), 16 + 86.0 * items_.size()), 62};
}

void TabBar::safeAreaInsetsDidChange() {
    View::safeAreaInsetsDidChange();
    setNeedsLayout();
}

bool TabBar::pointInside(ipr::Point point) const {
    const auto rect = itemPlatterView_ ? platterFrame() : bounds();
    return !items_.empty() && point.x >= rect.origin.x - 8 && point.y >= rect.origin.y - 8 &&
           point.x <= rect.origin.x + rect.size.width + 8 && point.y <= rect.origin.y + rect.size.height + 8;
}

double TabBar::itemWidth() const {
    if (items_.empty()) {
        return 0;
    }
    const double width = platterFrame().size.width;
    if (traitCollection().userInterfaceIdiom == UserInterfaceIdiom::Phone && items_.size() > 3) {
        const double inset = items_.size() > 4 ? 15 : 24;
        const double contentOutset = inset - 4;
        const double available = std::max(0.0, width - 2 * inset);
        const double contentWidth = std::max(
            std::min(54.0, std::max(0.0, available - 2 * (items_.size() - 1)) / items_.size()),
            available / items_.size() - contentOutset
        );
        return std::min(width, contentWidth + 2 * contentOutset);
    }
    return std::max(0.0, (width - 16) / items_.size()) + 8;
}

double TabBar::itemCenter(size_t index) const {
    // Items run in the effective layout direction; indices stay logical.
    const bool reverse = effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    const double position =
        reverse ? static_cast<double>(items_.size() - 1 - index) : static_cast<double>(index);
    const auto platter = platterFrame();
    if (items_.size() > 1 && traitCollection().userInterfaceIdiom == UserInterfaceIdiom::Phone) {
        const double width = itemWidth();
        const double spacing = (platter.size.width - 8 - width) / (items_.size() - 1);
        return platter.origin.x + 4 + width / 2 + spacing * position;
    }
    return platter.origin.x + 8 + (itemWidth() - 8) * (position + 0.5);
}

void TabBar::setSemanticContentAttribute(SemanticContentAttribute attribute) {
    const auto previous = effectiveUserInterfaceLayoutDirection();
    View::setSemanticContentAttribute(attribute);
    if (effectiveUserInterfaceLayoutDirection() != previous) {
        configured_ = false;
    }
}

void TabBar::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    if (previous.userInterfaceIdiom != traitCollection().userInterfaceIdiom) {
        configured_ = false;
        setNeedsLayout();
    }
    // The platter glass follows the color scheme and the display scale. It is resolved again here
    // rather than in a layout pass, which would set the platter's frame under its Flex transform.
    if (glassGroupView_ && (previous.userInterfaceStyle != traitCollection().userInterfaceStyle ||
                            previous.displayScale != traitCollection().displayScale)) {
        updatePlatterGlass();
    }
    if (View::userInterfaceLayoutDirection(semanticContentAttribute(), previous.layoutDirection) !=
        effectiveUserInterfaceLayoutDirection()) {
        configured_ = false;
    }
}

std::optional<size_t> TabBar::itemAtPosition(double x) const {
    const double halfWidth = itemWidth() / 2;
    const auto contains = [&](size_t index) {
        return x >= itemCenter(index) - halfWidth && x < itemCenter(index) + halfWidth;
    };
    // Adjacent item frames overlap; the committed selection takes hit-test priority.
    if (selectedIndex_ && contains(*selectedIndex_)) {
        return selectedIndex_;
    }
    for (size_t i = 0; i < items_.size(); ++i) {
        if (contains(i)) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<size_t> TabBar::previewIndex() const {
    return tracking_ ? highlightedIndex_ : selectedIndex_;
}

void TabBar::layoutSubviews() {
    ensureSubviews();
    const auto barBounds = bounds();
    ipr::Rect frame = barBounds;
    if (traitCollection().userInterfaceIdiom == UserInterfaceIdiom::Phone) {
        // Default floating configuration has 21 pt outer margins.
        const double available = std::max(0.0, barBounds.size.width - 42);
        const double width = items_.size() > 3 ? available : std::min(available, 16 + 86.0 * items_.size());
        frame = {barBounds.origin.x + (barBounds.size.width - width) / 2, barBounds.origin.y, width, 62};
    }
    itemPlatterView_->setFrame(frame);
    const auto rect = itemPlatterView_->bounds();
    itemPlatterView_->layer()->setCornerRadius(std::min(rect.size.width, rect.size.height) / 2);
    itemPlatterView_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    glassGroupView_->setFrame(barBounds);
    glassGroupView_->setBounds(barBounds);
    updatePlatterGlass();
    contentView_->setFrame(rect);
    selectionLensView_->setFrame(rect);
    const double width = itemWidth();
    std::vector<ipr::Rect> frames;
    for (size_t i = 0; i < buttons_.size(); ++i) {
        const ipr::Rect local{
            itemCenter(i) - frame.origin.x - width / 2, 4, width, std::max(0.0, rect.size.height - 8)
        };
        frames.push_back(local);
    }
    contentView_->layoutItems(frames);
    if (!configured_ || layoutBounds_ != frame) {
        configured_ = true;
        layoutBounds_ = frame;
        cancelSelection(false);
        targetX_ = selectedIndex_ ? itemCenter(*selectedIndex_) : 0;
        resetMotion();
    }
    updateMaterial();
}

void TabBar::updatePlatterGlass() {
    glassGroupView_->setResolvedGlass(
        detail::glass::GlassMaterialProvider::resolve(
            {detail::glass::GlassVariant::Regular,
             itemPlatterView_->bounds().size,
             traitCollection().userInterfaceStyle,
             std::nullopt,
             traitCollection().displayScale}
        )
    );
}

void TabBar::resetMotion() {
    releaseLensWhenNearTarget_ = false;
    position_ = targetX_;
    positionVelocity_ = 0;
    if (selectionLensView_) {
        selectionLensView_->forceUnliftWithoutAnimations();
    }
    animationTime_.reset();
}

void TabBar::didMoveToWindow() {
    cancelSelection(false);
    if (selectionGesture_) {
        if (auto owner = selectionGesture_->view()) {
            owner->removeGestureRecognizer(selectionGesture_);
        }
        selectionGesture_.reset();
    }
    bindGesture();
}

void TabBar::bindGesture() {
    if (selectionGesture_ || !window() || items_.empty()) {
        return;
    }
    auto self = std::static_pointer_cast<TabBar>(shared_from_this());
    std::weak_ptr<TabBar> weak = self;
    auto gesture = std::make_shared<ContinuousSelectionGestureRecognizer>();
    gesture->setAllowableMovement({0, 0});
    gesture->setCancelsTouchesInView(false);
    auto delegate = std::make_shared<SelectionDelegate>();
    delegate->accepts_ = [weak](const Touch &touch) {
        auto bar = weak.lock();
        return bar && bar->acceptsTouch(touch);
    };
    gestureDelegate_ = delegate;
    gesture->setDelegate(delegate);
    gesture->addTarget(self, &TabBar::handleSelection);
    selectionGesture_ = gesture;
    addGestureRecognizer(gesture);
}

bool TabBar::acceptsTouch(const Touch &touch) const {
    auto target = touch.view();
    const auto self = std::const_pointer_cast<View>(shared_from_this());
    if (!target || !target->isDescendantOfView(self) || touch.window() != window() || !selectedIndex_) {
        return false;
    }
    const auto local = touch.locationInView(itemPlatterView_);
    const auto point = local ? std::optional(layoutLocation(*local)) : std::nullopt;
    if (!point || !pointInside(*point)) {
        return false;
    }
    const auto index = itemAtPosition(point->x);
    return index && items_[*index].enabled;
}

void TabBar::requestLensRelease() {
    releaseLensWhenNearTarget_ = selectionLensView_ && selectionLensView_->isLifted();
    if (releaseLensWhenNearTarget_ && std::abs(position_ - targetX_) < 8) {
        releaseLensWhenNearTarget_ = false;
        selectionLensView_->setLifted(false);
    }
}

void TabBar::cancelSelection(bool animated) {
    tracking_ = false;
    highlightedIndex_.reset();
    selectionAnchor_ = 0.5;
    shouldReselect_ = false;
    if (animated) {
        requestLensRelease();
    }
    targetX_ = selectedIndex_ ? itemCenter(*selectedIndex_) : 0;
    if (!animated) {
        resetMotion();
    } else {
        setNeedsAnimationUpdate();
    }
    updateMaterial();
}

void TabBar::handleSelection(ContinuousSelectionGestureRecognizer &recognizer) {
    const auto gesture =
        std::static_pointer_cast<ContinuousSelectionGestureRecognizer>(recognizer.shared_from_this());
    if (gesture != selectionGesture_) {
        return;
    }
    const auto state = gesture->state();
    if (state == GestureState::Cancelled || state == GestureState::Failed) {
        cancelSelection(true);
        return;
    }
    const auto local = gesture->locationInView(itemPlatterView_);
    const auto point = local ? std::optional(layoutLocation(*local)) : std::nullopt;
    if (!point || !selectedIndex_) {
        cancelSelection(true);
        return;
    }
    if (state == GestureState::Began) {
        highlightedIndex_ = itemAtPosition(point->x);
        if (!highlightedIndex_ || !items_[*highlightedIndex_].enabled) {
            return;
        }
        selectionInitialX_ = point->x;
        selectionAnchor_ =
            itemWidth() > 0 ? (point->x - itemCenter(*highlightedIndex_)) / itemWidth() + 0.5 : 0.5;
        shouldReselect_ = true;
        tracking_ = true;
        releaseLensWhenNearTarget_ = false;
        if (!hasPendingAnimations()) {
            animationTime_.reset();
        }
        selectionLensView_->setLifted(true);
    }
    if (!tracking_) {
        return;
    }
    if (const auto index = itemAtPosition(point->x)) {
        highlightedIndex_ = index;
    }
    if (state == GestureState::Changed && std::abs(point->x - selectionInitialX_) >= 4) {
        shouldReselect_ = false;
    }
    // Preserve the contact's relative position within the initially touched item.
    // Moving beyond the row retains the last highlighted item rather than choosing a neighbor.
    const double width = itemWidth();
    const double minimum = platterFrame().origin.x + width / 2;
    const double maximum = std::max(minimum, platterFrame().origin.x + platterFrame().size.width - width / 2);
    targetX_ = std::clamp(point->x + (0.5 - selectionAnchor_) * width, minimum, maximum);
    setNeedsAnimationUpdate();
    if (state != GestureState::Ended) {
        return;
    }
    const auto index = highlightedIndex_;
    if (!index || !items_[*index].enabled || (index == selectedIndex_ && !shouldReselect_)) {
        cancelSelection(true);
        return;
    }
    const auto revision = itemsRevision_;
    const auto owner = window();
    auto delegate = delegate_.lock();
    const bool allowed = index && (!delegate || delegate->shouldSelectItem(*this, *index));
    if (revision != itemsRevision_ || gesture != selectionGesture_ || owner != window()) {
        return;
    }
    tracking_ = false;
    highlightedIndex_.reset();
    selectionAnchor_ = 0.5;
    shouldReselect_ = false;
    requestLensRelease();
    if (!allowed) {
        cancelSelection(true);
        return;
    }
    selectedIndex_ = index;
    targetX_ = itemCenter(*index);
    synchronizeSelection();
    const auto callback = selectionChanged_;
    if (delegate) {
        delegate->didSelectItem(*this, *index);
    }
    if (callback && revision == itemsRevision_ && selectedIndex_ == index) {
        callback(std::static_pointer_cast<TabBar>(shared_from_this()), *index);
    }
}

void TabBar::updateMaterial() {
    if (!configured_ || !selectedIndex_) {
        return;
    }
    const double height = std::max(0.0, itemPlatterView_->bounds().size.height - 8);
    selectionLensView_->setLensGeometry(
        {position_ - platterFrame().origin.x, platterFrame().size.height / 2},
        {itemWidth(), height},
        {itemWidth() + 16, height + 16}
    );
}

void TabBar::synchronizeLensContent() {
    if (!configured_ || !selectedIndex_) {
        return;
    }
    contentView_->updateSelection(std::clamp(selectionLensView_->expansionProgress(), 0.0, 1.0));
    lensRect_ = selectionLensView_->projectedLensRect();
    lensRect_.origin.x += platterFrame().origin.x;
    lensRect_.origin.y += platterFrame().origin.y;
}

FlexUpdate TabBar::flexOutput() const {
    return selectionLensView_ ? selectionLensView_->flexOutput() : FlexUpdate{};
}

bool TabBar::advanceAnimations(double timestamp) {
    if (!selectedIndex_ || !window()) {
        resetMotion();
        return false;
    }
    if (!animationTime_) {
        animationTime_ = timestamp;
    }
    const double dt = timestamp - *animationTime_;
    if (dt < 0) {
        return true;
    }
    animationTime_ = timestamp;
    const bool changed = selectionGesture_ && selectionGesture_->state() == GestureState::Changed;
    Spring::fromResponse(changed ? 0.2 : 0.4, 0.85).update(position_, positionVelocity_, targetX_, dt);
    if (releaseLensWhenNearTarget_) {
        requestLensRelease();
    }
    const bool settled =
        !tracking_ && std::abs(position_ - targetX_) < 0.001 && std::abs(positionVelocity_) < 0.001;
    if (settled) {
        position_ = targetX_;
        positionVelocity_ = 0;
        animationTime_.reset();
    }
    updateMaterial();
    return !settled;
}
} // namespace uiui
