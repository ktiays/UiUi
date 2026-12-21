//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Application/Window.h"
#include "UiUi/Controllers/Transition/TransitionTypes.h"
#include <functional>
#include <optional>
#include <unordered_map>
#include "UiUi/Animation/UpdateLink/UpdateLink.h"
#include "UiUi/Feedback/FeedbackGenerator/FeedbackPerformer.h"

namespace uiui {
class Application;

// A host surface owns one scene. Windows have independent view and gesture hierarchies.
class WindowScene : public Responder {
    public:
    WindowScene();

    ~WindowScene() override;

    std::shared_ptr<ipr::Layer> layer() const {
        return layer_;
    }

    std::vector<std::shared_ptr<Window>> windows() const {
        return windows_;
    }

    void addWindow(std::shared_ptr<Window> window);

    void removeWindow(const std::shared_ptr<Window> &window);

    std::shared_ptr<Window> keyWindow() const {
        return keyWindow_.lock();
    }

    std::shared_ptr<Responder> nextResponder() const override;

    void setBounds(ipr::Rect bounds);

    // The traits of the host surface, as UIWindowScene.traitCollection. Hosts set them from the
    // platform (appearance, contrast and display scale); every window inherits them.
    const TraitCollection &traitCollection() const {
        return traitCollection_;
    }

    void setTraitCollection(TraitCollection traits);

    // The insets of the host surface that system bars, rounded corners and sensor housings
    // obscure, as the safe area UIKit gives a scene's windows. Hosts set them from the platform;
    // every window's safe area is the part of these insets it overlaps.
    const EdgeInsets &safeAreaInsets() const {
        return safeAreaInsets_;
    }

    void setSafeAreaInsets(EdgeInsets insets);

    // The most frames per second the host's display shows, as UIScreen.maximumFramesPerSecond. Hosts set
    // it from the platform; it is 60 until they do.
    int maximumFramesPerSecond() const {
        return maximumFramesPerSecond_;
    }

    void setMaximumFramesPerSecond(int framesPerSecond);

    // The host's clock in the timebase of event and update timestamps, as CACurrentMediaTime(): when an
    // event is handled rather than when it happened. Empty when the host supplies no clock (a headless
    // scene); callers then use the event's time.
    std::optional<double> currentMediaTime() const {
        return mediaTimeSource_ ? std::optional<double>(mediaTimeSource_()) : std::nullopt;
    }

    void setMediaTimeSource(std::function<double()> source) {
        mediaTimeSource_ = std::move(source);
    }

    // The corner radius of the display the host surface is on, as UIScreen._displayCornerRadius. Hosts set
    // it from the platform; zero means square display corners.
    double displayCornerRadius() const {
        return displayCornerRadius_;
    }

    // The display's rectangle in the scene's coordinates. The host surface need not fill its
    // display; the display's rounded corners sit at this rectangle's corners. An empty rectangle
    // means the scene fills the display.
    ipr::Rect displayFrame() const {
        return displayFrame_;
    }

    void setDisplayCorners(double radius, ipr::Rect displayFrame);

    // The status bar style of the key window's root controller: the topmost presented controller,
    // or the child that decides it, as UIKit resolves the controller for the status bar.
    StatusBarStyle preferredStatusBarStyle() const;

    // Tells the host to read the status bar style again.
    void setNeedsStatusBarAppearanceUpdate();

    // The host's handler for status bar appearance updates.
    void setStatusBarAppearanceHandler(std::function<void()> handler) {
        statusBarAppearanceHandler_ = std::move(handler);
    }

    // Resolves prefersHomeIndicatorAutoHidden through keyWindow's root, presented, and
    // childForHomeIndicatorAutoHidden chain.
    bool prefersHomeIndicatorAutoHidden() const;

    // Notifies the host handler that prefersHomeIndicatorAutoHidden may have changed.
    void setNeedsUpdateOfHomeIndicatorAutoHidden();

    // The host's handler for home indicator auto-hidden updates.
    void setHomeIndicatorAutoHiddenHandler(std::function<void()> handler) {
        homeIndicatorAutoHiddenHandler_ = std::move(handler);
    }

    // Makes the performers of the feedback generators whose views are in this scene. Hosts set it from
    // the platform; until they do, those generators play through the application's provider.
    const FeedbackPerformerProvider &feedbackPerformerProvider() const {
        return feedbackPerformerProvider_;
    }

    void setFeedbackPerformerProvider(FeedbackPerformerProvider provider) {
        feedbackPerformerProvider_ = std::move(provider);
    }

    // Host touch input: one digitizer frame in scene coordinates. A contact that begins goes to the
    // window it hits and stays with it; each window that has or receives a touch gets the frame of its
    // own contacts, so a contact missing from the frame ends in the window that holds it.
    virtual void sendEvent(const TouchesFrame &frame);

    bool dispatchKey(KeyEvent event);

    // Host scroll input in scene coordinates: the window under the location when a sequence begins receives
    // the sequence's frames.
    void dispatchScroll(ScrollFrame frame);

    // While the host draws the pointer, route hover in scene coordinates to the window under it.
    // Leaving a window or switching back to touch input ends the current hover.
    void dispatchHover(HoverFrame frame);

    // The scene's pointer lock (UIPointerLockState): each window's hover event learns the change, which
    // cancels its hover recognizers.
    void setPointerLocked(bool locked);

    // Whether the host reported the pointer locked (setPointerLocked).
    bool isPointerLocked() const {
        return pointerLocked_;
    }

    // UIViewController.prefersPointerLocked, as the scene's content requests it: the host locks the
    // pointer when it can (the UIKit host through its view controller's prefersPointerLocked, the browser
    // host through requestPointerLock) and reports the result with setPointerLocked. A request without a
    // handler does nothing.
    void setPrefersPointerLocked(bool prefers);

    bool prefersPointerLocked() const {
        return prefersPointerLocked_;
    }

    // The host's handler for pointer lock requests.
    void setPointerLockRequestHandler(std::function<void(bool)> handler) {
        pointerLockRequestHandler_ = std::move(handler);
    }

    // UiUi design: whether UiUi draws the pointer itself. A host that hides the platform's cursor over its
    // surface turns it on; each window's pointer arbiter then shows the drawn pointer
    // (detail::DrawnPointerView) at the hover location, above the window's content. Off by default.
    void setDrawsPointer(bool draws);

    bool drawsPointer() const {
        return drawsPointer_;
    }

    // UiUi design: whether the scene's content asks for the drawn pointer. The host decides, as it does for
    // a pointer lock request: it hides the platform's cursor and calls setDrawsPointer(true) only while this
    // is set and its pointer can hover (the browser host follows the pointer type), and calls
    // setDrawsPointer(false) when it is cleared. Off by default, so the platform's cursor shows.
    void setPrefersDrawnPointer(bool prefers);

    bool prefersDrawnPointer() const {
        return prefersDrawnPointer_;
    }

    // The host's handler for drawn pointer requests (setPrefersDrawnPointer).
    void setDrawnPointerRequestHandler(std::function<void(bool)> handler) {
        drawnPointerRequestHandler_ = std::move(handler);
    }

    // Host transform input in scene coordinates: the window under the location when a sequence begins
    // receives the sequence's frames.
    void dispatchTransform(TransformFrame frame);

    void cancelAllPointers();

    // The host supplies monotonic seconds from its native display callback.
    void update(const UpdateInfo &info);

    void update(double timestamp = 0);

    std::shared_ptr<UpdateLink> createUpdateLink(UpdateLink::Callback callback);

    bool hasPendingGestures() const;

    bool hasPendingUpdates() const;

    private:
    std::vector<std::weak_ptr<UpdateLink>> updateLinks_;
    bool updating_ = false;

    friend class Window;
    friend class Application;
    void orderWindows();

    std::shared_ptr<Window> windowAt(ipr::Point location);
    std::shared_ptr<ipr::Layer> layer_;
    TraitCollection traitCollection_;
    EdgeInsets safeAreaInsets_;
    int maximumFramesPerSecond_ = 60;
    std::function<double()> mediaTimeSource_;
    double displayCornerRadius_ = 0;
    ipr::Rect displayFrame_;
    std::function<void()> statusBarAppearanceHandler_;
    std::function<void()> homeIndicatorAutoHiddenHandler_;
    std::function<void(bool)> pointerLockRequestHandler_;
    bool pointerLocked_ = false;
    bool prefersPointerLocked_ = false;
    bool drawsPointer_ = false;
    std::function<void(bool)> drawnPointerRequestHandler_;
    bool prefersDrawnPointer_ = false;
    FeedbackPerformerProvider feedbackPerformerProvider_;
    std::vector<std::shared_ptr<Window>> windows_;
    std::weak_ptr<Window> keyWindow_;
    HoverFrame lastHoverFrame_;
    std::weak_ptr<Window> hoveredWindow_;
    std::weak_ptr<Window> scrollWindow_;
    std::weak_ptr<Window> transformWindow_;
    std::weak_ptr<Application> application_;
    std::unordered_map<uint64_t, std::weak_ptr<Window>> captures_;
};
} // namespace uiui
