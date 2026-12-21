//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Text/StringLayout/StringLayout.h"
#include "UiUi/Views/View/View.h"
#include <optional>
#include <vector>
#include <string>

namespace uiui {
// A view that displays read-only text, as UILabel. The label lays its text out with StringLayout and
// draws it into its layer at the display scale; it draws again when its text, attributes, size or
// traits change. Text is centered vertically in the bounds, as UILabel draws it.
class Label : public View {
    public:
    Label();

    const std::string &text() const {
        return text_;
    }

    // Replaces the attributed text with plain text in the label's font and color.
    void setText(std::string text);

    const std::optional<AttributedString> &attributedText() const {
        return attributedText_;
    }

    // Runs that leave out their font, color or paragraph style take the label's.
    void setAttributedText(std::optional<AttributedString> text);

    const Font &font() const {
        return font_;
    }

    void setFont(Font font);

    const Color &textColor() const {
        return textColor_;
    }

    void setTextColor(Color color);

    TextAlignment textAlignment() const {
        return textAlignment_;
    }

    void setTextAlignment(TextAlignment alignment);

    LineBreakMode lineBreakMode() const {
        return lineBreakMode_;
    }

    void setLineBreakMode(LineBreakMode mode);

    // The most lines to show; zero shows as many as the bounds allow. One by default.
    size_t numberOfLines() const {
        return numberOfLines_;
    }

    void setNumberOfLines(size_t lines);

    bool isEnabled() const {
        return enabled_;
    }

    void setEnabled(bool enabled);

    bool isHighlighted() const {
        return highlighted_;
    }

    void setHighlighted(bool highlighted);

    const std::optional<Color> &highlightedTextColor() const {
        return highlightedTextColor_;
    }

    void setHighlightedTextColor(std::optional<Color> color);

    // Whether the font follows the preferred content size category: preferred and scaled fonts
    // are looked up again when the trait changes.
    bool adjustsFontForContentSizeCategory() const {
        return adjustsFontForContentSizeCategory_;
    }

    void setAdjustsFontForContentSizeCategory(bool adjusts);

    // Whether the font shrinks, down to the minimum scale factor, so the text fits the bounds.
    bool adjustsFontSizeToFitWidth() const {
        return adjustsFontSizeToFitWidth_;
    }

    void setAdjustsFontSizeToFitWidth(bool adjusts);

    double minimumScaleFactor() const {
        return minimumScaleFactor_;
    }

    void setMinimumScaleFactor(double factor);

    // The width multi-line text wraps at when sizeThatFits is given no width; zero uses the given
    // width.
    double preferredMaxLayoutWidth() const {
        return preferredMaxLayoutWidth_;
    }

    void setPreferredMaxLayoutWidth(double width);

    // The size of the text laid out in the given width (wrapping when more than one line is
    // allowed), rounded up to whole pixels. A single line reports its full width.
    ipr::Size sizeThatFits(ipr::Size size) const override;

    // sizeThatFits for an unlimited size, as UILabel's intrinsicContentSize.
    ipr::Size intrinsicContentSize() const;

    // The rectangle the text occupies when laid out in these bounds with this line limit, at the
    // bounds' origin, as textRectForBounds:limitedToNumberOfLines:.
    virtual ipr::Rect textRectForBounds(ipr::Rect bounds, size_t numberOfLines) const;

    // The baseline of the first and of the last line from the top of the bounds, rounded to the
    // pixel, for text laid out at the top: UILabel's baseline offsets leave out the vertical
    // centering it draws with.
    double firstBaselineOffsetFromTop() const;

    double lastBaselineOffsetFromTop() const;

    // Draws the text again at the next layout, as UIView's setNeedsDisplay; for an owner that showed
    // other content in the label's layer, such as a transition.
    void setNeedsDisplay();

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    void tintColorDidChange() override;

    void ancestorVisualEffectTintModeDidChange() override;

    void monochromaticTreatmentStateDidChange() override;

    MonochromaticTreatment supportedTreatmentForTreatment(MonochromaticTreatment treatment) const override;

    bool autoApplyMonochromaticVCM() const override;

    private:
    AttributedString displayedString() const;

    AttributedString contentEffectString(const AttributedString &string) const;

    void resolveMaterialColor();

    void invalidateMonochromaticTreatment();

    bool materialTextColorFollowsTintColor() const;

    TextAttributes defaultAttributes() const;

    std::shared_ptr<const StringLayout>
    makeLayout(double width, double height, size_t lines, double fontScale) const;

    std::shared_ptr<const StringLayout>
    createLayout(double width, double height, size_t lines, double fontScale) const;

    std::shared_ptr<const StringLayout> fittedLayout(ipr::Size size, double &fontScale) const;

    double pixelScale() const;

    std::string text_;
    std::optional<AttributedString> attributedText_;
    Font font_;
    Color textColor_ = Color::label();
    TextAlignment textAlignment_ = TextAlignment::Natural;
    LineBreakMode lineBreakMode_ = LineBreakMode::TruncatingTail;
    size_t numberOfLines_ = 1;
    bool enabled_ = true;
    bool highlighted_ = false;
    std::optional<Color> highlightedTextColor_;
    bool adjustsFontForContentSizeCategory_ = false;
    bool adjustsFontSizeToFitWidth_ = false;
    double minimumScaleFactor_ = 0;
    double preferredMaxLayoutWidth_ = 0;
    bool needsDisplay_ = true;
    bool lastMaterialFollowsTint_ = false;
    std::shared_ptr<const StringLayout> drawnLayout_;

    // Recent layouts by their constraints: measurement, drawing and baselines ask for the same
    // few. Cleared whenever the text, its attributes or the traits change.
    struct CachedLayout {
        double width;
        double height;
        size_t lines;
        double fontScale;
        std::shared_ptr<const StringLayout> layout;
    };

    mutable std::vector<CachedLayout> layouts_;
    ipr::Size drawnSize_;
    double drawnScale_ = 0;
    double drawnOffset_ = 0;
};
} // namespace uiui
