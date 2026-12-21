//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/NavigationBar/Internal/PlatformGlassInteractionView.h"
#include "UiUi/Application/Window.h"
#include <algorithm>

namespace uiui::detail::navigationBar {
namespace {
class PlatterFlexDelegate final : public FlexInteractionDelegate {
    public:
    std::weak_ptr<View> owner_;
    std::function<void()> didUpdate_;

    bool shouldBeginAtPoint(const FlexInteraction &interaction, ipr::Point point) override {
        const auto host = interaction.view();
        const auto owner = owner_.lock();
        const auto window = host ? host->window() : nullptr;
        if (!host || !owner || !window || host->alpha() <= .01 || host->isHidden()) {
            return false;
        }
        const auto bounds = host->bounds();
        if (point.x < bounds.origin.x || point.y < bounds.origin.y ||
            point.x > bounds.origin.x + bounds.size.width || point.y > bounds.origin.y + bounds.size.height) {
            return false;
        }
        const auto windowPoint = host->convertPointToView(point, window);
        const auto hit = windowPoint ? window->hitTest(*windowPoint) : nullptr;
        return hit && hit->isDescendantOfView(owner);
    }

    void didIssueUpdate(const FlexInteraction &, const FlexUpdate &) override {
        if (didUpdate_) {
            didUpdate_();
        }
    }
};
} // namespace

struct PlatformGlassInteractionView::Storage {
    std::shared_ptr<FlexInteraction> flex_;
    std::shared_ptr<PlatterFlexDelegate> flexDelegate_;
};

PlatformGlassInteractionView::PlatformGlassInteractionView() : storage_(std::make_unique<Storage>()) {
    layer()->setName("NavigationBarGlassInteractionView");
}

PlatformGlassInteractionView::~PlatformGlassInteractionView() = default;

void PlatformGlassInteractionView::configureFlex(std::weak_ptr<View> owner, std::function<void()> didUpdate) {
    auto &s = *storage_;
    if (!s.flex_) {
        s.flex_ = std::make_shared<FlexInteraction>();
        s.flexDelegate_ = std::make_shared<PlatterFlexDelegate>();
        s.flex_->setDelegate(s.flexDelegate_);
        addInteraction(s.flex_);
    }
    s.flexDelegate_->owner_ = std::move(owner);
    s.flexDelegate_->didUpdate_ = std::move(didUpdate);
}

void PlatformGlassInteractionView::cancelFlexContact() {
    if (storage_->flex_) {
        storage_->flex_->cancelContact();
    }
}

// The view itself takes no touches; its items do.
std::shared_ptr<View> PlatformGlassInteractionView::hitTest(ipr::Point point) {
    auto result = View::hitTest(point);
    return result.get() == this ? nullptr : result;
}

void PlatformGlassInteractionView::layoutSubviews() {
    const auto size = bounds().size;
    layer()->setCornerRadius(std::min(size.height / 2, size.width));
}
} // namespace uiui::detail::navigationBar
