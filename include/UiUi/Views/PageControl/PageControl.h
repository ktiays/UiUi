//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Images/Image.h"
#include "UiUi/Views/Control/Control.h"
#include "UiUi/Views/VisualEffectView/VisualEffectView.h"
#include "UiUi/VisualEffects/BlurEffect.h"
#include "UiUi/VisualEffects/GlassEffect.h"
#include "UiUi/VisualEffects/VisualEffect.h"
#include <memory>
#include <optional>

namespace uiui {

class LongPressGestureRecognizer;
class TapGestureRecognizer;

// UIPageControlBackgroundStyle.
enum class PageControlBackgroundStyle : int { Automatic = 0, Prominent = 1, Minimal = 2 };

enum class PageControlDirection : int {
    Natural = 0,
    LeftToRight = 1,
    RightToLeft = 2,
    TopToBottom = 3,
    BottomToTop = 4
};

// UIPageControlInteractionState.
enum class PageControlInteractionState : int { None = 0, Discrete = 1, Continuous = 2 };

// Interactive page indicator strip with capsule blur or Liquid Glass platter, 10-dot sliding overflow
// window with cubic edge-scale falloff, discrete tap stepping, and continuous 0.15 s long-press scrubbing.
class PageControl : public Control {
    public:
    PageControl();

    ~PageControl() override;

    // Clamps negative values to 0, clamps currentPage, and updates hidden when hidesForSinglePage.
    int numberOfPages() const;

    void setNumberOfPages(int pages);

    // Clamps to [0, max(0, pages - 1)] and animates the displayed indicator in-process without sending
    // ValueChanged.
    int currentPage() const;

    void setCurrentPage(int page);

    bool hidesForSinglePage() const;

    void setHidesForSinglePage(bool hides);

    PageControlBackgroundStyle backgroundStyle() const;

    void setBackgroundStyle(PageControlBackgroundStyle style);

    PageControlDirection direction() const;

    void setDirection(PageControlDirection direction);

    PageControlInteractionState interactionState() const;

    bool allowsContinuousInteraction() const;

    void setAllowsContinuousInteraction(bool allows);

    const std::optional<Color> &pageIndicatorTintColor() const;

    void setPageIndicatorTintColor(std::optional<Color> color);

    const std::optional<Color> &currentPageIndicatorTintColor() const;

    void setCurrentPageIndicatorTintColor(std::optional<Color> color);

    std::shared_ptr<const Image> preferredIndicatorImage() const;

    void setPreferredIndicatorImage(std::shared_ptr<const Image> image);

    std::shared_ptr<const Image> indicatorImageForPage(int page) const;

    void setIndicatorImage(std::shared_ptr<const Image> image, int page);

    std::shared_ptr<const Image> preferredCurrentPageIndicatorImage() const;

    void setPreferredCurrentPageIndicatorImage(std::shared_ptr<const Image> image);

    std::shared_ptr<const Image> currentPageIndicatorImageForPage(int page) const;

    void setCurrentPageIndicatorImage(std::shared_ptr<const Image> image, int page);

    // Defaults to BlurEffect::effectWithStyle(BlurEffectStyle::SystemThinMaterial) (style 7).
    std::shared_ptr<VisualEffect> platterEffect() const;

    void setPlatterEffect(std::shared_ptr<const VisualEffect> effect);

    // Throws std::invalid_argument when pageCount < 0.
    ipr::Size sizeForNumberOfPages(int pageCount) const;

    ipr::Size sizeThatFits(ipr::Size availableSize) const override;

    // Gesture recognizers replace legacy tracking.
    bool shouldTrack() const override {
        return false;
    }

    ControlEvent controlEventsForActionTriggered() const override {
        return ControlEvent::ValueChanged;
    }

    std::shared_ptr<View> hitTest(ipr::Point point) override;

    bool gestureRecognizerShouldBegin(const GestureRecognizer &gestureRecognizer) override;

    void touchesBegan(const Touches &touches, const Event &event) override;

    void setSemanticContentAttribute(SemanticContentAttribute attribute) override;

    // Internal inspection accessors for focused hierarchy, layout, and platter material tests.
    std::shared_ptr<View> contentViewForTesting() const;

    std::shared_ptr<VisualEffectView> platterBackgroundViewForTesting() const;

    std::shared_ptr<View> indicatorViewForPageForTesting(int page) const;

    bool isPlatterExpandedForTesting() const;

    double continuousStartIndexForTesting() const;

    double indicatorScaleForPageForTesting(int page) const;

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    void didMoveToWindow() override;

    void didMoveFromWindow(
        const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow
    ) override;

    bool advanceAnimations(double timestamp) override;

    private:
    void ensurePrepared();

    void updateCurrentPage(int page, bool updateDisplayImmediately);

    void emitValueChanged();

    bool isVertical() const;

    void didTapPageControl(TapGestureRecognizer &recognizer);

    void didScrubPageControl(LongPressGestureRecognizer &recognizer);

    struct Storage;
    std::unique_ptr<Storage> storage_;
};

} // namespace uiui
