//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include "UiUi/Events/PointerEvent.h"
#include <cstdint>
#include <optional>
#include <string>

namespace uiui {

// The phase a host's scroll or transform input carries, as IOHIDEventGetPhase reports it for UIKit's HID
// events: MayBegin (kIOHIDEventPhaseMayBegin, 128: fingers rest on a trackpad before they move), Began (1),
// Changed (2), Ended (4) and Cancelled (8); None for an unphased event.
enum class InputPhase { None, MayBegin, Began, Changed, Ended, Cancelled };

// UIScrollType: a discrete scroll moves in steps (a mouse wheel's clicks); a continuous one follows the
// fingers (a trackpad, or a mouse with a touch surface).
enum class ScrollType { Discrete = 0, Continuous = 1 };

// UIScrollTypeMask: bit n allows ScrollType n.
enum class ScrollTypeMask : unsigned { None = 0, Discrete = 1 << 0, Continuous = 1 << 1, All = 3 };

constexpr ScrollTypeMask operator|(ScrollTypeMask a, ScrollTypeMask b) {
    return static_cast<ScrollTypeMask>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}

// The device of a scroll, as the HID event's pointer attributes report it.
enum class ScrollSource { Other, Mouse, Trackpad };

enum class Key { Unknown, Escape, Return, Space, Tab, Left, Right, Up, Down, Delete };

enum InputModifier : uint32_t { Shift = 1, ControlModifier = 2, Option = 4, Command = 8, CapsLock = 16 };

struct ScrollFrame {
    ipr::Point location;
    ipr::Point delta;
    std::optional<ipr::Point> nonAcceleratedDelta;
    double timestamp = 0;
    InputPhase phase = InputPhase::None;
    ScrollSource source = ScrollSource::Trackpad;
    // A digitizer surface of nonzero width and height (-[BKSHIDEventPointerAttributes
    // digitizerSurfaceWidth] and -digitizerSurfaceHeight).
    bool hasDigitizerSurface = true;
    // Whether the scroll input reports high-resolution wheel/trackpad deltas.
    bool highResolution = false;
    // Whether the device inverts scroll direction (natural scrolling).
    bool directionInvertedFromDevice = false;
    // InputModifier bits, which the event reports as its modifierFlags (the values agree).
    uint32_t modifiers = 0;
};

// Host hover input: the position of a mouse or trackpad pointer that is over the scene while none of its
// buttons is down (a button down makes the pointer a touch, sent as a TouchesFrame contact of the
// IndirectPointer kind). Exited reports that the pointer left the scene or the window. The location uses
// the receiver's coordinates, as TouchesFrame's do. Each frame updates the window's hover touch and sends
// the window's hover event (detail::HoverEvent, UIHoverEvent).
struct HoverFrame {
    ipr::Point location;
    bool exited = false;
    // InputModifier bits, which the event reports as its modifierFlags (the values agree).
    uint32_t modifiers = 0;
    double timestamp = 0;
    // The buttons held. A pointer hovers with none down; a host may still report one that does not make
    // the pointer a touch.
    EventButtonMask buttonMask = EventButtonMask::None;
};

struct KeyEvent {
    Key key = Key::Unknown;
    bool pressed = true;
    bool repeats = false;
    uint32_t modifiers = 0;
    std::string characters;
};

// Host transform input, one HID transform event, in the receiver's coordinates: a trackpad's pinch,
// rotation and two-finger translation. Each component the event carries has its own phase; a component the
// event does not carry keeps its last phase. The window's transform event (detail::TransformEvent,
// UITransformEvent) accumulates the deltas over the sequence.
struct TransformFrame {
    ipr::Point location;
    double timestamp = 0;
    // The scale component (kIOHIDEventTypeScale): the change of the accumulated scale value, whose
    // reported scale is 1 + s when s >= 0.
    std::optional<InputPhase> scalePhase;
    double scaleDelta = 0;
    // The rotation component (kIOHIDEventTypeRotation): radians, counterclockwise positive, as AppKit's
    // rotation reports degrees.
    std::optional<InputPhase> rotationPhase;
    double rotationDelta = 0;
    // The translation component (kIOHIDEventTypeTranslation), in points.
    std::optional<InputPhase> translationPhase;
    ipr::Point translationDelta;
    uint32_t modifiers = 0;
};

} // namespace uiui
