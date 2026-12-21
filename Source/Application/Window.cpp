//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Controllers/ViewController.h"
#include "UiUi/Controllers/Presentation/PresentationController.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include <cmath>
#include <stdexcept>
#include <unordered_set>

namespace uiui {
Window::Window() {
    View::setHidden(true);
    setClipsToBounds(true);
}

Window::~Window() = default;

std::shared_ptr<Window> Window::window() const {
    return std::static_pointer_cast<Window>(std::const_pointer_cast<View>(shared_from_this()));
}

std::shared_ptr<Responder> Window::nextResponder() const {
    return scene_.lock();
}

std::shared_ptr<View> Window::parentGestureRecognizerContainer() const {
    return nullptr;
}

void Window::registerScrollToTopView(const std::shared_ptr<View> &view) {
    std::erase_if(scrollToTopViews_, [](const auto &registered) { return registered.expired(); });
    for (const auto &registered : scrollToTopViews_) {
        if (registered.lock() == view) {
            return;
        }
    }
    scrollToTopViews_.push_back(view);
}

namespace {
// Whether a view and its ancestors up to the window show (_isInVisibleHierarchy).
bool isInVisibleHierarchy(const View &view, const Window &window) {
    if (view.window().get() != &window || view.isHidden()) {
        return false;
    }
    for (auto current = view.superview(); current; current = current->superview()) {
        if (current->isHidden()) {
            return false;
        }
    }
    return true;
}

// The view's untransformed frame in window coordinates.
ipr::Rect frameInWindow(const View &view, const std::shared_ptr<Window> &window) {
    const auto size = view.bounds().size;
    const auto center = view.center();
    const ipr::Point origin{center.x - size.width / 2, center.y - size.height / 2};
    const auto parent = view.superview();
    const auto point = parent ? parent->convertPointToView(origin, window).value_or(origin) : origin;
    return {point.x, point.y, size.width, size.height};
}
} // namespace

bool Window::scrollToTopViewsUnderScreenPointIfNecessary(ipr::Point location) {
    std::vector<std::shared_ptr<View>> registered;
    for (const auto &weak : scrollToTopViews_) {
        if (auto view = weak.lock()) {
            registered.push_back(std::move(view));
        }
    }
    // UiUi shows a context menu as a subview of the window where UIKit presents it; UIKit's menu container
    // is then its presentation's view and the base for the scroll to top, so the page below does not
    // count. A registered view without a view controller placed directly in the window stands for that
    // presentation: the last one showing is the only candidate.
    for (auto view = registered.rbegin(); view != registered.rend(); ++view) {
        if ((*view)->superview().get() == this && !(*view)->viewControllerForAncestor() &&
            !(*view)->isHidden()) {
            registered = {*view};
            break;
        }
    }
    // The base is the top of the presentations over the root. A registered view counts when its view
    // controller descends from the base through parents and presenting controllers.
    auto base = rootViewController();
    while (base && base->presentedViewController()) {
        base = base->presentedViewController();
    }
    std::vector<std::shared_ptr<View>> matches;
    bool belongsToController = false;
    for (const auto &view : registered) {
        auto controller = view->viewControllerForAncestor();
        if (!controller) {
            continue;
        }
        belongsToController = true;
        while (controller && controller != base) {
            const auto parent = controller->parentViewController();
            controller = parent ? parent : controller->presentingViewController();
        }
        if (controller) {
            matches.push_back(view);
        }
    }
    if (!matches.empty() || belongsToController) {
        registered = std::move(matches);
    }
    // Visible views that scroll count; those whose bounds span the tap's x are candidates.
    const auto self = std::static_pointer_cast<Window>(shared_from_this());
    std::vector<std::shared_ptr<View>> candidates;
    size_t eligible = 0;
    for (const auto &view : registered) {
        const auto *scrollView = dynamic_cast<const ScrollView *>(view.get());
        if (!isInVisibleHierarchy(*view, *this) || (scrollView && !scrollView->isScrollEnabled())) {
            continue;
        }
        ++eligible;
        const auto point = convertPointToView(location, view);
        const auto bounds = view->bounds();
        if (point && bounds.origin.x <= point->x && point->x <= bounds.origin.x + bounds.size.width) {
            candidates.push_back(view);
        }
    }
    // The comparator: of two views, one whose frame inset by its safe area spans the tap's x goes first;
    // when both or neither span it, the one higher on screen goes first.
    const auto first = [&](const std::shared_ptr<View> &a, const std::shared_ptr<View> &b) {
        const auto spans = [&](const View &view) {
            const auto size = view.bounds().size;
            const auto safe = view.safeAreaInsets();
            const double x = view.center().x - size.width / 2 + safe.left;
            return x <= location.x && location.x <= x + size.width - safe.left - safe.right;
        };
        const bool aSpans = spans(*a);
        const bool bSpans = spans(*b);
        if (frameInWindow(*a, self).origin.y >= frameInWindow(*b, self).origin.y) {
            return aSpans && !bSpans;
        }
        return aSpans || !bSpans;
    };
    if (eligible >= 2) {
        // An insertion sort keeps the comparator's order without requiring a strict weak ordering.
        for (size_t index = 1; index < candidates.size(); ++index) {
            for (size_t position = index;
                 position > 0 && first(candidates[position], candidates[position - 1]);
                 --position) {
                std::swap(candidates[position], candidates[position - 1]);
            }
        }
    }
    // Each candidate still in this window tries in turn until one scrolls.
    for (const auto &view : candidates) {
        if (view->window().get() == this && view->scrollToTopFromTouchAtScreenLocation(location)) {
            return true;
        }
    }
    return false;
}

void Window::setWindowLevel(double level) {
    if (!std::isfinite(level)) {
        throw std::invalid_argument("Window level must be finite");
    }
    level_ = level;
    if (auto scene = scene_.lock()) {
        scene->orderWindows();
    }
}

std::shared_ptr<View> Window::exclusiveTouchView() const {
    return dispatcher_ ? dispatcher_->exclusiveTouchView() : nullptr;
}

bool Window::isKeyWindow() const {
    auto scene = scene_.lock();
    return scene && scene->keyWindow().get() == this;
}

void Window::makeKeyWindow() {
    if (auto scene = scene_.lock(); scene && !isHidden()) {
        scene->keyWindow_ = window();
    }
}

void Window::makeKeyAndVisible() {
    setHidden(false);
    makeKeyWindow();
}

void Window::resignKeyWindow() {
    if (auto scene = scene_.lock(); scene && isKeyWindow()) {
        scene->keyWindow_.reset();
    }
}

void Window::setHidden(bool hidden) {
    const auto lifetime = shared_from_this();
    if (controller_ && hidden != isHidden()) {
        if (controller_->isTransitioning()) {
            throw std::logic_error("Cannot hide a window during a controller transition");
        }
        controller_->updateHierarchyAppearance(!hidden);
    }
    View::setHidden(hidden);
    if (hidden) {
        resignKeyWindow();
        if (dispatcher_) {
            dispatcher_->cancelAllPointers();
        }
    }
}

std::shared_ptr<Responder> Window::firstResponder() const {
    auto responder = firstResponder_.lock();
    for (const auto &[weak, revision] : focusAncestry_) {
        auto view = weak.lock();
        if (!view || view->attachmentRevision() != revision) {
            return nullptr;
        }
    }
    return responder && responder->window().get() == this ? responder : nullptr;
}

bool Window::setFirstResponder(const std::shared_ptr<Responder> &responder) {
    auto previous = firstResponder();
    if (previous == responder) {
        return true;
    }
    if (changingFirstResponder_) {
        return false;
    }
    changingFirstResponder_ = true;
    try {
        const bool allowed =
            (!responder || (responder->window().get() == this && responder->canBecomeFirstResponder())) &&
            (!previous || previous->canResignFirstResponder());
        if (allowed && (!responder || responder->window().get() == this)) {
            firstResponder_ = responder;
            focusAncestry_.clear();
            std::unordered_set<const Responder *> visited;
            for (auto current = responder;
                 current && current.get() != this && visited.insert(current.get()).second;
                 current = current->nextResponder()) {
                if (auto view = std::dynamic_pointer_cast<View>(current)) {
                    focusAncestry_.push_back({view, view->attachmentRevision()});
                }
            }
        }
        changingFirstResponder_ = false;
        return allowed && firstResponder() == responder;
    } catch (...) {
        changingFirstResponder_ = false;
        throw;
    }
}

std::shared_ptr<EventDispatcher> Window::eventDispatcher() {
    if (!dispatcher_) {
        dispatcher_ = EventDispatcher::createForWindow(window());
    }
    return dispatcher_;
}

void Window::sendEvent(const TouchesFrame &frame) {
    eventDispatcher()->dispatchTouches(frame);
}

void Window::performTouchContinuation(const std::shared_ptr<View> &overrideHitTestedView) {
    eventDispatcher()->performTouchContinuation(overrideHitTestedView);
}

void Window::setRootViewController(std::shared_ptr<ViewController> controller) {
    if (controller == controller_) {
        return;
    }
    if (controller_ && controller_->isTransitioning()) {
        throw std::logic_error("Cannot replace a transitioning root controller");
    }
    if (controller && (controller->parentViewController() || controller->presentingViewController() ||
                       controller->window() || controller->isTransitioning())) {
        throw std::invalid_argument("Root controller must be unowned and idle");
    }
    auto content = controller ? controller->view() : nullptr;
    if (content && content->superview()) {
        throw std::invalid_argument("Controller already belongs to a hierarchy");
    }
    if (controller_) {
        if (controller_->presentedViewController()) {
            controller_->dismiss(false);
        }
        if (!isHidden()) {
            controller_->updateHierarchyAppearance(false);
        }
        controller_->rootWindow_.reset();
        controller_->view()->removeFromSuperview();
    }
    controller_ = std::move(controller);
    if (content) {
        controller_->rootWindow_ = window();
        addSubview(content);
        content->setFrame(bounds());
        if (!isHidden()) {
            controller_->updateHierarchyAppearance(true);
        }
    }
    setNeedsLayout();
}

void Window::layoutSubviews() {
    if (controller_) {
        if (controller_->view()->superview().get() == this) {
            controller_->view()->setFrame(bounds());
        }
        for (auto current = controller_->presentedViewController(); current;
             current = current->presentedViewController()) {
            if (auto presentation = current->presentationController()) {
                presentation->containerView()->setFrame(bounds());
            }
        }
    }
}
} // namespace uiui
