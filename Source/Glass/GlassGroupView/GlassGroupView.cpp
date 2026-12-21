//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Glass/GlassGroupView/GlassGroupView.h"
#include "Source/Glass/GlassLayers/GlassLayers.h"
#include "Scene/BackdropLayer.h"
#include "Scene/PortalLayer.h"
#include "Scene/SDFElementLayer.h"
#include "Scene/SDFLayer.h"
#include "UiUi/Views/View/MultiLayer.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace uiui::detail::glass {
namespace {
// Room for the outer refraction, bleed and shadow around the contour.
constexpr double materialMargin = 48;

// A contour field: an SDF layer whose element layers are the shapes, one element per shape.
struct Contour {
    std::shared_ptr<ipr::SDFLayer> field;
    std::shared_ptr<ipr::Layer> container = std::make_shared<ipr::Layer>();
    std::vector<std::shared_ptr<ipr::SDFElementLayer>> elements;

    void update(
        const std::vector<GlassShape> &shapes,
        ipr::Rect extent,
        double smoothness,
        double gaussianRadius,
        double gradientOvalization
    ) {
        field->setFrame(extent);
        container->setFrame({0, 0, extent.size.width, extent.size.height});
        field->setGaussianRadius(gaussianRadius);
        field->setSmoothness(smoothness);
        while (elements.size() > shapes.size()) {
            elements.back()->removeFromSuperlayer();
            elements.pop_back();
        }
        while (elements.size() < shapes.size()) {
            auto element = std::make_shared<ipr::SDFElementLayer>();
            // UISDFView tracked-element insertion.
            element->setHitTestsAsFill(true);
            container->addSublayer(element);
            elements.push_back(element);
        }
        for (size_t index = 0; index < shapes.size(); ++index) {
            const auto &shape = shapes[index];
            const double width = std::max(0.0, shape.rect.size.width);
            const double height = std::max(0.0, shape.rect.size.height);
            // The radius is at most half the shorter side.
            const auto clamp = [&](double radius) {
                return std::min(std::max(0.0, radius), std::min(width, height) / 2);
            };
            auto &element = *elements[index];
            element.setFrame(
                {shape.rect.origin.x - extent.origin.x, shape.rect.origin.y - extent.origin.y, width, height}
            );
            if (shape.cornerRadii) {
                const auto &radii = *shape.cornerRadii;
                element.setCornerRadii(
                    {clamp(radii.topLeft),
                     clamp(radii.bottomLeft),
                     clamp(radii.bottomRight),
                     clamp(radii.topRight)}
                );
            } else {
                element.setCornerRadius(clamp(shape.cornerRadius));
            }
            element.setCornerCurve(shape.cornerCurve);
            element.setGradientOvalization(gradientOvalization);
        }
    }
};

std::optional<GlassShape> trackedElementShape(const View &group, const std::shared_ptr<View> &view) {
    if (view->isHidden()) {
        return std::nullopt;
    }
    // The radii and curve are the view's layer's; its outermost layer carries the geometry when an
    // effect wraps the view (MultiLayer), as Flex does during contact.
    const auto layer = view->layer();
    const auto bounds = view->bounds();
    if (!(bounds.size.width > 0) || !(bounds.size.height > 0)) {
        return std::nullopt;
    }
    const auto self = std::const_pointer_cast<View>(group.shared_from_this());
    const ipr::Point corners[] = {
        bounds.origin,
        {bounds.origin.x + bounds.size.width, bounds.origin.y},
        {bounds.origin.x + bounds.size.width, bounds.origin.y + bounds.size.height},
        {bounds.origin.x, bounds.origin.y + bounds.size.height},
    };
    ipr::Point mapped[4];
    // The element matches the drawn geometry of the view's outermost layer (its property matches),
    // so the corners map through the drawn transforms, Flex included.
    for (size_t index = 0; index < 4; ++index) {
        const auto point = view->convertDrawnPointToView(corners[index], self);
        if (!point) {
            return std::nullopt;
        }
        mapped[index] = *point;
    }
    double minX = mapped[0].x;
    double minY = mapped[0].y;
    double maxX = minX;
    double maxY = minY;
    for (const auto &point : mapped) {
        minX = std::min(minX, point.x);
        minY = std::min(minY, point.y);
        maxX = std::max(maxX, point.x);
        maxY = std::max(maxY, point.y);
    }
    // The corner matrix's 2 x 2 part: the images of the bounds' unit axes.
    const double a = (mapped[1].x - mapped[0].x) / bounds.size.width;
    const double b = (mapped[1].y - mapped[0].y) / bounds.size.width;
    const double c = (mapped[3].x - mapped[0].x) / bounds.size.height;
    const double d = (mapped[3].y - mapped[0].y) / bounds.size.height;
    const double length = std::max(std::hypot(b, d), std::hypot(a, c));
    const double scale = length > 0 ? std::abs(a * d - b * c) / length : 0;
    GlassShape shape{{minX, minY, maxX - minX, maxY - minY}, 0, layer->cornerCurve()};
    if (layer->hasExplicitCornerRadii()) {
        const auto &radii = layer->cornerRadii();
        shape.cornerRadii = ipr::CornerRadii{
            radii.topLeft * scale, radii.bottomLeft * scale, radii.bottomRight * scale, radii.topRight * scale
        };
    } else {
        shape.cornerRadius = layer->cornerRadius() * scale;
    }
    return shape;
}
} // namespace

struct GlassGroupView::Storage {
    struct TrackedElement {
        std::weak_ptr<View> view;
        // Matches the view's geometry (IPR's synchronous property matching, the counterpart of
        // the element's CAMatchPropertyAnimations) so that every change of it reaches the group.
        std::shared_ptr<ipr::Layer> tracker;
        // Moves the geometry match to the view's new outermost layer.
        std::shared_ptr<MultiLayerObserver> observer;
    };

    class OutermostLayerObserver final : public MultiLayerObserver {
        public:
        explicit OutermostLayerObserver(std::shared_ptr<ipr::Layer> tracker) : tracker_(std::move(tracker)) {}

        void outermostLayerDidChange(const std::shared_ptr<View> &view) override {
            matchGeometry(*tracker_, *view);
        }

        static void matchGeometry(ipr::Layer &tracker, const View &view) {
            tracker.setPropertyMatch(
                view.outermostLayer(),
                ipr::LayerProperty::Bounds | ipr::LayerProperty::Position | ipr::LayerProperty::AnchorPoint |
                    ipr::LayerProperty::Transform | ipr::LayerProperty::CompositesInParent
            );
            tracker.setPropertyMatch(
                view.layer(), ipr::LayerProperty::CornerRadii | ipr::LayerProperty::CornerCurve
            );
        }

        private:
        std::shared_ptr<ipr::Layer> tracker_;
    };

    std::vector<TrackedElement> trackedElements_;
    Contour contour_;
    std::shared_ptr<ipr::SDFLayer> highlightContour_;
    std::shared_ptr<ipr::PortalLayer> highlightPortal_;
    std::unique_ptr<GlassLayers> layers_;
    double smoothness_ = 0;
    double gaussianRadius_ = 0;
};

GlassGroupView::GlassGroupView(const std::optional<std::string> &backdropGroupName)
    : storage_(std::make_unique<Storage>()) {
    setUserInteractionEnabled(false);
    layer()->setName("GlassGroup");
    auto &s = *storage_;
    const auto makeField = [] {
        auto field = std::make_shared<ipr::SDFLayer>();
        field->setCompositesInParent(false);
        return field;
    };
    s.contour_.field = makeField();
    s.contour_.field->setName("GlassGroupContour");
    layer()->addSublayer(s.contour_.field);
    s.contour_.field->addSublayer(s.contour_.container);
    // The highlight contour is the coverage of the ordinary highlight layer (GlassLayers): it composites
    // in that layer, whose vibrant matrix keeps it from being drawn itself.
    s.highlightContour_ = std::make_shared<ipr::SDFLayer>();
    s.highlightPortal_ = std::make_shared<ipr::PortalLayer>();
    s.highlightPortal_->setSourceLayer(s.contour_.container);
    s.highlightContour_->addSublayer(s.highlightPortal_);
    s.layers_ = std::make_unique<GlassLayers>(s.contour_.field, s.highlightContour_);
    static_cast<ipr::BackdropLayer &>(*s.layers_->backdropStage()).setGroupName(backdropGroupName);
    for (const auto &stage : s.layers_->stages()) {
        layer()->addSublayer(stage);
    }
    s.layers_->apply(GlassMaterialProvider::resolve({}));
    s.layers_->setDisplayScale(traitCollection().displayScale);
}

GlassGroupView::~GlassGroupView() {
    for (const auto &element : storage_->trackedElements_) {
        if (const auto view = element.view.lock()) {
            view->removeMultiLayerObserver(element.observer);
        }
        element.tracker->removeChangeObserver(this);
    }
}

void GlassGroupView::setShapes(std::vector<GlassShape> shapes) {
    std::erase_if(shapes, [](const GlassShape &shape) {
        return !(shape.rect.size.width > 0) || !(shape.rect.size.height > 0);
    });
    if (shapes == shapes_) {
        return;
    }
    shapes_ = std::move(shapes);
    updateTrackedElements();
}

void GlassGroupView::addTrackedElement(const std::shared_ptr<View> &view) {
    auto &s = *storage_;
    for (const auto &element : s.trackedElements_) {
        if (element.view.lock() == view) {
            return;
        }
    }
    auto tracker = std::make_shared<ipr::Layer>();
    tracker->setName("GlassGroupTrackedElement");
    Storage::OutermostLayerObserver::matchGeometry(*tracker, *view);
    tracker->addChangeObserver(this, [this](ipr::LayerChange) { updateTrackedElements(); });
    auto observer = std::make_shared<Storage::OutermostLayerObserver>(tracker);
    view->addMultiLayerObserver(observer);
    s.trackedElements_.push_back({view, tracker, observer});
    updateTrackedElements();
}

void GlassGroupView::removeTrackedElement(const std::shared_ptr<View> &view) {
    if (!view) {
        return;
    }
    auto &elements = storage_->trackedElements_;
    bool removed = false;
    for (auto it = elements.begin(); it != elements.end();) {
        const auto tracked = it->view.lock();
        if (!tracked || tracked == view) {
            if (tracked) {
                tracked->removeMultiLayerObserver(it->observer);
            }
            it->tracker->removeChangeObserver(this);
            it = elements.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    if (removed) {
        updateTrackedElements();
    }
}

void GlassGroupView::layoutSubviews() {
    View::layoutSubviews();
    // The group's own placement relative to the tracked views.
    updateTrackedElements();
}

void GlassGroupView::updateTrackedElements() {
    std::vector<GlassShape> shapes = shapes_;
    for (const auto &element : storage_->trackedElements_) {
        if (const auto view = element.view.lock()) {
            if (const auto shape = trackedElementShape(*this, view)) {
                if (shape->rect.size.width > 0 && shape->rect.size.height > 0) {
                    shapes.push_back(*shape);
                }
            }
        }
    }
    if (shapes == contourShapes_) {
        return;
    }
    contourShapes_ = std::move(shapes);
    updateGeometry();
}

void GlassGroupView::setSmoothness(double smoothness) {
    if (storage_->smoothness_ != smoothness) {
        storage_->smoothness_ = smoothness;
        updateGeometry();
    }
}

void GlassGroupView::setGaussianRadius(double radius) {
    radius = std::max(0.0, radius);
    if (storage_->gaussianRadius_ != radius) {
        storage_->gaussianRadius_ = radius;
        updateGeometry();
    }
}

double GlassGroupView::gaussianRadius() const {
    return storage_->gaussianRadius_;
}

void GlassGroupView::setResolvedGlass(const ResolvedGlass &glass) {
    const double margin = sdfBackdropMargin(storage_->layers_->resolvedGlass());
    storage_->layers_->apply(glass);
    if (sdfBackdropMargin(glass) != margin) {
        updateGeometry();
    }
}

void GlassGroupView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    storage_->layers_->setDisplayScale(traitCollection().displayScale);
}

const ResolvedGlass &GlassGroupView::resolvedGlass() const {
    return storage_->layers_->resolvedGlass();
}

void GlassGroupView::updateGeometry() {
    auto &s = *storage_;
    const bool visible = !contourShapes_.empty();
    for (const auto &stage : s.layers_->stages()) {
        stage->setCompositesInParent(visible);
    }
    if (!visible) {
        return;
    }
    double minX = contourShapes_.front().rect.origin.x;
    double minY = contourShapes_.front().rect.origin.y;
    double maxX = minX;
    double maxY = minY;
    for (const auto &shape : contourShapes_) {
        minX = std::min(minX, shape.rect.origin.x);
        minY = std::min(minY, shape.rect.origin.y);
        maxX = std::max(maxX, shape.rect.origin.x + shape.rect.size.width);
        maxY = std::max(maxY, shape.rect.origin.y + shape.rect.size.height);
    }
    // Stages extend beyond the contour so refraction, bleed and shadow have room.
    const ipr::Rect extent{
        minX - materialMargin,
        minY - materialMargin,
        maxX - minX + 2 * materialMargin,
        maxY - minY + 2 * materialMargin
    };
    for (const auto &stage : s.layers_->stages()) {
        stage->setBounds(extent);
        stage->setPosition(
            {extent.origin.x + extent.size.width / 2, extent.origin.y + extent.size.height / 2}
        );
    }
    // The backdrop's bounds are the glass's and its margin is the glass filter's: its capture covers the
    // bounds outset by the margin.
    const ipr::Rect glassBounds{minX, minY, maxX - minX, maxY - minY};
    const auto &backdrop = s.layers_->backdropStage();
    backdrop->setBounds(glassBounds);
    backdrop->setPosition(
        {glassBounds.origin.x + glassBounds.size.width / 2,
         glassBounds.origin.y + glassBounds.size.height / 2}
    );
    if (auto *backdropLayer = dynamic_cast<ipr::BackdropLayer *>(backdrop.get())) {
        backdropLayer->setMarginWidth(sdfBackdropMargin(s.layers_->resolvedGlass()));
    }
    s.contour_.update(
        contourShapes_,
        extent,
        s.smoothness_,
        s.gaussianRadius_,
        s.layers_->resolvedGlass().gradientOvalization
    );
    s.highlightContour_->setFrame(extent);
    s.highlightContour_->setSmoothness(s.smoothness_);
    s.highlightContour_->setGaussianRadius(s.gaussianRadius_);
    s.highlightPortal_->setFrame({0, 0, extent.size.width, extent.size.height});
}
} // namespace uiui::detail::glass
