//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include <memory>

namespace uiui {

class View;

// A regular IPR composition layer, without animation or alternate state.
class MultiLayer final : public ipr::Layer {
    public:
    MultiLayer() = default;

    std::shared_ptr<ipr::Layer> makeRenderCopy() const override {
        return std::shared_ptr<ipr::Layer>(new MultiLayer(RenderCopy{renderID()}));
    }

    private:
    explicit MultiLayer(RenderCopy copy) : Layer(copy) {}
};

// Keep the wrapper alive for an effect's lifetime. Release on the UI thread.
class MultiLayerAssertion final {
    public:
    ~MultiLayerAssertion();

    MultiLayerAssertion(const MultiLayerAssertion &) = delete;

    MultiLayerAssertion &operator=(const MultiLayerAssertion &) = delete;

    private:
    friend class View;
    explicit MultiLayerAssertion(std::weak_ptr<View> view);

    std::weak_ptr<View> view_;
};

// Registered weakly; observers may safely unregister during notification.
class MultiLayerObserver {
    public:
    virtual ~MultiLayerObserver() = default;

    virtual void outermostLayerDidChange(const std::shared_ptr<View> &view) = 0;
};

} // namespace uiui
