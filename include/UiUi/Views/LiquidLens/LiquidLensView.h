//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Views/View/View.h"
#include "UiUi/Interactions/FlexInteraction/FlexInteraction.h"
#include <functional>
#include <optional>

namespace uiui {
enum class LiquidLensStyle { Small, Large };

// The spring a lens change of lift state animates with: the variant spec's liftSpring or unLiftSpring.
struct LiquidLensSpring {
    double response = 0;
    double dampingRatio = 1;
    double retargetImpulse = 0;
};

struct LiquidLensRestingShadow {
    Color color = Color::black();
    double opacity = 0;
    double radius = 0;
    ipr::Size offset{};

    bool operator==(const LiquidLensRestingShadow &) const = default;
};

// Changes made alongside a lift state change. The argument is the spring UIKit runs them in, or
// nothing when they apply without animation (the state was already current, or the change is
// not animated).
using LiquidLensAlongsideAnimations = std::function<void(const std::optional<LiquidLensSpring> &)>;

// A noninteractive lens in the receiver's local coordinate space. The private
// material view owns its FlexInteraction; controls own selection and dragging.
class LiquidLensView : public View {
    public:
    explicit LiquidLensView(LiquidLensStyle style = LiquidLensStyle::Small);

    ~LiquidLensView() override;

    void setLensGeometry(ipr::Point center, ipr::Size restingSize, ipr::Size liftedSize);

    // The lens size UIKit's -bounds reports: the size its alongside animations set (the lifted or
    // the resting one, at once) while the presented size animates. Flex computes from it. Empty
    // (the default) uses the size the lens's own lift heads to; an owner that animates the size
    // itself and passes the presented one to setLensGeometry sets it.
    void setModelSize(std::optional<ipr::Size> size);

    void setLifted(bool lifted, bool animated = true, LiquidLensAlongsideAnimations alongside = {});

    bool isLifted() const;

    double liftProgress() const;

    double expansionProgress() const;

    ipr::Rect lensRect() const;

    ipr::Rect projectedLensRect() const;

    FlexUpdate flexOutput() const;

    std::shared_ptr<FlexInteraction> flexInteraction() const;

    // Source content uses receiver coordinates and stays stationary under Flex.
    // The portal holds a weak reference; the caller owns the source layer.
    void setLiftedContent(const std::shared_ptr<ipr::Layer> &content);

    // The isolated content group uses receiver coordinates. The lens owns the
    // destination-out shape and follows geometry, Flex, visibility and lifetime.
    // The container is weak; pass nullptr to remove the cutout.
    void setContentCutoutContainer(const std::shared_ptr<ipr::Layer> &container);

    // An optional resting fill is independent of the Small/Large optical and
    // spring variant. Clearing it restores the variant's default background. The
    // color resolves with the lens's trait collection.
    void setRestingBackgroundColor(std::optional<Color> color);

    std::optional<Color> restingBackgroundColor() const;

    void setRestingShadow(std::optional<LiquidLensRestingShadow> shadow);

    std::optional<LiquidLensRestingShadow> restingShadow() const;

    void setWarpsContentBelow(bool enabled);

    bool warpsContentBelow() const;

    // Defaults to the window. The external portal escapes ancestor clipping.
    void setLiftedContainerView(const std::shared_ptr<View> &container);

    void setGeometryChanged(std::function<void()> callback);

    /// Keeps the in-bar lens replay attached even while the lifted copy fully covers it.
    /// Measurement and test hook; the default detaches the invisible replay.
    void setRetainsLocalPortal(bool retains);

    /// Whether the material's content warps are clipped to the lens field frame (default on).
    /// Measurement and test hook.
    void setClipsWarpsToField(bool clips);

    void forceUnliftWithoutAnimations();

    void setHidden(bool hidden) override;

    protected:
    bool advanceAnimations(double timestamp) override;

    void didMoveToWindow() override;

    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    void tintColorDidChange() override;

    void updatePrivateSubviewGeometry(ipr::Rect) override;

    private:
    void ensureMaterial();

    void updateMaterial();

    void actuallySetLifted(bool lifted, bool animated, const LiquidLensAlongsideAnimations &alongside);

    // The clock the hang time is measured with: the host's media time, or the event dispatcher's
    // clock in a scene without one. Empty outside a window.
    std::optional<double> currentTime() const;

    LiquidLensSpring geometrySpring(bool lifted) const;

    void retarget(bool lifted);

    void updatePortal();

    void updateContentCutout();

    struct Storage;
    std::unique_ptr<Storage> storage_;
};
} // namespace uiui
