//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"

namespace uiui {
class EventDispatcher;
class ScrollView;
class WindowScene;
class ViewController;

class Window : public View {
    public:
    static constexpr double NormalLevel = 0;
    static constexpr double AlertLevel = 2000;
    Window();

    ~Window() override;

    std::shared_ptr<Window> window() const override;

    std::shared_ptr<Responder> nextResponder() const override;

    // Windows are root containers.
    std::shared_ptr<View> parentGestureRecognizerContainer() const override;

    std::shared_ptr<WindowScene> windowScene() const {
        return scene_.lock();
    }

    double windowLevel() const {
        return level_;
    }

    void setWindowLevel(double level);

    // The exclusive-touch view that holds the window's touches (View::setExclusiveTouch), until they end.
    std::shared_ptr<View> exclusiveTouchView() const;

    bool isKeyWindow() const;

    void makeKeyWindow();

    void makeKeyAndVisible();

    void resignKeyWindow();

    void setHidden(bool hidden) override;

    std::shared_ptr<Responder> firstResponder() const;

    std::shared_ptr<EventDispatcher> eventDispatcher();

    // One digitizer frame of the touches this window receives, in window coordinates: the window's touches
    // event is updated and delivered to its gesture recognizers and views.
    virtual void sendEvent(const TouchesFrame &frame);

    // The window's touches continue into `overrideHitTestedView`, a view of this window, or into the views
    // hit-tested at their locations when it is null (EventDispatcher::performTouchContinuation).
    void performTouchContinuation(const std::shared_ptr<View> &overrideHitTestedView);

    void setRootViewController(std::shared_ptr<ViewController> controller);

    std::shared_ptr<ViewController> rootViewController() const {
        return controller_;
    }

    // A view a status bar tap may reach, usually a scroll view. The window keeps it weakly.
    void registerScrollToTopView(const std::shared_ptr<View> &view);

    // The status bar's tap at `location` (window coordinates) scrolls the first eligible registered view
    // to its top. Returns whether one scrolled.
    bool scrollToTopViewsUnderScreenPointIfNecessary(ipr::Point location);

    protected:
    void layoutSubviews() override;

    private:
    friend class Responder;
    friend class WindowScene;
    bool setFirstResponder(const std::shared_ptr<Responder> &responder);
    std::weak_ptr<WindowScene> scene_;
    std::weak_ptr<Responder> firstResponder_;
    std::vector<std::pair<std::weak_ptr<View>, uint64_t>> focusAncestry_;
    std::shared_ptr<EventDispatcher> dispatcher_;
    std::shared_ptr<ViewController> controller_;
    std::vector<std::weak_ptr<View>> scrollToTopViews_;
    double level_ = NormalLevel;
    bool changingFirstResponder_ = false;
};
} // namespace uiui
