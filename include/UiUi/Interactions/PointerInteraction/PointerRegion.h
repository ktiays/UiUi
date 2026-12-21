//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/Axis.h"
#include "Scene/Layer.h"
#include <cstdint>
#include <memory>
#include <string>

namespace uiui {
class View;

// UIPointerRegion: a rectangle of the interaction's view whose pointer style the delegate provides. UIKit's
// identifier is any object; UiUi's is a string (empty for nil).
class PointerRegion {
    public:
    static std::shared_ptr<PointerRegion> regionWithRect(ipr::Rect rect, std::string identifier = {});

    ipr::Rect rect() const {
        return rect_;
    }

    void setRect(ipr::Rect rect) {
        rect_ = rect;
    }

    const std::string &identifier() const {
        return identifier_;
    }

    // UIPointerRegion.latchingAxes: while the primary button is down, a latching region keeps the pointer.
    Axis latchingAxes() const {
        return latchingAxes_;
    }

    void setLatchingAxes(Axis axes) {
        latchingAxes_ = axes;
    }

    bool isLatching() const {
        return latchingAxes_ != Axis::Neither;
    }

    // The interaction's generation when the region was made (invalidate advances it).
    uint64_t generationID() const {
        return generationID_;
    }

    void setGenerationID(uint64_t generation) {
        generationID_ = generation;
    }

    // The view whose coordinates the rectangle is in, the interaction's view unless the delegate set
    // another (held weakly).
    std::shared_ptr<View> referenceView() const {
        return referenceView_.lock();
    }

    void setReferenceView(const std::shared_ptr<View> &view) {
        referenceView_ = view;
    }

    // The identifiers, reference views, rectangles, generations and latching axes are equal.
    bool isEqual(const PointerRegion &other) const;

    std::shared_ptr<PointerRegion> copy() const;

    private:
    ipr::Rect rect_;
    std::string identifier_;
    Axis latchingAxes_ = Axis::Neither;
    uint64_t generationID_ = 0;
    std::weak_ptr<View> referenceView_;
};

// Whether two regions are both null or equal.
bool pointerRegionsEqual(const std::shared_ptr<PointerRegion> &a, const std::shared_ptr<PointerRegion> &b);

} // namespace uiui
