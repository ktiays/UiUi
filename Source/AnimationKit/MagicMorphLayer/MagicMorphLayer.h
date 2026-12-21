//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include <memory>
#include <vector>

namespace ipr {
class BlurFilter;
class PortalLayer;
} // namespace ipr

namespace uiui::detail::animationKit {
// What a blob shows of another layer, replayed through a portal.
struct MorphContent {
    std::shared_ptr<ipr::Layer> layer;
    // The replayed rectangle, in the layer's coordinates.
    ipr::Rect rect;
    // Suppresses the layer's own placement while the portal exists.
    bool hidesSource = false;
};

// MagicMorphLayer.currentMorphingAxis: which of the content's sides a destination is scaled to follow.
enum class MorphingAxis { None, Width, Height };

// One destination of a blob, a MagicMorphTransformLayer: the content it replays, the size of the
// item it came from, and its progress (1 while it is the blob's top destination).
struct MorphDestination {
    // Identifies the destination's transform layer across updates.
    int identifier = 0;
    MorphContent content;
    ipr::Size itemSize;
    double progress = 0;
};

class MagicMorphLayer {
    public:
    MagicMorphLayer();

    ~MagicMorphLayer();

    const std::shared_ptr<ipr::Layer> &layer() const {
        return layer_;
    }

    // Places the blob and its destinations, bottom first; the last is drawn on top. - The transformer: for
    // a destination of item size iw × ih, sx = w / iw and sy = h / ih, folded by the axis (Width: sy = sx;
    // Height: sx = sy); the transform layer is scaled by them, with bounds (iw, h / sx) at (w / 2, 0) for
    // Width, (w / sy, ih) at (w / 2, 0) for Height, (iw, ih) at (w / 2, 0) otherwise. - The destination
    // transformer: opacity p and a Gaussian blur of (1 − p) × `crossBlur`.
    void update(
        ipr::Size content,
        ipr::Point center,
        ipr::Point scale,
        MorphingAxis axis,
        const std::vector<MorphDestination> &destinations,
        double crossBlur
    );

    // Drops the portals, which restores hidden sources.
    void clearContents();

    private:
    struct Transform {
        int identifier = 0;
        std::shared_ptr<ipr::Layer> layer;
        // Clips the replay to the item's rectangle: a portal replays its whole source, and the
        // source can be larger than the item (a bar's group content spans the bar's row).
        std::shared_ptr<ipr::Layer> clip;
        std::shared_ptr<ipr::PortalLayer> portal;
        std::shared_ptr<ipr::BlurFilter> blur;
        std::shared_ptr<ipr::Layer> source;
        ipr::Rect rect;
    };

    void setContent(Transform &transform, const MorphContent &content);

    std::shared_ptr<ipr::Layer> layer_;
    std::vector<Transform> transforms_;
};
} // namespace uiui::detail::animationKit
