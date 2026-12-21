//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Scene/Layer.h"
#include <memory>
#include <optional>

namespace uiui {
class View;
class Window;

// View owns its interactions; an interaction never owns its view.
// Lifecycle callbacks and explicit frame updates execute on the owning UI thread.
class Interaction : public std::enable_shared_from_this<Interaction> {
    public:
    Interaction() = default;

    virtual ~Interaction() = default;

    Interaction(const Interaction &) = delete;

    Interaction &operator=(const Interaction &) = delete;

    std::shared_ptr<View> view() const {
        return view_.lock();
    }

    virtual void willMoveToView(const std::shared_ptr<View> &view) {}

    virtual void didMoveToView(const std::shared_ptr<View> &view) {}

    protected:
    void setNeedsAnimationUpdate();

    // Compose an explicit effect with the view-owned transform. Null removes it.
    void setTransformContribution(std::optional<ipr::Transform3D> transform);

    virtual bool advanceAnimations(double timestamp) {
        return false;
    }

    virtual void
    didMoveToWindow(const std::shared_ptr<Window> &oldWindow, const std::shared_ptr<Window> &newWindow) {}

    private:
    friend class View;

    void moveTo(const std::shared_ptr<View> &view);

    void detachAfterViewDestruction();

    std::weak_ptr<View> view_;
    bool moving_ = false;
    bool animationPending_ = false;
    std::optional<std::shared_ptr<View>> pendingView_;
};
} // namespace uiui
