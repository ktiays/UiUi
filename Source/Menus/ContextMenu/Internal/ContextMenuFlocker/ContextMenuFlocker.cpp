//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenu/Internal/ContextMenuFlocker/ContextMenuFlocker.h"
#include "Scene/PortalLayer.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Colors/Color.h"
#include "UiUi/Text/Font/Font.h"
#include "UiUi/Views/Label/Label.h"
#include "UiUi/Views/View/View.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace uiui::detail::contextMenu {
namespace {

// Matches UIKit's _UIFlocker spring (dampingRatio 1.0, response 0.3).
const Spring flockerSpring = Spring::fromResponse(0.3, 1.0);
constexpr double maxFlockAngleRadians = 6.0 * std::numbers::pi / 180.0;
constexpr double maxFlockTranslationPoints = 8.0;
constexpr double ghostPortalTargetAlpha = 0.5;
constexpr double badgeDiameter = 26.0;

ipr::Point rectCenter(ipr::Rect rect) {
    return {rect.origin.x + rect.size.width / 2, rect.origin.y + rect.size.height / 2};
}

ipr::Transform3D scaleRotateTransform(double scale, double radians) {
    ipr::Transform3D transform;
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    transform.m11 = scale * c;
    transform.m12 = scale * s;
    transform.m21 = -scale * s;
    transform.m22 = scale * c;
    return transform;
}

// Deterministic pseudo-random offset & angle in [-1, 1] per stack index so tests and animations are
// reproducible while preserving UIKit's staggered stack look.
double seededUnit(size_t index, size_t salt) {
    uint64_t x = static_cast<uint64_t>(index + 1) * 0x9e3779b97f4a7c15ULL ^
                 (static_cast<uint64_t>(salt + 1) * 0xbf58476d1ce4e5b9ULL);
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    x = x ^ (x >> 31);
    const double unit = static_cast<double>(x & 0xffffffULL) / static_cast<double>(0xffffffULL);
    return unit * 2.0 - 1.0;
}

class GhostPortalView final : public View {
    public:
    static std::shared_ptr<GhostPortalView> create(const std::shared_ptr<View> &source) {
        if (!source) {
            return nullptr;
        }
        std::shared_ptr<GhostPortalView> view(new GhostPortalView());
        view->setUserInteractionEnabled(false);
        view->setClipsToBounds(true);
        view->layer()->setName("FlockerGhostPortal");
        view->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        view->layer()->setCornerRadii(source->layer()->cornerRadii());
        view->portal_ = std::make_shared<ipr::PortalLayer>();
        view->portal_->setSourceLayer(source->outermostLayer());
        view->portal_->setHidesSourceLayer(false);
        const auto size = source->bounds().size;
        view->portal_->setFrame({0, 0, size.width, size.height});
        view->layer()->addSublayer(view->portal_);
        view->setAlpha(0);
        return view;
    }

    ~GhostPortalView() override {
        if (portal_) {
            portal_->setSourceLayer(nullptr);
        }
    }

    private:
    GhostPortalView() = default;

    std::shared_ptr<ipr::PortalLayer> portal_;
};

} // namespace

std::shared_ptr<ContextMenuFlocker> ContextMenuFlocker::create(
    std::vector<SecondaryPlatterHandoff> secondaryPlatters,
    const std::shared_ptr<View> &platterTransitionView,
    const std::shared_ptr<MorphingPlatterView> &primaryPlatter
) {
    if (secondaryPlatters.empty() || !platterTransitionView || !primaryPlatter) {
        return nullptr;
    }
    std::shared_ptr<ContextMenuFlocker> flocker(new ContextMenuFlocker());
    flocker->install(std::move(secondaryPlatters), platterTransitionView, primaryPlatter);
    return flocker;
}

ContextMenuFlocker::~ContextMenuFlocker() {
    tearDown();
}

void ContextMenuFlocker::install(
    std::vector<SecondaryPlatterHandoff> secondaryPlatters,
    const std::shared_ptr<View> &platterTransitionView,
    const std::shared_ptr<MorphingPlatterView> &primaryPlatter
) {
    const size_t count = secondaryPlatters.size();
    items_.reserve(count);

    // Find primary platter index so ghosts and secondary platters stay strictly below primaryPlatter.
    size_t primaryIndex = platterTransitionView->subviews().size();
    for (size_t i = 0; i < platterTransitionView->subviews().size(); ++i) {
        if (platterTransitionView->subviews()[i] == primaryPlatter) {
            primaryIndex = i;
            break;
        }
    }

    // Add ghost portals at original cell positions first (lowest z-order inside platterTransitionView).
    size_t insertCursor = primaryIndex;
    for (size_t i = 0; i < count; ++i) {
        auto &handoff = secondaryPlatters[i];
        if (!handoff.platter) {
            continue;
        }
        FlockedItem item;
        item.platter = std::move(handoff.platter);
        item.sourceFrame = handoff.state.sourceFrame;
        const auto originCenter = rectCenter(item.sourceFrame);
        item.startCenter = {originCenter.x + handoff.state.offset.x, originCenter.y + handoff.state.offset.y};
        const double width = std::max(1.0, item.sourceFrame.size.width);
        const double maxAngle = std::min(std::asin(std::min(1.0, 15.0 / width)), maxFlockAngleRadians);
        const double sign = (i % 2 == 0) ? 1.0 : -1.0;
        item.stackOffset = {
            seededUnit(i, 1) * maxFlockTranslationPoints, seededUnit(i, 2) * maxFlockTranslationPoints
        };
        item.stackRotation = sign * (0.45 + 0.55 * std::abs(seededUnit(i, 3))) * maxAngle;
        item.hiddenInStack = (count >= 6 && i >= 3 && i + 2 < count);

        if (const auto source = item.platter->sourceView()) {
            item.ghostPortal = GhostPortalView::create(source);
            if (item.ghostPortal) {
                item.ghostPortal->setFrame(item.sourceFrame);
                platterTransitionView->insertSubview(item.ghostPortal, insertCursor++);
            }
        }
        items_.push_back(std::move(item));
    }

    // Reparent secondary platters in reverse order (farthest below nearest) immediately beneath primary.
    for (auto it = items_.rbegin(); it != items_.rend(); ++it) {
        it->platter->removeFromSuperview();
        it->platter->setUserInteractionEnabled(false);
        platterTransitionView->insertSubview(it->platter, insertCursor++);
    }

    // Build count badge above primary platter.
    badgeContainer_ = std::make_shared<View>();
    badgeContainer_->setUserInteractionEnabled(false);
    badgeContainer_->layer()->setName("FlockerCountBadge");
    badgeContainer_->setBackgroundColor(Color::systemBlue());
    badgeContainer_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    badgeContainer_->layer()->setCornerRadius(badgeDiameter / 2);
    badgeContainer_->layer()->setShadowColor({0, 0, 0, 1});
    badgeContainer_->layer()->setShadowOffset({0, 2});
    badgeContainer_->layer()->setShadowRadius(6);
    badgeContainer_->layer()->setShadowOpacity(0.25f);
    badgeContainer_->setAlpha(0);

    badgeLabel_ = std::make_shared<Label>();
    badgeLabel_->setText(std::to_string(totalItemCount()));
    badgeLabel_->setFont(Font::systemFont(14, FontWeight::Bold));
    badgeLabel_->setTextColor(Color::white());
    badgeLabel_->setTextAlignment(TextAlignment::Center);
    badgeContainer_->addSubview(badgeLabel_);

    const auto textSize = badgeLabel_->sizeThatFits({120, badgeDiameter});
    const double badgeWidth = std::max(badgeDiameter, std::ceil(textSize.width) + 14.0);
    badgeContainer_->setBounds({0, 0, badgeWidth, badgeDiameter});
    badgeLabel_->setFrame({0, 0, badgeWidth, badgeDiameter});

    // Place badge right above primaryPlatter.
    size_t abovePrimary = platterTransitionView->subviews().size();
    for (size_t i = 0; i < platterTransitionView->subviews().size(); ++i) {
        if (platterTransitionView->subviews()[i] == primaryPlatter) {
            abovePrimary = i + 1;
            break;
        }
    }
    platterTransitionView->insertSubview(badgeContainer_, abovePrimary);
}

void ContextMenuFlocker::flock(bool animated) {
    if (tornDown_) {
        return;
    }
    progressTarget_ = 1.0;
    if (!animated) {
        progress_ = 1.0;
        progressVelocity_ = 0;
    }
}

void ContextMenuFlocker::unflock(bool animated) {
    if (tornDown_) {
        return;
    }
    progressTarget_ = 0.0;
    if (!animated) {
        progress_ = 0.0;
        progressVelocity_ = 0;
        tearDown();
    }
}

bool ContextMenuFlocker::advance(double delta) {
    if (tornDown_) {
        return false;
    }
    if (delta > 0) {
        flockerSpring.update(progress_, progressVelocity_, progressTarget_, delta);
    }
    if (std::abs(progress_ - progressTarget_) < 0.001 && std::abs(progressVelocity_) < 0.01) {
        progress_ = progressTarget_;
        progressVelocity_ = 0;
        return false;
    }
    return true;
}

void ContextMenuFlocker::updateFlockLocation(
    ipr::Point primaryCenter, ipr::Size primaryRenderedSize, double primaryScale
) {
    if (tornDown_) {
        return;
    }
    const double p = progress_;
    const double clampedP = std::clamp(p, 0.0, 1.0);
    const double countFactor = std::clamp(static_cast<double>(items_.size()) / 5.0, 0.0, 1.0);
    const double targetShadow =
        std::clamp(std::lerp(1.0, 0.6, countFactor), 0.6, 1.0) * MorphingPlatterView::shadowMaxOpacity;

    for (const auto &item : items_) {
        if (!item.platter) {
            continue;
        }
        const auto originCenter = progressTarget_ < 0.5 ? rectCenter(item.sourceFrame) : item.startCenter;
        const ipr::Point targetCenter{
            primaryCenter.x + item.stackOffset.x, primaryCenter.y + item.stackOffset.y
        };
        const ipr::Point center{
            std::lerp(originCenter.x, targetCenter.x, p), std::lerp(originCenter.y, targetCenter.y, p)
        };
        const double scale = std::max(0.01, std::lerp(1.0, primaryScale, p));
        const double angle = item.stackRotation * p;

        item.platter->setCenter(center);
        item.platter->setTransform(scaleRotateTransform(scale, angle));
        item.platter->setPresentationAppearance(targetShadow * clampedP, clampedP, 0.0);
        if (item.hiddenInStack) {
            item.platter->setAlpha(std::clamp(1.0 - clampedP, 0.0, 1.0));
        } else {
            item.platter->setAlpha(1.0);
        }
        if (item.ghostPortal) {
            item.ghostPortal->setAlpha(ghostPortalTargetAlpha * clampedP);
        }
    }

    if (badgeContainer_) {
        badgeContainer_->setCenter(
            {primaryCenter.x + primaryRenderedSize.width / 2 - 4.0,
             primaryCenter.y - primaryRenderedSize.height / 2 + 4.0}
        );
        const double badgeScale = std::max(0.01, std::lerp(0.2, 1.0, p));
        badgeContainer_->setTransform(scaleRotateTransform(badgeScale, 0));
        badgeContainer_->setAlpha(clampedP);
    }
}

void ContextMenuFlocker::tearDown() {
    if (tornDown_) {
        return;
    }
    tornDown_ = true;
    for (auto &item : items_) {
        if (item.platter) {
            item.platter->tearDown();
        }
        if (item.ghostPortal) {
            item.ghostPortal->removeFromSuperview();
        }
    }
    items_.clear();
    if (badgeContainer_) {
        badgeContainer_->removeFromSuperview();
        badgeContainer_.reset();
    }
    badgeLabel_.reset();
}

} // namespace uiui::detail::contextMenu
