//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include <memory>

namespace uiui {
namespace detail {
enum class GestureFeatureState;
}

// UIScreenEdgePanGestureRecognizer: a pan that begins when its feature tree recognizes the touch. Unless
// it recognizes without an edge, it receives only host-qualified edge input: UiUi's hosts decide the edge
// a touch comes from, which UIKit's HID edge flags and edge-region features decide.
class ScreenEdgePanGestureRecognizer : public PanGestureRecognizer {
    public:
    ScreenEdgePanGestureRecognizer();

    ~ScreenEdgePanGestureRecognizer() override;

    ScreenEdge edges() const {
        return edges_;
    }

    void setEdges(ScreenEdge edges);

    // The recognizer takes touches anywhere, and its feature tree ignores edge flags and edge regions.
    bool recognizesWithoutEdge() const {
        return recognizesWithoutEdge_;
    }

    void setRecognizesWithoutEdge(bool recognizesWithoutEdge) {
        recognizesWithoutEdge_ = recognizesWithoutEdge;
    }

    // The feature settings share the pan's hysteresis.
    void setHysteresis(double hysteresis) override;

    // The state of the root feature, Possible before the first touch.
    detail::GestureFeatureState rootFeatureState() const;

    bool acceptsPointer(const PointerEvent &event) const override;

    protected:
    void pointerEvent(const PointerEvent &event) override;

    void reset() override;

    // The root feature has recognized.
    bool shouldTryToBegin(ipr::Point movement) override;

    private:
    class FeatureTree;

    // A failed root fails the recognizer; a recognized one removes the hysteresis from the translation,
    // before this touch's movement is added, and begins it.
    void featureDidChangeState();

    std::unique_ptr<FeatureTree> features_;
    ScreenEdge edges_ = ScreenEdge::None;
    bool recognizesWithoutEdge_ = false;
};
} // namespace uiui
