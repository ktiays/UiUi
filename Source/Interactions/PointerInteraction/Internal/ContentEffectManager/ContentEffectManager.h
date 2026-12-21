//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Interactions/PointerInteraction/PointerRegion.h"
#include "UiUi/Interactions/PointerInteraction/PointerStyle.h"
#include <functional>
#include <memory>
#include <vector>

namespace uiui::detail {
class PointerContentEffect;

// The live content effects, keyed by pointer region.
class ContentEffectManager {
    public:
    std::shared_ptr<PointerContentEffect>
    objectForKeyedSubscript(const std::shared_ptr<PointerRegion> &key) const;

    // A null effect removes the key.
    void setObjectForKeyedSubscript(
        const std::shared_ptr<PointerContentEffect> &effect, const std::shared_ptr<PointerRegion> &key
    );

    // The effect of `key`; else an effect that can transition to `descriptor`, which moves to `key`;
    // either takes the descriptor and the key (-setDescriptor:andKey:). Otherwise `constructor` makes one,
    // which the manager stops managing when it completes.
    std::shared_ptr<PointerContentEffect> compatibleEffectForKey(
        const std::shared_ptr<PointerRegion> &key,
        const PointerStyle &descriptor,
        const std::function<std::shared_ptr<PointerContentEffect>()> &constructor
    );

    // Every key of the effect is removed.
    void stopManagingEffect(const PointerContentEffect &effect);

    std::vector<std::shared_ptr<PointerContentEffect>> effects() const;

    private:
    struct Entry {
        std::shared_ptr<PointerRegion> key;
        std::shared_ptr<PointerContentEffect> effect;
    };

    std::vector<Entry> entries_;
};

// `style` is an effect style whose preview's view is the view of `descriptor`'s preview.
bool canTransitionInPlaceToEffectWithDescriptor(const PointerStyle &style, const PointerStyle &descriptor);

} // namespace uiui::detail
