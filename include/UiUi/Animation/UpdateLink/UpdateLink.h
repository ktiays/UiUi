//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <functional>
#include <memory>
#include <utility>

namespace uiui {
class WindowScene;

struct UpdateInfo {
    double timestamp = 0;
    double targetTimestamp = 0;
};

// Retain the link to receive host display updates on the owning UI thread.
class UpdateLink final {
    public:
    using Callback = std::function<void(const UpdateInfo &)>;

    UpdateLink(const UpdateLink &) = delete;

    UpdateLink &operator=(const UpdateLink &) = delete;

    void setEnabled(bool enabled) {
        enabled_ = enabled;
    }

    bool isEnabled() const {
        return enabled_;
    }

    private:
    friend class WindowScene;

    explicit UpdateLink(Callback callback) : callback_(std::move(callback)) {}

    Callback callback_;
    bool enabled_ = true;
};
} // namespace uiui
