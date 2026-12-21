//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/AnimationKit/LiquidMorphAnimation/LiquidMorphAnimation.h"
#include "Scene/BlurFilter.h"
#include "Scene/DisplacementMapFilter.h"
#include "Scene/SDFElementLayer.h"
#include "Scene/SDFLayer.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::animationKit {
namespace {
// Settling thresholds for blob animation channels: standard precision for positions, sizes, scales,
// content size, progress, and kick; decomposed components are skipped within 0.001 of their model value.
constexpr double standardFloat = 0.001 * 0.001;
constexpr double componentEpsilon = 0.001;

double lerp(double a, double b, double t) {
    return a + (b - a) * t;
}

ipr::Point rectCenter(ipr::Rect rect) {
    return {rect.origin.x + rect.size.width / 2, rect.origin.y + rect.size.height / 2};
}

ipr::Rect centeredRect(ipr::Point center, ipr::Size size) {
    return {center.x - size.width / 2, center.y - size.height / 2, size.width, size.height};
}

double clampValue(double value, double low, double high) {
    if (value > high) {
        value = high;
    }
    if (value < low) {
        value = low;
    }
    return value;
}

double roundedCenter(double center, double side) {
    return std::round(center - side / 2) + side / 2;
}

// A blob's continuous rounded rectangle as an SDF element of the lensing field. The radius is at
// most half the shorter side.
void configureElement(ipr::SDFElementLayer &element, const MorphShape &shape) {
    const double width = std::max(0.0, shape.rect.size.width);
    const double height = std::max(0.0, shape.rect.size.height);
    element.setFrame({shape.rect.origin.x, shape.rect.origin.y, width, height});
    element.setCornerRadius(std::min(std::max(0.0, shape.cornerRadius), std::min(width, height) / 2));
    element.setCornerCurve(ipr::CornerCurve::Continuous);
}

// LensingSDFLayer's CASDFGlassDisplacementEffect: `height`, curvature 1.
ipr::SDFGlassDisplacementEffect lensingEffect(double height) {
    ipr::SDFGlassDisplacementEffect effect;
    effect.height = height;
    effect.curvature = 1;
    return effect;
}
} // namespace

LiquidMorphAnimation::LiquidMorphAnimation(
    std::shared_ptr<MorphAnimationContext> context, const MorphAnimationSettings &settings
)
    : context_(std::move(context)), settings_(settings), lensing_(std::make_shared<ipr::Layer>()),
      portalContainer_(std::make_shared<ipr::Layer>()), lensingField_(std::make_shared<ipr::SDFLayer>()) {
    // LiquidMorphAnimation.LensingLayer: [gaussianBlur, displacementMap] over a portal container
    // of both blobs, with LiquidMorphAnimation.LensingSDFLayer (a CASDFGlassDisplacementEffect of
    // the blobs' union) as the displacement map.
    lensing_->setName("LiquidMorphAnimation.LensingLayer");
    portalContainer_->setName("LiquidMorphAnimation.LensingPortalContainer");
    lensing_->addSublayer(portalContainer_);
    portalContainer_->addSublayer(groupBlob_.layer.layer());
    portalContainer_->addSublayer(menuBlob_.layer.layer());
    lensingField_->setName("LiquidMorphAnimation.LensingSDFLayer");
    lensingField_->setSmoothness(0);
    lensingField_->setCompositesInParent(false);
    for (int index = 0; index < 2; ++index) {
        auto element = std::make_shared<ipr::SDFElementLayer>();
        element->setGradientOvalization(0.5);
        element->setHitTestsAsFill(true);
        lensingField_->addSublayer(element);
        lensingElements_.push_back(element);
    }
    lensingField_->setEffect(lensingEffect(lensingHeight_.presented()));
    lensing_->addSublayer(lensingField_);
    lensingBlurFilter_ = std::make_shared<ipr::BlurFilter>();
    lensingDisplacement_ = std::make_shared<ipr::DisplacementMapFilter>();
    lensingDisplacement_->setMap(lensingField_);
    if (settings_.lensingEnabled) {
        lensing_->setFilters({lensingBlurFilter_, lensingDisplacement_});
    }
}

LiquidMorphAnimation::~LiquidMorphAnimation() = default;

void LiquidMorphAnimation::setContainerSize(ipr::Size size) {
    containerSize_ = size;
    updateLayers();
}

std::array<LiquidMorphAnimation::State, 6> LiquidMorphAnimation::states() const {
    const auto &rP = pivot_.frame;
    const auto &rS = collapsed_.frame;
    const auto &rL = expanded_.frame;
    const double W = rL.size.width;
    const double H = rL.size.height;
    const auto pivotCenter = rectCenter(rP);
    // C: the button's centre clamped into the group inset by half the button.
    const ipr::Point c{
        clampValue(
            pivotCenter.x, rS.origin.x + rP.size.width / 2, rS.origin.x + rS.size.width - rP.size.width / 2
        ),
        clampValue(
            pivotCenter.y, rS.origin.y + rP.size.height / 2, rS.origin.y + rS.size.height - rP.size.height / 2
        ),
    };
    const double m = std::min(rS.size.width, rS.size.height);
    const double s = rP.size.height * 0.5 / std::max(W, H);
    const double quarter = settings_.collapsedSourceRatio;
    // Q: a quarter of the way from the (unclamped) button centre to the menu's, inside the menu inset by m
    // / 8.
    const auto menuCenter = rectCenter(rL);
    const double inset = m * quarter * 0.5;
    const ipr::Point q{
        clampValue(
            lerp(pivotCenter.x, menuCenter.x, quarter),
            rL.origin.x + inset,
            rL.origin.x + rL.size.width - inset
        ),
        clampValue(
            lerp(pivotCenter.y, menuCenter.y, quarter),
            rL.origin.y + inset,
            rL.origin.y + rL.size.height - inset
        ),
    };
    std::array<State, 6> result;
    // The pivot item carries the glass group's view: the tracking derives the group's centre.
    result[static_cast<size_t>(StateName::Pivot)] = {
        StateName::Pivot,
        ItemKind::Pivot,
        {roundedCenter(c.x, W), roundedCenter(c.y, W)},
        {W, W},
        {s, s},
        W / 2,
        rP.size,
        rectCenter(rS),
    };
    result[static_cast<size_t>(StateName::Source)] = {
        StateName::Source,
        ItemKind::Group,
        rectCenter(rS),
        rS.size,
        {collapsed_.scale, collapsed_.scale},
        collapsed_.cornerRadius,
        rS.size,
        std::nullopt,
    };
    result[static_cast<size_t>(StateName::CollapsedSource)] = {
        StateName::CollapsedSource,
        ItemKind::Group,
        {roundedCenter(c.x, m), roundedCenter(c.y, m)},
        {m, m},
        {1, 1},
        m / 2,
        rS.size,
        std::nullopt,
    };
    result[static_cast<size_t>(StateName::Quarter)] = {
        StateName::Quarter,
        ItemKind::Pivot,
        {roundedCenter(q.x, m), roundedCenter(q.y, m)},
        {m, m},
        {quarter, quarter},
        m / 2,
        rP.size,
        std::nullopt,
    };
    result[static_cast<size_t>(StateName::Overrounded)] = {
        StateName::Overrounded,
        ItemKind::Menu,
        menuCenter,
        rL.size,
        {1, 1},
        W,
        rL.size,
        std::nullopt,
    };
    result[static_cast<size_t>(StateName::Menu)] = {
        StateName::Menu,
        ItemKind::Menu,
        menuCenter,
        rL.size,
        {1, 1},
        expanded_.cornerRadius,
        rL.size,
        std::nullopt,
    };
    return result;
}

LiquidMorphAnimation::Write LiquidMorphAnimation::stepWrite(const SpringParameters &parameters) const {
    return {Write::Kind::Animated, parameters.dampingRatio, parameters.response * settings_.speed};
}

void LiquidMorphAnimation::write(
    SpringAnimationState &channel, double value, const Write &how, double epsilon
) const {
    // An equal write asks for no action; a decomposed component is skipped within its epsilon.
    if (epsilon > 0 ? std::abs(channel.model() - value) <= epsilon : channel.model() == value) {
        return;
    }
    switch (how.kind) {
        case Write::Kind::Immediate:
            channel.reset(value);
            break;
        case Write::Kind::Animated:
            channel.setTarget(value, how.dampingRatio, how.response);
            break;
        case Write::Kind::RetargetOnly:
            channel.retargetKeepingSpring(value);
            break;
    }
}

void LiquidMorphAnimation::setUp(Blob &blob, const State &target) {
    blob.x.reset(target.center.x);
    blob.y.reset(target.center.y);
    blob.scaleX.reset(target.scale.x);
    blob.scaleY.reset(target.scale.y);
    blob.width.reset(target.size.width);
    blob.height.reset(target.size.height);
    blob.radius.reset(target.radius);
    blob.kickAmount.reset(0);
    blob.kickScale.reset(target.scale.y);
    blob.viewSize = target.size;
    blob.destinations.clear();
    Destination destination;
    destination.kind = target.kind;
    destination.itemSize = target.itemSize;
    destination.radius = target.radius;
    destination.progress.reset(1);
    blob.destinations.push_back(std::move(destination));
    blob.axis = MorphingAxis::None;
    blob.contentSizeChanged = false;
    blob.needsLayout = false;
    blob.items = {target.kind};
    blob.lastState = target;
    blob.lastWrite = {};
}

bool LiquidMorphAnimation::setViewSize(Blob &blob, ipr::Size size) {
    if (blob.viewSize == size) {
        return false;
    }
    blob.viewSize = size;
    return true;
}

MorphingAxis LiquidMorphAnimation::morphAxis(ipr::Size itemSize, ipr::Size bounds) const {
    const double dw = bounds.width != 0 ? std::abs(itemSize.width - bounds.width) / bounds.width : 0;
    const double dh = bounds.height != 0 ? std::abs(itemSize.height - bounds.height) / bounds.height : 0;
    return dh >= dw ? MorphingAxis::Width : MorphingAxis::Height;
}

void LiquidMorphAnimation::layout(Blob &blob, const Write &how) {
    blob.needsLayout = false;
    auto &top = blob.destinations.back();
    if (blob.contentSizeChanged) {
        blob.contentSizeChanged = false;
        if (blob.axis != MorphingAxis::None) {
            blob.axis = morphAxis(top.itemSize, {blob.width.presented(), blob.height.presented()});
        }
    }
    write(blob.radius, top.radius, how);
    write(blob.width, blob.viewSize.width, how);
    write(blob.height, blob.viewSize.height, how);
    for (auto &destination : blob.destinations) {
        write(destination.progress, &destination == &top ? 1.0 : 0.0, how);
    }
}

void LiquidMorphAnimation::animate(
    Blob &blob, const State &target, const Write &how, const std::optional<Write> &host
) {
    if (std::find(blob.items.begin(), blob.items.end(), target.kind) != blob.items.end()) {
        // Refresh an existing destination item and re-layout immediately inside the host's animation block.
        for (auto &destination : blob.destinations) {
            if (destination.kind == target.kind) {
                destination.itemSize = target.itemSize;
                destination.radius = target.radius;
            }
        }
        blob.contentSizeChanged = true;
        blob.needsLayout = true;
        if (host) {
            layout(blob, *host);
        }
    } else {
        blob.items.push_back(target.kind);
    }
    blob.lastState = target;
    blob.lastWrite = how;
    // The width block, then the height block.
    if (setViewSize(blob, {target.size.width, blob.viewSize.height}) || blob.needsLayout) {
        layout(blob, how);
    }
    if (setViewSize(blob, target.size) || blob.needsLayout) {
        layout(blob, how);
    }
    if (blob.axis == MorphingAxis::None && !blob.destinations.empty()) {
        blob.axis = morphAxis(target.itemSize, {blob.width.presented(), blob.height.presented()});
    }
    auto found =
        std::find_if(blob.destinations.begin(), blob.destinations.end(), [&](const Destination &destination) {
            return destination.kind == target.kind;
        });
    if (found == blob.destinations.end()) {
        Destination destination;
        destination.kind = target.kind;
        destination.itemSize = target.itemSize;
        destination.radius = target.radius;
        blob.destinations.push_back(std::move(destination));
    } else {
        auto destination = std::move(*found);
        blob.destinations.erase(found);
        destination.itemSize = target.itemSize;
        destination.radius = target.radius;
        blob.destinations.push_back(std::move(destination));
        blob.contentSizeChanged = true;
    }
    layout(blob, how);
    // The position blocks and the transform block, decomposed; kickScale follows the item's vertical
    // scale.
    write(blob.x, target.center.x, how, componentEpsilon);
    write(blob.y, target.center.y, how, componentEpsilon);
    write(blob.scaleX, target.scale.x, how, componentEpsilon);
    write(blob.scaleY, target.scale.y, how, componentEpsilon);
    write(blob.kickScale, target.scale.y, how);
}

void LiquidMorphAnimation::track(Blob &blob) {
    // A changed centre is written in a perform that only retargets; the unchanged component is skipped.
    if (!blob.lastState || !blob.lastState->trackedCenter) {
        return;
    }
    const auto center = *blob.lastState->trackedCenter;
    const Write retarget{Write::Kind::RetargetOnly};
    write(blob.x, center.x, retarget, componentEpsilon);
    write(blob.y, center.y, retarget, componentEpsilon);
}

double LiquidMorphAnimation::kickAmount(double base) const {
    const auto &s = settings_;
    const double t = std::clamp(
        (expanded_.frame.size.height - s.kickMinimumHeight) / s.kickHeightRange, s.kickMinimumFraction, 1.0
    );
    double anchor = expanded_.anchorY;
    if (anchor == 0.5) {
        anchor = std::clamp(
            (rectCenter(pivot_.frame).y - expanded_.frame.origin.y) /
                std::max(expanded_.frame.size.height, 1e-6),
            0.0,
            1.0
        );
    }
    return (anchor - (1 - anchor)) * (base * t);
}

void LiquidMorphAnimation::writeLensing(bool lensing) {
    const auto &s = settings_;
    const auto &small = collapsed_.frame.size;
    const auto &large = expanded_.frame.size;
    const double dimension =
        expanding_ ? std::min(large.width, large.height) : std::min(small.width, small.height);
    const double strength = lensing ? std::min(dimension / s.lensingDimensionReference, 1.0) : 0.0;
    const auto lensingWrite = stepWrite(
        lensing ? (expanding_ ? s.mainEjectSpring : s.mainAbsorbSpring)
                : (expanding_ ? s.lensingGrowReturnSpring : s.lensingShrinkReturnSpring)
    );
    write(lensingHeight_, s.lensingDisplacement * strength, lensingWrite);
    write(lensingAmount_, std::min(-s.lensingDisplacement * strength, s.lensingMinimumAmount), lensingWrite);
    const double blurOutScale = lerp(
        s.blurOutMaxScale, s.blurOutMinScale, std::clamp((expanded_.frame.size.height - 215) / 305, 0.0, 1.0)
    );
    const auto blurWrite = stepWrite(lensing ? s.blurInSpring : s.blurOutSpring);
    write(lensingBlur_, lensing ? s.lensingBlurRadius : 0.0, blurWrite);
    write(lensingScale_, lensing ? blurOutScale : 1.0, blurWrite);
}

void LiquidMorphAnimation::writeUnion(bool smooth) {
    // "Smooth on", then "Smooth off".
    const auto &s = settings_;
    write(
        unionRadius_,
        smooth ? s.unionGaussianRadius : 0.0,
        stepWrite(smooth ? s.unionRiseSpring : s.unionReturnSpring)
    );
}

const MorphItemCoordinator *LiquidMorphAnimation::coordinator(ItemKind kind) const {
    switch (kind) {
        case ItemKind::Pivot:
            return pivot_.coordinator.get();
        case ItemKind::Group:
            return collapsed_.coordinator.get();
        case ItemKind::Menu:
            return expanded_.coordinator.get();
    }
    return nullptr;
}

void LiquidMorphAnimation::configureHierarchy(ItemKind menuItem) {
    if (context_) {
        context_->configureMorphAnimationHierarchyIfNeeded(coordinator(menuItem));
    }
}

void LiquidMorphAnimation::configureReparentingView(ItemKind menuItem, ItemKind groupItem) {
    if (context_) {
        context_->configureReparentingView({coordinator(menuItem), coordinator(groupItem)});
    }
}

void LiquidMorphAnimation::schedule(double time, std::function<void()> action) {
    const auto position =
        std::upper_bound(steps_.begin(), steps_.end(), time, [](double value, const Step &step) {
            return value < step.time;
        });
    steps_.insert(position, {time, std::move(action)});
}

void LiquidMorphAnimation::morph(
    const MorphItem &collapsed,
    const MorphItem &expanded,
    const MorphPivot &pivot,
    bool expanding,
    std::optional<SpringParameters> hostSpring
) {
    const auto &s = settings_;
    const bool wasRunning = running_;
    const bool restarts = !running_ || expanding != expanding_;
    collapsed_ = collapsed;
    expanded_ = expanded;
    pivot_ = pivot;
    expanding_ = expanding;
    const auto all = states();
    const std::optional<Write> host =
        hostSpring ? std::optional<Write>(
                         Write{Write::Kind::Animated, hostSpring->dampingRatio, hostSpring->response}
                     )
                   : std::nullopt;
    if (!wasRunning) {
        // Fresh blobs take their first state without animation, and the lensing layers their
        // initial values.
        setUp(menuBlob_, state(all, expanding ? StateName::Pivot : StateName::Menu));
        setUp(groupBlob_, state(all, expanding ? StateName::Source : StateName::Quarter));
        lensingAmount_.reset(-0.001);
        lensingBlur_.reset(0);
        lensingHeight_.reset(20);
        lensingScale_.reset(1);
        unionRadius_.reset(0);
    }
    if (restarts) {
        // A new timeline replaces the running one: its pending steps never fire.
        time_ = 0;
        steps_.clear();
        if (expanding) {
            if (wasRunning) {
                // Re-anchor existing blobs to the source state using the liquid morph source spring.
                const auto source = stepWrite(s.liquidMorphSourceSpring);
                configureHierarchy(ItemKind::Pivot);
                animate(menuBlob_, state(all, StateName::Pivot), source, host);
                animate(groupBlob_, state(all, StateName::Source), source, host);
                configureReparentingView(ItemKind::Pivot, ItemKind::Group);
            }
            const auto collapsedSource = stepWrite(s.collapsedSourceSpring);
            configureHierarchy(ItemKind::Pivot);
            animate(menuBlob_, state(all, StateName::Pivot), collapsedSource, host);
            animate(groupBlob_, state(all, StateName::CollapsedSource), collapsedSource, host);
            configureReparentingView(ItemKind::Pivot, ItemKind::Group);
            const auto eject = stepWrite(s.mainEjectSpring);
            configureHierarchy(ItemKind::Menu);
            animate(menuBlob_, state(all, StateName::Overrounded), eject, host);
            animate(groupBlob_, state(all, StateName::Quarter), eject, host);
            configureReparentingView(ItemKind::Menu, ItemKind::Pivot);
            write(menuBlob_.kickAmount, kickAmount(s.menuKickBase), stepWrite(s.kickRiseSpring));
            schedule(s.fullyExpandedDelay * s.speed, [this] {
                const auto current = states();
                const auto eject = stepWrite(settings_.mainEjectSpring);
                configureHierarchy(ItemKind::Menu);
                animate(menuBlob_, state(current, StateName::Menu), eject, std::nullopt);
                animate(groupBlob_, state(current, StateName::Quarter), eject, std::nullopt);
                configureReparentingView(ItemKind::Menu, ItemKind::Pivot);
            });
            schedule(s.menuKickReturnDelay * s.speed, [this] {
                write(menuBlob_.kickAmount, 0, stepWrite(settings_.mainEjectSpring));
            });
        } else {
            // "Fully expanded" and "Source" both on the absorb spring.
            const auto absorb = stepWrite(s.mainAbsorbSpring);
            configureHierarchy(ItemKind::Menu);
            animate(menuBlob_, state(all, StateName::Menu), absorb, host);
            animate(groupBlob_, state(all, StateName::Quarter), absorb, host);
            configureReparentingView(ItemKind::Menu, ItemKind::Pivot);
            configureHierarchy(ItemKind::Pivot);
            animate(menuBlob_, state(all, StateName::Pivot), absorb, host);
            animate(groupBlob_, state(all, StateName::Source), absorb, host);
            configureReparentingView(ItemKind::Pivot, ItemKind::Group);
            write(menuBlob_.kickAmount, kickAmount(s.menuKickBase), stepWrite(s.kickRiseSpring));
            write(groupBlob_.kickAmount, kickAmount(s.groupKickBase), absorb);
            schedule(s.menuKickReturnDelay * s.speed, [this] {
                write(menuBlob_.kickAmount, 0, stepWrite(settings_.mainAbsorbSpring));
            });
            schedule(s.groupKickReturnDelay * s.speed, [this] {
                write(groupBlob_.kickAmount, 0, stepWrite(settings_.mainAbsorbSpring));
            });
        }
        writeLensing(true);
        writeUnion(true);
        schedule((expanding ? s.lensingGrowDelay : s.lensingShrinkDelay) * s.speed, [this] {
            writeLensing(false);
        });
        schedule(expanding ? s.unionGrowDuration : s.unionShrinkDuration, [this] { writeUnion(false); });
    } else {
        // New geometry in the same direction: each blob aims at its current state again with the
        // spring it was last animated with; equal writes change nothing.
        if (menuBlob_.lastState) {
            configureHierarchy(menuBlob_.lastState->kind);
        }
        for (auto *blob : {&menuBlob_, &groupBlob_}) {
            if (blob->lastState) {
                animate(*blob, state(all, blob->lastState->name), blob->lastWrite, std::nullopt);
            }
        }
        if (menuBlob_.lastState && groupBlob_.lastState) {
            configureReparentingView(menuBlob_.lastState->kind, groupBlob_.lastState->kind);
        }
    }
    track(menuBlob_);
    track(groupBlob_);
    running_ = true;
    lensing_->setCompositesInParent(true);
    updateLayers();
}

bool LiquidMorphAnimation::advanceBlob(Blob &blob, double delta) {
    const double pixel = settling::scaledFloat(pointScale_);
    bool moving = false;
    moving |= blob.x.advance(delta, standardFloat);
    moving |= blob.y.advance(delta, standardFloat);
    moving |= blob.scaleX.advance(delta, standardFloat);
    moving |= blob.scaleY.advance(delta, standardFloat);
    moving |= blob.width.advance(delta, standardFloat);
    moving |= blob.height.advance(delta, standardFloat);
    // Animatable corner radii settle at pixel precision.
    moving |= blob.radius.advance(delta, pixel);
    moving |= blob.kickAmount.advance(delta, standardFloat);
    moving |= blob.kickScale.advance(delta, standardFloat);
    for (auto &destination : blob.destinations) {
        moving |= destination.progress.advance(delta, standardFloat);
    }
    return moving;
}

bool LiquidMorphAnimation::advance(double delta) {
    if (!running_) {
        return false;
    }
    bool moving = false;
    if (delta > 0) {
        moving |= advanceBlob(menuBlob_, delta);
        moving |= advanceBlob(groupBlob_, delta);
        // The lensing channels settle within their value types' thresholds.
        const double pixel = settling::scaledFloat(pointScale_);
        moving |= lensingAmount_.advance(delta, settling::coarseFloat);
        moving |= lensingHeight_.advance(delta, settling::coarseFloat);
        moving |= lensingBlur_.advance(delta, pixel);
        moving |= lensingScale_.advance(delta, settling::transformScale);
        moving |= unionRadius_.advance(delta, pixel);
        time_ += delta;
    } else {
        for (const auto *channel :
             {&lensingAmount_, &lensingHeight_, &lensingBlur_, &lensingScale_, &unionRadius_}) {
            moving |= channel->isRunning();
        }
        for (const auto *blob : {&menuBlob_, &groupBlob_}) {
            for (const auto *channel :
                 {&blob->x,
                  &blob->y,
                  &blob->scaleX,
                  &blob->scaleY,
                  &blob->width,
                  &blob->height,
                  &blob->radius,
                  &blob->kickAmount,
                  &blob->kickScale}) {
                moving |= channel->isRunning();
            }
            for (const auto &destination : blob->destinations) {
                moving |= destination.progress.isRunning();
            }
        }
    }
    // A delayed step fires from the timeline's timer and takes effect at the next frame; the frame
    // it fired in advanced under the previous targets.
    while (!steps_.empty() && steps_.front().time <= time_ + 1e-12) {
        auto action = std::move(steps_.front().action);
        steps_.erase(steps_.begin());
        action();
        moving = true;
    }
    track(menuBlob_);
    track(groupBlob_);
    updateLayers();
    return moving || !steps_.empty();
}

double LiquidMorphAnimation::progress() const {
    for (const auto &destination : menuBlob_.destinations) {
        if (destination.kind == ItemKind::Menu) {
            return destination.progress.presented();
        }
    }
    return 0;
}

MorphShape LiquidMorphAnimation::shape(const Blob &blob) const {
    // The glass shape is the content layers inside the view: the content size from the contentWidth /
    // contentHeight properties, the radius clamped to half its shorter side, scaled by the view and moved
    // by the kick.
    const double w = blob.width.presented();
    const double h = blob.height.presented();
    const double sx = blob.scaleX.presented();
    const double sy = blob.scaleY.presented();
    const double kick = blob.kickScale.presented() * blob.kickAmount.presented();
    const ipr::Point center{blob.x.presented(), blob.y.presented() + kick};
    const double radius = clampValue(blob.radius.presented(), 0, std::min(w / 2, h / 2));
    return {centeredRect(center, {w * sx, h * sy}), radius * std::min(sx, sy)};
}

std::array<MorphShape, 2> LiquidMorphAnimation::shapes() const {
    return {shape(menuBlob_), shape(groupBlob_)};
}

MorphContent LiquidMorphAnimation::content(ItemKind kind) const {
    switch (kind) {
        case ItemKind::Pivot:
            return pivot_.content;
        case ItemKind::Group:
            return collapsed_.content;
        case ItemKind::Menu:
            return expanded_.content;
    }
    return {};
}

void LiquidMorphAnimation::updateLayers() {
    lensing_->setFrame({0, 0, containerSize_.width, containerSize_.height});
    portalContainer_->setBounds({0, 0, containerSize_.width, containerSize_.height});
    portalContainer_->setPosition({containerSize_.width / 2, containerSize_.height / 2});
    if (!running_) {
        return;
    }
    const auto &s = settings_;
    for (auto *blob : {&menuBlob_, &groupBlob_}) {
        std::vector<MorphDestination> destinations;
        for (const auto &destination : blob->destinations) {
            destinations.push_back(
                {static_cast<int>(destination.kind),
                 content(destination.kind),
                 destination.itemSize,
                 destination.progress.presented()}
            );
        }
        const double kick = blob->kickScale.presented() * blob->kickAmount.presented();
        blob->layer.update(
            {blob->width.presented(), blob->height.presented()},
            {blob->x.presented(), blob->y.presented() + kick},
            {blob->scaleX.presented(), blob->scaleY.presented()},
            blob->axis,
            destinations,
            s.crossfadeBlur
        );
    }
    const auto expanded = shape(menuBlob_);
    const auto collapsed = shape(groupBlob_);
    // The lensing portal container's scale, about the expanded blob.
    const auto center = rectCenter(expanded.rect);
    const double scale = lensingScale_.presented();
    ipr::Transform3D transform;
    transform.m11 = scale;
    transform.m22 = scale;
    transform.m41 = (1 - scale) * (center.x - containerSize_.width / 2);
    transform.m42 = (1 - scale) * (center.y - containerSize_.height / 2);
    portalContainer_->setTransform(transform);
    // Clamp the presented blur radius at zero or above.
    lensingBlurFilter_->setRadius(lensingBlur_.presented(0.0));
    lensingDisplacement_->setAmount(lensingAmount_.presented());
    lensingField_->setEffect(lensingEffect(lensingHeight_.presented()));
    lensingField_->setFrame({0, 0, containerSize_.width, containerSize_.height});
    lensingField_->setGaussianRadius(unionGaussianRadius());
    const std::array<MorphShape, 2> elements{expanded, collapsed};
    for (size_t index = 0; index < lensingElements_.size(); ++index) {
        configureElement(*lensingElements_[index], elements[index]);
    }
}

void LiquidMorphAnimation::finish() {
    running_ = false;
    steps_.clear();
    // Remove the morph views once the presentation settles.
    lensing_->setCompositesInParent(false);
    menuBlob_.layer.clearContents();
    groupBlob_.layer.clearContents();
}
} // namespace uiui::detail::animationKit
