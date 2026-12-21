//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Events/PointerEvent.h"
#include <algorithm>
#include <vector>

namespace uiui::testing {
// Turns recorded per-contact samples into digitizer frames, as a digitizer reports the contacts on the
// screen: each frame carries every contact that is down, the sampled ones updated and the others where
// they were (the dispatcher makes those Stationary), plus the sampled contacts that lifted or were
// cancelled. Scripts and tests that drive one contact at a time go through it. Header-only, so test
// executables use it without linking UiUi::Testing.
class TouchDigitizer {
    public:
    // The frame of samples taken at one moment; its timestamp is the latest sample's.
    TouchesFrame frame(const std::vector<PointerEvent> &samples) {
        TouchesFrame result;
        for (auto &contact : contacts_) {
            contact.phase = PointerPhase::Moved;
        }
        std::vector<TouchContact> lifted;
        for (const auto &sample : samples) {
            result.timestamp = std::max(result.timestamp, sample.timestamp);
            // A sample's buttons and modifiers are the event's (EventButtonMask and KeyModifierFlags share
            // the sample's bit layout).
            result.buttonMask = result.buttonMask | static_cast<EventButtonMask>(sample.buttons);
            result.modifierFlags = result.modifierFlags | static_cast<KeyModifierFlags>(sample.modifiers);
            TouchContact contact;
            contact.identifier = sample.identifier;
            contact.phase = sample.phase;
            contact.location = sample.location;
            contact.kind = sample.kind;
            contact.pressure = sample.pressure;
            contact.screenEdge = sample.screenEdge;
            const auto existing = std::find_if(contacts_.begin(), contacts_.end(), [&](const auto &value) {
                return value.identifier == sample.identifier;
            });
            if (sample.phase == PointerPhase::Ended || sample.phase == PointerPhase::Cancelled) {
                if (existing != contacts_.end()) {
                    contacts_.erase(existing);
                }
                lifted.push_back(contact);
            } else if (existing != contacts_.end()) {
                *existing = contact;
            } else {
                contacts_.push_back(contact);
            }
        }
        result.contacts = contacts_;
        result.contacts.insert(result.contacts.end(), lifted.begin(), lifted.end());
        return result;
    }

    TouchesFrame frame(const PointerEvent &sample) {
        return frame(std::vector<PointerEvent>{sample});
    }

    bool hasContacts() const {
        return !contacts_.empty();
    }

    void reset() {
        contacts_.clear();
    }

    private:
    std::vector<TouchContact> contacts_;
};
} // namespace uiui::testing
