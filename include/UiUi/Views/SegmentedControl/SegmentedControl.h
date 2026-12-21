//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/Control/Control.h"
#include "UiUi/Images/Image.h"

namespace uiui {
class LiquidLensView;
struct LiquidLensSpring;

struct Segment {
    // Shown when the segment has no image.
    std::string title;
    // Displayed image content. Zero width uses automatic sizing.
    std::shared_ptr<const Image> image;
    bool enabled = true;
    double width = 0;
};

class SegmentedControl : public Control {
    public:
    SegmentedControl();

    ~SegmentedControl() override;

    // UIControl.selected, which the private per-segment overload below would otherwise hide.
    using Control::setSelected;

    void setSegments(std::vector<Segment> segments);

    std::vector<Segment> segments() const;

    size_t numberOfSegments() const;

    void insertSegment(Segment segment, size_t index);

    void removeSegment(size_t index);

    void removeAllSegments();

    void setTitle(std::string title, size_t index);

    void setImage(std::shared_ptr<const Image> image, size_t index);

    void setSegmentEnabled(bool enabled, size_t index);

    void setWidth(double width, size_t index);

    std::optional<size_t> selectedSegmentIndex() const;

    // Programmatic changes never send ValueChanged. A null index clears selection.
    void setSelectedSegmentIndex(std::optional<size_t> index, bool animated = false);

    bool isMomentary() const;

    void setMomentary(bool momentary);

    bool apportionsSegmentWidthsByContent() const;

    void setApportionsSegmentWidthsByContent(bool enabled);

    // Whether the segments run right to left: the effective layout direction. Indices stay logical.
    bool isRightToLeft() const {
        return effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    }

    void setSemanticContentAttribute(SemanticContentAttribute attribute) override;

    std::optional<size_t> highlightedSegmentIndex() const;

    // Frames use control coordinates and preserve logical indices in RTL layout.
    std::vector<ipr::Rect> segmentFrames() const;

    std::shared_ptr<LiquidLensView> liquidLensView() const;

    ipr::Size sizeThatFits(ipr::Size availableSize) const override;

    ControlEvent controlEventsForActionTriggered() const override {
        return ControlEvent::ValueChanged;
    }

    bool gestureRecognizerShouldBegin(const GestureRecognizer &gestureRecognizer) override;

    std::shared_ptr<PointerRegion> pointerInteractionRegionForRequest(
        PointerInteraction &interaction,
        const PointerRegionRequest &request,
        const std::shared_ptr<PointerRegion> &defaultRegion
    ) override;

    // The selected segment lifts (UISegmentedControlPointerLiftEffect) over its frame inset by the
    // selection indicator's inset, previewed in the control's superview (past a clipping superview and a
    // visual effect view); another segment is highlighted (UISegmentedControlPointerHighlightEffect) over
    // its frame adjusted for the dividers by its position. The shape's corner radius is the control's,
    // less the indicator's inset for the selected segment. A region that is not a segment's hides the
    // pointer.
    std::optional<PointerStyle> pointerInteractionStyleForRegion(
        PointerInteraction &interaction, const std::shared_ptr<PointerRegion> &region
    ) override;

    void pointerInteractionWillEnterRegion(
        PointerInteraction &interaction,
        const std::shared_ptr<PointerRegion> &region,
        PointerInteractionAnimator &animator
    ) override;

    void pointerInteractionWillExitRegion(
        PointerInteraction &interaction,
        const std::shared_ptr<PointerRegion> &region,
        PointerInteractionAnimator &animator
    ) override;

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    void didMoveToWindow() override;

    void stateDidChange() override;

    bool beginTracking(const std::shared_ptr<Touch> &touch, const Event &event) override;

    bool continueTracking(const std::shared_ptr<Touch> &touch, const Event &event) override;

    void endTracking(const std::shared_ptr<Touch> &touch, const Event &event) override;

    void cancelTracking(const Event *event) override;

    bool advanceAnimations(double timestamp) override;

    private:
    class ValueChangedDeferral;

    void ensureSubviews();

    void updateSegments();

    void updateAppearance();

    void trackingBegan(ipr::Point point, double deliveryTime);

    void trackingMoved(ipr::Point point, ipr::Point previousPoint);

    void trackingEnded(ipr::Point point);

    void trackingCancelled();

    // Ends input tracking when segments, momentary mode or enablement change under it.
    void resetTracking();

    void tapSegmentAtPoint(ipr::Point point, bool touchDown, double deliveryTime);

    void setSelectedSegmentIndex(std::optional<size_t> index, bool notify, bool animate);

    void setSelected(bool selected, size_t index, bool forceInfoDisplay);

    void emitValueChanged();

    void sendValueChanged();

    void clearSelectedSegment();

    void highlightSegment(std::optional<size_t> index);

    void setHighlightedSegmentHighlighted(bool highlighted);

    void setHoverOnSegment(std::optional<size_t> index, bool hovered);

    void hoverOnSegment(size_t index);

    void hoverOffSegment(size_t index);

    void animationDidStop(bool finished);

    // UiUi design: suppresses pointer platters whose source hierarchy is concurrently replayed by the
    // control's visible selection lens.
    void updatePointerPlatters();

    std::optional<size_t> segmentIndexToHighlight(bool &highlight) const;

    bool disableSlidingControl() const;

    void updateSelectionIndicator();

    void insertSelectionViewForSegment(size_t index);

    void updateSelectionToSegment(size_t index, bool highlight, bool shouldAnimate, bool sameSegment);

    std::optional<size_t> closestSegmentIndexAtPoint(ipr::Point point) const;

    bool pointMostlyInside(ipr::Point point) const;

    void
    setIndicatorSize(ipr::Size size, const std::optional<LiquidLensSpring> &spring, bool smoothDraggedWidth);

    struct Storage;
    std::unique_ptr<Storage> storage_;
};
} // namespace uiui
