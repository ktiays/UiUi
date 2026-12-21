//
//  Created by ktiays on 2026/9/26.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

namespace uiui {
class ScrollView;

// How an edge effect covers content scrolled under a bar, UIScrollEdgeEffect.Style.
enum class ScrollEdgeEffectStyle {
    // The system chooses: a thin film under a bar with a title, else a blur under the status bar.
    Automatic,
    // A soft fade into the background.
    Soft,
    // A thin film even without a titled bar.
    Hard,
};

// The effect at one edge of a scroll view where content scrolls under bars or the status bar,
// UIScrollEdgeEffect. The scroll view owns it; changes apply at its next layout.
class ScrollEdgeEffect {
    public:
    ScrollEdgeEffectStyle style() const {
        return style_;
    }

    void setStyle(ScrollEdgeEffectStyle style);

    bool isHidden() const {
        return hidden_;
    }

    void setHidden(bool hidden);

    ScrollEdgeEffect(const ScrollEdgeEffect &) = delete;

    ScrollEdgeEffect &operator=(const ScrollEdgeEffect &) = delete;

    private:
    friend class ScrollView;

    explicit ScrollEdgeEffect(ScrollView &owner) : owner_(owner) {}

    ScrollView &owner_;
    ScrollEdgeEffectStyle style_ = ScrollEdgeEffectStyle::Automatic;
    bool hidden_ = false;
};
} // namespace uiui
