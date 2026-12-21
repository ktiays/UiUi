//
//  Created by ktiays on 2026/11/11.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/Presentation/PresentationController.h"
#include "UiUi/Traits/TraitCollection.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace uiui {
class PanGestureRecognizer;

namespace detail::sheet {
class SheetPresentationState;
class SheetTransitionAnimator;
class SheetPanHandler;
class SheetLayout;
struct SheetLayoutInput;
struct SheetAppearance;
} // namespace detail::sheet

class SheetPresentationController : public PresentationController {
    public:
    // UISheetPresentationControllerDetentResolutionContext.
    struct DetentResolutionContext {
        double maximumDetentValue = 0;
        TraitCollection containerTraitCollection;
        // The container's height, which the medium detent reads (UIKit reads it from the sheet layout, the
        // context's object).
        double containerHeight = 0;
    };

    // UISheetPresentationControllerDetent: a height the sheet can rest at. A resolver that returns nothing
    // makes the detent inactive.
    class Detent {
        public:
        using Resolver = std::function<std::optional<double>(const DetentResolutionContext &)>;

        // +largeDetent: the maximum detent value.
        static Detent large();

        // +mediumDetent: 0.56 of the maximum value (0.63 in a container 568 points tall or less); inactive
        // in a compact height.
        static Detent medium();

        // +customDetentWithIdentifier:resolver:.
        static Detent custom(std::string identifier, Resolver resolver);

        const std::string &identifier() const {
            return identifier_;
        }

        std::optional<double> resolvedValue(const DetentResolutionContext &context) const;

        bool operator==(const Detent &other) const {
            return identifier_ == other.identifier_;
        }

        private:
        Detent(std::string identifier, Resolver resolver)
            : identifier_(std::move(identifier)), resolver_(std::move(resolver)) {}

        std::string identifier_;
        Resolver resolver_;
    };

    static const std::string largeDetentIdentifier;
    static const std::string mediumDetentIdentifier;

    class Delegate {
        public:
        virtual ~Delegate() = default;

        // sheetPresentationControllerDidChangeSelectedDetentIdentifier:.
        virtual void
        sheetPresentationControllerDidChangeSelectedDetentIdentifier(SheetPresentationController &) {}

        // presentationControllerShouldDismiss: (UIAdaptivePresentationControllerDelegate): whether a drag or
        // a tap outside may dismiss the sheet. Not asked while the presented controller is modal in
        // presentation.
        virtual bool presentationControllerShouldDismiss(SheetPresentationController &) {
            return true;
        }
    };

    SheetPresentationController(
        std::shared_ptr<ViewController> presented,
        std::shared_ptr<ViewController> presenting,
        PresentationStyle style = PresentationStyle::FormSheet
    );

    ~SheetPresentationController() override;

    const std::vector<Detent> &detents() const {
        return detents_;
    }

    // Defaults to the large detent alone. An empty list resets it.
    void setDetents(std::vector<Detent> detents);

    const std::optional<std::string> &selectedDetentIdentifier() const {
        return selectedDetentIdentifier_;
    }

    // Nothing selects the smallest active detent.
    void setSelectedDetentIdentifier(std::optional<std::string> identifier);

    const std::optional<std::string> &largestUndimmedDetentIdentifier() const {
        return largestUndimmedDetentIdentifier_;
    }

    // Detents up to this one leave the presenting view undimmed; nothing dims at every detent.
    void setLargestUndimmedDetentIdentifier(std::optional<std::string> identifier);

    bool prefersGrabberVisible() const {
        return prefersGrabberVisible_;
    }

    void setPrefersGrabberVisible(bool visible);

    // Page sizing (a readable width, the page sheet) rather than form sizing (preferredContentSize, the
    // form sheet); -setPrefersPageSizing: sets the layout mode to !prefers.
    bool prefersPageSizing() const {
        return mode_ == 0;
    }

    void setPrefersPageSizing(bool prefers);

    bool prefersEdgeAttachedInCompactHeight() const {
        return prefersEdgeAttachedInCompactHeight_;
    }

    void setPrefersEdgeAttachedInCompactHeight(bool prefers);

    bool widthFollowsPreferredContentSizeWhenEdgeAttached() const {
        return widthFollowsPreferredContentSizeWhenEdgeAttached_;
    }

    void setWidthFollowsPreferredContentSizeWhenEdgeAttached(bool follows);

    std::optional<double> preferredCornerRadius() const {
        return preferredCornerRadius_;
    }

    void setPreferredCornerRadius(std::optional<double> radius);

    void setDelegate(const std::shared_ptr<Delegate> &delegate) {
        delegate_ = delegate;
    }

    std::shared_ptr<Delegate> delegate() const {
        return delegate_.lock();
    }

    // -animateChanges:: changes made in `changes` to the detents or the selection move the sheet with the
    // sheet spring.
    void animateChanges(const std::function<void()> &changes);

    std::shared_ptr<View> presentedView() const override;

    ipr::Rect frameOfPresentedViewInContainerView() const override;

    bool shouldRemovePresentersView() const override {
        return false;
    }

    void presentationTransitionWillBegin() override;

    void presentationTransitionDidEnd(bool completed) override;

    void dismissalTransitionWillBegin() override;

    void dismissalTransitionDidEnd(bool completed) override;

    void containerViewWillLayoutSubviews() override;

    std::shared_ptr<AnimatedTransitioning> preferredAnimationController(bool presenting) override;

    private:
    friend class detail::sheet::SheetPresentationState;
    friend class detail::sheet::SheetTransitionAnimator;
    friend class detail::sheet::SheetPanHandler;

    void invalidateLayout();

    detail::sheet::SheetLayoutInput layoutInput() const;

    // Form sheet preferred size, or page sheet readable width and container height.
    ipr::Size preferredSize() const;

    void ensureViews();

    // Records the dismissed and presented layouts a transition moves between.
    void beginTransition(bool presenting);

    void applyTransitionProgress(double progress);

    // Lays the sheet out at rest.
    void applyLayout();

    void applyAppearance(const detail::sheet::SheetAppearance &appearance);

    void layoutGrabber(const detail::sheet::SheetAppearance &appearance);

    void layoutDimmingViews();

    void removeDimmingViews();

    bool shouldDismiss();

    void dismissFromGrabberOrDimmingViewIfPossible();

    // Handles the sheet interaction's drag and settle transition.
    void handlePan(PanGestureRecognizer &pan);

    double constrainedOffset(const detail::sheet::SheetLayout &layout, double point) const;

    void endDrag(const detail::sheet::SheetLayout &layout, double point, double velocity);

    bool advanceSettle(double timestamp);

    detail::sheet::SheetAppearance currentChangeAppearance() const;

    void grabberDidTriggerPrimaryAction();

    std::vector<Detent> detents_;
    std::optional<std::string> selectedDetentIdentifier_;
    std::optional<std::string> largestUndimmedDetentIdentifier_;
    bool prefersGrabberVisible_ = false;
    int mode_ = 1;
    bool prefersEdgeAttachedInCompactHeight_ = false;
    bool widthFollowsPreferredContentSizeWhenEdgeAttached_ = false;
    std::optional<double> preferredCornerRadius_;
    std::weak_ptr<Delegate> delegate_;
    std::unique_ptr<detail::sheet::SheetPresentationState> state_;
};
} // namespace uiui
