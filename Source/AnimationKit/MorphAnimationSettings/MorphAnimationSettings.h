//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Animation/Spring.h"

namespace uiui::detail::animationKit {
// Spring parameters (damping ratio and response in seconds) before applying the global speed multiplier.
struct SpringParameters {
    double dampingRatio = 1;
    double response = 0.4;
};

// Tuning parameters for liquid morph animations, including springs, delays, kicks, and lensing targets.
struct MorphAnimationSettings {
    // Multiplies every response.
    double speed = 0.7;
    SpringParameters mainEjectSpring{0.75, 0.5};
    SpringParameters mainAbsorbSpring{0.8, 0.7};
    // "Collapsed Source": the source becomes the pivot's circle.
    SpringParameters collapsedSourceSpring{1.0, 0.3};
    SpringParameters blurInSpring{1.0, 0.3};
    SpringParameters blurOutSpring{0.8, 0.45};
    // "Lens off": the lensing strength's return, growing and shrinking. The lensing dimension's first step
    // commits together with "Change lensing dimension", which retargets it before it animates a frame, so
    // it has no effect.
    SpringParameters lensingGrowReturnSpring{1.0, 0.6};
    SpringParameters lensingShrinkReturnSpring{1.0, 0.4};
    // "Blur in" scales the lensing portal container to lerp(blurOutMaxScale, blurOutMinScale, clamp((H −
    // 215) / 305, 0, 1)) for a menu of height H.
    double blurOutMinScale = 1.2;
    double blurOutMaxScale = 1.65;
    // The group blob ends a quarter of the way from the button to the menu at a quarter scale.
    double collapsedSourceRatio = 0.25;
    // "Lens off" and "Blur out" at `delay × speed`, growing and shrinking.
    double lensingGrowDelay = 0.12;
    double lensingShrinkDelay = 0.1;
    bool lensingEnabled = true;

    // Every step runs at `delay × speed` from the morph call, where the springs start too; UIKit's first
    // frame appears about 50 ms later only because of its commit and display pipeline. The union of the
    // two SDF elements is blurred by a 20 pt gaussian (CASDFLayer gaussianRadius). It rises on a 0.07 s
    // spring ("Smooth on", 0.1 × speed), holds until "Smooth off" at 0.3 × speed growing and 0.1 × speed
    // shrinking, then returns to zero on a critically damped 0.42 s spring.
    double unionGaussianRadius = 20;
    double unionGrowDuration = 0.3 * 0.7;
    double unionShrinkDuration = 0.1 * 0.7;
    SpringParameters unionRiseSpring{1.0, 0.1};
    SpringParameters unionReturnSpring{1.0, 0.6};
    // Each blob's contents cross-fade with this blur.
    double crossfadeBlur = 4;
    // "Fully expanded" at `fullyExpandedDelay × speed` while growing: the menu blob takes the menu's
    // own corner radius after "Expanded, Overrounded" gave it the menu's width.
    double fullyExpandedDelay = 0.1;
    // Spring used to re-anchor blobs to the source state when reversing a shrinking morph.
    SpringParameters liquidMorphSourceSpring{0.8, 0.3};
    // Vertical kicks: amount(base) = (2a − 1) × base × t, where a is the menu's vertical anchor and t =
    // clamp((H − kickMinimumHeight) / kickHeightRange, kickMinimumFraction, 1) for a menu of height H.
    // Each blob's kick view moves by its amount times the blob's scale. The menu blob's kick rises at once
    // on `kickRiseSpring` and returns at `menuKickReturnDelay × speed` on the main spring; while shrinking
    // the group blob's kick rises and returns at `groupKickReturnDelay × speed`, both on the absorb
    // spring.
    SpringParameters kickRiseSpring{1.0, 0.2};
    double menuKickBase = -80;
    double groupKickBase = 40;
    double kickMinimumHeight = 60;
    double kickHeightRange = 140;
    double kickMinimumFraction = 0.5;
    double menuKickReturnDelay = 0.1;
    double groupKickReturnDelay = 0.15;
    // "Blur in": the lensing layer's gaussian blur radius.
    double lensingBlurRadius = 4;
    double lensingDimensionReference = 250;
    double lensingDisplacement = 75;
    double lensingMinimumAmount = -0.001;

    static const MorphAnimationSettings &standard();

    // A spring for parameters, with the settings' speed applied.
    Spring spring(const SpringParameters &parameters) const;
};
} // namespace uiui::detail::animationKit
