//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenuInteraction/Internal/GravityWellEffect/GravityWellEffect.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Views/View/View.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::contextMenu {
namespace {

constexpr double secondaryNearPullPoints = 20.0;
constexpr double secondaryFarPullPoints = 10.0;

ipr::Point rectCenter(ipr::Rect rect) {
    return {rect.origin.x + rect.size.width / 2, rect.origin.y + rect.size.height / 2};
}

} // namespace

std::shared_ptr<GravityWellEffect> GravityWellEffect::create(
    const std::shared_ptr<View> &primarySource,
    const std::vector<std::shared_ptr<View>> &secondarySources,
    const std::shared_ptr<Window> &window
) {
    if (!primarySource || !window || primarySource->window() != window) {
        return nullptr;
    }
    auto primaryPlatter = MorphingPlatterView::createForHighlight(primarySource, window);
    if (!primaryPlatter) {
        return nullptr;
    }
    std::shared_ptr<GravityWellEffect> effect(new GravityWellEffect());
    effect->primaryPlatter_ = std::move(primaryPlatter);

    const auto primaryFrame = effect->primaryPlatter_->currentSourceFrameInView(window);
    if (!primaryFrame) {
        return effect;
    }
    const auto primaryCenter = rectCenter(*primaryFrame);

    for (const auto &secondary : secondarySources) {
        if (!secondary || secondary == primarySource || secondary->window() != window) {
            continue;
        }
        auto platter = MorphingPlatterView::createForHighlight(secondary, window);
        if (!platter) {
            continue;
        }
        const auto secondaryFrame = platter->currentSourceFrameInView(window);
        if (!secondaryFrame) {
            platter->tearDown();
            continue;
        }
        const auto secondaryCenter = rectCenter(*secondaryFrame);
        const double dx = secondaryCenter.x - primaryCenter.x;
        const double dy = secondaryCenter.y - primaryCenter.y;
        effect->secondaryBodies_.push_back({std::move(platter), std::hypot(dx, dy), std::atan2(dy, dx)});
    }
    // Keep the primary platter visually above every attracted secondary body.
    if (!effect->secondaryBodies_.empty()) {
        window->addSubview(effect->primaryPlatter_);
    }

    std::sort(
        effect->secondaryBodies_.begin(),
        effect->secondaryBodies_.end(),
        [](const SecondaryBody &first, const SecondaryBody &second) {
            return first.distanceFromPrimary < second.distanceFromPrimary;
        }
    );
    return effect;
}

GravityWellEffect::~GravityWellEffect() {
    if (!ended_) {
        end(false);
    }
}

void GravityWellEffect::updateWithProgress(double progress) {
    if (ended_) {
        return;
    }
    const double clamped = std::max(0.0, progress);
    if (primaryPlatter_) {
        primaryPlatter_->setHighlightProgress(clamped);
    }
    if (secondaryBodies_.empty()) {
        return;
    }
    const double maxDistance = secondaryBodies_.back().distanceFromPrimary;
    for (const auto &body : secondaryBodies_) {
        const double ratio =
            maxDistance > 1e-6 ? std::clamp(body.distanceFromPrimary / maxDistance, 0.0, 1.0) : 0.0;
        const double falloff = (1.0 - ratio) * (1.0 - ratio);
        const double pull = std::min(
            body.distanceFromPrimary,
            clamped * (falloff * secondaryNearPullPoints + (1.0 - falloff) * secondaryFarPullPoints)
        );
        const ipr::Point offset{
            -pull * std::cos(body.angleFromPrimary), -pull * std::sin(body.angleFromPrimary)
        };
        body.platter->setSecondaryHighlightState(clamped, offset);
    }
}

void GravityWellEffect::end(bool animated, std::function<void()> onFinish) {
    if (ended_) {
        if (onFinish) {
            onFinish();
        }
        return;
    }
    ended_ = true;
    auto primary = std::move(primaryPlatter_);
    auto secondaries = std::move(secondaryBodies_);
    if (!animated) {
        if (primary) {
            primary->endHighlight(false);
        }
        for (const auto &body : secondaries) {
            if (body.platter) {
                body.platter->endHighlight(false);
            }
        }
        if (onFinish) {
            onFinish();
        }
        return;
    }

    const size_t total = (primary ? 1 : 0) + secondaries.size();
    if (total == 0) {
        if (onFinish) {
            onFinish();
        }
        return;
    }
    auto remaining = std::make_shared<size_t>(total);
    auto finishOnce = [remaining, handler = std::move(onFinish)]() mutable {
        if (--(*remaining) == 0 && handler) {
            handler();
        }
    };
    if (primary) {
        primary->endHighlight(true, finishOnce);
    }
    for (const auto &body : secondaries) {
        if (body.platter) {
            body.platter->endHighlight(true, finishOnce);
        } else {
            finishOnce();
        }
    }
}

GravityWellHandoff GravityWellEffect::endForHandOff() {
    GravityWellHandoff handoff;
    if (ended_) {
        return handoff;
    }
    ended_ = true;
    if (primaryPlatter_) {
        handoff.primaryState = primaryPlatter_->prepareForHandOff();
        handoff.primaryPlatter = std::move(primaryPlatter_);
    }
    handoff.secondaryPlatters.reserve(secondaryBodies_.size());
    for (auto &body : secondaryBodies_) {
        if (!body.platter) {
            continue;
        }
        auto state = body.platter->prepareForHandOff();
        handoff.secondaryPlatters.push_back({std::move(body.platter), state});
    }
    secondaryBodies_.clear();
    return handoff;
}

} // namespace uiui::detail::contextMenu
