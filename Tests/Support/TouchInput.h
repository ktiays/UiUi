//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Application/Application.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Testing/TouchDigitizer.h"
#include <memory>
#include <vector>

namespace uiui::testing {
// Tests drive contacts one sample at a time. Each input target keeps a digitizer, so the contacts
// already down on that target stay in every frame it receives, Stationary unless sampled.
inline TouchDigitizer &digitizerFor(const std::shared_ptr<void> &target) {
    struct Entry {
        std::weak_ptr<void> target;
        TouchDigitizer digitizer;
    };

    static std::vector<std::unique_ptr<Entry>> entries;
    std::erase_if(entries, [](const auto &entry) { return entry->target.expired(); });
    for (const auto &entry : entries) {
        if (!entry->target.owner_before(target) && !target.owner_before(entry->target)) {
            return entry->digitizer;
        }
    }
    entries.push_back(std::make_unique<Entry>(Entry{target, {}}));
    return entries.back()->digitizer;
}

inline void sendTouch(const std::shared_ptr<WindowScene> &scene, const PointerEvent &sample) {
    scene->sendEvent(digitizerFor(scene).frame(sample));
}

inline void sendTouch(const std::shared_ptr<Window> &window, const PointerEvent &sample) {
    window->sendEvent(digitizerFor(window).frame(sample));
}

inline void sendTouch(const std::shared_ptr<EventDispatcher> &dispatcher, const PointerEvent &sample) {
    dispatcher->dispatchTouches(digitizerFor(dispatcher).frame(sample));
}

inline void sendTouch(
    const std::shared_ptr<Application> &application,
    const PointerEvent &sample,
    const std::shared_ptr<WindowScene> &scene
) {
    application->sendEvent(digitizerFor(scene).frame(sample), scene);
}
} // namespace uiui::testing
