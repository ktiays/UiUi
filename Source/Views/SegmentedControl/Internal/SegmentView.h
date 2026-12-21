//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/SegmentedControl/SegmentedControl.h"
#include <optional>

namespace uiui {
class LiquidLensView;
} // namespace uiui

namespace uiui::detail::segmentedControl {
class SegmentLabel;

// A value animated with Core Animation's default timing function from its displayed value, as an
// implicit layer animation inside the selection animation (options 327685: curve 5, begin from
// the current state). It starts at the given time (the host's clock at the change, as Core
// Animation starts an animation at the commit), or at the first display update without one.
struct TimedValue {
    double value = 0;
    double from = 0;
    double target = 0;
    double duration = 0;
    std::optional<double> start;

    // Animates over `duration`, or assigns immediately without one. An unchanged target leaves a
    // running animation alone, as UIKit adds no animation for a property that does not change.
    void setTarget(double next, double duration, std::optional<double> startTime = std::nullopt);

    // Returns whether the value is still animating.
    bool advance(double timestamp);
};

// UISegment: one segment's info view (a title label or an image view), its provisional highlight
// and the per-segment selection indicator of momentary controls and hovered selected segments.
class SegmentView final : public View {
    public:
    explicit SegmentView(Segment segment);

    ~SegmentView() override;

    // Creates and adds the info view. Views add subviews once shared, so this follows construction.
    void setObjectValue();

    // The first text color and content update.
    void finishInitialSegmentSetup();

    const Segment &segment() const {
        return segment_;
    }

    bool isSelected() const {
        return selected_;
    }

    bool isHighlighted() const {
        return highlighted_;
    }

    bool isHovered() const {
        return hovered_;
    }

    bool isAnimatingSelectionIndicator() const {
        return animatingSelectionIndicator_;
    }

    // The content update waits for the next layout or a forced info display; the image tint follows at
    // once.
    void setSelected(bool selected);

    void setHighlighted(bool highlighted);

    void setSelectionIndicatorDragged(bool dragged);

    void setHovered(bool hovered);

    void setAnimatingSelectionIndicator(bool animating);

    void setMomentary(bool momentary);

    // Whether the owning control is enabled; the segment's own flag comes from its Segment.
    void setControlEnabled(bool enabled);

    // The content update and the info view's display now, inside the caller's animation, so the title's
    // new image crossfades with the old one and its frame moves with it.
    void forceInfoDisplay();

    // The info view, UISegment's _info.
    std::shared_ptr<View> infoView() const {
        return info_;
    }

    // The per-segment selection indicator, when shown.
    std::shared_ptr<LiquidLensView> selectionIndicatorView() const {
        return selectionIndicatorView_;
    }

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    bool advanceAnimations(double timestamp) override;

    private:
    void setNeedsBackgroundAndContentViewUpdate();

    void updateBackgroundAndContentViewsIfNeeded();

    void updateBackgroundAndContentViews();

    void updateTextColors();

    void updateMasking();

    void updateHighlight();

    void updateSelectionIndicator();

    void insertSelectionView();

    void updateSelectionToTransform(bool hideSelection);

    // The info view at its fitting size, centered.
    void positionInfo();

    Color foregroundColor() const;

    void updateSelectionIndicatorGeometry();

    Segment segment_;
    std::shared_ptr<View> info_;
    std::shared_ptr<SegmentLabel> title_;
    std::shared_ptr<LiquidLensView> selectionIndicatorView_;
    ipr::Size contentSize_;
    TimedValue selectionScale_{1, 1, 1};
    TimedValue selectionOpacity_{1, 1, 1};
    bool selected_ = false;
    bool highlighted_ = false;
    bool selectionIndicatorDragged_ = false;
    // Hovered by the pointer interaction.
    bool hovered_ = false;
    // The control's selection indicator is animating onto this segment.
    bool animatingSelectionIndicator_ = false;
    bool momentary_ = false;
    bool controlEnabled_ = true;
    bool mediumFont_ = false;
    // A background and content update is pending.
    bool needsBackgroundAndContentViewUpdate_ = false;
};
} // namespace uiui::detail::segmentedControl
