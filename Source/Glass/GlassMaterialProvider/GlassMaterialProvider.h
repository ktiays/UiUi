//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/ColorMatrix.h"
#include "Scene/Layer.h"
#include "UiUi/Traits/TraitCollection.h"
#include <optional>

namespace uiui::detail::glass {
enum class GlassVariant { Regular, Clear, Control, Slider };

// Inputs from which a glass recipe is resolved. Shape size and color scheme determine the resolved
// parameters; Unspecified user interface style resolves as Light.
struct GlassConfiguration {
    GlassVariant variant = GlassVariant::Regular;
    ipr::Size size;
    UserInterfaceStyle userInterfaceStyle = UserInterfaceStyle::Light;
    std::optional<ipr::Color> controlTint;
    // Display scale of the environment in which the glass resolves.
    double displayScale = 3;
};

// How a glass recipe chooses the resolution of its backdrop capture. Fixed stores an explicit scale;
// Perceptual estimates the scale from blur parameters.
struct GlassBackdropScale {
    enum class Kind { Fixed, Perceptual };
    Kind kind = Kind::Perceptual;
    double value = 0;

    bool operator==(const GlassBackdropScale &) const = default;
};

// Resolved layer inputs for a glass surface. Every scalar field interpolates linearly so glass can
// animate smoothly between sizes, variants, or from identity().
struct ResolvedGlass {
    // CASDFElementLayer gradientOvalization.
    double gradientOvalization = 0;
    // glassBackground: refraction.
    double innerRefractionAmount = 0;
    double innerRefractionHeight = 0;
    double outerRefractionAmount = 0;
    double outerRefractionHeight = 0;
    double outerRefractionDistance = 0;
    double outerRefractionOpacity = 0;
    // glassBackground: blur, with inputBlurDistance0 and 1 and the opacities at the four distances.
    double blurRadius = 0;
    double blurDistance = 0;
    double blurDistance1 = 0;
    double blurOpacity0 = 0;
    double blurOpacity1 = 0;
    double blurOpacity2 = 0;
    double blurOpacity3 = 0;
    double blurFillRadius = 0;
    double blurFillDarkenOpacity = 0;
    double blurFillLightenOpacity = 0;
    double blurFillNormalOpacity = 0;
    // glassBackground: face color transfer and fill.
    double faceWhite = 1;
    double faceBlack = 0;
    double faceSaturation = 1;
    double faceFillOpacity = 0;
    double faceOpacity = 0;
    // GlassBackground: inputFaceColorMatrixMaxLumaSDR, the face luminance limit an SDR target uses.
    double faceMaxLuminance = 1;
    // glassBackground: bleed. inputBleedAmount equals inputBleedHeight in every capture.
    double bleed = 0;
    double bleedBlurRadius = 0;
    double bleedOpacity = 0;
    double bleedDistance = 0;
    double bleedWhite = 1;
    double bleedBlack = 0;
    double bleedSaturation = 1;
    // inputBleedDarkenBlend. Not animatable: an interpolated glass takes the destination's value.
    bool bleedDarkenBlend = true;
    // glassBackground: the ring shadow.
    double ringShadowWidth = 0;
    double ringShadowBlurRadius = 0;
    double ringShadowOffset = 0;
    double ringShadowOpacity = 0;
    double ringShadowMask = 1;
    // glassBackground: the drop shadow. inputShadowRadius is not a gaussian standard deviation.
    double shadowOpacity = 0;
    double shadowRadius = 0;
    double shadowOffset = 0;
    ipr::Color shadowColor{0, 0, 0, 0.3f};
    // glassBackground: the key and fill highlight inputs, which IPR renders as glass lighting.
    double lightingAmount = 0;
    double lightingHeight = 0;
    double lightingSpread = 0;
    double lightingOffset = 0;
    double lightingColorBias = -0.3;
    // CASDFKeyFillHighlightEffect: the key and fill lights' spread in radians.
    double highlightSpread = 0;
    // glassForeground.
    double aberrationAmount = 0;
    double aberrationOffset = 0;
    double aberrationAngle = 0;
    double aberrationHeight = 0;
    double foregroundRefractionHeight = 0;
    double foregroundRefractionOffset = 0;
    double foregroundEdgeStart = 0;
    double foregroundEdgeOpacityEnd = 0;
    // ContentLensingView: the displacement of the content under the glass and its map height.
    double contentLensingAmount = 0;
    double contentLensingHeight = 0;
    // The recipe's backdrop scale. Not animatable: an interpolated glass takes the destination's,
    // and the estimate reads the interpolated inputs.
    GlassBackdropScale backdropScale;

    // Identity glass that leaves its backdrop unchanged, used as the starting endpoint when a lens lifts.
    static ResolvedGlass identity();

    // Linearly interpolates resolved glass parameters.
    static ResolvedGlass interpolated(const ResolvedGlass &from, const ResolvedGlass &to, double progress);

    bool operator==(const ResolvedGlass &) const = default;
};

// Resolves a GlassConfiguration into concrete glass layer parameters.
class GlassMaterialProvider {
    public:
    class ResolvedStyleProvider {
        public:
        static ipr::ColorMatrix resolveAdaptiveColor(ipr::Color color, UserInterfaceStyle colorScheme);
    };

    static ResolvedGlass resolve(const GlassConfiguration &configuration);
};
} // namespace uiui::detail::glass
