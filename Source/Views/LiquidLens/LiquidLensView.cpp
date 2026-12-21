//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/LiquidLens/LiquidLensView.h"
#include "Source/Views/LiquidLens/Internal/MaterialUtilities.h"
#include "Source/Views/LiquidLens/Internal/MaterialView.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/EventDispatcher.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "Scene/PortalLayer.h"
#include "Scene/ShapeLayer.h"
#include "Scene/ShapeContent.h"
#include "Path/Path.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace uiui {
namespace {
struct ScalarSpring {
    double value_ = 0;
    double velocity_ = 0;
    double target_ = 0;
    Spring spring_ = Spring::fromResponse(0.25, 1);

    void retarget(double next, double response, double damping, double impulse) {
        const double frequency = 2 * std::numbers::pi / response;
        velocity_ += (next - target_) * frequency * frequency * impulse;
        target_ = next;
        spring_ = Spring::fromResponse(response, damping);
    }

    bool advance(double dt) {
        spring_.update(value_, velocity_, target_, dt);
        if (std::abs(value_ - target_) < 0.00001 && std::abs(velocity_) < 0.0001) {
            value_ = target_;
            velocity_ = 0;
            return false;
        }
        return true;
    }
};

class FlexDelegate final : public FlexInteractionDelegate {
    public:
    std::function<void()> update_;

    bool shouldBeginAtPoint(const FlexInteraction &, ipr::Point) override {
        return false;
    }

    void didIssueUpdate(const FlexInteraction &, const FlexUpdate &) override {
        if (update_) {
            update_();
        }
    }
};
} // namespace

struct LiquidLensView::Storage {
    LiquidLensStyle style_;
    std::optional<Color> restingBackgroundColor_;
    std::optional<LiquidLensRestingShadow> restingShadow_;
    std::shared_ptr<detail::liquidLens::MaterialView> material_;
    std::shared_ptr<FlexInteraction> flex_ = std::make_shared<FlexInteraction>();
    std::shared_ptr<FlexDelegate> delegate_ = std::make_shared<FlexDelegate>();
    std::weak_ptr<ipr::Layer> content_;
    std::weak_ptr<View> container_;
    std::weak_ptr<ipr::Layer> cutoutContainer_;
    std::shared_ptr<ipr::Layer> cutout_;
    std::optional<ipr::Size> cutoutSize_;
    std::shared_ptr<ipr::PortalLayer> portal_ = std::make_shared<ipr::PortalLayer>();
    std::function<void()> geometryChanged_;
    ScalarSpring expansion_;
    ScalarSpring lift_;
    ipr::Point center_;
    ipr::Size restingSize_{37, 24};
    ipr::Size liftedSize_{58, 115.0 / 3};
    std::optional<ipr::Size> modelSize_;
    std::optional<double> timestamp_;
    // UIKit's liftTimestamp: the clock when the last animated lift was requested. Like UIKit's, it
    // is kept after the lowering.
    std::optional<double> liftTimestamp_;
    // UIKit's unliftDelayTimer: when it fires and the alongside animations the delayed lowering runs.
    std::optional<double> unliftDelayDeadline_;
    LiquidLensAlongsideAnimations unliftDelayAlongside_;
    bool lifted_ = false;
    bool warpsBelow_ = true;
};

LiquidLensView::LiquidLensView(LiquidLensStyle style) : storage_(std::make_unique<Storage>()) {
    storage_->style_ = style;
    setUserInteractionEnabled(false);
    layer()->setName("LiquidLens");
    auto &flex = storage_->flex_;
    flex->setPreferredActivationMode(FlexActivationMode::Manual);
    flex->setPreferredFlexSources(FlexSources::Movement);
    flex->setPreferredVariant(FlexVariant::LiquidLens);
    flex->setGlowEnabled(false);
    flex->setLiftEnabled(false);
}

LiquidLensView::~LiquidLensView() {
    storage_->portal_->removeFromSuperlayer();
    if (storage_->cutout_) {
        storage_->cutout_->removeFromSuperlayer();
    }
}

void LiquidLensView::ensureMaterial() {
    auto &s = *storage_;
    if (s.material_) {
        return;
    }
    s.material_ = std::make_shared<detail::liquidLens::MaterialView>();
    s.material_->setSelectedContent(s.content_.lock());
    s.material_->setRestingBackgroundColor(s.restingBackgroundColor_);
    s.material_->setRestingShadow(s.restingShadow_);
    addPrivateSubview(s.material_);
    std::weak_ptr<LiquidLensView> weak = std::static_pointer_cast<LiquidLensView>(shared_from_this());
    s.delegate_->update_ = [weak] {
        if (auto lens = weak.lock()) {
            lens->updateMaterial();
        }
    };
    s.flex_->setDelegate(s.delegate_);
    s.material_->addInteraction(s.flex_);
    s.portal_->setName("LiquidLensLiftPortal");
    s.portal_->setMatchesPosition(true);
    s.portal_->setMatchesTransform(true);
    s.portal_->setAllowsBackdropGroups(true);
    s.portal_->setHidesSourceLayerInOtherPortals(true);
    s.portal_->setSourceLayer(s.material_->materialLayer());
}

void LiquidLensView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    setNeedsLayout();
}

// The slider recipe's (style 0) ring shadow and shadow follow the lens's tint (GlassMaterialProvider's
// controlTint), which its material view inherits.
void LiquidLensView::tintColorDidChange() {
    View::tintColorDidChange();
    updateMaterial();
}

void LiquidLensView::setLensGeometry(ipr::Point center, ipr::Size restingSize, ipr::Size liftedSize) {
    const auto valid = [](ipr::Size size) {
        return std::isfinite(size.width) && std::isfinite(size.height) && size.width >= 0 && size.height >= 0;
    };
    if (!std::isfinite(center.x) || !std::isfinite(center.y) || !valid(restingSize) || !valid(liftedSize)) {
        throw std::invalid_argument("Lens geometry must be finite and nonnegative");
    }
    auto &s = *storage_;
    s.center_ = center;
    s.restingSize_ = restingSize;
    s.liftedSize_ = liftedSize;
    ensureMaterial();
    updateMaterial();
}

void LiquidLensView::setModelSize(std::optional<ipr::Size> size) {
    storage_->modelSize_ = size;
    storage_->flex_->setModelSize(
        size.value_or(storage_->lifted_ ? storage_->liftedSize_ : storage_->restingSize_)
    );
}

LiquidLensSpring LiquidLensView::geometrySpring(bool lifted) const {
    if (storage_->style_ == LiquidLensStyle::Small) {
        return lifted ? LiquidLensSpring{0.27, 0.625, 0.032} : LiquidLensSpring{0.5, 0.7, 0.016};
    }
    return {0.25, 1, 0};
}

void LiquidLensView::retarget(bool lifted) {
    auto &s = *storage_;
    s.lifted_ = lifted;
    const auto spring = geometrySpring(lifted);
    s.expansion_.retarget(lifted ? 1 : 0, spring.response, spring.dampingRatio, spring.retargetImpulse);
    // Lowering animates the material separately with response.4, damping 1.
    s.lift_.retarget(
        lifted ? 1 : 0,
        lifted ? spring.response : 0.4,
        lifted ? spring.dampingRatio : 1,
        lifted ? spring.retargetImpulse : 0
    );
    if (lifted) {
        s.flex_->activateIfPermitted();
    }
}

void LiquidLensView::setLifted(bool lifted, bool animated, LiquidLensAlongsideAnimations alongside) {
    ensureMaterial();
    auto &s = *storage_;
    if (lifted == s.lifted_) {
        // The current state: only the alongside animations run, in the caller's context. A pending
        // delayed lowering is left in place.
        if (alongside) {
            alongside(std::nullopt);
        }
        return;
    }
    // The unliftDelayTimer is invalidated.
    s.unliftDelayDeadline_.reset();
    s.unliftDelayAlongside_ = {};
    if (animated && detail::ViewAnimationState::areAnimationsEnabled()) {
        // UIKit reads the wall clock (Foundation's Date.timeIntervalSinceReferenceDate) when the request
        // is made: an animated lift records liftTimestamp, and an animated lowering within the variant's
        // lensHangTime times UIAnimationDragCoefficient (1) of it schedules a nonrepeating timer for the
        // remainder (+scheduledTimerWithTimeInterval:repeats: block:), whose block lowers the lens with
        // the latest alongside animations.
        const auto now = currentTime();
        if (lifted) {
            s.liftTimestamp_ = now;
        } else if (s.liftTimestamp_ && now) {
            constexpr double lensHangTime = 0.22;
            const double remainder = lensHangTime - (*now - *s.liftTimestamp_);
            if (remainder > 0) {
                s.unliftDelayDeadline_ = *now + remainder;
                s.unliftDelayAlongside_ = std::move(alongside);
                setNeedsAnimationUpdate();
                return;
            }
        }
    }
    actuallySetLifted(lifted, animated, alongside);
}

std::optional<double> LiquidLensView::currentTime() const {
    const auto window = this->window();
    if (!window) {
        return std::nullopt;
    }
    // The host's clock while it handles an event or a display update; a scene without one uses the
    // time of the input or update being processed.
    if (const auto scene = window->windowScene()) {
        if (const auto now = scene->currentMediaTime()) {
            return now;
        }
    }
    return window->eventDispatcher()->currentTime();
}

void LiquidLensView::actuallySetLifted(
    bool lifted, bool animated, const LiquidLensAlongsideAnimations &alongside
) {
    auto &s = *storage_;
    if (!animated) {
        s.unliftDelayDeadline_.reset();
        s.unliftDelayAlongside_ = {};
        s.timestamp_.reset();
        retarget(lifted);
        s.expansion_.value_ = s.expansion_.target_;
        s.expansion_.velocity_ = 0;
        s.lift_.value_ = s.lift_.target_;
        s.lift_.velocity_ = 0;
        if (!lifted) {
            s.material_->removeInteraction(s.flex_);
            s.material_->addInteraction(s.flex_);
        }
        if (alongside) {
            alongside(std::nullopt);
        }
        updateMaterial();
        setNeedsAnimationUpdate();
        return;
    }
    retarget(lifted);
    if (alongside) {
        alongside(geometrySpring(lifted));
    }
    setNeedsAnimationUpdate();
}

bool LiquidLensView::isLifted() const {
    return storage_->lifted_;
}

double LiquidLensView::liftProgress() const {
    return storage_->lift_.value_;
}

double LiquidLensView::expansionProgress() const {
    return storage_->expansion_.value_;
}

FlexUpdate LiquidLensView::flexOutput() const {
    return storage_->flex_->currentUpdate();
}

std::shared_ptr<FlexInteraction> LiquidLensView::flexInteraction() const {
    return storage_->flex_;
}

ipr::Rect LiquidLensView::lensRect() const {
    const auto &s = *storage_;
    const double width = std::max(
        0.0, s.restingSize_.width + (s.liftedSize_.width - s.restingSize_.width) * s.expansion_.value_
    );
    const double height = std::max(
        0.0, s.restingSize_.height + (s.liftedSize_.height - s.restingSize_.height) * s.expansion_.value_
    );
    return {s.center_.x - width / 2, s.center_.y - height / 2, width, height};
}

ipr::Rect LiquidLensView::projectedLensRect() const {
    const auto rect = lensRect();
    const auto flex = flexOutput();
    const auto center = storage_->center_;
    const double width = rect.size.width * flex.scale.x;
    const double height = rect.size.height * flex.scale.y;
    return {
        center.x + flex.translation.x * flex.scale.x - width / 2,
        center.y + flex.translation.y * flex.scale.y - height / 2,
        width,
        height
    };
}

void LiquidLensView::setLiftedContent(const std::shared_ptr<ipr::Layer> &content) {
    storage_->content_ = content;
    ensureMaterial();
    storage_->material_->setSelectedContent(content);
    updateMaterial();
}

void LiquidLensView::setContentCutoutContainer(const std::shared_ptr<ipr::Layer> &container) {
    auto &s = *storage_;
    if (s.cutout_) {
        s.cutout_->removeFromSuperlayer();
    }
    s.cutoutContainer_ = container;
    if (container && !s.cutout_) {
        // A stretched solid image with a rounded clip: the cutout resizes with the lens every
        // frame, and a size-independent raster keeps it out of the atlas.
        s.cutout_ = std::make_shared<ipr::Layer>();
        s.cutout_->setContent(detail::liquidLens::solidContent({1, 1, 1, 1}));
        s.cutout_->setName("LiquidLensContentCutout");
        s.cutout_->setCompositingMode(ipr::CompositingMode::DestinationOut);
        s.cutout_->setCornerCurve(ipr::CornerCurve::Continuous);
        s.cutout_->setClipToBounds(true);
    }
    updateContentCutout();
}

void LiquidLensView::updateContentCutout() {
    auto &s = *storage_;
    if (!s.cutout_) {
        return;
    }
    const auto container = s.cutoutContainer_.lock();
    if (!container || isHidden() || !window()) {
        s.cutout_->removeFromSuperlayer();
        return;
    }
    const auto rect = lensRect();
    const auto projected = projectedLensRect();
    const auto flex = flexOutput();
    s.cutout_->setBounds({0, 0, rect.size.width, rect.size.height});
    s.cutout_->setPosition(
        {projected.origin.x + projected.size.width / 2, projected.origin.y + projected.size.height / 2}
    );
    s.cutout_->setTransform(ipr::Transform3D::scale(flex.scale.x, flex.scale.y));
    if (s.cutoutSize_ != rect.size) {
        s.cutout_->setCornerRadius(rect.size.height / 2);
        s.cutoutSize_ = rect.size;
    }
    if (s.cutout_->superlayer() != container.get()) {
        container->addSublayer(s.cutout_);
    }
}

void LiquidLensView::setRestingBackgroundColor(std::optional<Color> color) {
    storage_->restingBackgroundColor_ = color;
    if (storage_->material_) {
        storage_->material_->setRestingBackgroundColor(std::move(color));
        updateMaterial();
    }
}

// The color set, not the resolved default.
std::optional<Color> LiquidLensView::restingBackgroundColor() const {
    return storage_->restingBackgroundColor_;
}

void LiquidLensView::setRestingShadow(std::optional<LiquidLensRestingShadow> shadow) {
    storage_->restingShadow_ = shadow;
    if (storage_->material_) {
        storage_->material_->setRestingShadow(std::move(shadow));
        updateMaterial();
    }
}

std::optional<LiquidLensRestingShadow> LiquidLensView::restingShadow() const {
    return storage_->restingShadow_;
}

void LiquidLensView::setWarpsContentBelow(bool enabled) {
    storage_->warpsBelow_ = enabled;
    updateMaterial();
}

bool LiquidLensView::warpsContentBelow() const {
    return storage_->warpsBelow_;
}

void LiquidLensView::setLiftedContainerView(const std::shared_ptr<View> &container) {
    if (container && container->isDescendantOfView(shared_from_this())) {
        throw std::invalid_argument("A lifted container cannot be inside its lens");
    }
    storage_->container_ = container;
    updatePortal();
}

void LiquidLensView::updatePortal() {
    auto &s = *storage_;
    if (!s.material_) {
        return;
    }
    auto container = s.container_.lock();
    if (!container) {
        container = window();
    }
    bool visible = true;
    for (auto view = shared_from_this(); view; view = view->superview()) {
        visible = visible && !view->isHidden();
    }
    const double progress = std::clamp(4 * s.lift_.value_, 0.0, 1.0);
    if (!container || !visible || progress == 0 || !window() || container->window() != window()) {
        s.portal_->removeFromSuperlayer();
        s.material_->setPortalProgress(0);
        return;
    }
    const auto size = s.material_->bounds().size;
    s.portal_->setFrame({0, 0, size.width, size.height});
    s.portal_->setOpacity(progress);
    if (s.portal_->superlayer() != container->layer().get()) {
        container->layer()->addSublayer(s.portal_);
    }
    s.material_->setPortalProgress(progress);
}

void LiquidLensView::setClipsWarpsToField(bool clips) {
    ensureMaterial();
    storage_->material_->setClipsWarpsToField(clips);
}

void LiquidLensView::setRetainsLocalPortal(bool retains) {
    ensureMaterial();
    storage_->material_->setRetainsLocalPortal(retains);
}

void LiquidLensView::setGeometryChanged(std::function<void()> callback) {
    storage_->geometryChanged_ = std::move(callback);
}

void LiquidLensView::updateMaterial() {
    auto &s = *storage_;
    if (!s.material_) {
        return;
    }
    const auto rect = lensRect();
    s.flex_->setModelSize(s.modelSize_.value_or(s.lifted_ ? s.liftedSize_ : s.restingSize_));
    s.material_->setBounds({0, 0, rect.size.width, rect.size.height});
    s.material_->setCenter(s.center_);
    s.material_->update(
        rect,
        s.lift_.value_,
        s.expansion_.value_,
        flexOutput(),
        s.style_ == LiquidLensStyle::Small,
        s.warpsBelow_
    );
    updatePortal();
    updateContentCutout();
    const auto callback = s.geometryChanged_;
    if (callback) {
        callback();
    }
}

bool LiquidLensView::advanceAnimations(double timestamp) {
    auto &s = *storage_;
    for (auto ancestor = superview(); ancestor; ancestor = ancestor->superview()) {
        if (ancestor->isHidden()) {
            const auto flex = flexOutput();
            if (s.lifted_ || s.unliftDelayDeadline_ || s.expansion_.value_ != 0 || s.lift_.value_ != 0 ||
                flex.scale != ipr::Point{1, 1} || flex.translation != ipr::Point{}) {
                forceUnliftWithoutAnimations();
            }
            return false;
        }
    }
    if (!std::isfinite(timestamp) || (s.timestamp_ && timestamp < *s.timestamp_)) {
        return true;
    }
    const double dt = s.timestamp_ ? timestamp - *s.timestamp_ : 0;
    s.timestamp_ = timestamp;
    // The unliftDelayTimer fires once the clock reaches its deadline. The springs advance to the
    // deadline before the lowering retargets them, so sparse display updates do not apply the new
    // target to the entire elapsed interval.
    double beforeRelease = dt;
    const auto now = currentTime();
    const bool release = s.unliftDelayDeadline_ && now && *now >= *s.unliftDelayDeadline_;
    if (release) {
        beforeRelease = std::clamp(*s.unliftDelayDeadline_ - (timestamp - dt), 0.0, dt);
    }
    bool expansionPending = s.expansion_.advance(beforeRelease);
    bool liftPending = s.lift_.advance(beforeRelease);
    if (release) {
        // The timer block lowers the lens with the latest alongside animations, in the unlift spring.
        s.unliftDelayDeadline_.reset();
        const auto alongside = std::exchange(s.unliftDelayAlongside_, {});
        actuallySetLifted(false, true, alongside);
        expansionPending = s.expansion_.advance(dt - beforeRelease);
        liftPending = s.lift_.advance(dt - beforeRelease);
    }
    if (!s.lifted_ && !expansionPending && !liftPending) {
        s.flex_->deactivate();
        s.timestamp_.reset();
    }
    updateMaterial();
    return s.lifted_ || expansionPending || liftPending || s.unliftDelayDeadline_;
}

void LiquidLensView::forceUnliftWithoutAnimations() {
    ensureMaterial();
    actuallySetLifted(false, false, {});
}

void LiquidLensView::didMoveToWindow() {
    if (storage_->material_) {
        forceUnliftWithoutAnimations();
    }
}

void LiquidLensView::setHidden(bool hidden) {
    View::setHidden(hidden);
    updateContentCutout();
    if (hidden && storage_->material_) {
        forceUnliftWithoutAnimations();
    }
}

void LiquidLensView::updatePrivateSubviewGeometry(ipr::Rect) {}

void LiquidLensView::layoutSubviews() {
    ensureMaterial();
    updateMaterial();
}
} // namespace uiui
