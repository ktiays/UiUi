//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include <cstdint>
#include <optional>
#include <vector>

namespace uiui {

enum class ScreenEdge : uint8_t { None = 0, Top = 1, Left = 2, Bottom = 4, Right = 8, All = 15 };

constexpr ScreenEdge operator|(ScreenEdge a, ScreenEdge b) {
    return static_cast<ScreenEdge>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
}

// The host determines screen-edge eligibility from its native input system.
// Contact coordinates alone cannot establish system edge ownership.
struct ScreenEdgeInput {
    ScreenEdge edges = ScreenEdge::None;
    bool eligible = false;
};

enum class PointerPhase { Began, Moved, Ended, Cancelled };

// UIEventButtonMask: the buttons of an indirect pointer (a mouse or a trackpad) held during an event;
// empty for direct touches. Bit n - 1 is button number n, so the primary button is bit 0 and the
// secondary button bit 1 (UiUi's layout, which UIEventButtonMaskForButtonNumber shares).
enum class EventButtonMask : uint64_t { None = 0, Primary = 1 << 0, Secondary = 1 << 1 };

constexpr EventButtonMask operator|(EventButtonMask a, EventButtonMask b) {
    return static_cast<EventButtonMask>(static_cast<uint64_t>(a) | static_cast<uint64_t>(b));
}

constexpr EventButtonMask operator&(EventButtonMask a, EventButtonMask b) {
    return static_cast<EventButtonMask>(static_cast<uint64_t>(a) & static_cast<uint64_t>(b));
}

// UIEventButtonMaskForButtonNumber: the mask of button `number`, counted from 1 (the primary button).
constexpr EventButtonMask eventButtonMaskForButtonNumber(unsigned number) {
    return number == 0 || number > 64 ? EventButtonMask::None
                                      : static_cast<EventButtonMask>(uint64_t(1) << (number - 1));
}

// UIKeyModifierFlags: the modifier keys held during an event. UiUi's bit values match InputModifier's
// and add the numeric pad.
enum class KeyModifierFlags : uint64_t {
    None = 0,
    Shift = 1 << 0,
    Control = 1 << 1,
    Alternate = 1 << 2,
    Command = 1 << 3,
    AlphaShift = 1 << 4,
    NumericPad = 1 << 5
};

constexpr KeyModifierFlags operator|(KeyModifierFlags a, KeyModifierFlags b) {
    return static_cast<KeyModifierFlags>(static_cast<uint64_t>(a) | static_cast<uint64_t>(b));
}

constexpr KeyModifierFlags operator&(KeyModifierFlags a, KeyModifierFlags b) {
    return static_cast<KeyModifierFlags>(static_cast<uint64_t>(a) & static_cast<uint64_t>(b));
}
// UITouchType as UiUi has it: the kind of contact a touch reports. IndirectPointer is
// UITouchTypeIndirectPointer, the touch of a mouse or trackpad pointer while one of its buttons is down;
// Mouse is UiUi's earlier name for it. Touch is a direct contact and Pen a pencil. UIKit's indirect type
// (a remote's touch surface) has no UiUi counterpart.
enum class PointerKind { IndirectPointer, Touch, Pen, Mouse = IndirectPointer };

// One contact's sample at one moment: what a gesture recognizer's pointerEvent hook, acceptsPointer and
// View::handlePointerEvent receive, and the unit of recorded input scripts. Locations use root-view
// coordinates in logical units, not physical pixels. Hosts submit contacts as TouchesFrame values.
struct PointerEvent {
    uint64_t identifier = 0;
    PointerPhase phase = PointerPhase::Began;
    ipr::Point location;
    double timestamp = 0;
    PointerKind kind = PointerKind::Touch;
    uint32_t buttons = 0;
    uint32_t modifiers = 0;
    double pressure = 0;
    ScreenEdgeInput screenEdge;
};

// One contact of a digitizer frame. Began reports a contact that starts in this frame and Moved one that
// stays down, whether or not it changed (the dispatcher makes an unchanged touch Stationary); Ended and
// Cancelled report a contact that lifted or was cancelled in this frame.
struct TouchContact {
    uint64_t identifier = 0;
    PointerPhase phase = PointerPhase::Moved;
    ipr::Point location;
    PointerKind kind = PointerKind::Touch;
    double pressure = 0;
    ScreenEdgeInput screenEdge;
    // The digitizer path (finger slot) of the contact, which orders locationOfTouchInView. The dispatcher
    // assigns the lowest free index when the host has none.
    std::optional<uint32_t> pathIndex;
};

// Host touch input: one frame of the digitizer, with every contact that is down and the contacts that
// lifted or were cancelled since the previous frame. A contact down in the previous frame and absent from
// this one has lifted, as UIKit ends a touch whose contact is missing from a HID digitizer event.
// Locations use the receiver's coordinates (scene coordinates for WindowScene, window coordinates for
// Window).
struct TouchesFrame {
    double timestamp = 0;
    std::vector<TouchContact> contacts;
    // The event's buttons and modifier keys: the hosts report them per event, not per contact.
    EventButtonMask buttonMask = EventButtonMask::None;
    KeyModifierFlags modifierFlags = KeyModifierFlags::None;
};

} // namespace uiui
