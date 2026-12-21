//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include <optional>
#include <string>

namespace uiui {
class VisualEffectBackdropView;

// A temporary card that holds a controller's view in a clipping content view whose corners follow the
// display's rounded corners, with a faint shadow of its rounded bounds. The navigation animator creates
// one card for each page and removes both when the transition ends; application views never carry the
// radius or the shadow themselves.
class ParallaxTransitionCardView final : public View {
    public:
    ParallaxTransitionCardView();

    ~ParallaxTransitionCardView() override;

    // The view that holds the page. The card attaches it on first use: a view cannot add
    // subviews while it is being constructed.
    const std::shared_ptr<View> &contentView();

    bool roundsCorners() const {
        return roundsCorners_;
    }

    void setRoundsCorners(bool roundsCorners);

    bool hasShadow() const {
        return hasShadow_;
    }

    void setHasShadow(bool hasShadow);

    void updateProperties();

    // The copy of a backdrop capture group behind the page, if the card shows one.
    const std::shared_ptr<VisualEffectBackdropView> &backdropView() const {
        return backdropView_;
    }

    // A group places a backdrop view of that group behind the content view, nothing removes it.
    void setBackdropCaptureGroup(std::optional<std::string> group);

    protected:
    void layoutSubviews() override;

    private:
    // UIKit marks the card with setNeedsUpdateProperties; UiUi has no separate property pass, so
    // the card applies its properties in its next layout pass.
    void setNeedsUpdateProperties();

    std::shared_ptr<View> contentView_;
    std::shared_ptr<VisualEffectBackdropView> backdropView_;
    bool roundsCorners_ = true;
    bool hasShadow_ = true;
    bool needsUpdateProperties_ = true;
};
} // namespace uiui
