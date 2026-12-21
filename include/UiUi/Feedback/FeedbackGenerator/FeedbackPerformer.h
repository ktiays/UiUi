//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include <functional>
#include <memory>
#include <optional>
#include <variant>

namespace uiui {
// The mass of the colliding objects an impact simulates, as UIImpactFeedbackStyle.
enum class ImpactFeedbackStyle { Light, Medium, Heavy, Soft, Rigid };

// The outcome a notification reports, as UINotificationFeedbackType.
enum class NotificationFeedbackType { Success, Warning, Error };

// One feedback a generator plays: the UIKit generator method that played it, with its arguments.
struct Feedback {
    struct Impact {
        double intensity = 1;
    };

    struct SelectionChange {};

    struct Notification {
        NotificationFeedbackType type = NotificationFeedbackType::Success;
    };

    struct Alignment {};

    struct PathCompletion {};

    // The click of a press going down.
    struct PressedDown {};

    // The click of a press going up.
    struct PressedUp {};

    std::variant<Impact, SelectionChange, Notification, Alignment, PathCompletion, PressedDown, PressedUp>
        occurrence;
    // Where the feedback occurred, in the coordinates of the host surface (the window scene). Empty when
    // the caller gave no location (UIKit passes CGFLOAT_MAX for both coordinates), when the generator's
    // view is in no scene, or when the view's transform cannot map it.
    std::optional<ipr::Point> location;
};

// Plays the feedback of one generator on the platform: the part of UIKit below the generator API. UIKit's
// generators play through its private feedback engines, whose impact patterns are CoreHaptics' private
// pattern library entries; so the platform owns everything from the generator call down: pacing,
// activation and preparation timeouts, and the patterns themselves. On iOS the host's performer is a UIKit
// generator of the same class, which plays the system's own feedback. A performer belongs to one generator
// and is used on the owning UI thread.
class FeedbackPerformer {
    public:
    virtual ~FeedbackPerformer() = default;

    // The generator expects to play soon; warm the hardware for a while.
    virtual void prepare() = 0;

    // Keep the hardware ready until deactivate, as a control does for the length of an interaction.
    // Activations nest.
    virtual void activate() = 0;

    virtual void deactivate() = 0;

    virtual void perform(const Feedback &feedback) = 0;
};

// The generator class it configures, with that class's fixed parameters.
struct FeedbackGeneratorConfiguration {
    struct Impact {
        ImpactFeedbackStyle style = ImpactFeedbackStyle::Medium;
    };

    struct Selection {};

    struct Notification {};

    struct Canvas {};

    struct Click {};

    std::variant<Impact, Selection, Notification, Canvas, Click> generator;
};

// Makes the performer of a generator from its configuration. A generator plays only the occurrences of its
// own class, so a performer made for a configuration receives only those. Returns null when the platform
// plays no feedback for it; the generator then plays nothing.
using FeedbackPerformerProvider =
    std::function<std::unique_ptr<FeedbackPerformer>(const FeedbackGeneratorConfiguration &)>;
} // namespace uiui
