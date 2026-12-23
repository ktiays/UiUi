//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Application/WindowScene.h"
#include <set>
#include "UiUi/Controllers/ViewController.h"
#include "UiUi/Application/Application.h"
#include "UiUi/Events/EventDispatcher.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace uiui {
WindowScene::WindowScene() : layer_(std::make_shared<ipr::Layer>()) {}

WindowScene::~WindowScene() {
    for (const auto &window : windows_) {
        window->scene_.reset();
        // Clear the scene-derived safe area insets on detachment.
        window->setEnvironmentNeedsUpdate();
        window->outermostLayer()->removeFromSuperlayer();
    }
}

std::shared_ptr<Responder> WindowScene::nextResponder() const {
    return application_.lock();
}

void WindowScene::setBounds(ipr::Rect bounds) {
    if (bounds == layer_->bounds()) {
        return;
    }
    layer_->setBounds(bounds);
    // A window's safe area is the part of the scene's it overlaps.
    for (const auto &window : windows_) {
        if (window->windowScene().get() == this) {
            window->setEnvironmentNeedsUpdate();
        }
    }
}

void WindowScene::setTraitCollection(TraitCollection traits) {
    if (!std::isfinite(traits.displayScale) || traits.displayScale < 0) {
        throw std::invalid_argument("A display scale must be finite and nonnegative");
    }
    if (traits.glassTintAmount && !(*traits.glassTintAmount >= 0 && *traits.glassTintAmount <= 1)) {
        throw std::invalid_argument("A glass tint amount must be between 0 and 1");
    }
    if (traits == traitCollection_) {
        return;
    }
    const auto lifetime = shared_from_this();
    traitCollection_ = traits;
    const auto snapshot = windows_;
    for (const auto &window : snapshot) {
        if (window->windowScene().get() == this) {
            window->updateTraitCollection();
        }
    }
}

void WindowScene::setMaximumFramesPerSecond(int framesPerSecond) {
    if (framesPerSecond <= 0) {
        throw std::invalid_argument("The maximum frame rate must be positive");
    }
    maximumFramesPerSecond_ = framesPerSecond;
}

void WindowScene::setSafeAreaInsets(EdgeInsets insets) {
    for (const double inset : {insets.top, insets.left, insets.bottom, insets.right}) {
        if (!std::isfinite(inset) || inset < 0) {
            throw std::invalid_argument("Safe area insets must be finite and nonnegative");
        }
    }
    if (insets == safeAreaInsets_) {
        return;
    }
    safeAreaInsets_ = insets;
    // The next layout pass observes the change in each window's subtree.
    for (const auto &window : windows_) {
        if (window->windowScene().get() == this) {
            window->setEnvironmentNeedsUpdate();
            window->setNeedsLayout();
        }
    }
}

void WindowScene::setDisplayCorners(double radius, ipr::Rect displayFrame) {
    if (!std::isfinite(radius) || radius < 0) {
        throw std::invalid_argument("A display corner radius must be finite and nonnegative");
    }
    displayCornerRadius_ = radius;
    displayFrame_ = displayFrame;
}

StatusBarStyle WindowScene::preferredStatusBarStyle() const {
    const auto window = keyWindow();
    auto controller = window ? window->rootViewController() : nullptr;
    if (!controller) {
        return StatusBarStyle::Default;
    }
    for (;;) {
        if (auto presented = controller->presentedViewController()) {
            controller = presented;
        } else if (auto child = controller->childForStatusBarStyle()) {
            controller = child;
        } else {
            break;
        }
    }
    return controller->preferredStatusBarStyle();
}

void WindowScene::setNeedsStatusBarAppearanceUpdate() {
    if (statusBarAppearanceHandler_) {
        const auto handler = statusBarAppearanceHandler_;
        handler();
    }
}

bool WindowScene::prefersHomeIndicatorAutoHidden() const {
    const auto window = keyWindow();
    auto controller = window ? window->rootViewController() : nullptr;
    if (!controller) {
        return false;
    }
    std::set<const ViewController *> visited;
    while (controller && visited.insert(controller.get()).second) {
        if (auto presented = controller->presentedViewController()) {
            controller = presented;
        } else if (auto child = controller->childForHomeIndicatorAutoHidden()) {
            controller = child;
        } else {
            break;
        }
    }
    return controller ? controller->prefersHomeIndicatorAutoHidden() : false;
}

void WindowScene::setNeedsUpdateOfHomeIndicatorAutoHidden() {
    if (homeIndicatorAutoHiddenHandler_) {
        const auto handler = homeIndicatorAutoHiddenHandler_;
        handler();
    }
}

void WindowScene::addWindow(std::shared_ptr<Window> window) {
    if (!window || window->superview()) {
        throw std::invalid_argument("A scene requires a detached window");
    }
    if (window->windowScene().get() == this) {
        return;
    }
    if (window->windowScene()) {
        throw std::invalid_argument("Remove the window from its previous scene first");
    }
    const auto self = std::static_pointer_cast<WindowScene>(shared_from_this());
    windows_.push_back(window);
    window->scene_ = self;
    window->setEnvironmentNeedsUpdate();
    orderWindows();
    window->updateTraitCollection();
}

void WindowScene::removeWindow(const std::shared_ptr<Window> &window) {
    if (!window || window->windowScene().get() != this) {
        return;
    }
    const auto retained = window;
    window->resignKeyWindow();
    window->scene_.reset();
    window->setEnvironmentNeedsUpdate();
    std::erase(windows_, window);
    std::erase_if(captures_, [&](const auto &entry) { return entry.second.lock() == window; });
    window->outermostLayer()->removeFromSuperlayer();
    window->eventDispatcher()->cancelAllPointers();
}

void WindowScene::orderWindows() {
    std::stable_sort(windows_.begin(), windows_.end(), [](const auto &a, const auto &b) {
        return a->windowLevel() < b->windowLevel();
    });
    const auto snapshot = windows_;
    for (const auto &window : snapshot) {
        layer_->addSublayer(window->outermostLayer());
    }
}

std::shared_ptr<Window> WindowScene::windowAt(ipr::Point location) {
    const auto snapshot = windows_;
    for (auto it = snapshot.rbegin(); it != snapshot.rend(); ++it) {
        const auto &window = *it;
        window->layoutIfNeeded();
        auto local = window->convertPointFromSuperview(location);
        if (window->windowScene().get() == this && local && window->hitTest(*local)) {
            return window;
        }
    }
    return nullptr;
}

void WindowScene::sendEvent(const TouchesFrame &frame) {
    if (!std::isfinite(frame.timestamp)) {
        throw std::invalid_argument("Touch input must be finite");
    }
    for (const auto &contact : frame.contacts) {
        if (!std::isfinite(contact.location.x) || !std::isfinite(contact.location.y)) {
            throw std::invalid_argument("Touch input must be finite");
        }
    }
    const auto lifetime = shared_from_this();
    // The windows holding a touch before this frame, which receive a frame even without contacts so that
    // their missing contacts end.
    std::vector<std::shared_ptr<Window>> windows;
    const auto addWindow = [&](const std::shared_ptr<Window> &window) {
        if (std::find(windows.begin(), windows.end(), window) == windows.end()) {
            windows.push_back(window);
        }
    };
    for (const auto &[identifier, weak] : captures_) {
        if (auto window = weak.lock()) {
            addWindow(window);
        }
    }
    std::vector<std::pair<std::shared_ptr<Window>, TouchContact>> routed;
    for (const auto &contact : frame.contacts) {
        std::shared_ptr<Window> window;
        if (contact.phase == PointerPhase::Began) {
            if (auto it = captures_.find(contact.identifier); it != captures_.end()) {
                auto previous = it->second.lock();
                captures_.erase(it);
                if (previous) {
                    previous->eventDispatcher()->cancelPointer(contact.identifier);
                }
            }
            window = windowAt(contact.location);
            if (window) {
                captures_[contact.identifier] = window;
            }
        } else if (auto it = captures_.find(contact.identifier); it != captures_.end()) {
            window = it->second.lock();
            if (contact.phase == PointerPhase::Ended || contact.phase == PointerPhase::Cancelled) {
                captures_.erase(it);
            }
        }
        if (!window) {
            continue;
        }
        auto local = window->convertPointFromSuperview(contact.location);
        if (window->windowScene().get() != this || window->isHidden() || !local) {
            captures_.erase(contact.identifier);
            window->eventDispatcher()->cancelPointer(contact.identifier);
            continue;
        }
        addWindow(window);
        auto converted = contact;
        converted.location = *local;
        routed.push_back({window, converted});
    }
    // A capture whose contact is missing from the frame has lifted.
    std::set<uint64_t> present;
    for (const auto &contact : frame.contacts) {
        present.insert(contact.identifier);
    }
    std::erase_if(captures_, [&](const auto &entry) { return !present.contains(entry.first); });
    // Dispatch the event to each affected window in scene stacking order.
    const auto snapshot = windows_;
    std::stable_sort(windows.begin(), windows.end(), [&](const auto &a, const auto &b) {
        return std::find(snapshot.begin(), snapshot.end(), a) <
               std::find(snapshot.begin(), snapshot.end(), b);
    });
    for (const auto &window : windows) {
        if (window->windowScene().get() != this) {
            continue;
        }
        TouchesFrame local;
        local.timestamp = frame.timestamp;
        // The event's buttons and modifier keys are the frame's in every window.
        local.buttonMask = frame.buttonMask;
        local.modifierFlags = frame.modifierFlags;
        for (const auto &[target, contact] : routed) {
            if (target == window) {
                local.contacts.push_back(contact);
            }
        }
        window->sendEvent(local);
    }
}

bool WindowScene::dispatchKey(KeyEvent event) {
    const auto lifetime = shared_from_this();
    auto window = keyWindow();
    return window && !window->isHidden() && window->eventDispatcher()->dispatchKey(event);
}

// Route a scroll sequence to the hit-tested window when the sequence begins (MayBegin or Began)
// and keep targeting that window until it ends, is cancelled, or an unphased scroll arrives.
void WindowScene::dispatchScroll(ScrollFrame frame) {
    if (!std::isfinite(frame.location.x) || !std::isfinite(frame.location.y) ||
        !std::isfinite(frame.delta.x) || !std::isfinite(frame.delta.y) || !std::isfinite(frame.timestamp)) {
        throw std::invalid_argument("Scroll input must be finite");
    }
    const auto lifetime = shared_from_this();
    auto window = scrollWindow_.lock();
    if (frame.phase == InputPhase::MayBegin || frame.phase == InputPhase::None || !window) {
        window = windowAt(frame.location);
        scrollWindow_ = window;
    }
    if (frame.phase == InputPhase::Ended || frame.phase == InputPhase::Cancelled ||
        frame.phase == InputPhase::None) {
        scrollWindow_.reset();
    }
    if (window && window->windowScene().get() == this && !window->isHidden()) {
        if (auto point = window->convertPointFromSuperview(frame.location)) {
            frame.location = *point;
            window->eventDispatcher()->dispatchScroll(frame);
        }
    }
}

// The window under the location when a transform sequence begins keeps it until its event ends.
void WindowScene::dispatchTransform(TransformFrame frame) {
    if (!std::isfinite(frame.location.x) || !std::isfinite(frame.location.y) ||
        !std::isfinite(frame.timestamp)) {
        throw std::invalid_argument("Transform input must be finite");
    }
    const auto lifetime = shared_from_this();
    auto window = transformWindow_.lock();
    if (!window) {
        window = windowAt(frame.location);
        transformWindow_ = window;
    }
    if (window && window->windowScene().get() == this && !window->isHidden()) {
        if (auto point = window->convertPointFromSuperview(frame.location)) {
            frame.location = *point;
            window->eventDispatcher()->dispatchTransform(frame);
        }
        const auto phase = window->eventDispatcher()->transformEvent()->phase();
        if (phase == TransformPhase::None || phase == TransformPhase::Ended ||
            phase == TransformPhase::Cancelled) {
            transformWindow_.reset();
        }
    } else {
        transformWindow_.reset();
    }
}

void WindowScene::dispatchHover(HoverFrame event) {
    if (!std::isfinite(event.location.x) || !std::isfinite(event.location.y)) {
        throw std::invalid_argument("Hover input must be finite");
    }
    const auto lifetime = shared_from_this();
    if (!drawsPointer_ && !event.exited) {
        return;
    }
    lastHoverFrame_ = event;
    auto window = event.exited ? nullptr : windowAt(event.location);
    auto previous = hoveredWindow_.lock();
    hoveredWindow_ = window;
    if (previous && previous != window) {
        auto exit = event;
        exit.exited = true;
        if (auto local = previous->convertPointFromSuperview(event.location)) {
            exit.location = *local;
        }
        previous->eventDispatcher()->dispatchHover(exit);
    }
    // An exit callback can disable pointer input or move hover to another window.
    if (window && hoveredWindow_.lock() == window) {
        if (auto local = window->convertPointFromSuperview(event.location)) {
            event.location = *local;
            window->eventDispatcher()->dispatchHover(event);
        }
    }
}

void WindowScene::setPointerLocked(bool locked) {
    const auto lifetime = shared_from_this();
    pointerLocked_ = locked;
    for (const auto &window : windows()) {
        window->eventDispatcher()->setPointerLocked(locked);
    }
}

void WindowScene::setPrefersPointerLocked(bool prefers) {
    if (prefersPointerLocked_ == prefers) {
        return;
    }
    prefersPointerLocked_ = prefers;
    if (pointerLockRequestHandler_) {
        pointerLockRequestHandler_(prefers);
    }
}

void WindowScene::setPrefersDrawnPointer(bool prefers) {
    if (prefersDrawnPointer_ == prefers) {
        return;
    }
    prefersDrawnPointer_ = prefers;
    if (drawnPointerRequestHandler_) {
        drawnPointerRequestHandler_(prefers);
    }
}

void WindowScene::setDrawsPointer(bool draws) {
    if (drawsPointer_ == draws) {
        return;
    }
    const auto lifetime = shared_from_this();
    drawsPointer_ = draws;
    if (!draws && !hoveredWindow_.expired()) {
        auto exit = lastHoverFrame_;
        exit.exited = true;
        exit.timestamp = currentMediaTime().value_or(exit.timestamp);
        dispatchHover(exit);
    }
    for (const auto &window : windows()) {
        window->eventDispatcher()->updateDrawnPointer();
    }
}

void WindowScene::cancelAllPointers() {
    const auto lifetime = shared_from_this();
    captures_.clear();
    scrollWindow_.reset();
    transformWindow_.reset();
    const auto snapshot = windows_;
    for (const auto &window : snapshot) {
        window->eventDispatcher()->cancelAllPointers();
    }
}

std::shared_ptr<UpdateLink> WindowScene::createUpdateLink(UpdateLink::Callback callback) {
    if (!callback) {
        throw std::invalid_argument("An update link requires a callback");
    }
    auto link = std::shared_ptr<UpdateLink>(new UpdateLink(std::move(callback)));
    updateLinks_.push_back(link);
    return link;
}

void WindowScene::update(double timestamp) {
    update(UpdateInfo{timestamp, timestamp});
}

void WindowScene::update(const UpdateInfo &info) {
    if (!std::isfinite(info.timestamp) || !std::isfinite(info.targetTimestamp) ||
        info.targetTimestamp < info.timestamp) {
        throw std::invalid_argument("Display update times must be finite and ordered");
    }
    if (updating_) {
        return;
    }
    const auto lifetime = shared_from_this();
    updating_ = true;

    struct Guard {
        bool &value;

        ~Guard() {
            value = false;
        }
    } guard{updating_};

    const double timestamp = info.targetTimestamp;
    std::erase_if(updateLinks_, [](const auto &link) { return link.expired(); });
    const auto links = updateLinks_;
    for (const auto &entry : links) {
        if (auto link = entry.lock(); link && link->isEnabled()) {
            link->callback_(info);
        }
    }

    const auto snapshot = windows_;
    for (const auto &window : snapshot) {
        if (window->windowScene().get() == this) {
            window->eventDispatcher()->update(timestamp);
        }
    }
    std::erase_if(captures_, [&](const auto &entry) {
        auto window = entry.second.lock();
        return !window || window->windowScene().get() != this || window->isHidden();
    });
}

bool WindowScene::hasPendingUpdates() const {
    for (const auto &entry : updateLinks_) {
        if (auto link = entry.lock(); link && link->isEnabled()) {
            return true;
        }
    }
    // An attached recognizer needs the display updates only while its state advances with time (a hover
    // resting on a control does not); other gesture work requests an update when it is left
    // (GestureNodeCoordinator::setUpdateRequestHandler).
    for (const auto &window : windows_) {
        const auto &dispatcher = window->eventDispatcher();
        if (window->hasPendingAnimations() || dispatcher->hasPendingTimers() ||
            dispatcher->hasGesturesAdvancingWithTime()) {
            return true;
        }
    }
    return false;
}

bool WindowScene::hasPendingGestures() const {
    for (const auto &window : windows_) {
        if (window->eventDispatcher()->hasPendingGestures()) {
            return true;
        }
    }
    return false;
}
} // namespace uiui
