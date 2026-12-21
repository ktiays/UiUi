//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Gestures/ScreenEdgePanGestureRecognizer/Internal/GestureFeature.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>

namespace uiui::detail {
namespace {
uint8_t edgeBits(ScreenEdge edges) {
    return static_cast<uint8_t>(edges);
}

// A corner requires an adjacent horizontal and vertical edge.
bool touchesCorner(ScreenEdge edges) {
    constexpr std::array<uint8_t, 4> corners{3, 9, 6, 12};
    return std::any_of(corners.begin(), corners.end(), [&](uint8_t corner) {
        return (edgeBits(edges) & corner) == corner;
    });
}

double distance(ipr::Point a, ipr::Point b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}
} // namespace

void GestureFeature::incorporateSample(const GestureFeatureSample &sample) {
    if (state_ == GestureFeatureState::Possible) {
        incorporateUndecidedSample(sample);
    }
}

void GestureFeature::setState(GestureFeatureState state) {
    if (state == GestureFeatureState::Possible || state_ != GestureFeatureState::Possible) {
        return;
    }
    state_ = state;
    if (delegate_) {
        delegate_->featureDidChangeState(*this);
    }
}

AnyGestureFeature::AnyGestureFeature(std::vector<std::unique_ptr<GestureFeature>> subfeatures)
    : subfeatures_(std::move(subfeatures)) {
    for (const auto &feature : subfeatures_) {
        feature->setDelegate(this);
    }
}

void AnyGestureFeature::featureDidChangeState(GestureFeature &feature) {
    setState(feature.state());
}

void AnyGestureFeature::incorporateUndecidedSample(const GestureFeatureSample &sample) {
    for (const auto &feature : subfeatures_) {
        if (state() != GestureFeatureState::Possible) {
            break;
        }
        feature->incorporateSample(sample);
    }
}

AllGestureFeature::AllGestureFeature(std::vector<std::unique_ptr<GestureFeature>> subfeatures)
    : subfeatures_(std::move(subfeatures)) {
    for (size_t index = 0; index < subfeatures_.size(); ++index) {
        subfeatures_[index]->setDelegate(this);
        unrecognizedIndexes_.push_back(index);
    }
}

void AllGestureFeature::featureDidChangeState(GestureFeature &feature) {
    if (state() != GestureFeatureState::Possible) {
        return;
    }
    if (feature.state() == GestureFeatureState::Failed) {
        setState(GestureFeatureState::Failed);
        return;
    }
    const auto found = std::find_if(subfeatures_.begin(), subfeatures_.end(), [&](const auto &candidate) {
        return candidate.get() == &feature;
    });
    if (found == subfeatures_.end()) {
        return;
    }
    std::erase(unrecognizedIndexes_, static_cast<size_t>(found - subfeatures_.begin()));
    if (unrecognizedIndexes_.empty()) {
        setState(GestureFeatureState::Recognized);
    }
}

void AllGestureFeature::incorporateUndecidedSample(const GestureFeatureSample &sample) {
    if (sample.phase != GestureFeatureSample::Phase::Moved) {
        for (const auto &feature : subfeatures_) {
            if (state() != GestureFeatureState::Possible) {
                break;
            }
            feature->incorporateSample(sample);
        }
        return;
    }
    // A movement goes to the first subfeature that has not recognized, and on to the next one only when
    // that subfeature recognizes with it.
    std::optional<size_t> previous;
    while (state() == GestureFeatureState::Possible && !unrecognizedIndexes_.empty()) {
        const size_t index = unrecognizedIndexes_.front();
        if (previous == index) {
            break;
        }
        subfeatures_[index]->incorporateSample(sample);
        previous = index;
    }
}

MuxGestureFeature::MuxGestureFeature(
    std::shared_ptr<GestureFeatureSettings> settings, CreateFeature createFeature
)
    : settings_(std::move(settings)), createFeature_(std::move(createFeature)) {}

void MuxGestureFeature::featureDidChangeState(GestureFeature &feature) {
    if (state() != GestureFeatureState::Possible) {
        return;
    }
    if (feature.state() == GestureFeatureState::Recognized) {
        if (++recognizes_ >= settings_->minimumNumberOfSubfeatures) {
            setState(GestureFeatureState::Recognized);
        }
    } else if (feature.state() == GestureFeatureState::Failed) {
        if (++fails_ >= subfeatures_.size()) {
            setState(GestureFeatureState::Failed);
        }
    }
}

void MuxGestureFeature::incorporateUndecidedSample(const GestureFeatureSample &sample) {
    auto &feature = subfeatures_[sample.touchIdentifier];
    if (!feature) {
        feature = createFeature_();
        feature->setDelegate(this);
    }
    feature->incorporateSample(sample);
}

void TeleportFailGestureFeature::incorporateUndecidedSample(const GestureFeatureSample &sample) {
    if (sample.phase == GestureFeatureSample::Phase::Moved) {
        if (distance(lastLocation_, sample.location) > 100) {
            setState(GestureFeatureState::Failed);
        }
    } else if (sample.phase != GestureFeatureSample::Phase::Began) {
        return;
    }
    lastLocation_ = sample.location;
}

OrthogonalHysteresisGestureFeature::OrthogonalHysteresisGestureFeature(
    std::shared_ptr<GestureFeatureSettings> settings
)
    : settings_(std::move(settings)) {}

void OrthogonalHysteresisGestureFeature::incorporateUndecidedSample(const GestureFeatureSample &sample) {
    const double hysteresis = settings_->hysteresis;
    if (sample.phase == GestureFeatureSample::Phase::Began) {
        initialLocation_ = sample.location;
        initialTimestamp_ = sample.timestamp;
        return;
    }
    if (sample.phase != GestureFeatureSample::Phase::Moved) {
        return;
    }
    if (hysteresis <= 0) {
        setState(GestureFeatureState::Recognized);
        return;
    }
    const ScreenEdge touched = settings_->targetEdges;
    double orthogonal = 0;
    double window = 0;
    if (touchesCorner(touched)) {
        if (distance(initialLocation_, sample.location) > hysteresis) {
            setState(GestureFeatureState::Recognized);
            return;
        }
        window = settings_->cornerAngleWindow;
    } else {
        // A left or right edge measures away from the edge along x; a top or bottom edge along y.
        const uint32_t horizontalMask = edgeBits(ScreenEdge::Left) | edgeBits(ScreenEdge::Right);
        const bool horizontal = (edgeBits(touched) & horizontalMask) != 0;
        const double along =
            horizontal ? sample.location.x - initialLocation_.x : sample.location.y - initialLocation_.y;
        if (std::abs(along) > hysteresis) {
            setState(GestureFeatureState::Recognized);
            return;
        }
        orthogonal = std::abs(
            horizontal ? sample.location.y - initialLocation_.y : sample.location.x - initialLocation_.x
        );
        window = touched == settings_->interfaceBottomEdge ? settings_->bottomEdgeAngleWindow
                                                           : settings_->edgeAngleWindow;
    }
    // The movement along the edge the window allows at the hysteresis, decaying over time to 20 points.
    const double allowed = std::min(hysteresis, 10.0) / std::tan(std::numbers::pi / 2 - window / 2);
    const double elapsed = sample.timestamp - initialTimestamp_;
    if (orthogonal > std::max(allowed * (1 - elapsed / settings_->edgeAngleWindowDecayTime), 20.0)) {
        setState(GestureFeatureState::Failed);
    }
}

VelocityDirectionEdgesGestureFeature::VelocityDirectionEdgesGestureFeature(
    std::shared_ptr<GestureFeatureSettings> settings, bool exactMatchEdges
)
    : settings_(std::move(settings)), exactMatchEdges_(exactMatchEdges) {}

void VelocityDirectionEdgesGestureFeature::incorporateUndecidedSample(const GestureFeatureSample &sample) {
    if (sample.phase == GestureFeatureSample::Phase::Began) {
        initialLocation_ = sample.location;
        return;
    }
    if (sample.phase != GestureFeatureSample::Phase::Moved) {
        return;
    }
    const ScreenEdge touched = settings_->targetEdges;
    const uint8_t bits = edgeBits(touched);
    const double angle =
        std::atan2(sample.location.y - initialLocation_.y, sample.location.x - initialLocation_.x);

    // Direction pointing inward from the touched edge or adjacent corner pair.
    const double inwardX = ((bits & edgeBits(ScreenEdge::Left)) ? 1.0 : 0.0) -
                           ((bits & edgeBits(ScreenEdge::Right)) ? 1.0 : 0.0);
    const double inwardY = ((bits & edgeBits(ScreenEdge::Top)) ? 1.0 : 0.0) -
                           ((bits & edgeBits(ScreenEdge::Bottom)) ? 1.0 : 0.0);
    const double expected = (inwardX != 0.0 || inwardY != 0.0) ? std::atan2(inwardY, inwardX) : 0.0;

    const double window = touchesCorner(touched)
                              ? settings_->cornerAngleWindow
                              : (touched == settings_->interfaceBottomEdge ? settings_->bottomEdgeAngleWindow
                                                                           : settings_->edgeAngleWindow);
    const double deviation = std::abs(std::remainder(angle - expected, 2.0 * std::numbers::pi));
    uint8_t moved = deviation < window * 0.5 ? bits : 0;

    // Outside the corner window, resolve to the single constituent edge matching the movement quadrant.
    if (touchesCorner(touched) && deviation >= window * 0.5) {
        const int quadrant = static_cast<int>(angle / (std::numbers::pi * 0.5)) % 4;
        constexpr std::array<uint8_t, 4> quadrantEdges{
            static_cast<uint8_t>(ScreenEdge::Left),
            static_cast<uint8_t>(ScreenEdge::Top),
            static_cast<uint8_t>(ScreenEdge::Right),
            static_cast<uint8_t>(ScreenEdge::Bottom)
        };
        moved = quadrant >= 0 ? static_cast<uint8_t>(quadrantEdges[quadrant] & bits) : 0;
    }
    const uint8_t target = edgeBits(settings_->targetEdges);
    if (exactMatchEdges_) {
        if (moved == target) {
            touchedEdges_ = static_cast<ScreenEdge>(moved);
        }
    } else if ((moved & target) != 0) {
        touchedEdges_ = static_cast<ScreenEdge>(moved & target);
    }
    setState(
        touchedEdges_ != ScreenEdge::None ? GestureFeatureState::Recognized : GestureFeatureState::Failed
    );
}

} // namespace uiui::detail
