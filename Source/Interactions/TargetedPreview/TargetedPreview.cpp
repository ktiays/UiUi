//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Interactions/TargetedPreview/TargetedPreview.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Views/View/View.h"
#include <cmath>
#include <stdexcept>

namespace uiui {

TargetedPreview::TargetedPreview(const std::shared_ptr<View> &view, PreviewParameters parameters)
    : view_(view), parameters_(std::move(parameters)) {
    if (!view) {
        throw std::invalid_argument("A targeted preview needs a view");
    }
    // -initWithView: targets the view's superview at the view's center.
    target_.container = view->superview();
    target_.center = view->center();
}

TargetedPreview::TargetedPreview(
    const std::shared_ptr<View> &view, PreviewParameters parameters, PreviewTarget target
)
    : view_(view), parameters_(std::move(parameters)), target_(std::move(target)), hasCustomTarget_(true) {
    if (!view) {
        throw std::invalid_argument("A targeted preview needs a view");
    }
}

ipr::Size TargetedPreview::size() const {
    if (parameters_.visiblePath) {
        if (const auto box = parameters_.visiblePath->boundingBox()) {
            return box->size;
        }
    }
    const auto view = view_.lock();
    return view ? view->bounds().size : ipr::Size{};
}

ipr::Size TargetedPreview::sizeRespectingTransforms(ipr::Size size) const {
    const double width = std::abs(size.width * target_.a) + std::abs(size.height * target_.c);
    const double height = std::abs(size.width * target_.b) + std::abs(size.height * target_.d);
    return {width, height};
}

bool TargetedPreview::sourceViewIsInViewHierarchy() const {
    const auto view = view_.lock();
    return view && EventDispatcher::eventDispatcherForView(*view) != nullptr;
}

bool TargetedPreview::operator==(const TargetedPreview &other) const {
    return view_.lock() == other.view_.lock() && target_.container.lock() == other.target_.container.lock() &&
           target_.center == other.target_.center && target_.a == other.target_.a &&
           target_.b == other.target_.b && target_.c == other.target_.c && target_.d == other.target_.d;
}

} // namespace uiui
