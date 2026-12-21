//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Images/Image.h"
#include "UiUi/Views/View/View.h"
#include <memory>
#include <optional>

namespace uiui {

enum class ProgressViewStyle : int {
    Default = 0,
    Bar = 1,
};

// UIProgressView backed by UIProgressViewModernVisualElement's geometry, colors and in-process linear
// progress animation.
class ProgressView : public View {
    public:
    explicit ProgressView(ProgressViewStyle style = ProgressViewStyle::Default);

    ~ProgressView() override;

    ProgressViewStyle progressViewStyle() const;

    void setProgressViewStyle(ProgressViewStyle style);

    float progress() const;

    void setProgress(float progress);

    void setProgress(float progress, bool animated);

    const std::optional<Color> &progressTintColor() const;

    void setProgressTintColor(std::optional<Color> color);

    const std::optional<Color> &trackTintColor() const;

    void setTrackTintColor(std::optional<Color> color);

    const std::shared_ptr<const Image> &progressImage() const;

    // Clears progressTintColor.
    void setProgressImage(std::shared_ptr<const Image> image);

    const std::shared_ptr<const Image> &trackImage() const;

    void setTrackImage(std::shared_ptr<const Image> image);

    EdgeInsets alignmentRectInsets() const;

    ipr::Size sizeThatFits(ipr::Size availableSize) const override;

    // Clamps height to sizeThatFits.
    void setBounds(ipr::Rect bounds) override;

    // Clamps height to sizeThatFits.
    void setFrame(ipr::Rect frame) override;

    void setSemanticContentAttribute(SemanticContentAttribute attribute) override;

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    void tintColorDidChange() override;

    bool advanceAnimations(double timestamp) override;

    private:
    struct ProgressAnimation {
        double fromProgress = 0.0;
        double toProgress = 0.0;
        double fromAlpha = 0.0;
        double toAlpha = 0.0;
        double duration = 0.0;
        std::optional<double> startTimestamp;
    };

    static ipr::Size defaultSize();

    void setProgressAnimated(float progress, double duration);

    Color defaultTrackColorForCurrentStyle() const;

    void updateImages();

    void applyCustomImage(
        const std::shared_ptr<ipr::Layer> &targetLayer,
        const std::shared_ptr<const Image> &image,
        ipr::Size size
    ) const;

    void layoutProgressLayers();

    void resizeHeightToFit();

    std::shared_ptr<ipr::Layer> trackLayer_;
    std::shared_ptr<ipr::Layer> progressLayer_;
    ProgressViewStyle progressViewStyle_ = ProgressViewStyle::Default;
    float progress_ = 0.0f;
    double displayedProgress_ = 0.0;
    double displayedAlpha_ = 0.0;
    std::optional<ProgressAnimation> progressAnimation_;
    bool isAnimating_ = false;
    std::optional<Color> progressTintColor_;
    std::optional<Color> trackTintColor_;
    std::shared_ptr<const Image> progressImage_;
    std::shared_ptr<const Image> trackImage_;
};

} // namespace uiui
