//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/PointerEvent.h"
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <numbers>
#include <vector>

namespace uiui::detail {


enum class GestureFeatureState { Possible = 0, Recognized = 1, Failed = 2 };

struct GestureFeatureSample {
    enum class Phase { Began = 0, Moved = 1, Ended = 2 };
    Phase phase = Phase::Began;
    uint64_t touchIdentifier = 0;
    ipr::Point location;
    double timestamp = 0;
};

struct GestureFeatureSettings {
    double hysteresis = 15;
    double edgeAngleWindow = 155.0 * std::numbers::pi / 180.0;
    double edgeAngleWindowDecayTime = 0.5;
    double bottomEdgeAngleWindow = 120.0 * std::numbers::pi / 180.0;
    double cornerAngleWindow = 75.0 * std::numbers::pi / 180.0;
    unsigned minimumNumberOfSubfeatures = 1;
    ScreenEdge targetEdges = ScreenEdge::None;
    ScreenEdge interfaceBottomEdge = ScreenEdge::None;
};

class GestureFeature;

class GestureFeatureDelegate {
    public:
    virtual ~GestureFeatureDelegate() = default;

    virtual void featureDidChangeState(GestureFeature &feature) = 0;
};

class GestureFeature {
    public:
    virtual ~GestureFeature() = default;

    GestureFeatureState state() const {
        return state_;
    }

    void setDelegate(GestureFeatureDelegate *delegate) {
        delegate_ = delegate;
    }

    // A decided feature ignores samples.
    void incorporateSample(const GestureFeatureSample &sample);

    protected:
    virtual void incorporateUndecidedSample(const GestureFeatureSample &) {}

    // Decides once, then tells the delegate.
    void setState(GestureFeatureState state);

    private:
    GestureFeatureState state_ = GestureFeatureState::Possible;
    GestureFeatureDelegate *delegate_ = nullptr;
};

// Takes the first decision of any subfeature.
class AnyGestureFeature final : public GestureFeature, public GestureFeatureDelegate {
    public:
    explicit AnyGestureFeature(std::vector<std::unique_ptr<GestureFeature>> subfeatures);

    void featureDidChangeState(GestureFeature &feature) override;

    protected:
    void incorporateUndecidedSample(const GestureFeatureSample &sample) override;

    private:
    std::vector<std::unique_ptr<GestureFeature>> subfeatures_;
};

// Fails with any subfeature, recognizes once all have recognized. Movement reaches only the first
// subfeature that has not recognized yet.
class AllGestureFeature final : public GestureFeature, public GestureFeatureDelegate {
    public:
    explicit AllGestureFeature(std::vector<std::unique_ptr<GestureFeature>> subfeatures);

    void featureDidChangeState(GestureFeature &feature) override;

    protected:
    void incorporateUndecidedSample(const GestureFeatureSample &sample) override;

    private:
    std::vector<std::unique_ptr<GestureFeature>> subfeatures_;
    std::vector<size_t> unrecognizedIndexes_;
};

// One subfeature per touch.
class MuxGestureFeature final : public GestureFeature, public GestureFeatureDelegate {
    public:
    using CreateFeature = std::function<std::unique_ptr<GestureFeature>()>;

    MuxGestureFeature(std::shared_ptr<GestureFeatureSettings> settings, CreateFeature createFeature);

    void featureDidChangeState(GestureFeature &feature) override;

    protected:
    void incorporateUndecidedSample(const GestureFeatureSample &sample) override;

    private:
    std::shared_ptr<GestureFeatureSettings> settings_;
    CreateFeature createFeature_;
    std::map<uint64_t, std::unique_ptr<GestureFeature>> subfeatures_;
    size_t fails_ = 0;
    size_t recognizes_ = 0;
};

// Fails when a touch jumps more than 100 points between samples.
class TeleportFailGestureFeature final : public GestureFeature {
    protected:
    void incorporateUndecidedSample(const GestureFeatureSample &sample) override;

    private:
    ipr::Point lastLocation_;
};

// Recognizes once the touch has moved beyond the hysteresis away from the touched edge, and fails when it
// first moves too far along the edge.
class OrthogonalHysteresisGestureFeature final : public GestureFeature {
    public:
    explicit OrthogonalHysteresisGestureFeature(std::shared_ptr<GestureFeatureSettings> settings);

    protected:
    void incorporateUndecidedSample(const GestureFeatureSample &sample) override;

    private:
    std::shared_ptr<GestureFeatureSettings> settings_;
    ipr::Point initialLocation_;
    double initialTimestamp_ = 0;
};

// Decides on the first movement it receives whether the touch moves away from the touched edge, within
// half the edge's angle window.
class VelocityDirectionEdgesGestureFeature final : public GestureFeature {
    public:
    // -initWithSettings:touchedEdgesProvider:exactMatchEdges:, created by the content swipe's feature
    // block with exact matching.
    VelocityDirectionEdgesGestureFeature(
        std::shared_ptr<GestureFeatureSettings> settings, bool exactMatchEdges
    );

    protected:
    void incorporateUndecidedSample(const GestureFeatureSample &sample) override;

    private:
    std::shared_ptr<GestureFeatureSettings> settings_;
    ipr::Point initialLocation_;
    ScreenEdge touchedEdges_ = ScreenEdge::None;
    bool exactMatchEdges_ = false;
};

} // namespace uiui::detail
