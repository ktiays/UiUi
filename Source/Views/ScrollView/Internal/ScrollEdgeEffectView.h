//
//  Created by ktiays on 2026/9/26.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Animation/Spring.h"
#include "UiUi/Views/View/View.h"
#include "Scene/BackdropLayer.h"
#include "Scene/ColorMatrixFilter.h"
#include "Scene/VariableBlurFilter.h"
#include <optional>

namespace uiui::detail {
// Visual variant of a scroll edge effect.
enum class ScrollEdgeEffectVariant {
    // A blur under the status bar (glass/statusBar).
    StatusBar,
    // A tinted, saturated blur under a titled bar, closed by a keyline (thinFilm(floating)).
    ThinFilm,
    // A blur fading into the background (soft).
    Soft,
};

// What the effect is laid out and drawn from. Lengths are points from the scroll view's top edge.
struct ScrollEdgeEffectConfiguration {
    ScrollEdgeEffectVariant variant = ScrollEdgeEffectVariant::StatusBar;
    double width = 0;
    // Where the edge's bars end: the bar's bottom for a thin film, the status bar otherwise.
    double effectInset = 0;
    double statusBarInset = 0;
    double barHeight = 54;
    // A thin film without a bar (the hard style) blurs its pocket evenly.
    bool ramps = true;
    // The scroll view's background, which tints the content; none for a clear background.
    std::optional<ipr::Color> tint;
    bool dark = false;
    double displayScale = 1;

    bool operator==(const ScrollEdgeEffectConfiguration &) const = default;
};

// Scroll edge effect view placed above scroll content, spanning the edge's inset plus 40 points.
// Its pocket backdrop layer blurs content beneath bars with a variable blur ramped by an ease-in-ease-out
// mask, blends a wide blur fill over it, and for thin-film variants raises saturation. The replay layer
// below the pocket tints content with the background first.
class ScrollEdgeEffectView final : public View {
    public:
    ScrollEdgeEffectView();

    // Applies the configuration. A new variant animates only when `variantAnimated` (the bar changed
    // inside its 0.2 second animation): the pocket's height moves from the previous one with its top
    // edge fixed, and the tint fades in its previous geometry, both over 0.2 seconds with CA's
    // ease-in-ease-out curve; the masks, keyline and view frame switch at once.
    void configure(const ScrollEdgeEffectConfiguration &configuration, bool variantAnimated);

    // Shows the effect where content lies under the edge; `animated` starts UIKit's 0.35 second
    // spring from the presented alpha at rest.
    void setShown(bool shown, bool animated);

    protected:
    bool advanceAnimations(double timestamp) override;

    private:
    struct Transition {
        double from = 0;
        double to = 0;
        double value = 0;
        double elapsed = 0;
        bool running = false;

        void set(double target, bool animated);

        bool advance(double delta);
    };

    void applyFilters();

    void applyGeometry();

    ScrollEdgeEffectConfiguration configuration_;
    bool configured_ = false;
    std::shared_ptr<ipr::Layer> container_;
    std::shared_ptr<ipr::Layer> replay_;
    std::shared_ptr<ipr::BackdropLayer> pocket_;
    std::shared_ptr<ipr::Layer> blurMask_;
    std::shared_ptr<ipr::Layer> keyline_;
    std::shared_ptr<ipr::VariableBlurFilter> blur_ = std::make_shared<ipr::VariableBlurFilter>();
    std::shared_ptr<ipr::ColorMatrixFilter> saturation_ = std::make_shared<ipr::ColorMatrixFilter>();
    Transition pocketHeight_;
    Transition replayOpacity_;
    // The tint's height: the thin film's pocket, kept while the tint fades out of a switch.
    double replayHeight_ = 0;
    double transitionTimestamp_ = -1;
    // The visibility: the view's alpha, springing toward 0 or 1.
    double visibility_ = 0;
    double visibilityVelocity_ = 0;
    double visibilityTarget_ = 0;
    double visibilityTimestamp_ = -1;
};
} // namespace uiui::detail
