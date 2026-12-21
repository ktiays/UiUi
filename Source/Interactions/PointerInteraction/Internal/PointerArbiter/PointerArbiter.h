//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Colors/Color.h"
#include "UiUi/Interactions/PointerInteraction/PointerRegion.h"
#include "UiUi/Interactions/PointerInteraction/PointerStyle.h"
#include "Source/Interactions/PointerInteraction/Internal/ContentEffectManager/ContentEffectManager.h"
#include <functional>
#include <memory>
#include <optional>

namespace uiui {
class EventDispatcher;
class View;
} // namespace uiui

namespace uiui::detail {
class DrawnPointerView;

struct PointerLens {
    // The lens's center in window coordinates, its bounds size, corner radius and uniform scale (its
    // transform), its alpha and its tint color (-setTintColor:).
    ipr::Point center;
    ipr::Size size;
    double cornerRadius = 0;
    double scale = 1;
    double alpha = 0;
    // The alpha the lens presents in the current frame: the drawn pointer's, which animates it; 0 when
    // nothing draws the lens.
    double presentedAlpha = 0;
    std::optional<Color> tintColor;
    // The springs the content effect animates the lens with: the geometry with damping ratio 1 and response
    // 0.12 when the lens is visible (presentation opacity of at least 0.05), else at once; the alpha with the
    // effect's damped spring (damping ratio 1, response 0.4).
    bool animatesGeometry = false;
    double alphaDampingRatio = 1;
    double alphaResponse = 0.4;
    // Incremented on each change, so the drawn pointer notices one.
    uint64_t revision = 0;
};

// The pointer's state and the style committed for the region under it. UIKit's arbiter sends the style to
// the pointer's render server (PointerUIServices' PSPointerClientController, out of process), which draws
// the pointer; UiUi has no render server. Its arbiter, one per window, keeps the active style and region,
// the content effects and the plasma lens, and, as a UiUi design, shows the drawn pointer when the scene
// draws the pointer (WindowScene::setDrawsPointer).
class PointerArbiter : public std::enable_shared_from_this<PointerArbiter> {
    public:
    explicit PointerArbiter(const std::shared_ptr<View> &root);

    ~PointerArbiter();

    // The arbiter of the window (or detached root) `view` is in, or null outside one.
    static std::shared_ptr<PointerArbiter> arbiterForView(const View &view);

    // Pointer arbiter state (always active in UiUi).
    int pointerState() const {
        return 1;
    }

    void applyStyle(
        const std::optional<PointerStyle> &style,
        const std::shared_ptr<PointerRegion> &region,
        const std::function<void()> &completion = {}
    );

    // When removing the style of the active region, the active style and region are cleared; then the
    // completion runs.
    void exitRegion(
        const std::shared_ptr<PointerRegion> &region,
        bool removeStyle,
        const std::function<void()> &completion = {}
    );

    const std::optional<PointerStyle> &activePointerStyle() const {
        return activePointerStyle_;
    }

    const std::shared_ptr<PointerRegion> &activePointerRegion() const {
        return activePointerRegion_;
    }

    // The content effects of this window.
    ContentEffectManager &contentEffectManager() {
        return contentEffectManager_;
    }

    // The plasma pointer's lens.
    PointerLens &lens() {
        return lens_;
    }

    const PointerLens &lens() const {
        return lens_;
    }

    // The lens changed: the drawn pointer follows it.
    void lensDidChange();

    // The window this arbiter belongs to: the root of the dispatcher.
    std::shared_ptr<View> rootView() const {
        return root_.lock();
    }

    // UiUi design. The dispatcher reports the pointer's location in window coordinates after each hover frame
    // and each frame of a pressed pointer; `exited` when it left the window. `pressed` while a button is
    // down.
    void pointerDidMove(ipr::Point location, bool exited, bool pressed);

    // UiUi design: while the pointer is locked the drawn pointer is hidden.
    void setPointerLocked(bool locked);

    // UiUi design: the scene's drawsPointer changed.
    void updateDrawnPointer();

    // The drawn pointer view while the scene draws the pointer and it was shown once; for inspection.
    const std::shared_ptr<DrawnPointerView> &drawnPointerView() const {
        return drawnPointerView_;
    }

    // The pointer's last location in window coordinates, while it is in the window.
    const std::optional<ipr::Point> &pointerLocation() const {
        return pointerLocation_;
    }

    bool isPointerPressed() const {
        return pointerPressed_;
    }

    bool isPointerLocked() const {
        return pointerLocked_;
    }

    private:
    void setActiveHoverRegion(
        const std::optional<PointerStyle> &style, const std::shared_ptr<PointerRegion> &region
    );

    bool sceneDrawsPointer() const;

    std::weak_ptr<View> root_;
    std::optional<PointerStyle> activePointerStyle_;
    std::shared_ptr<PointerRegion> activePointerRegion_;
    ContentEffectManager contentEffectManager_;
    PointerLens lens_;
    std::shared_ptr<DrawnPointerView> drawnPointerView_;
    std::optional<ipr::Point> pointerLocation_;
    bool pointerPressed_ = false;
    bool pointerLocked_ = false;
};

} // namespace uiui::detail
