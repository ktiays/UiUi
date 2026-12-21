//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/PointerEvent.h"
#include "UiUi/Events/Touch.h"
#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

namespace uiui::detail {

class TouchFrameBuilder {
    public:
    using Key = const void *;

    // A touch a touches method delivers, with its location in the host view.
    struct DeliveredTouch {
        Key key = nullptr;
        ipr::Point location;
        double pressure = 0;
        PointerKind kind = PointerKind::Touch;
    };

    // A touch of the event's set for the host view.
    struct ViewTouch {
        Key key = nullptr;
        TouchPhase phase = TouchPhase::Stationary;
        ipr::Point location;
        double pressure = 0;
    };

    // The frame for one touches method call (`phase` is the method's phase), or nothing when the call
    // reports nothing new.
    std::optional<TouchesFrame> touchesDelivered(
        PointerPhase phase,
        const std::vector<DeliveredTouch> &touches,
        double timestamp,
        const std::vector<ViewTouch> &viewTouches
    ) {
        const bool newer = !latest_ || timestamp > *latest_;
        if (newer) {
            latest_ = timestamp;
            reported_.clear();
        }

        struct Change {
            Key key;
            PointerPhase phase;
            ipr::Point location;
            double pressure;
            PointerKind kind;
        };

        std::vector<Change> changes;
        for (const auto &touch : touches) {
            if (!wasReported(touch.key, phase)) {
                changes.push_back({touch.key, phase, touch.location, touch.pressure, touch.kind});
            }
        }
        if (newer) {
            for (const auto &touch : viewTouches) {
                const bool delivered = std::any_of(touches.begin(), touches.end(), [&](const auto &value) {
                    return value.key == touch.key;
                });
                if (touch.phase == TouchPhase::Moved && !delivered && contact(touch.key) &&
                    !wasReported(touch.key, PointerPhase::Moved)) {
                    changes.push_back({touch.key, PointerPhase::Moved, touch.location, touch.pressure, {}});
                }
            }
        }
        std::vector<Key> changed;
        for (const auto &change : changes) {
            if (change.phase == PointerPhase::Began) {
                // A UITouch address the host still holds belongs to a new touch: it gets a new identifier.
                std::erase_if(contacts_, [&](const auto &value) { return value.key == change.key; });
                TouchContact value;
                value.identifier = ++nextIdentifier_;
                value.kind = change.kind;
                contacts_.push_back({change.key, value});
            }
            auto *entry = contact(change.key);
            if (!entry) {
                continue;
            }
            entry->contact.phase = change.phase;
            entry->contact.location = change.location;
            entry->contact.pressure = change.pressure;
            changed.push_back(change.key);
            reported_.push_back({change.key, change.phase});
        }
        if (changed.empty()) {
            return std::nullopt;
        }
        // A delayed touch's cloned event is older than the frames already submitted; frames stay
        // monotonic.
        TouchesFrame frame;
        frame.timestamp = *latest_;
        for (auto &entry : contacts_) {
            if (std::find(changed.begin(), changed.end(), entry.key) == changed.end()) {
                entry.contact.phase = PointerPhase::Moved;
            }
            frame.contacts.push_back(entry.contact);
        }
        std::erase_if(contacts_, [](const auto &entry) {
            return entry.contact.phase == PointerPhase::Ended ||
                   entry.contact.phase == PointerPhase::Cancelled;
        });
        return frame;
    }

    // Forgets every contact, when the host cancels its input.
    void reset() {
        contacts_.clear();
        reported_.clear();
    }

    size_t contactCount() const {
        return contacts_.size();
    }

    private:
    struct Entry {
        Key key;
        TouchContact contact;
    };

    Entry *contact(Key key) {
        const auto it = std::find_if(contacts_.begin(), contacts_.end(), [&](const auto &entry) {
            return entry.key == key;
        });
        return it == contacts_.end() ? nullptr : &*it;
    }

    bool wasReported(Key key, PointerPhase phase) const {
        return std::find(reported_.begin(), reported_.end(), std::pair{key, phase}) != reported_.end();
    }

    std::vector<Entry> contacts_;
    std::optional<double> latest_;
    std::vector<std::pair<Key, PointerPhase>> reported_;
    uint64_t nextIdentifier_ = 0;
};

} // namespace uiui::detail
