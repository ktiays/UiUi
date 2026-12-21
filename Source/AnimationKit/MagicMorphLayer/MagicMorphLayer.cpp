//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/AnimationKit/MagicMorphLayer/MagicMorphLayer.h"
#include "Scene/BlurFilter.h"
#include "Scene/PortalLayer.h"
#include <algorithm>

namespace uiui::detail::animationKit {
namespace {
ipr::Transform3D scaleTransform(double x, double y) {
    return ipr::Transform3D::scale(x, y);
}
} // namespace

MagicMorphLayer::MagicMorphLayer() : layer_(std::make_shared<ipr::Layer>()) {
    layer_->setName("MagicMorphLayer");
}

MagicMorphLayer::~MagicMorphLayer() = default;

void MagicMorphLayer::setContent(Transform &transform, const MorphContent &content) {
    if (transform.source != content.layer || transform.rect != content.rect) {
        transform.source = content.layer;
        transform.rect = content.rect;
        transform.portal->setSourceLayer(content.layer);
        // Configure the portal to mirror opacity and optionally hide the source layer while replaying
        // centered within the portal's bounds.
        transform.portal->setHidesSourceLayer(content.hidesSource);
        transform.portal->setMatchesOpacity(true);
        transform.portal->setHidesSourceLayerInOtherPortals(false);
        // AnimationKit's portal replays the item's own view; here the item is a rectangle of its
        // source, so only that rectangle is replayed, and the destination's blur applies to it alone.
        transform.clip->setFrame({0, 0, content.rect.size.width, content.rect.size.height});
    }
    if (content.layer) {
        // -[MagicMorphTransformLayer layoutSublayers] gives the portal the source's bounds and centre at
        // every layout, so a source that changes size is followed.
        const auto bounds = content.layer->bounds();
        transform.portal->setFrame(
            {bounds.origin.x - content.rect.origin.x,
             bounds.origin.y - content.rect.origin.y,
             bounds.size.width,
             bounds.size.height}
        );
    }
}

void MagicMorphLayer::update(
    ipr::Size content,
    ipr::Point center,
    ipr::Point scale,
    MorphingAxis axis,
    const std::vector<MorphDestination> &destinations,
    double crossBlur
) {
    const double w = content.width;
    const double h = content.height;
    layer_->setBounds({0, 0, w, h});
    layer_->setPosition(center);
    layer_->setTransform(scaleTransform(scale.x, scale.y));
    // Transform layers follow their destinations; the sublayer order follows the destinations'.
    std::vector<Transform> ordered;
    for (const auto &destination : destinations) {
        auto found = std::find_if(transforms_.begin(), transforms_.end(), [&](const Transform &transform) {
            return transform.identifier == destination.identifier;
        });
        if (found != transforms_.end()) {
            ordered.push_back(std::move(*found));
            transforms_.erase(found);
            continue;
        }
        Transform transform;
        transform.identifier = destination.identifier;
        transform.layer = std::make_shared<ipr::Layer>();
        transform.layer->setName("MagicMorphTransformLayer");
        transform.layer->setAnchorPoint({0.5, 0});
        transform.portal = std::make_shared<ipr::PortalLayer>();
        // MagicMorphTransformLayer's initializer.
        transform.portal->setAllowsBackdropGroups(true);
        transform.blur = std::make_shared<ipr::BlurFilter>();
        transform.clip = std::make_shared<ipr::Layer>();
        transform.clip->setClipToBounds(true);
        transform.clip->addSublayer(transform.portal);
        transform.layer->addSublayer(transform.clip);
        ordered.push_back(std::move(transform));
    }
    for (auto &removed : transforms_) {
        setContent(removed, {});
        removed.layer->removeFromSuperlayer();
    }
    transforms_ = std::move(ordered);
    const auto &sublayers = layer_->sublayers();
    bool inOrder = sublayers.size() == transforms_.size();
    for (size_t index = 0; inOrder && index < transforms_.size(); ++index) {
        inOrder = sublayers[index] == transforms_[index].layer;
    }
    if (!inOrder) {
        for (auto &transform : transforms_) {
            transform.layer->removeFromSuperlayer();
            layer_->addSublayer(transform.layer);
        }
    }
    for (size_t index = 0; index < transforms_.size(); ++index) {
        auto &transform = transforms_[index];
        const auto &destination = destinations[index];
        setContent(transform, destination.content);
        const double iw = destination.itemSize.width;
        const double ih = destination.itemSize.height;
        double sx = iw != 0 ? w / iw : 1;
        double sy = ih != 0 ? h / ih : 1;
        if (axis == MorphingAxis::Height) {
            sx = sy;
        } else if (axis == MorphingAxis::Width) {
            sy = sx;
        }
        transform.layer->setTransform(scaleTransform(sx, sy));
        if (axis == MorphingAxis::Height) {
            transform.layer->setBounds({0, 0, sy != 0 ? w / sy : 0, ih});
        } else if (axis == MorphingAxis::Width) {
            transform.layer->setBounds({0, 0, iw, sx != 0 ? h / sx : 0});
        } else {
            transform.layer->setBounds({0, 0, iw, ih});
        }
        transform.layer->setPosition({w / 2, 0});
        // AnimationKit does not clamp the opacity; the renderer shows an overshoot below 0 as nothing.
        const double progress = destination.progress;
        transform.layer->setOpacity(std::clamp(progress, 0.0, 1.0));
        const double radius = (1.0 - progress) * crossBlur;
        if (radius > 0) {
            transform.blur->setRadius(radius);
            if (transform.layer->filters().empty()) {
                transform.layer->setFilters({transform.blur});
            }
        } else if (!transform.layer->filters().empty()) {
            transform.layer->setFilters({});
        }
    }
}

void MagicMorphLayer::clearContents() {
    for (auto &transform : transforms_) {
        setContent(transform, {});
    }
}
} // namespace uiui::detail::animationKit
