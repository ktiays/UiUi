//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include <array>
#include <memory>
#include <optional>

namespace uiui {

// UIActivityIndicatorViewStyle.
enum class ActivityIndicatorViewStyle : int {
    Medium = 100,
    Large = 101,
};

// UIActivityIndicatorView built on 8 clockwise vector spoke layers with in-process 16-step discrete
// opacity progression over a 0.8 s cycle.
class ActivityIndicatorView : public View {
    public:
    static constexpr size_t kSpokeCount = 8;
    static constexpr int kStepCount = 16;
    static constexpr double kFullLoopDuration = 0.8;

    explicit ActivityIndicatorView(ActivityIndicatorViewStyle style = ActivityIndicatorViewStyle::Medium);

    ~ActivityIndicatorView() override;

    ActivityIndicatorViewStyle activityIndicatorViewStyle() const;

    void setActivityIndicatorViewStyle(ActivityIndicatorViewStyle style);

    bool hidesWhenStopped() const;

    void setHidesWhenStopped(bool hidesWhenStopped);

    Color color() const;

    // Nullopt restores secondaryLabel.
    void setColor(std::optional<Color> color);

    bool isAnimating() const;

    void startAnimating();

    void stopAnimating();

    ipr::Size sizeThatFits(ipr::Size availableSize) const override;

    void setBounds(ipr::Rect bounds) override;

    void setFrame(ipr::Rect frame) override;

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    void didMoveToWindow() override;

    bool advanceAnimations(double timestamp) override;

    private:
    static ipr::Size defaultSizeForStyle(ActivityIndicatorViewStyle style);

    static Color defaultColorForStyle(ActivityIndicatorViewStyle style);

    static double alphaValueForStep(int step);

    static double widthForGearWidth(double gearWidth);

    double spokeWidthForGearWidth(double gearWidth) const;

    double spokeLengthForGearWidth(double gearWidth) const;

    ipr::Rect animatingImageViewFrameForBounds(ipr::Rect bounds) const;

    void updateSubviewFramesWithBounds(ipr::Rect bounds);

    void setUpAnimation();

    void tearDownAnimation();

    void updateGearGeometry();

    void applyStep(int step);

    std::shared_ptr<ipr::Layer> gearLayer_;
    std::array<std::shared_ptr<ipr::Layer>, kSpokeCount> spokeLayers_{};
    ActivityIndicatorViewStyle activityIndicatorViewStyle_ = ActivityIndicatorViewStyle::Medium;
    std::optional<Color> color_;
    bool hidesWhenStopped_ = true;
    bool isAnimating_ = false;
    int currentStep_ = 0;
    int baseStep_ = 0;
    std::optional<double> startTimestamp_;
};

} // namespace uiui
