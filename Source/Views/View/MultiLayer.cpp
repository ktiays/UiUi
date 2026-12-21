//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/View/View.h"
#include "UiUi/Application/Window.h"
#include <algorithm>
#include <stdexcept>

namespace uiui {
namespace {

// IPR exposes append/reorder. Retain a snapshot to preserve the surrounding order.
void insertLayer(
    const std::shared_ptr<ipr::Layer> &parent, const std::shared_ptr<ipr::Layer> &child, size_t index
) {
    auto siblings = parent->sublayers();
    std::erase(siblings, child);
    index = std::min(index, siblings.size());
    parent->addSublayer(child);
    for (size_t i = index; i < siblings.size(); ++i) {
        parent->addSublayer(siblings[i]);
    }
}

void replaceLayer(const std::shared_ptr<ipr::Layer> &oldLayer, const std::shared_ptr<ipr::Layer> &newLayer) {
    const auto parent = oldLayer->superlayer() ? oldLayer->superlayer()->shared_from_this() : nullptr;
    if (!parent) {
        newLayer->removeFromSuperlayer();
        return;
    }
    // A layer that is its superlayer's mask, not one of its sublayers, is replaced as the mask.
    if (parent->mask() == oldLayer) {
        parent->setMask(newLayer);
        return;
    }
    const auto siblings = parent->sublayers();
    const auto index =
        static_cast<size_t>(std::find(siblings.begin(), siblings.end(), oldLayer) - siblings.begin());
    oldLayer->removeFromSuperlayer();
    insertLayer(parent, newLayer, index);
}

void copyExternalProperties(
    const std::shared_ptr<ipr::Layer> &source, const std::shared_ptr<ipr::Layer> &destination
) {
    destination->setBounds(source->bounds());
    destination->setAnchorPoint(source->anchorPoint());
    destination->setPosition(source->position());
    destination->setTransform(source->transform());
    destination->setOpacity(source->opacity());
    destination->setCompositesInParent(source->compositesInParent());
    destination->setCompositingMode(source->compositingMode());
    destination->setIsolatesCompositing(source->isolatesCompositing());
}

class BackingUpdate {
    public:
    explicit BackingUpdate(bool &updating) : updating_(updating) {
        updating_ = true;
    }

    ~BackingUpdate() {
        updating_ = false;
    }

    private:
    bool &updating_;
};

} // namespace

MultiLayerAssertion::MultiLayerAssertion(std::weak_ptr<View> view) : view_(std::move(view)) {}

MultiLayerAssertion::~MultiLayerAssertion() {
    if (const auto view = view_.lock()) {
        view->releaseMultiLayerAssertion();
    }
}

std::shared_ptr<ipr::Layer> View::outermostLayer() const {
    return multiLayer_ ? multiLayer_ : layer_;
}

std::vector<std::shared_ptr<ipr::Layer>> View::allSublayers() const {
    if (!multiLayer_) {
        return layer_->sublayers();
    }
    std::vector<std::shared_ptr<ipr::Layer>> result;
    for (const auto &child : multiLayer_->sublayers()) {
        if (child == layer_) {
            result.insert(result.end(), layer_->sublayers().begin(), layer_->sublayers().end());
        } else {
            result.push_back(child);
        }
    }
    return result;
}

std::vector<std::shared_ptr<View>> View::allSubviews() const {
    if (!multiLayer_) {
        return subviews_;
    }
    std::vector<std::shared_ptr<View>> result;
    for (const auto &childLayer : allSublayers()) {
        const auto append = [&](const auto &children) {
            for (const auto &child : children) {
                if (child->outermostLayer() == childLayer) {
                    result.push_back(child);
                    break;
                }
            }
        };
        append(subviews_);
        append(privateSubviews_);
    }
    return result;
}

void View::ensureMultiLayer() {
    if (multiLayer_) {
        return;
    }
    const auto lifetime = shared_from_this();
    {
        BackingUpdate update(updatingBacking_);
        auto outer = std::make_shared<MultiLayer>();
        outer->setName("MultiLayer");
        copyExternalProperties(layer_, outer);
        outer->setBounds({0, 0, layer_->bounds().size.width, layer_->bounds().size.height});
        observedOuterBounds_ = outer->bounds();
        // The mask moves to the MultiLayer, and the mask view is marked as masking it. UIKit then records
        // the layer's bounds origin as the mask's frame origin and leaves the mask layer where it is, so
        // the mask is displaced by the bounds origin and jumps to that origin at the next bounds change.
        // UiUi records the mask view's frame origin instead and places the mask in the MultiLayer's space,
        // which is UIKit's result whenever the mask sits at the bounds origin.
        if (const auto maskLayer = layer_->mask()) {
            outer->setMask(maskLayer);
            if (retainedMaskView_ && retainedMaskView_->outermostLayer() == maskLayer) {
                retainedMaskView_->isMaskingIntermediateLayer_ = true;
                retainedMaskView_->intermediateLayerMaskFrameOrigin_ =
                    retainedMaskView_->outermostLayerFrameOrigin();
                retainedMaskView_->applyIntermediateLayerMaskFrameOrigin();
            }
        }
        replaceLayer(layer_, outer);
        layer_->setAnchorPoint({0.5, 0.5});
        layer_->setPosition({outer->bounds().size.width * 0.5, outer->bounds().size.height * 0.5});
        layer_->setTransform({});
        layer_->setOpacity(1);
        layer_->setCompositesInParent(true);
        layer_->setCompositingMode(ipr::CompositingMode::SourceOver);
        layer_->setIsolatesCompositing(false);
        outer->addSublayer(layer_);
        multiLayer_ = outer;
        outer->addChangeObserver(this, [this](ipr::LayerChange change) {
            const auto lifetime = weak_from_this().lock();
            if (!lifetime) {
                return;
            }
            if (change == ipr::LayerChange::Hierarchy) {
                invalidateSubviewSnapshot();
            }
            if (updatingBacking_) {
                return;
            }
            if (observedOuterBounds_ != multiLayer_->bounds()) {
                synchronizeBacking();
            }
            updateEnvironmentGeometry();
        });
    }
    invalidateSubviewSnapshot();
    updateEnvironmentGeometry();
    notifyOutermostLayerChange();
}

void View::synchronizeBacking(bool clientBoundsChanged) {
    if (updatingBacking_) {
        return;
    }
    BackingUpdate update(updatingBacking_);
    if (multiLayer_) {
        if (clientBoundsChanged) {
            const auto size = layer_->bounds().size;
            multiLayer_->setBounds({0, 0, size.width, size.height});
        }
        observedOuterBounds_ = multiLayer_->bounds();
        const auto rect = multiLayer_->bounds();
        auto contentBounds = layer_->bounds();
        contentBounds.size = rect.size;
        layer_->setBounds(contentBounds);
        layer_->setPosition({rect.origin.x + rect.size.width * 0.5, rect.origin.y + rect.size.height * 0.5});
        const auto children = privateSubviews_;
        const auto siblings = multiLayer_->sublayers();
        for (const auto &sibling : siblings) {
            const bool viewOwned = std::any_of(children.begin(), children.end(), [&](const auto &child) {
                return child->outermostLayer() == sibling;
            });
            if (sibling != layer_ && !viewOwned) {
                auto localBounds = sibling->bounds();
                localBounds.size = rect.size;
                sibling->setPosition(
                    {rect.origin.x + rect.size.width * 0.5, rect.origin.y + rect.size.height * 0.5}
                );
                sibling->setBounds(localBounds);
            }
        }
        for (const auto &child : children) {
            if (child->superview().get() == this) {
                child->updatePrivateSubviewGeometry(rect);
            }
        }
        // A mask view masking the MultiLayer sets its frame again from its recorded origin, so the mask
        // follows this view's bounds origin.
        if (retainedMaskView_ && retainedMaskView_->isMaskingIntermediateLayer_) {
            retainedMaskView_->applyIntermediateLayerMaskFrameOrigin();
        }
    }
    if (observedBounds_ != layer_->bounds()) {
        observedBounds_ = layer_->bounds();
        setNeedsLayout();
    }
    updateEnvironmentGeometry();
}

void View::updatePrivateSubviewGeometry(ipr::Rect bounds) {
    setCenter({bounds.origin.x + bounds.size.width * 0.5, bounds.origin.y + bounds.size.height * 0.5});
    auto local = this->bounds();
    local.size = bounds.size;
    setBounds(local);
}

void View::updatePrivateSubviewClipping(const std::shared_ptr<ipr::Layer> &source) {
    layer_->setPropertyMatch(
        source,
        ipr::LayerProperty::CornerRadii | ipr::LayerProperty::CornerCurve | ipr::LayerProperty::ClipToBounds
    );
}

void View::removePrivateSubviewClipping(const std::shared_ptr<ipr::Layer> &source) {
    for (const auto property :
         {ipr::LayerProperty::CornerRadii,
          ipr::LayerProperty::CornerCurve,
          ipr::LayerProperty::ClipToBounds}) {
        if (layer_->propertyMatchSource(property) == source) {
            layer_->removePropertyMatches(property);
        }
    }
}

void View::addPrivateSubview(std::shared_ptr<View> view) {
    insertPrivateSubview(std::move(view), multiLayer_ ? multiLayer_->sublayers().size() : 1);
}

void View::insertPrivateSubview(std::shared_ptr<View> view, size_t index) {
    const size_t count = multiLayer_ ? multiLayer_->sublayers().size() : 1;
    if (index > count) {
        throw std::out_of_range("Private subview index exceeds backing layer count");
    }
    attachSubview(std::move(view), true, index);
}

void View::attachSubview(std::shared_ptr<View> view, bool isPrivate, size_t index) {
    if (!view || std::dynamic_pointer_cast<Window>(view) || isDescendantOfView(view)) {
        throw std::invalid_argument("Cannot add a null view or create a view cycle");
    }
    // Adding the view's own mask view fails an assertion for programs linked on iOS 17 or later.
    if (!isPrivate && view == maskView_.lock()) {
        throw std::invalid_argument("Set the mask to null before adding it as a subview");
    }
    const auto lifetime = shared_from_this();
    const auto previousParent = view->superview();
    const auto previousTint = view->ancestorTintColor();
    // Check the whole composition, including private effects, before changing ownership.
    if (outermostLayer()->isDescendantOfLayer(view->outermostLayer().get()) ||
        layer_->isDescendantOfLayer(view->outermostLayer().get())) {
        throw std::invalid_argument("Cannot create a backing-layer cycle");
    }
    // When the window changes (the new window is the receiver when it is a window, else the receiver's
    // window), the subtree is told before it moves (_willMoveToWindow:withAncestorView:), and after
    // (_postMovedFromSuperview: → _didMoveFromWindow:toWindow:).
    const auto previousWindow = view->eventWindow();
    const auto newWindow = eventWindow();
    if (previousParent.get() != this && previousWindow != newWindow) {
        view->subtreeWillMoveToWindow(newWindow, lifetime);
        if (view->superview() != previousParent) {
            // A callback moved the view meanwhile: add it from where it is now.
            attachSubview(std::move(view), isPrivate, index);
            return;
        }
    }
    auto &children = isPrivate ? privateSubviews_ : subviews_;
    children.reserve(children.size() + 1);
    const auto assertion = isPrivate ? takeMultiLayerAssertion() : nullptr;
    if (previousParent) {
        if (std::find(
                previousParent->privateSubviews_.begin(), previousParent->privateSubviews_.end(), view
            ) != previousParent->privateSubviews_.end()) {
            view->removePrivateSubviewClipping(previousParent->layer_);
        }
        std::erase(previousParent->subviews_, view);
        std::erase(previousParent->privateSubviews_, view);
        // A mask view leaves the view it masks: adding its layer below takes it out of that view's mask.
        // The masked view's mask() keeps it, as UIKit's weak reference does.
        if (previousParent->retainedMaskView_ == view) {
            previousParent->retainedMaskView_.reset();
            view->isMaskingIntermediateLayer_ = false;
        }
        previousParent->invalidateSubviewSnapshot();
        previousParent->setNeedsLayout();
    }
    view->superview_ = lifetime;
    ++view->attachmentRevision_;
    if (isPrivate) {
        children.push_back(view);
    } else {
        children.insert(children.begin() + std::min(index, children.size()), view);
    }
    invalidateSubviewSnapshot();
    if (isPrivate) {
        insertLayer(multiLayer_, view->outermostLayer(), index);
        view->updatePrivateSubviewClipping(layer_);
        synchronizeBacking();
    } else {
        const auto next = std::find(children.begin(), children.end(), view) + 1;
        if (next == children.end()) {
            layer_->addSublayer(view->outermostLayer());
        } else {
            auto layers = layer_->sublayers();
            std::erase(layers, view->outermostLayer());
            const size_t layerIndex = std::distance(
                layers.begin(), std::find(layers.begin(), layers.end(), (*next)->outermostLayer())
            );
            insertLayer(layer_, view->outermostLayer(), layerIndex);
        }
    }
    setNeedsLayout();
    view->setEnvironmentNeedsUpdate();
    if (previousParent) {
        previousParent->unwrapMultiLayerIfPossible();
    }
    view->updateTraitCollection();
    view->notifyWindowChange();
    view->updateTintColorAfterMove(previousTint);
    // A move inside one window changes no window: UIKit sends _didMoveFromWindow:toWindow: only when the
    // window changes.
    if (previousWindow != newWindow) {
        view->subtreeDidMoveFromWindow(previousWindow, newWindow);
    }
}

std::shared_ptr<MultiLayerAssertion> View::takeMultiLayerAssertion() {
    const auto lifetime = shared_from_this();
    auto assertion = std::shared_ptr<MultiLayerAssertion>(new MultiLayerAssertion(lifetime));
    ++multiLayerAssertions_;
    ensureMultiLayer();
    return assertion;
}

void View::releaseMultiLayerAssertion() {
    --multiLayerAssertions_;
    unwrapMultiLayerIfPossible();
}

void View::unwrapMultiLayerIfPossible() {
    if (!multiLayer_ || updatingBacking_ || multiLayerAssertions_ || !privateSubviews_.empty()) {
        return;
    }
    const auto outer = multiLayer_;
    // Never discard effects installed directly on either layer.
    if (outer->sublayers().size() != 1 || outer->sublayers().front() != layer_ || !outer->filters().empty() ||
        outer->content() || outer->clipToBounds() || outer->hasRoundedCorners() ||
        layer_->transform() != ipr::Transform3D{} || layer_->opacity() != 1 ||
        !layer_->compositesInParent() ||
        layer_->position() !=
            ipr::Point{
                outer->bounds().origin.x + outer->bounds().size.width * 0.5,
                outer->bounds().origin.y + outer->bounds().size.height * 0.5
            } ||
        layer_->compositingMode() != ipr::CompositingMode::SourceOver || layer_->isolatesCompositing()) {
        return;
    }
    const auto lifetime = shared_from_this();
    {
        BackingUpdate update(updatingBacking_);
        outer->removeChangeObserver(this);
        const auto origin = layer_->bounds().origin;
        copyExternalProperties(outer, layer_);
        auto restoredBounds = layer_->bounds();
        restoredBounds.origin = origin;
        layer_->setBounds(restoredBounds);
        // The mask view no longer masks a MultiLayer and sets its frame to its recorded origin, and the
        // mask moves back to the layer.
        if (const auto maskLayer = outer->mask()) {
            if (retainedMaskView_ && retainedMaskView_->outermostLayer() == maskLayer &&
                retainedMaskView_->isMaskingIntermediateLayer_) {
                retainedMaskView_->isMaskingIntermediateLayer_ = false;
                retainedMaskView_->applyIntermediateLayerMaskFrameOrigin();
            }
            layer_->setMask(maskLayer);
        }
        replaceLayer(outer, layer_);
        multiLayer_.reset();
    }
    invalidateSubviewSnapshot();
    updateEnvironmentGeometry();
    notifyOutermostLayerChange();
}

void View::addMultiLayerObserver(const std::shared_ptr<MultiLayerObserver> &observer) {
    if (!observer) {
        throw std::invalid_argument("MultiLayer observer must not be null");
    }
    removeMultiLayerObserver(observer);
    multiLayerObservers_.push_back(observer);
}

void View::removeMultiLayerObserver(const std::shared_ptr<MultiLayerObserver> &observer) {
    std::erase_if(multiLayerObservers_, [&](const auto &entry) {
        const auto current = entry.lock();
        return !current || current == observer;
    });
}

void View::notifyOutermostLayerChange() {
    const auto lifetime = shared_from_this();
    const auto observers = multiLayerObservers_;
    outermostLayerDidChange();
    for (const auto &entry : observers) {
        if (const auto observer = entry.lock()) {
            const bool registered = std::any_of(
                multiLayerObservers_.begin(), multiLayerObservers_.end(), [&](const auto &current) {
                    return current.lock() == observer;
                }
            );
            if (registered) {
                observer->outermostLayerDidChange(lifetime);
            }
        }
    }
}

void View::outermostLayerDidChange() {}

} // namespace uiui
