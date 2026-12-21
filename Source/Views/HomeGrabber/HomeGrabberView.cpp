//
//  Created by ktiays on 2026/11/15.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/HomeGrabber/HomeGrabberView.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/Timer/Timer.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include "UiUi/Interactions/PointerInteraction/PointerEffect.h"
#include "UiUi/Interactions/PointerInteraction/PointerInteraction.h"
#include "UiUi/Interactions/PointerInteraction/PointerRegion.h"
#include "UiUi/Interactions/PointerInteraction/PointerShape.h"
#include "UiUi/Interactions/PointerInteraction/PointerStyle.h"
#include "UiUi/Interactions/TargetedPreview/TargetedPreview.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace uiui {
namespace {

// SBFHomeGrabberSettings coverSheetHomeAffordanceCursorEdgeInsets = {-4, -7, -4, -7}.
constexpr double kPointerCapsuleHorizontalOutset = 7.0;
constexpr double kPointerCapsuleVerticalOutset = 4.0;
constexpr double kBottomEdgeRevealBandHeight = 20.0;
constexpr double kBottomEdgeRevealMinUpwardTranslation = 8.0;

UserInterfaceIdiom resolvedIdiom(UserInterfaceIdiom traitIdiom, ipr::Size referenceSize) {
    if (traitIdiom != UserInterfaceIdiom::Unspecified) {
        return traitIdiom;
    }
    return std::min(referenceSize.width, referenceSize.height) >= 700.0 ? UserInterfaceIdiom::Pad
                                                                        : UserInterfaceIdiom::Phone;
}

bool rectContainsPoint(ipr::Rect rect, ipr::Point point) {
    return point.x >= rect.origin.x && point.x <= rect.origin.x + rect.size.width &&
           point.y >= rect.origin.y && point.y <= rect.origin.y + rect.size.height;
}

} // namespace

class HomeGrabberView::GestureDelegate final : public GestureRecognizerDelegate {
    public:
    bool shouldRecognizeSimultaneously(const GestureRecognizer &, const GestureRecognizer &) override {
        return true;
    }

    bool canPrevent(const GestureRecognizer &, const GestureRecognizer &) override {
        return false;
    }

    bool canBePreventedBy(const GestureRecognizer &, const GestureRecognizer &) override {
        return false;
    }
};

class HomeGrabberView::PointerDelegate final : public PointerInteractionDelegate {
    public:
    explicit PointerDelegate(std::weak_ptr<HomeGrabberView> owner) : owner_(std::move(owner)) {}

    // Activates only when not hidden, edge protect is off, and `request.location` lies inside
    // _pointerInteractionHitTestRect.
    std::shared_ptr<PointerRegion> regionForRequest(
        PointerInteraction &, const PointerRegionRequest &request, const std::shared_ptr<PointerRegion> &
    ) override {
        const auto grabber = owner_.lock();
        if (!grabber || grabber->isHidden() || grabber->isEdgeProtectEnabled()) {
            return nullptr;
        }
        const ipr::Rect regionRect = grabber->pointerInteractionHitTestRect(grabber->bounds());
        if (!rectContainsPoint(regionRect, request.location)) {
            return nullptr;
        }
        return PointerRegion::regionWithRect(regionRect, "HomeGrabber");
    }

    // Lifts _homeAffordanceView with a capsule pointer shape outset by (-7, -4) around the pill frame.
    std::optional<PointerStyle>
    styleForRegion(PointerInteraction &, const std::shared_ptr<PointerRegion> &) override {
        const auto grabber = owner_.lock();
        if (!grabber || !grabber->homeAffordanceView_ || grabber->isEdgeProtectEnabled()) {
            return std::nullopt;
        }
        grabber->layoutIfNeeded();
        const ipr::Rect pillFrame = grabber->homeAffordanceView_->bounds().size.width > 0.0
                                        ? ipr::Rect{
                                              grabber->homeAffordanceView_->center().x -
                                                  grabber->homeAffordanceView_->bounds().size.width * 0.5,
                                              grabber->homeAffordanceView_->center().y -
                                                  grabber->homeAffordanceView_->bounds().size.height * 0.5,
                                              grabber->homeAffordanceView_->bounds().size.width,
                                              grabber->homeAffordanceView_->bounds().size.height,
                                          }
                                        : grabber->grabberFrameForBounds(grabber->bounds());
        const ipr::Rect capsuleRect{
            pillFrame.origin.x - kPointerCapsuleHorizontalOutset,
            pillFrame.origin.y - kPointerCapsuleVerticalOutset,
            pillFrame.size.width + kPointerCapsuleHorizontalOutset * 2.0,
            pillFrame.size.height + kPointerCapsuleVerticalOutset * 2.0,
        };
        auto effect = PointerLiftEffect::effectWithPreview(TargetedPreview(grabber->homeAffordanceView_));
        return PointerStyle::styleWithEffect(
            std::move(effect), PointerShape::capsuleShapeWithRect(capsuleRect)
        );
    }

    // Entering the pointer region disables idle auto-hide and reveals the grabber.
    void willEnterRegion(
        PointerInteraction &, const std::shared_ptr<PointerRegion> &, PointerInteractionAnimator &
    ) override {
        if (const auto grabber = owner_.lock()) {
            grabber->pointerHovered_ = true;
            grabber->resetAutoHide();
        }
    }

    // Restarts the auto-hide timer when the pointer leaves the grabber's hit-test region.
    void willExitRegion(
        PointerInteraction &, const std::shared_ptr<PointerRegion> &, PointerInteractionAnimator &
    ) override {
        if (const auto grabber = owner_.lock()) {
            grabber->pointerHovered_ = false;
            grabber->scheduleAutoHideTimer();
        }
    }

    private:
    std::weak_ptr<HomeGrabberView> owner_;
};

// -[SBHomeGrabberView initWithFrame:settings:shouldEnableGestures:] and.
HomeGrabberView::HomeGrabberView()
    : homeAffordanceView_(std::make_shared<View>()), pillView_(std::make_shared<LumaDodgePillView>()) {
    layer()->setName("HomeGrabberView");
    setClipsToBounds(false);
    setShouldAdaptToMaterials(false);

    homeAffordanceView_->layer()->setName("HomeAffordanceView");
    homeAffordanceView_->setUserInteractionEnabled(false);
    homeAffordanceView_->setClipsToBounds(false);
    homeAffordanceView_->setShouldAdaptToMaterials(false);
    homeAffordanceView_->addSubview(pillView_);

    // Transitions between White and Black over lumaResponseDuration whenever the pill is visible.
    pillView_->setBackgroundLuminanceChangedHandler([this](LumaDodgePillView &) {
        if (presence_ == HomeGrabberPresence::Visible) {
            const double duration = window() ? pillView_->settings().lumaResponseDuration : 0.0;
            pillView_->setStyle(calculateStyle(), duration, AnimationCurve::Linear);
        }
    });
    pillView_->setStyle(calculateStyle(), 0.0);
    updateEffectiveSettings();
}

HomeGrabberView::HomeGrabberView(ipr::Rect frame) : HomeGrabberView() {
    layer()->setBounds({0.0, 0.0, frame.size.width, frame.size.height});
    layer()->setPosition({frame.origin.x + frame.size.width * 0.5, frame.origin.y + frame.size.height * 0.5});
    updateEffectiveSettings();
    setNeedsLayout();
}

HomeGrabberView::~HomeGrabberView() {
    cancelAutoHideTimer();
}

void HomeGrabberView::setAutoHides(bool autoHides) {
    if (autoHides_ == autoHides) {
        return;
    }
    autoHides_ = autoHides;
    updateAutoHideState();
}

void HomeGrabberView::updateAutoHideState() {
    if (!window()) {
        return;
    }
    if (!effectiveAutoHides()) {
        cancelAutoHideTimer();
        setPresence(HomeGrabberPresence::Visible, true);
        return;
    }
    if (pointerHovered_) {
        cancelAutoHideTimer();
        return;
    }
    if (presence_ == HomeGrabberPresence::Visible && !autoHideTimer_) {
        scheduleAutoHideTimer();
    }
}

void HomeGrabberView::setColorBias(LumaDodgePillBackgroundLuminance colorBias) {
    if (colorBias_ == colorBias) {
        return;
    }
    colorBias_ = colorBias;
    pillView_->setBackgroundLuminanceBias(colorBias_);
    if (presence_ == HomeGrabberPresence::Visible &&
        pillView_->backgroundLuminance() == LumaDodgePillBackgroundLuminance::Unknown) {
        pillView_->setStyle(calculateStyle(), 0.0);
    }
}

// -[SBHomeGrabberView setEdgeProtectEnabled:].
void HomeGrabberView::setEdgeProtectEnabled(bool enabled) {
    if (edgeProtectEnabled_ == enabled) {
        return;
    }
    edgeProtectEnabled_ = enabled;
    if (pointerInteraction_) {
        pointerInteraction_->invalidate();
    }
    if (presence_ == HomeGrabberPresence::Visible) {
        const double duration = window() ? pillView_->settings().edgeProtectTransitionDuration : 0.0;
        pillView_->setStyle(calculateStyle(), duration, AnimationCurve::Linear);
    }
}

void HomeGrabberView::setCustomSettings(std::optional<LumaDodgePillSettings> settings) {
    if (customSettings_ == settings) {
        return;
    }
    customSettings_ = std::move(settings);
    updateEffectiveSettings();
    setNeedsLayout();
}

// -[SBHomeGrabberView grabberFrameForBounds:].
ipr::Rect HomeGrabberView::grabberFrameForBounds(ipr::Rect bounds) const {
    const ipr::Size refSize = effectiveReferenceSize(bounds.size);
    const LumaDodgePillSettings settings =
        customSettings_ ? *customSettings_
                        : LumaDodgePillSettings::settingsForIdiom(
                              resolvedIdiom(traitCollection().userInterfaceIdiom, refSize), refSize
                          );
    const double longSide = std::max(refSize.width, refSize.height);
    const double shortSide = std::min(refSize.width, refSize.height);
    double pillWidth = settings.minWidth;
    if (longSide > shortSide && bounds.size.width > 0.0) {
        const double fraction =
            std::clamp((bounds.size.width - shortSide) / (longSide - shortSide), 0.0, 1.0);
        pillWidth = settings.minWidth + fraction * (settings.maxWidth - settings.minWidth);
    }
    const double pillHeight = settings.height;
    const double edgeSpacing = settings.edgeSpacing;
    const double scale = traitCollection().displayScale > 0.0 ? traitCollection().displayScale : 1.0;
    const double x = std::round(((bounds.size.width - pillWidth) * 0.5) * scale) / scale;
    const double y = std::round((bounds.size.height - edgeSpacing - pillHeight) * scale) / scale;
    return {x, y, pillWidth, pillHeight};
}

// Centered on effectiveHomeAffordanceViewFrame with hitTestOutsetSides (10 pt) on left/right and
// hitTestOutsetTop (10 pt) on top/bottom.
ipr::Rect HomeGrabberView::pointerInteractionHitTestRect(ipr::Rect bounds) const {
    const ipr::Rect pillFrame = grabberFrameForBounds(bounds);
    const double outset = pillView_->settings().edgeOutset;
    const double width = pillFrame.size.width + outset * 2.0;
    const double height = pillFrame.size.height + outset * 2.0;
    const double centerX = pillFrame.origin.x + pillFrame.size.width * 0.5;
    const double centerY = pillFrame.origin.y + pillFrame.size.height * 0.5;
    return {
        centerX - width * 0.5,
        centerY - height * 0.5,
        width,
        height,
    };
}

// -[SBHomeGrabberView standardHomeAffordanceHitTestRectOutsets] and.
ipr::Rect HomeGrabberView::interactiveRectForBounds(ipr::Rect bounds) const {
    const ipr::Rect pillFrame = grabberFrameForBounds(bounds);
    const double outset = pillView_->settings().edgeOutset;
    const double bottomOutset = std::max(outset, pillView_->suggestedEdgeSpacing());
    return {
        pillFrame.origin.x - outset,
        pillFrame.origin.y - outset,
        pillFrame.size.width + outset * 2.0,
        pillFrame.size.height + outset + bottomOutset,
    };
}

// -[SBHomeGrabberView resetAutoHide].
void HomeGrabberView::resetAutoHide() {
    setPresence(HomeGrabberPresence::Visible, window() != nullptr);
    if (pointerHovered_) {
        cancelAutoHideTimer();
    } else if (window()) {
        scheduleAutoHideTimer();
    }
}

// SBHomeAffordanceInteractionManager _revealTapRecognized: / _revealEdgePanRecognized:
void HomeGrabberView::observeSceneTouches(const TouchesFrame &frame) {
    if (isHidden() || !isUserInteractionEnabled()) {
        bottomEdgeTouchOrigins_.clear();
        return;
    }
    const ipr::Rect viewBounds = bounds();
    const ipr::Rect hitRect = interactiveRectForBounds(viewBounds);
    const double bottomBandMinY = viewBounds.size.height - kBottomEdgeRevealBandHeight;

    std::set<uint64_t> activeIdentifiers;
    for (const auto &contact : frame.contacts) {
        activeIdentifiers.insert(contact.identifier);
        switch (contact.phase) {
            case PointerPhase::Began: {
                if (presence_ == HomeGrabberPresence::Hidden &&
                    rectContainsPoint(hitRect, contact.location)) {
                    resetAutoHide();
                }
                if (contact.location.x >= viewBounds.origin.x &&
                    contact.location.x <= viewBounds.origin.x + viewBounds.size.width &&
                    contact.location.y >= bottomBandMinY &&
                    contact.location.y <= viewBounds.origin.y + viewBounds.size.height) {
                    bottomEdgeTouchOrigins_[contact.identifier] = contact.location;
                } else {
                    bottomEdgeTouchOrigins_.erase(contact.identifier);
                }
                break;
            }
            case PointerPhase::Moved: {
                if (const auto it = bottomEdgeTouchOrigins_.find(contact.identifier);
                    it != bottomEdgeTouchOrigins_.end()) {
                    const double dx = contact.location.x - it->second.x;
                    const double dy = contact.location.y - it->second.y;
                    if (dy <= -kBottomEdgeRevealMinUpwardTranslation &&
                        std::abs(dx) <= std::abs(dy) * 1.5) {
                        bottomEdgeTouchOrigins_.erase(it);
                        resetAutoHide();
                    }
                }
                break;
            }
            case PointerPhase::Ended:
            case PointerPhase::Cancelled:
                bottomEdgeTouchOrigins_.erase(contact.identifier);
                break;
        }
    }
    std::erase_if(bottomEdgeTouchOrigins_, [&](const auto &entry) {
        return !activeIdentifiers.contains(entry.first);
    });
}

bool HomeGrabberView::pointInside(ipr::Point point) const {
    return rectContainsPoint(interactiveRectForBounds(bounds()), point);
}

std::shared_ptr<View> HomeGrabberView::hitTest(ipr::Point point) {
    if (!isUserInteractionEnabled() || isHidden() || alpha() <= 0.01) {
        return nullptr;
    }
    ensurePrepared();
    if (!pointInside(point)) {
        return nullptr;
    }
    return std::static_pointer_cast<View>(shared_from_this());
}

void HomeGrabberView::layoutSubviews() {
    View::layoutSubviews();
    ensurePrepared();
    updateEffectiveSettings();
    const ipr::Rect pillFrame = grabberFrameForBounds(bounds());
    homeAffordanceView_->setFrame(pillFrame);
    pillView_->setFrame({0.0, 0.0, pillFrame.size.width, pillFrame.size.height});
}

void HomeGrabberView::didMoveToWindow() {
    View::didMoveToWindow();
    if (!window()) {
        pointerHovered_ = false;
        bottomEdgeTouchOrigins_.clear();
        cancelAutoHideTimer();
        return;
    }
    ensurePrepared();
    updateEffectiveSettings();
    presence_ = HomeGrabberPresence::Visible;
    View::performWithoutAnimation([&] { homeAffordanceView_->setAlpha(1.0); });
    pillView_->setStyle(calculateStyle(), 0.0);
    scheduleAutoHideTimer();
    setNeedsLayout();
}

void HomeGrabberView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    const bool idiomChanged = previous.userInterfaceIdiom != traitCollection().userInterfaceIdiom;
    const bool scaleChanged = previous.displayScale != traitCollection().displayScale;
    const bool appearanceChanged = previous.hasDifferentColorAppearance(traitCollection());
    if (idiomChanged || scaleChanged) {
        updateEffectiveSettings();
        setNeedsLayout();
    }
    if (appearanceChanged && presence_ == HomeGrabberPresence::Visible &&
        pillView_->backgroundLuminance() == LumaDodgePillBackgroundLuminance::Unknown) {
        pillView_->setStyle(calculateStyle(), 0.0);
    }
    if (pointerInteraction_ && (idiomChanged || scaleChanged)) {
        pointerInteraction_->invalidate();
    }
}

void HomeGrabberView::ensurePrepared() {
    if (prepared_) {
        return;
    }
    const auto self = std::static_pointer_cast<HomeGrabberView>(Responder::weak_from_this().lock());
    if (!self) {
        return;
    }
    prepared_ = true;

    if (!homeAffordanceView_->superview()) {
        addSubview(homeAffordanceView_);
    }

    gestureDelegate_ = std::make_shared<GestureDelegate>();
    tapRecognizer_ = std::make_shared<TapGestureRecognizer>(1);
    tapRecognizer_->setCancelsTouchesInView(false);
    tapRecognizer_->setDelaysTouchesBegan(false);
    tapRecognizer_->setDelaysTouchesEnded(false);
    tapRecognizer_->setDelegate(gestureDelegate_);
    tapRecognizer_->addTarget(self, &HomeGrabberView::didTapGrabber);
    addGestureRecognizer(tapRecognizer_);

    pointerDelegate_ = std::make_shared<PointerDelegate>(self);
    pointerInteraction_ = std::make_shared<PointerInteraction>(pointerDelegate_);
    addInteraction(pointerInteraction_);
}

void HomeGrabberView::updateEffectiveSettings() {
    const ipr::Size refSize = effectiveReferenceSize(bounds().size);
    pillView_->setReferenceBounds(refSize);
    if (customSettings_) {
        pillView_->setSettings(*customSettings_);
        return;
    }
    const auto idiom = resolvedIdiom(traitCollection().userInterfaceIdiom, refSize);
    pillView_->setSettings(LumaDodgePillSettings::settingsForIdiom(idiom, refSize));
}

// Maps Light backdrop luminance to Black pill and Dark backdrop luminance to White pill; falls back to
// colorBias (or trait appearance before the first GPU luma sample arrives).
LumaDodgePillStyle HomeGrabberView::calculateLumaStyle() const {
    switch (pillView_->backgroundLuminance()) {
        case LumaDodgePillBackgroundLuminance::Dark:
            return LumaDodgePillStyle::White;
        case LumaDodgePillBackgroundLuminance::Light:
            return LumaDodgePillStyle::Black;
        case LumaDodgePillBackgroundLuminance::Unknown:
            break;
    }
    switch (colorBias_) {
        case LumaDodgePillBackgroundLuminance::Dark:
            return LumaDodgePillStyle::White;
        case LumaDodgePillBackgroundLuminance::Light:
            return LumaDodgePillStyle::Black;
        case LumaDodgePillBackgroundLuminance::Unknown:
            break;
    }
    return traitCollection().userInterfaceStyle == UserInterfaceStyle::Dark ? LumaDodgePillStyle::White
                                                                            : LumaDodgePillStyle::Black;
}

// Thin is selected exclusively when edgeProtectEnabled is active; otherwise uses _calculateLumaStyle.
LumaDodgePillStyle HomeGrabberView::calculateStyle() const {
    return edgeProtectEnabled_ ? LumaDodgePillStyle::Thin : calculateLumaStyle();
}

// -[SBHomeGrabberView _updatePresence:style:withAnimationSettings:] and.
void HomeGrabberView::setPresence(HomeGrabberPresence presence, bool animated) {
    const bool presenceChanged = presence_ != presence;
    presence_ = presence;

    if (presence == HomeGrabberPresence::Visible) {
        const LumaDodgePillStyle targetStyle = calculateStyle();
        const bool wakingFromHidden =
            outstandingVisibilityTransitions_ == 0 && homeAffordanceView_->alpha() <= 0.001;
        if (wakingFromHidden) {
            pillView_->setStyle(targetStyle, 0.0);
        } else if (pillView_->style() != targetStyle) {
            pillView_->setStyle(
                targetStyle,
                animated ? pillView_->settings().lumaResponseDuration : 0.0,
                AnimationCurve::Linear
            );
        }
        if (!presenceChanged && homeAffordanceView_->alpha() >= 0.999 &&
            outstandingVisibilityTransitions_ == 0) {
            return;
        }
        if (!animated || !window()) {
            View::performWithoutAnimation([&] { homeAffordanceView_->setAlpha(1.0); });
            return;
        }
        ++outstandingVisibilityTransitions_;
        const std::weak_ptr<HomeGrabberView> weakSelf =
            std::static_pointer_cast<HomeGrabberView>(Responder::weak_from_this().lock());
        View::animate(
            pillView_->settings().unhideDuration,
            0.0,
            AnimationOptions(AnimationCurve::Linear, 1, false, true, true, true),
            [&] { homeAffordanceView_->setAlpha(1.0); },
            [weakSelf](bool) {
                if (const auto strong = weakSelf.lock()) {
                    if (strong->outstandingVisibilityTransitions_ > 0) {
                        --strong->outstandingVisibilityTransitions_;
                    }
                }
            }
        );
        return;
    }

    if (!presenceChanged && homeAffordanceView_->alpha() <= 0.001 &&
        outstandingVisibilityTransitions_ == 0) {
        return;
    }
    if (!animated || !window()) {
        View::performWithoutAnimation([&] { homeAffordanceView_->setAlpha(0.0); });
        pillView_->setStyle(LumaDodgePillStyle::None, 0.0);
        pillView_->resetBackgroundLuminanceHysteresis();
        return;
    }
    ++outstandingVisibilityTransitions_;
    const std::weak_ptr<HomeGrabberView> weakSelf =
        std::static_pointer_cast<HomeGrabberView>(Responder::weak_from_this().lock());
    View::animate(
        pillView_->settings().hideDuration,
        0.0,
        AnimationOptions(AnimationCurve::Linear, 1, false, true, true, true),
        [&] { homeAffordanceView_->setAlpha(0.0); },
        [weakSelf](bool) {
            const auto strong = weakSelf.lock();
            if (!strong) {
                return;
            }
            if (strong->outstandingVisibilityTransitions_ > 0) {
                --strong->outstandingVisibilityTransitions_;
            }
            // SBFHomeGrabberSettings.removeViewOnHide: once fully hidden, disable the pill's backdrop
            // capture and GPU luma tracking until revealed again.
            if (strong->outstandingVisibilityTransitions_ == 0 &&
                strong->presence_ == HomeGrabberPresence::Hidden &&
                strong->homeAffordanceView_->alpha() <= 0.001) {
                strong->pillView_->setStyle(LumaDodgePillStyle::None, 0.0);
                strong->pillView_->resetBackgroundLuminanceHysteresis();
            }
        }
    );
}

bool HomeGrabberView::effectiveAutoHides() const {
    if (autoHides_) {
        return true;
    }
    if (const auto win = window()) {
        if (const auto scene = win->windowScene()) {
            return scene->prefersHomeIndicatorAutoHidden();
        }
    }
    return false;
}

void HomeGrabberView::scheduleAutoHideTimer() {
    cancelAutoHideTimer();
    if (pointerHovered_ || !effectiveAutoHides()) {
        return;
    }
    const auto dispatcher = EventDispatcher::eventDispatcherForView(*this);
    if (!dispatcher) {
        return;
    }
    double delay = std::max(0.001, pillView_->settings().autoHideDelay);
    if (const auto win = window()) {
        if (const auto scene = win->windowScene()) {
            if (const auto mediaTime = scene->currentMediaTime();
                mediaTime && std::isfinite(*mediaTime) && *mediaTime > dispatcher->currentTime()) {
                delay += *mediaTime - dispatcher->currentTime();
            }
        }
    }
    const std::weak_ptr<HomeGrabberView> weakSelf =
        std::static_pointer_cast<HomeGrabberView>(Responder::weak_from_this().lock());
    if (weakSelf.expired()) {
        return;
    }
    autoHideTimer_ = Timer::create(delay, false, [weakSelf](Timer &) {
        if (const auto strong = weakSelf.lock()) {
            strong->autoHideTimerFired();
        }
    });
    dispatcher->addTimer(autoHideTimer_);
}

void HomeGrabberView::cancelAutoHideTimer() {
    if (autoHideTimer_) {
        autoHideTimer_->invalidate();
        autoHideTimer_.reset();
    }
}

void HomeGrabberView::autoHideTimerFired() {
    autoHideTimer_.reset();
    if (pointerHovered_ || !effectiveAutoHides()) {
        return;
    }
    setPresence(HomeGrabberPresence::Hidden, window() != nullptr);
}

// -[SBFHomeAffordanceView performHintAnimation].
void HomeGrabberView::didTapGrabber() {
    resetAutoHide();
    pillView_->bounce();
}

ipr::Size HomeGrabberView::effectiveReferenceSize(ipr::Size fallbackSize) const {
    if (const auto win = window()) {
        const auto winSize = win->bounds().size;
        if (winSize.width > 0.0 && winSize.height > 0.0) {
            return winSize;
        }
    }
    if (pillView_ && pillView_->referenceBounds().width > 0.0 && pillView_->referenceBounds().height > 0.0 &&
        fallbackSize.width <= 0.0) {
        return pillView_->referenceBounds();
    }
    return fallbackSize;
}

} // namespace uiui
