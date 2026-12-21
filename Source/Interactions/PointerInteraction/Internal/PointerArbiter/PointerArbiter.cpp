//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Interactions/PointerInteraction/Internal/PointerArbiter/PointerArbiter.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/EventDispatcher.h"
#include "Source/Interactions/PointerInteraction/Internal/DrawnPointerView/DrawnPointerView.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerContentEffect/PointerContentEffect.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerGeometry.h"

namespace uiui::detail {
namespace {
using namespace pointerInteraction;

// UiUi design values of the drawn pointer (DrawnPointerView).
constexpr double pressedScale = 0.85;
constexpr float circleWhite = 0.45f;
constexpr float circleAlpha = 0.6f;
constexpr float shapeWhite = 0.3f;
constexpr float shapeAlpha = 0.85f;
constexpr float lensFillAlpha = 0.2f;
} // namespace

PointerArbiter::PointerArbiter(const std::shared_ptr<View> &root) : root_(root) {}

PointerArbiter::~PointerArbiter() {
    if (drawnPointerView_) {
        drawnPointerView_->removeFromSuperview();
    }
}

std::shared_ptr<PointerArbiter> PointerArbiter::arbiterForView(const View &view) {
    const auto dispatcher = EventDispatcher::eventDispatcherForView(view);
    return dispatcher ? dispatcher->pointerArbiter() : nullptr;
}

void PointerArbiter::applyStyle(
    const std::optional<PointerStyle> &style,
    const std::shared_ptr<PointerRegion> &region,
    const std::function<void()> &completion
) {
    const auto lifetime = shared_from_this();
    if (pointerState() == 1) {
        // _hoverRegionWithStyle:forRegion: is nil without a style or a region.
        if (style && region) {
            setActiveHoverRegion(style, region);
        } else {
            setActiveHoverRegion(std::nullopt, region);
        }
    }
    if (completion) {
        completion();
    }
}

void PointerArbiter::exitRegion(
    const std::shared_ptr<PointerRegion> &region, bool removeStyle, const std::function<void()> &completion
) {
    const auto lifetime = shared_from_this();
    // Removing the style of the active region clears it.
    if (removeStyle && pointerRegionsEqual(activePointerRegion_, region)) {
        setActiveHoverRegion(std::nullopt, region);
    }
    if (completion) {
        completion();
    }
}

void PointerArbiter::setActiveHoverRegion(
    const std::optional<PointerStyle> &style, const std::shared_ptr<PointerRegion> &region
) {
    if (style) {
        activePointerStyle_ = style;
        activePointerRegion_ = region;
    } else {
        activePointerStyle_.reset();
        activePointerRegion_.reset();
    }
    updateDrawnPointer();
}

void PointerArbiter::lensDidChange() {
    ++lens_.revision;
    updateDrawnPointer();
}

void PointerArbiter::pointerDidMove(ipr::Point location, bool exited, bool pressed) {
    if (exited) {
        pointerLocation_.reset();
        pointerPressed_ = false;
    } else {
        pointerLocation_ = location;
        pointerPressed_ = pressed;
    }
    updateDrawnPointer();
}

void PointerArbiter::setPointerLocked(bool locked) {
    pointerLocked_ = locked;
    updateDrawnPointer();
}

bool PointerArbiter::sceneDrawsPointer() const {
    const auto root = root_.lock();
    const auto window = std::dynamic_pointer_cast<Window>(root);
    const auto scene = window ? window->windowScene() : nullptr;
    return scene && scene->drawsPointer();
}

void PointerArbiter::updateDrawnPointer() {
    const auto root = root_.lock();
    if (!root) {
        return;
    }
    if (!sceneDrawsPointer()) {
        if (drawnPointerView_ && drawnPointerView_->superview()) {
            drawnPointerView_->removeFromSuperview();
        }
        lens_.presentedAlpha = 0;
        return;
    }
    if (!drawnPointerView_) {
        drawnPointerView_ = std::make_shared<DrawnPointerView>();
    }
    const auto previousMode = drawnPointerView_->target().mode;
    // The lens's presented opacity: the drawn pointer's once it has presented the lens in a frame.
    lens_.presentedAlpha =
        previousMode == DrawnPointerView::Mode::Lens && drawnPointerView_->hasPresentedCurrentMode()
            ? drawnPointerView_->presentedAlpha()
            : 0;
    // The drawn pointer stays above the window's content.
    const auto subviews = root->subviews();
    if (subviews.empty() || subviews.back() != drawnPointerView_) {
        root->addSubview(drawnPointerView_);
    }
    DrawnPointerView::Target target;
    if (!pointerLocation_ || pointerLocked_) {
        target = drawnPointerView_->target();
        target.mode = DrawnPointerView::Mode::Hidden;
        drawnPointerView_->setTarget(target);
        return;
    }
    target.mode = DrawnPointerView::Mode::Circle;
    target.center = *pointerLocation_;
    target.size = {DrawnPointerView::circleDiameter, DrawnPointerView::circleDiameter};
    target.cornerRadius = DrawnPointerView::circleDiameter * 0.5;
    target.scale = pointerPressed_ ? pressedScale : 1;
    target.alpha = 1;
    target.fill = Color::withWhite(circleWhite, circleAlpha);
    target.followsPointer = true;
    if (activePointerStyle_) {
        const auto &style = *activePointerStyle_;
        const auto &shape = style.pointerShape();
        if (style.type() == PointerStyleType::Hidden) {
            target.mode = DrawnPointerView::Mode::Hidden;
        } else if (style.type() == PointerStyleType::Shape) {
            if (shape && (style.options() & pointerStyleOption::SystemShape) == 0 && !shape->isEmpty()) {
                target.mode = DrawnPointerView::Mode::Shape;
                target.size = shape->size();
                target.cornerRadius = shape->path() ? 0 : shape->effectiveCornerRadius();
                target.fill = Color::withWhite(shapeWhite, shapeAlpha);
            }
        } else if (style.pointerEffect()) {
            const bool lens = (style.options() & pointerStyleOption::Lens) != 0 && lens_.alpha > 0;
            if (lens) {
                target.mode = DrawnPointerView::Mode::Lens;
                target.center = lens_.center;
                target.size = lens_.size;
                target.cornerRadius = lens_.cornerRadius;
                target.scale = lens_.scale;
                target.followsPointer = false;
                target.fill = Color::withWhite(circleWhite, lensFillAlpha);
                target.alphaDampingRatio = lens_.alphaDampingRatio;
                target.alphaResponse = lens_.alphaResponse;
                if (previousMode == DrawnPointerView::Mode::Lens && lens_.animatesGeometry) {
                    // Lens spring: damping ratio 1, response 0.12.
                    target.geometryDampingRatio = 1;
                    target.geometryResponse = 0.12;
                }
            } else if (style.pointerEffect()->kind() == PointerEffect::Kind::Lift) {
                target.mode = DrawnPointerView::Mode::Hidden;
            } else if (
                shape && (style.options() & pointerStyleOption::SystemShape) == 0 && !shape->isEmpty()
            ) {
                // An effect that does not keep the system shape: the pointer takes the shape at its place in
                // the preview's container.
                const auto *preview = style.targetedPreview();
                const auto container = preview ? preview->container() : nullptr;
                if (const auto rect =
                        container ? convertRect(*container, shape->bounds(), root) : std::nullopt) {
                    target.mode = DrawnPointerView::Mode::Shape;
                    target.center = rectCenter(*rect);
                    target.size = rect->size;
                    target.cornerRadius = shape->path() ? 0 : shape->effectiveCornerRadius();
                    target.followsPointer = false;
                    target.fill = Color::withWhite(circleWhite, circleAlpha * 0.5f);
                }
            }
        }
    }
    drawnPointerView_->setTarget(target);
}

} // namespace uiui::detail
