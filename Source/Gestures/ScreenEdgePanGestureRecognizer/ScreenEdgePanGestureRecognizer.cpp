//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/ScreenEdgePanGestureRecognizer/ScreenEdgePanGestureRecognizer.h"
#include "Source/Gestures/ScreenEdgePanGestureRecognizer/Internal/GestureFeature.h"
#include <stdexcept>

namespace uiui {

// The recognizer's _settings and _rootFeature, and the root feature's delegate.
class ScreenEdgePanGestureRecognizer::FeatureTree final : public detail::GestureFeatureDelegate {
    public:
    explicit FeatureTree(ScreenEdgePanGestureRecognizer &owner) : owner_(owner) {}

    void featureDidChangeState(detail::GestureFeature &) override {
        owner_.featureDidChangeState();
    }

    std::shared_ptr<detail::GestureFeatureSettings> settings =
        std::make_shared<detail::GestureFeatureSettings>();
    std::unique_ptr<detail::MuxGestureFeature> root;

    private:
    ScreenEdgePanGestureRecognizer &owner_;
};

ScreenEdgePanGestureRecognizer::ScreenEdgePanGestureRecognizer()
    : features_(std::make_unique<FeatureTree>(*this)) {
    // _commonInit gives the pan the settings' hysteresis; -initWithTarget:action: allows one touch.
    setHysteresis(features_->settings->hysteresis);
    setMaximumNumberOfTouches(1);
}

ScreenEdgePanGestureRecognizer::~ScreenEdgePanGestureRecognizer() = default;

void ScreenEdgePanGestureRecognizer::setEdges(ScreenEdge edges) {
    if (static_cast<unsigned>(edges) > static_cast<unsigned>(ScreenEdge::All)) {
        throw std::invalid_argument("Invalid screen edge mask");
    }
    edges_ = edges;
}

void ScreenEdgePanGestureRecognizer::setHysteresis(double hysteresis) {
    PanGestureRecognizer::setHysteresis(hysteresis);
    features_->settings->hysteresis = hysteresis;
}

detail::GestureFeatureState ScreenEdgePanGestureRecognizer::rootFeatureState() const {
    return features_->root ? features_->root->state() : detail::GestureFeatureState::Possible;
}

bool ScreenEdgePanGestureRecognizer::acceptsPointer(const PointerEvent &event) const {
    if (recognizesWithoutEdge_) {
        return PanGestureRecognizer::acceptsPointer(event);
    }
    return event.screenEdge.eligible &&
           (static_cast<unsigned>(edges_) & static_cast<unsigned>(event.screenEdge.edges)) != 0 &&
           PanGestureRecognizer::acceptsPointer(event);
}

void ScreenEdgePanGestureRecognizer::pointerEvent(const PointerEvent &event) {
    auto &features = *features_;
    if (event.phase == PointerPhase::Began && !features.root) {
        // UiUi has no interface orientation: the target edges are the edges as given, and the interface's
        // bottom edge is the portrait bottom.
        features.settings->targetEdges = edges_;
        features.settings->interfaceBottomEdge = ScreenEdge::Bottom;
        const auto settings = features.settings;
        features.root = std::make_unique<detail::MuxGestureFeature>(features.settings, [settings] {
            std::vector<std::unique_ptr<detail::GestureFeature>> all;
            all.push_back(std::make_unique<detail::OrthogonalHysteresisGestureFeature>(settings));
            all.push_back(std::make_unique<detail::VelocityDirectionEdgesGestureFeature>(settings, true));
            std::vector<std::unique_ptr<detail::GestureFeature>> any;
            any.push_back(std::make_unique<detail::TeleportFailGestureFeature>());
            any.push_back(std::make_unique<detail::AllGestureFeature>(std::move(all)));
            return std::make_unique<detail::AnyGestureFeature>(std::move(any));
        });
        features.root->setDelegate(&features);
    }
    // Cancelled touches are not sampled (touchesCancelled: is the pan's).
    if (features.root && event.phase != PointerPhase::Cancelled) {
        detail::GestureFeatureSample sample;
        sample.phase = event.phase == PointerPhase::Began   ? detail::GestureFeatureSample::Phase::Began
                       : event.phase == PointerPhase::Moved ? detail::GestureFeatureSample::Phase::Moved
                                                            : detail::GestureFeatureSample::Phase::Ended;
        sample.touchIdentifier = event.identifier;
        sample.location = event.location;
        sample.timestamp = event.timestamp;
        features.root->incorporateSample(sample);
    }
    PanGestureRecognizer::pointerEvent(event);
}

void ScreenEdgePanGestureRecognizer::featureDidChangeState() {
    if (isRecognizing() || state() != GestureState::Possible) {
        return;
    }
    switch (rootFeatureState()) {
        case detail::GestureFeatureState::Failed:
            setState(GestureState::Failed);
            break;
        case detail::GestureFeatureState::Recognized:
            removeHysteresisFromTranslation();
            setState(GestureState::Began);
            break;
        case detail::GestureFeatureState::Possible:
            break;
    }
}

bool ScreenEdgePanGestureRecognizer::shouldTryToBegin(ipr::Point) {
    return rootFeatureState() == detail::GestureFeatureState::Recognized;
}

void ScreenEdgePanGestureRecognizer::reset() {
    features_->settings->targetEdges = ScreenEdge::None;
    features_->root.reset();
    PanGestureRecognizer::reset();
}

} // namespace uiui
