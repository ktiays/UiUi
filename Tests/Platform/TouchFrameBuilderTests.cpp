//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

// The UIKit host's frames, built from fake deliveries: UIKit's touches methods and -[UIEvent
// touchesForView:] are replaced by keys and phases.

#include "Platform/UIKit/Internal/TouchFrameBuilder.h"
#include <iostream>
#include <stdexcept>

namespace {

using Builder = uiui::detail::TouchFrameBuilder;
using uiui::PointerPhase;
using uiui::TouchPhase;

void require(bool value, const char *message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

// Fake UITouch addresses.
int touchA = 0;
int touchB = 0;
int touchC = 0;
int touchD = 0;

Builder::DeliveredTouch delivered(const void *key, ipr::Point location) {
    return {key, location, 0, uiui::PointerKind::Touch};
}

Builder::ViewTouch viewTouch(const void *key, TouchPhase phase, ipr::Point location) {
    return {key, phase, location, 0};
}

const uiui::TouchContact *find(const uiui::TouchesFrame &frame, uint64_t identifier) {
    for (const auto &contact : frame.contacts) {
        if (contact.identifier == identifier) {
            return &contact;
        }
    }
    return nullptr;
}

void eventFormsOneFrame() {
    Builder builder;
    // Two touches begin in one event: one touchesBegan call.
    auto frame = builder.touchesDelivered(
        PointerPhase::Began,
        {delivered(&touchA, {10, 10}), delivered(&touchB, {20, 20})},
        1,
        {viewTouch(&touchA, TouchPhase::Began, {10, 10}), viewTouch(&touchB, TouchPhase::Began, {20, 20})}
    );
    require(frame && frame->contacts.size() == 2, "Began touches did not form one frame");
    const auto a = frame->contacts[0].identifier;
    const auto b = frame->contacts[1].identifier;
    require(a != b && frame->contacts[0].phase == PointerPhase::Began, "The began contacts are wrong");

    // A third touch begins while A moves: touchesBegan, then touchesMoved for the same event.
    frame = builder.touchesDelivered(
        PointerPhase::Began,
        {delivered(&touchC, {30, 30})},
        2,
        {viewTouch(&touchA, TouchPhase::Moved, {12, 10}),
         viewTouch(&touchB, TouchPhase::Stationary, {20, 20}),
         viewTouch(&touchC, TouchPhase::Began, {30, 30})}
    );
    require(frame && frame->contacts.size() == 3, "The event's frame did not hold every contact");
    require(
        find(*frame, a)->phase == PointerPhase::Moved && find(*frame, a)->location == ipr::Point{12, 10},
        "The event's moved touch was not in its frame"
    );
    require(find(*frame, b)->location == ipr::Point{20, 20}, "A stationary contact moved");
    frame = builder.touchesDelivered(PointerPhase::Moved, {delivered(&touchA, {12, 10})}, 2, {});
    require(!frame, "The event's touchesMoved call made a second frame");
}

// D1: a cancellation outside a digitizer frame, with the same event and timestamp.
void cancellationWithTheSameTimestamp() {
    Builder builder;
    builder.touchesDelivered(
        PointerPhase::Began,
        {delivered(&touchA, {10, 10}), delivered(&touchB, {20, 20})},
        1,
        {viewTouch(&touchA, TouchPhase::Began, {10, 10}), viewTouch(&touchB, TouchPhase::Began, {20, 20})}
    );
    auto frame = builder.touchesDelivered(PointerPhase::Cancelled, {delivered(&touchA, {10, 10})}, 1, {});
    require(frame && frame->contacts.size() == 2, "A cancellation with the event's timestamp was dropped");
    require(frame->contacts[0].phase == PointerPhase::Cancelled, "The touch was not cancelled");
    require(frame->contacts[1].phase == PointerPhase::Moved, "The other contact did not stay down");
    require(builder.contactCount() == 1, "The cancelled touch stayed with the host");
    frame = builder.touchesDelivered(
        PointerPhase::Moved,
        {delivered(&touchB, {25, 20})},
        2,
        {viewTouch(&touchB, TouchPhase::Moved, {25, 20})}
    );
    require(frame && frame->contacts.size() == 1, "The cancelled touch reappeared");
}

// D2: a touch a UIKit recognizer delays is in the event's set before it is delivered, and arrives later
// with a cloned, older event.
void delayedTouchArrivesOnce() {
    Builder builder;
    builder.touchesDelivered(
        PointerPhase::Began,
        {delivered(&touchA, {10, 10})},
        1,
        {viewTouch(&touchA, TouchPhase::Began, {10, 10})}
    );
    // D begins and is delayed; A moves in the same event.
    auto frame = builder.touchesDelivered(
        PointerPhase::Moved,
        {delivered(&touchA, {15, 10})},
        2,
        {viewTouch(&touchA, TouchPhase::Moved, {15, 10}), viewTouch(&touchD, TouchPhase::Began, {50, 50})}
    );
    require(frame && frame->contacts.size() == 1, "A delayed touch was submitted before UIKit delivered it");
    builder.touchesDelivered(
        PointerPhase::Moved,
        {delivered(&touchA, {20, 10})},
        3,
        {viewTouch(&touchA, TouchPhase::Moved, {20, 10})}
    );
    // The delayed began arrives with the event cloned at time 2, whose set shows A at its old location.
    frame = builder.touchesDelivered(
        PointerPhase::Began,
        {delivered(&touchD, {50, 50})},
        2,
        {viewTouch(&touchA, TouchPhase::Moved, {15, 10}), viewTouch(&touchD, TouchPhase::Began, {50, 50})}
    );
    require(frame && frame->contacts.size() == 2, "The delayed touch did not arrive with the other contacts");
    require(frame->timestamp == 3, "The delayed touch's frame went back in time");
    require(
        frame->contacts[0].phase == PointerPhase::Moved && frame->contacts[0].location == ipr::Point{20, 10},
        "The cloned event moved the other contact back"
    );
    require(frame->contacts[1].phase == PointerPhase::Began, "The delayed touch did not begin");
    frame = builder.touchesDelivered(PointerPhase::Began, {delivered(&touchD, {50, 50})}, 2, {});
    require(!frame, "The delayed touch began twice");
}

// When a delaying recognizer fails during a move, UIKit delivers the held began and a catch-up move
// from the cloned touch event followed by the live move. The builder submits the began, the move, and
// a frame of the live event whose contact did not move, which the dispatcher sees as Stationary.
void delayedReleaseInsideAnEvent() {
    Builder builder;
    builder.touchesDelivered(
        PointerPhase::Began,
        {delivered(&touchA, {10, 10})},
        1,
        {viewTouch(&touchA, TouchPhase::Began, {10, 10})}
    );
    // D begins at time 2 and is delayed: nothing reaches the host. At time 3 it moves and is released.
    auto frame = builder.touchesDelivered(
        PointerPhase::Began,
        {delivered(&touchD, {50, 50})},
        2,
        {viewTouch(&touchA, TouchPhase::Stationary, {10, 10}),
         viewTouch(&touchD, TouchPhase::Began, {50, 50})}
    );
    require(frame && frame->contacts.size() == 2, "The held began did not form a frame");
    require(
        frame->contacts[1].phase == PointerPhase::Began && frame->contacts[1].location == ipr::Point{50, 50},
        "The held began did not carry its saved location"
    );
    const auto d = frame->contacts[1].identifier;
    frame = builder.touchesDelivered(
        PointerPhase::Moved,
        {delivered(&touchD, {58, 50})},
        2,
        {viewTouch(&touchA, TouchPhase::Stationary, {10, 10}),
         viewTouch(&touchD, TouchPhase::Moved, {58, 50})}
    );
    require(
        frame && find(*frame, d)->phase == PointerPhase::Moved &&
            find(*frame, d)->location == ipr::Point{58, 50},
        "The catch-up move did not form a frame"
    );
    frame = builder.touchesDelivered(
        PointerPhase::Moved,
        {delivered(&touchD, {58, 50})},
        3,
        {viewTouch(&touchA, TouchPhase::Stationary, {10, 10}),
         viewTouch(&touchD, TouchPhase::Moved, {58, 50})}
    );
    require(
        frame && frame->timestamp == 3 && find(*frame, d)->location == ipr::Point{58, 50},
        "The live move did not form a frame at the contact's current location"
    );
    frame = builder.touchesDelivered(PointerPhase::Moved, {delivered(&touchD, {58, 50})}, 3, {});
    require(!frame, "The live move formed a second frame");
}

// UIKit may deliver a touch's end after the event's other phases, or hold it: the end waits for its
// delivery.
void endWaitsForDelivery() {
    Builder builder;
    builder.touchesDelivered(
        PointerPhase::Began,
        {delivered(&touchA, {10, 10}), delivered(&touchB, {20, 20})},
        1,
        {viewTouch(&touchA, TouchPhase::Began, {10, 10}), viewTouch(&touchB, TouchPhase::Began, {20, 20})}
    );
    auto frame = builder.touchesDelivered(
        PointerPhase::Moved,
        {delivered(&touchA, {15, 10})},
        2,
        {viewTouch(&touchA, TouchPhase::Moved, {15, 10}), viewTouch(&touchB, TouchPhase::Ended, {22, 20})}
    );
    require(
        frame && frame->contacts.size() == 2 && frame->contacts[1].phase == PointerPhase::Moved &&
            frame->contacts[1].location == ipr::Point{20, 20},
        "An undelivered end was submitted"
    );
    frame = builder.touchesDelivered(PointerPhase::Ended, {delivered(&touchB, {22, 20})}, 2, {});
    require(
        frame && frame->contacts.size() == 2 && frame->contacts[1].phase == PointerPhase::Ended &&
            frame->contacts[1].location == ipr::Point{22, 20},
        "The delivered end did not end the contact"
    );
    require(builder.contactCount() == 1, "The ended touch stayed with the host");
}

// D3: a UITouch address reused for a new touch gets a new identifier.
void reusedAddressGetsANewIdentifier() {
    Builder builder;
    auto frame = builder.touchesDelivered(PointerPhase::Began, {delivered(&touchA, {10, 10})}, 1, {});
    const auto first = frame->contacts[0].identifier;
    frame = builder.touchesDelivered(PointerPhase::Began, {delivered(&touchA, {40, 40})}, 2, {});
    require(
        frame && frame->contacts.size() == 1 && frame->contacts[0].identifier != first &&
            frame->contacts[0].phase == PointerPhase::Began,
        "A reused address kept its identifier"
    );
    frame = builder.touchesDelivered(PointerPhase::Ended, {delivered(&touchA, {40, 40})}, 3, {});
    frame = builder.touchesDelivered(PointerPhase::Began, {delivered(&touchA, {60, 60})}, 4, {});
    require(frame && frame->contacts.size() == 1, "An ended address stayed with the host");
    frame = builder.touchesDelivered(PointerPhase::Moved, {delivered(&touchB, {1, 1})}, 5, {});
    require(!frame, "A touch the host was never delivered began");
}

void contactKindStaysFixedDuringAPress() {
    Builder builder;
    auto touch = delivered(&touchA, {10, 10});
    builder.touchesDelivered(PointerPhase::Began, {touch}, 1, {});
    touch.kind = uiui::PointerKind::IndirectPointer;
    auto frame = builder.touchesDelivered(PointerPhase::Ended, {touch}, 2, {});
    require(
        frame && frame->contacts.front().kind == uiui::PointerKind::Touch,
        "Enabling the pointer interrupted a direct touch"
    );
    builder.touchesDelivered(PointerPhase::Began, {touch}, 3, {});
    touch.kind = uiui::PointerKind::Touch;
    frame = builder.touchesDelivered(PointerPhase::Moved, {touch}, 4, {});
    require(
        frame && frame->contacts.front().kind == uiui::PointerKind::IndirectPointer,
        "Disabling the pointer interrupted a pointer press"
    );
}

} // namespace

int main() {
    try {
        contactKindStaysFixedDuringAPress();
        eventFormsOneFrame();
        cancellationWithTheSameTimestamp();
        delayedTouchArrivesOnce();
        delayedReleaseInsideAnEvent();
        endWaitsForDelivery();
        reusedAddressGetsANewIdentifier();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::cout << "Touch frame builder tests passed\n";
    return 0;
}
