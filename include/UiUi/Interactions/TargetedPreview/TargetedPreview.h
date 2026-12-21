//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Colors/Color.h"
#include "Path/Path.h"
#include "Scene/Layer.h"
#include <memory>
#include <optional>

namespace uiui {
class View;

// UIPreviewParameters: how a targeted preview draws its view. UiUi keeps the members the pointer effects
// read: the visible path (the part of the view the preview shows, in the view's coordinates), the shadow
// path and the background color.
struct PreviewParameters {
    std::optional<ipr::Path> visiblePath;
    std::optional<ipr::Path> shadowPath;
    std::optional<Color> backgroundColor;
};

// UIPreviewTarget: where a preview is placed. `center` is in the container's coordinates; `transform` is
// the preview's 2D transform about its center (a, b, c, d of a CGAffineTransform, translation unused).
struct PreviewTarget {
    std::weak_ptr<View> container;
    ipr::Point center;
    double a = 1;
    double b = 0;
    double c = 0;
    double d = 1;
};

// UITargetedPreview: a view, the parameters it is drawn with and the target it is placed at.
// -initWithView: targets the view's superview at the view's center; -initWithView:parameters:target: takes
// an explicit target.
class TargetedPreview {
    public:
    explicit TargetedPreview(const std::shared_ptr<View> &view, PreviewParameters parameters = {});

    TargetedPreview(const std::shared_ptr<View> &view, PreviewParameters parameters, PreviewTarget target);

    std::shared_ptr<View> view() const {
        return view_.lock();
    }

    const PreviewParameters &parameters() const {
        return parameters_;
    }

    PreviewParameters &parameters() {
        return parameters_;
    }

    const PreviewTarget &target() const {
        return target_;
    }

    std::shared_ptr<View> container() const {
        return target_.container.lock();
    }

    bool hasCustomTarget() const {
        return hasCustomTarget_;
    }

    // The visible path's bounds size, else the view's bounds size.
    ipr::Size size() const;

    ipr::Size sizeRespectingTransforms(ipr::Size size) const;

    bool sourceViewIsInViewHierarchy() const;

    bool operator==(const TargetedPreview &other) const;

    private:
    std::weak_ptr<View> view_;
    PreviewParameters parameters_;
    PreviewTarget target_;
    bool hasCustomTarget_ = false;
};
} // namespace uiui
