//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/View/View.h"
#include "UiUi/Application/WindowScene.h"
#include "Scene/ColorBrightnessFilter.h"
#include <cmath>
#include <functional>
#include <iostream>
#include <stdexcept>

namespace {

void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

class EffectView : public uiui::View {
    public:
    int layouts_ = 0;
    int frames_ = 0;
    int windowChanges_ = 0;
    std::function<void()> onLayout_;

    protected:
    void layoutSubviews() override {
        ++layouts_;
        if (onLayout_) {
            onLayout_();
        }
    }

    bool advanceAnimations(double) override {
        ++frames_;
        return false;
    }

    void didMoveToWindow() override {
        ++windowChanges_;
    }
};

class Observer : public uiui::MultiLayerObserver {
    public:
    int changes_ = 0;
    std::function<void(const std::shared_ptr<uiui::View> &)> callback_;

    void outermostLayerDidChange(const std::shared_ptr<uiui::View> &view) override {
        ++changes_;
        if (callback_) {
            callback_(view);
        }
    }
};

void geometryAndIdentity() {
    const auto parent = std::make_shared<uiui::View>();
    const auto before = std::make_shared<uiui::View>();
    const auto host = std::make_shared<uiui::View>();
    const auto after = std::make_shared<uiui::View>();
    parent->addSubview(before);
    parent->addSubview(host);
    parent->addSubview(after);
    host->setBounds({7, 11, 120, 80});
    host->layer()->setAnchorPoint({0.2, 0.7});
    host->setCenter({120, 160});
    ipr::Transform3D transform;
    transform.m11 = 0.8;
    transform.m12 = 0.3;
    transform.m21 = -0.2;
    transform.m22 = 1.2;
    transform.m41 = 9;
    host->setTransform(transform);
    host->setAlpha(0.4);
    host->setHidden(true);
    const auto client = host->layer();
    const auto mapped = host->convertPointToSuperview({20, 30});
    const auto observer = std::make_shared<Observer>();
    host->addMultiLayerObserver(observer);
    const auto effect = std::make_shared<EffectView>();
    host->addPrivateSubview(effect);
    const auto outer = host->outermostLayer();
    require(client == host->layer() && outer != client, "Client layer identity changed");
    require(
        outer->transform() == transform && outer->opacity() == 0.4 && host->isHidden(), "External state lost"
    );
    require(
        client->transform() == ipr::Transform3D{} && client->opacity() == 1 && client->compositesInParent(),
        "Content state not normalized"
    );
    require(host->convertPointToSuperview({20, 30}) == mapped, "Wrapping changed point conversion");
    require(effect->bounds() == ipr::Rect{0, 0, 120, 80}, "Private origin was overwritten");
    require(
        client->anchorPoint() == ipr::Point{0.5, 0.5} && outer->bounds() == ipr::Rect{0, 0, 120, 80},
        "Wrapper geometry not normalized"
    );
    require(
        effect->convertPointToSuperview({20, 30}) == ipr::Point{27, 41}, "Private geometry is not coincident"
    );
    require(
        parent->layer()->sublayers()[1] == outer && parent->layer()->sublayers()[2] == after->layer(),
        "Wrapping changed sibling order"
    );
    host->setBounds({13, 17, 200, 100});
    require(
        client->bounds() == host->bounds() && effect->bounds() == ipr::Rect{0, 0, 200, 100},
        "Bounds were not propagated"
    );
    client->setBounds({2, 3, 90, 70});
    require(
        outer->bounds() == ipr::Rect{0, 0, 90, 70} && effect->bounds() == ipr::Rect{0, 0, 90, 70},
        "Direct client bounds were not observed"
    );
    outer->setBounds({4, 5, 110, 60});
    require(
        client->bounds() == ipr::Rect{2, 3, 110, 60} && effect->bounds() == ipr::Rect{0, 0, 110, 60},
        "Direct outer bounds were not observed"
    );
    effect->setCenter({19, 23});
    host->setAlpha(0.4);
    host->setCenter({100, 200});
    require(effect->center() == ipr::Point{19, 23}, "Non-geometric update reset private geometry");
    host->setHidden(false);
    host->setTransform({});
    host->setFrame({30, 40, 250, 150});
    require(host->center() == ipr::Point{80, 145}, "Frame lost custom anchor");
    require(effect->bounds() == ipr::Rect{0, 0, 250, 150}, "Frame did not resize effects");
    const auto anchor = outer->anchorPoint();
    effect->removeFromSuperview();
    require(
        host->outermostLayer() == client && client->opacity() == 0.4 && client->anchorPoint() == anchor,
        "Unwrapping lost state"
    );
    require(
        parent->layer()->sublayers()[1] == client && outer->sublayers().empty(),
        "Unwrapping left stale hierarchy"
    );
    require(observer->changes_ == 2, "Outermost layer notifications missing");
}

void traversalAndEvents() {
    const auto host = std::make_shared<uiui::View>();
    host->setFrame({0, 0, 100, 100});
    const auto publicChild = std::make_shared<EffectView>();
    publicChild->setFrame({0, 0, 100, 100});
    const auto background = std::make_shared<EffectView>();
    const auto foreground = std::make_shared<EffectView>();
    host->addSubview(publicChild);
    host->insertPrivateSubview(background, 0);
    host->addPrivateSubview(foreground);
    require(
        host->subviews() == std::vector<std::shared_ptr<uiui::View>>{publicChild},
        "Private views leaked into public list"
    );
    require(
        host->allSubviews() == std::vector<std::shared_ptr<uiui::View>>{background, publicChild, foreground},
        "Flattened order is incorrect"
    );
    require(host->allSublayers().size() == 3, "Backing layers were recursively flattened or omitted");
    require(host->hitTest({5, 5}) == foreground, "Private foreground did not participate in hit testing");
    foreground->setUserInteractionEnabled(false);
    require(host->hitTest({5, 5}) == publicChild, "Disabled effect intercepted hit");
    publicChild->setHidden(true);
    require(host->hitTest({5, 5}) == background, "Private background hit ordering failed");
    host->layoutIfNeeded();
    require(background->layouts_ == 1 && foreground->layouts_ == 1, "Private layout missing");
    foreground->setNeedsAnimationUpdate();
    require(host->hasPendingAnimations(), "Private animation was not scheduled");
    require(foreground->frames_ == 0, "Animation advanced without explicit update");
    host->updateAnimations(1);
    require(
        foreground->frames_ == 1 && !host->hasPendingAnimations(), "Private explicit animation update failed"
    );
    background->onLayout_ = [foreground] { foreground->removeFromSuperview(); };
    background->setNeedsLayout();
    foreground->setNeedsLayout();
    host->layoutIfNeeded();
    require(foreground->layouts_ == 1, "Removed effect received stale layout callback");
    bool rejected = false;
    try {
        background->addPrivateSubview(host);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    require(rejected && background->superview() == host, "Private cycle was not rejected");
    rejected = false;
    try {
        host->insertPrivateSubview(foreground, 99);
    } catch (const std::out_of_range &) {
        rejected = true;
    }
    require(rejected && !foreground->superview(), "Invalid insertion changed ownership");
}

void clippingAndNestedBacking() {
    const auto host = std::make_shared<uiui::View>();
    host->setBounds({5, 8, 90, 70});
    const auto effect = std::make_shared<uiui::View>();
    const auto nested = std::make_shared<uiui::View>();
    effect->addPrivateSubview(nested);
    host->addPrivateSubview(effect);
    host->layer()->setCornerRadii({1, 2, 3, 4});
    host->layer()->setCornerCurve(ipr::CornerCurve::Circular);
    host->setClipsToBounds(true);
    require(
        effect->layer()->cornerRadii() == host->layer()->cornerRadii() &&
            nested->layer()->cornerRadii() == host->layer()->cornerRadii(),
        "Nested corner sync failed"
    );
    require(
        nested->clipsToBounds() && nested->layer()->cornerCurve() == ipr::CornerCurve::Circular,
        "Nested clipping sync failed"
    );
    require(
        !host->outermostLayer()->clipToBounds() && !host->outermostLayer()->hasRoundedCorners(),
        "Clipping incorrectly moved to outer layer"
    );
    require(nested->bounds().size == host->bounds().size, "Nested geometry sync failed");
    require(
        effect->layer()->propertyMatchSource(ipr::LayerProperty::CornerRadii) == host->layer(),
        "Private clipping did not declare IPR matching"
    );
    nested->removeFromSuperview();
    require(effect->outermostLayer() == effect->layer(), "Nested unwrap failed");
    require(
        !nested->layer()->propertyMatchSource(ipr::LayerProperty::CornerRadii),
        "Private detachment retained clipping dependency"
    );
    host->layer()->setCornerRadius(9);
    require(
        nested->layer()->cornerRadii() == ipr::CornerRadii{1, 2, 3, 4},
        "Detached private view continued to follow host"
    );
    require(
        host->allSubviews() == std::vector<std::shared_ptr<uiui::View>>{effect},
        "Nested unwrap broke traversal"
    );
}

void lifecycle() {
    auto host = std::make_shared<uiui::View>();
    const auto observer = std::make_shared<Observer>();
    // A receiver attempting an early unwrap must not invalidate private insertion.
    observer->callback_ = [](const auto &view) { view->unwrapMultiLayerIfPossible(); };
    host->addMultiLayerObserver(observer);
    auto first = host->takeMultiLayerAssertion();
    auto second = host->takeMultiLayerAssertion();
    auto outer = host->outermostLayer();
    first.reset();
    require(host->outermostLayer() == outer, "One assertion released another assertion's backing");
    const auto effect = std::make_shared<uiui::View>();
    host->addPrivateSubview(effect);
    second.reset();
    require(host->outermostLayer() == outer, "Private child failed to retain backing");
    const auto destination = std::make_shared<uiui::View>();
    destination->addSubview(effect);
    require(
        host->outermostLayer() == host->layer() && effect->superview() == destination,
        "Private to public reparent failed"
    );
    effect->layer()->setPropertyMatch(destination->layer(), ipr::LayerProperty::CornerCurve);
    effect->removeFromSuperview();
    require(
        effect->layer()->propertyMatchSource(ipr::LayerProperty::CornerCurve) == destination->layer(),
        "Public removal changed client-owned matching"
    );
    destination->addPrivateSubview(effect);
    require(
        destination->subviews().empty() && destination->allSubviews().size() == 1,
        "Public to private conversion duplicated child"
    );
    destination->addSubview(effect);
    require(
        destination->outermostLayer() == destination->layer() && destination->subviews().size() == 1,
        "Private to public conversion failed"
    );
    auto held = host->takeMultiLayerAssertion();
    outer = host->outermostLayer();
    outer->setFilters({std::make_shared<ipr::ColorBrightnessFilter>()});
    held.reset();
    require(host->outermostLayer() == outer, "Unwrap discarded outer filter");
    outer->setFilters({});
    host->unwrapMultiLayerIfPossible();
    require(host->outermostLayer() == host->layer(), "Unwrap failed after effect removal");
    held = host->takeMultiLayerAssertion();
    auto decoration = std::make_shared<ipr::Layer>();
    decoration->setBounds({9, 12, 10, 20});
    host->outermostLayer()->addSublayer(decoration);
    host->setBounds({5, 6, 90, 80});
    require(
        decoration->bounds() == ipr::Rect{9, 12, 90, 80} && decoration->position() == ipr::Point{45, 40},
        "Raw backing sibling geometry not synchronized"
    );
    held.reset();
    require(host->outermostLayer() != host->layer(), "Unwrap discarded direct decoration");
    decoration->removeFromSuperlayer();
    host->unwrapMultiLayerIfPossible();
    require(host->outermostLayer() == host->layer(), "Decoration removal did not permit unwrap");
    host->addPrivateSubview(effect);
    outer = host->outermostLayer();
    held = host->takeMultiLayerAssertion();
    std::weak_ptr<uiui::View> weak = host;
    host.reset();
    require(
        weak.expired() && !effect->superview() && !effect->outermostLayer()->superlayer(),
        "Backing lifetime retained view or stale attachment"
    );
    held.reset();
    outer->setBounds({0, 0, 1, 1});
}

void windows() {
    const auto scene = std::make_shared<uiui::WindowScene>();
    const auto first = std::make_shared<uiui::Window>();
    const auto second = std::make_shared<uiui::Window>();
    first->setFrame({0, 0, 100, 100});
    second->setFrame({0, 0, 100, 100});
    scene->addWindow(first);
    scene->addWindow(second);
    const auto host = std::make_shared<uiui::View>();
    const auto effect = std::make_shared<EffectView>();
    host->addPrivateSubview(effect);
    first->addSubview(host);
    require(effect->window() == first && effect->windowChanges_ == 1, "Private window attachment missing");
    second->addSubview(host);
    require(effect->window() == second && effect->windowChanges_ == 2, "Private window propagation missing");
    host->removeFromSuperview();
    require(!effect->window() && effect->windowChanges_ == 3, "Private window detachment missing");
    const auto firstClient = first->layer();
    auto assertion = first->takeMultiLayerAssertion();
    require(scene->layer()->sublayers().front() == first->outermostLayer(), "Scene lost wrapped window");
    first->setWindowLevel(2);
    require(
        scene->layer()->sublayers().back() == first->outermostLayer(),
        "Scene ordered client layer instead of composition"
    );
    scene->removeWindow(first);
    require(!first->outermostLayer()->superlayer(), "Scene did not detach complete window backing");
    assertion.reset();
    require(
        first->outermostLayer() == firstClient && !firstClient->superlayer(), "Detached window unwrap failed"
    );
}

void renderCopy() {
    const auto view = std::make_shared<EffectView>();
    auto assertion = view->takeMultiLayerAssertion();
    const auto outermost = view->outermostLayer();
    require(
        dynamic_cast<const uiui::MultiLayer *>(outermost.get()) != nullptr, "Wrapper is not a MultiLayer"
    );
    const auto copy = outermost->makeRenderCopy();
    require(copy != outermost, "Render copy is the wrapper itself");
    require(
        dynamic_cast<const uiui::MultiLayer *>(copy.get()) != nullptr, "Render copy lost the wrapper's type"
    );
    require(copy->renderID() == outermost->renderID(), "Render copy lost the wrapper's render ID");
}

} // namespace

int main() {
    try {
        geometryAndIdentity();
        traversalAndEvents();
        clippingAndNestedBacking();
        lifecycle();
        windows();
        renderCopy();
        std::cout << "UiUi MultiLayer tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
