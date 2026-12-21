//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/AnimationKit/LiquidMorphAnimation/MorphAnimationContext.h"
#include "Source/AnimationKit/MagicMorphLayer/MagicMorphLayer.h"
#include "Source/AnimationKit/MorphAnimationSettings/MorphAnimationSettings.h"
#include "Source/AnimationKit/SpringAnimationState/SpringAnimationState.h"
#include <array>
#include <functional>
#include <optional>
#include <vector>

namespace ipr {
class BlurFilter;
class DisplacementMapFilter;
class SDFElementLayer;
class SDFLayer;
} // namespace ipr

namespace uiui::detail::animationKit {
// One side of a morph in the container's coordinates: the item's model size about its presented
// centre (a targeted preview's frame).
struct MorphItem {
    MorphContent content;
    ipr::Rect frame;
    double cornerRadius = 0;
    // The presented scale the item starts from, such as a glass group's flex.
    double scale = 1;
    // The item's vertical anchor: 0 for a menu that hangs down from its source, 1 for one that
    // rises from it. It sets the direction of the kick.
    double anchorY = 0;
    // Coordinator handed back to the context when configuring reparenting views.
    std::shared_ptr<MorphItemCoordinator> coordinator;
};

// The pivot a morph passes through: the tapped control's bounds. Its height sets the circle the
// expanded item grows out of.
struct MorphPivot {
    MorphContent content;
    ipr::Rect frame;
    std::shared_ptr<MorphItemCoordinator> coordinator;
};

// An SDF element AnimationKit adds to the host's glass group ("Add SDF Elements").
struct MorphShape {
    ipr::Rect rect;
    double cornerRadius = 0;
};

class LiquidMorphAnimation {
    public:
    // Without a context (such as geometry tests), steps place no container and configure no reparenting
    // views.
    explicit LiquidMorphAnimation(
        std::shared_ptr<MorphAnimationContext> context = nullptr,
        const MorphAnimationSettings &settings = MorphAnimationSettings::standard()
    );

    ~LiquidMorphAnimation();

    // The lensing layer holding both blobs, covering the container; the context's shared animation
    // container holds it above the container's glass, and the host sizes it with setContainerSize.
    const std::shared_ptr<ipr::Layer> &layer() const {
        return lensing_;
    }

    void setContainerSize(ipr::Size size);

    // The screen scale AnimationKit's context reports: one pixel is the settling threshold of the
    // point-valued channels.
    void setPointScale(double scale) {
        pointScale_ = scale > 0 ? scale : 1;
    }

    // Grows the collapsed item into the expanded one through the pivot, or, with `expanding`
    // false, shrinks it back. A morph in the other direction continues from the running blobs; one in
    // the same direction takes new geometry. `hostSpring` is the spring of the host's animation
    // block around the call, without the settings' speed: a blob that already shows an item lays it
    // out in that block.
    void morph(
        const MorphItem &collapsed,
        const MorphItem &expanded,
        const MorphPivot &pivot,
        bool expanding,
        std::optional<SpringParameters> hostSpring = std::nullopt
    );

    // Advances by `delta` seconds, then applies the steps that have come due, as UIKit's step timer
    // does between frames; false once every channel has settled and no step is pending.
    bool advance(double delta);

    bool isExpanding() const {
        return expanding_;
    }

    // The menu's destination progress in its blob: 0 at the collapsed item, 1 at the expanded one;
    // overshoots.
    double progress() const;

    // The expanded blob, then the collapsed one.
    std::array<MorphShape, 2> shapes() const;

    // The blur of the blobs' union: the glass group's and the lensing field's gaussianRadius.
    double unionGaussianRadius() const {
        return unionRadius_.presented();
    }

    // Removes the portals, restoring the items' contents in place.
    void finish();

    private:
    // The items MagicMorphAnimation tells apart (its destinations).
    enum class ItemKind { Pivot, Group, Menu };

    // The states morph builds.
    enum class StateName { Pivot, Source, CollapsedSource, Quarter, Overrounded, Menu };

    struct State {
        StateName name = StateName::Pivot;
        ItemKind kind = ItemKind::Pivot;
        ipr::Point center;
        ipr::Size size;
        ipr::Point scale{1, 1};
        double radius = 0;
        // The destination's item size.
        ipr::Size itemSize;
        // The centre the geometry tracking derives for the item, when it differs.
        std::optional<ipr::Point> trackedCenter;
    };

    // How a write reaches the runtime: set at once, animated in a block with a spring, or
    // retargeting only (the geometry tracking's perform).
    struct Write {
        enum class Kind { Immediate, Animated, RetargetOnly };

        Kind kind = Kind::Immediate;
        double dampingRatio = 1;
        double response = 1;
    };

    struct Destination {
        ItemKind kind = ItemKind::Pivot;
        ipr::Size itemSize;
        double radius = 0;
        SpringAnimationState progress{0};
    };

    // A MagicMorphAnimation with its view, MagicMorphLayer and kick view.
    struct Blob {
        SpringAnimationState x;
        SpringAnimationState y;
        SpringAnimationState scaleX{1};
        SpringAnimationState scaleY{1};
        // MagicMorphLayer's contentWidth / contentHeight and radii properties.
        SpringAnimationState width;
        SpringAnimationState height;
        SpringAnimationState radius;
        SpringAnimationState kickAmount;
        SpringAnimationState kickScale{1};
        ipr::Size viewSize;
        // Bottom first; the last is the top destination.
        std::vector<Destination> destinations;
        MorphingAxis axis = MorphingAxis::None;
        bool contentSizeChanged = false;
        bool needsLayout = false;
        std::vector<ItemKind> items;
        std::optional<State> lastState;
        Write lastWrite;
        MagicMorphLayer layer;
    };

    struct Step {
        double time = 0;
        std::function<void()> action;
    };

    std::array<State, 6> states() const;

    const State &state(const std::array<State, 6> &all, StateName name) const {
        return all[static_cast<size_t>(name)];
    }

    Write stepWrite(const SpringParameters &parameters) const;

    void
    write(SpringAnimationState &channel, double value, const Write &how, double componentEpsilon = 0) const;

    // Initializes a blob at its target state without animation.
    void setUp(Blob &blob, const State &target);

    // Animates a blob toward the target state using the supplied spring parameters.
    void animate(Blob &blob, const State &target, const Write &how, const std::optional<Write> &host);

    // Updates blob layer geometry and destination progress channels.
    void layout(Blob &blob, const Write &how);

    bool setViewSize(Blob &blob, ipr::Size size);

    // The geometry tracking frame.
    void track(Blob &blob);

    MorphingAxis morphAxis(ipr::Size itemSize, ipr::Size bounds) const;

    // (2a − 1) × base × t for the expanded item.
    double kickAmount(double base) const;

    void writeLensing(bool lensing);

    void writeUnion(bool smooth);

    // The end of a step: the shared container is placed before the step's writes and the reparenting views
    // configured after them with the items the step morphed the menu blob and the group blob to.
    void configureHierarchy(ItemKind menuItem);

    void configureReparentingView(ItemKind menuItem, ItemKind groupItem);

    const MorphItemCoordinator *coordinator(ItemKind kind) const;

    void schedule(double time, std::function<void()> action);

    bool advanceBlob(Blob &blob, double delta);

    MorphShape shape(const Blob &blob) const;

    MorphContent content(ItemKind kind) const;

    void updateLayers();

    std::shared_ptr<MorphAnimationContext> context_;
    MorphAnimationSettings settings_;
    MorphItem collapsed_;
    MorphItem expanded_;
    MorphPivot pivot_;
    bool expanding_ = true;
    bool running_ = false;
    double time_ = 0;
    std::vector<Step> steps_;
    Blob menuBlob_;
    Blob groupBlob_;
    // The lensing key paths: the lensing layer's displacementMap.inputAmount and gaussianBlur.inputRadius,
    // the lensing field's effect.height, the portal container's sublayerTransform scale and the field's
    // union gaussianRadius, with the lensing layers' initial values.
    SpringAnimationState lensingAmount_{-0.001};
    SpringAnimationState lensingBlur_{0};
    SpringAnimationState lensingHeight_{20};
    SpringAnimationState lensingScale_{1};
    SpringAnimationState unionRadius_{0};
    double pointScale_ = 1;
    ipr::Size containerSize_;
    std::shared_ptr<ipr::Layer> lensing_;
    std::shared_ptr<ipr::Layer> portalContainer_;
    std::shared_ptr<ipr::SDFLayer> lensingField_;
    std::vector<std::shared_ptr<ipr::SDFElementLayer>> lensingElements_;
    std::shared_ptr<ipr::BlurFilter> lensingBlurFilter_;
    std::shared_ptr<ipr::DisplacementMapFilter> lensingDisplacement_;
};
} // namespace uiui::detail::animationKit
