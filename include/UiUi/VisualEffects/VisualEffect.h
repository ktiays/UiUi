//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <memory>

namespace uiui {

// UIVisualEffect: an immutable or copy-on-assign material specification consumed by VisualEffectView.
class VisualEffect {
    public:
    virtual ~VisualEffect() = default;

    virtual std::shared_ptr<VisualEffect> clone() const = 0;

    protected:
    VisualEffect() = default;
    VisualEffect(const VisualEffect &) = default;
    VisualEffect &operator=(const VisualEffect &) = default;
    VisualEffect(VisualEffect &&) noexcept = default;
    VisualEffect &operator=(VisualEffect &&) noexcept = default;
    bool operator==(const VisualEffect &) const = default;
};

} // namespace uiui
