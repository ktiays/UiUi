//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/AnimationKit/SpringAnimationState/SpringAnimationState.h"
#include "UiUi/Views/NavigationBar/NavigationBar.h"
#include "UiUi/Views/Button/Button.h"
#include <set>
#include "Source/Views/NavigationBar/Internal/ButtonTransition.h"
#include "Source/Views/NavigationBar/Internal/GlassItemID.h"
#include "Scene/BlurFilter.h"
#include <optional>

namespace uiui {
class NavigationBarContentView : public View {
    public:
    NavigationBarContentView(
        std::weak_ptr<NavigationBar> bar, std::vector<std::shared_ptr<NavigationItem>> items
    );

    const std::map<unsigned, ipr::Rect> &platterFrames() const {
        return platterFrames_;
    }

    // One bar item's glass element as laid out: its element and union IDs, its platter, and its box, the
    // element's frame (the item with its platter padding, the platter's height), in the receiver's
    // coordinates.
    struct ItemLayout {
        detail::navigationBar::GlassItemID id;
        detail::navigationBar::GlassUnionID unionID;
        unsigned section = 0;
        ipr::Rect box;
        // The item's platter frame as laid out (the box keeps its offset from it).
        ipr::Rect sectionFrame;
        std::shared_ptr<View> view;
        // An item the navigation item no longer has: its view stays while its element disappears.
        bool retired = false;
    };

    const std::vector<ItemLayout> &itemLayouts() const {
        return itemLayouts_;
    }

    // How an item presents while its element animates: the box at the element's presented origin, and the
    // item's match appearance: opacity, a scale about the item's centre and a Gaussian blur.
    struct ItemPresentation {
        ipr::Point boxOrigin;
        double opacity = 1;
        double scale = 1;
        double blurRadius = 0;
    };

    void
    setItemPresentation(const detail::navigationBar::GlassItemID &id, const ItemPresentation &presentation);

    // Drops every presentation; items return to their laid-out boxes.
    void clearItemPresentations();

    // Removes the views of retired items whose elements are gone.
    void dropRetiredItems();

    // While a transition is interactive each item's content is clipped to its element's capsule.
    void setItemContentClipped(bool clipped);

    // The view that hosts an item view and carries its appearance.
    std::shared_ptr<View> itemAppearanceView(const View *view) const;

    void setInlineTitleHidden(bool hidden, std::optional<double> scrollVelocity = std::nullopt);

    // The blur of a platter's items: the pulse's content blur and, for a platter that appears or
    // disappears as a whole, its section appearance blur 10 · (1 − opacity). The platter's glass
    // interaction view, which hosts the group, carries its geometry, transform and opacity.
    void setPlatterPresentation(unsigned key, double pulseBlurRadius, std::optional<double> sectionOpacity);

    // Takes the platter groups out of the glass interaction views that host them.
    void removeButtonGroups();

    // The view that draws a group's buttons, in the receiver's coordinates; the bar places it in the
    // platter's glass interaction view.
    std::shared_ptr<View> platterContentView(unsigned key) const;

    std::optional<unsigned> platterKeyForView(const View *view) const;

    const std::map<unsigned, std::set<View *>> &platterContents() const {
        return platterContents_;
    }

    std::shared_ptr<View> hitTest(ipr::Point point) override;

    std::shared_ptr<View> titleTransitionView();

    // The content view's shouldAnimateNextLayout: the next layout updates the hosted views with an
    // animator.
    void setShouldAnimateNextLayout(bool animate) {
        shouldAnimateNextLayout_ = animate;
    }

    void setTitleTransition(bool active, bool push, bool incoming, double progress);

    // Recomputes whether the top item draws its inline large title and sets it; `animated` is the
    // configuration's animate flag, the navigation controller's interactiveScrollActive
    // (_navigationBarLayoutIsInInteractiveScroll).
    void updateRenderInlineLargeTitle(bool animated);

    protected:
    void layoutSubviews() override;

    bool advanceAnimations(double timestamp) override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    // The point size of bar button and back button titles at the content view's traits.
    double barButtonTitleFontSize() const;

    private:
    std::shared_ptr<View> itemView(const std::shared_ptr<BarButtonItem> &item);

    void ensureTitleLabel();

    // The navigation title's intrinsic width: its title view's, or its title's in the bar's title
    // font.
    double navigationTitleWidth(const std::shared_ptr<NavigationItem> &item);

    // Shows the inline title at its progress: 1 shown, 0 hidden.
    void applyInlineTitleProgress();

    std::shared_ptr<View> titleClippingView_;
    std::shared_ptr<View> titleContentView_;
    // The title wrapper's opacity, drop below its shown position and blur radius.
    detail::animationKit::SpringAnimationState inlineTitleOpacity_{1};
    detail::animationKit::SpringAnimationState inlineTitleOffset_{0};
    detail::animationKit::SpringAnimationState inlineTitleBlurRadius_{0};
    // The show spring the last hide stored (damping ratio, response); Spring(duration: 0.45) at rest.
    std::pair<double, double> inlineTitleShowSpring_{1, 0.45};
    double inlineTitleTimestamp_ = -1;
    std::shared_ptr<ipr::BlurFilter> inlineTitleBlur_;
    bool titleTransitionActive_ = false;
    bool titleTransitionPush_ = true;
    bool titleTransitionIncoming_ = true;
    double titleTransitionProgress_ = 1;
    std::weak_ptr<NavigationBar> bar_;
    std::vector<std::shared_ptr<NavigationItem>> items_;
    std::map<
        std::shared_ptr<BarButtonItem>,
        std::shared_ptr<View>,
        std::owner_less<std::shared_ptr<BarButtonItem>>>
        itemViews_;
    std::map<unsigned, ipr::Rect> platterFrames_;
    std::map<unsigned, std::set<View *>> platterContents_;
    std::map<unsigned, std::shared_ptr<View>> buttonGroups_;

    // Blur radius applied during match and materialize appearance transitions.
    static constexpr double appearanceBlurRadius = 10;

    struct GroupPresentation {
        double pulseBlurRadius = 0;
        std::optional<double> sectionOpacity;
    };

    std::map<unsigned, GroupPresentation> groupPresentations_;

    void updateGroupBlur(unsigned key);

    // Whether `view` is in the receiver's item hierarchy (content → group → appearance view → item).
    bool hostsItemView(const View &view) const;

    // Places an item view in its appearance view at its box, or at the presented box.
    void applyItemPresentation(const ItemLayout &layout);

    std::vector<ItemLayout> itemLayouts_;
    std::vector<ItemLayout> retiredLayouts_;
    std::map<detail::navigationBar::GlassItemID, ItemPresentation> itemPresentations_;
    std::map<const View *, std::shared_ptr<View>> appearanceViews_;
    bool itemContentClipped_ = false;
    std::shared_ptr<Button> backButton_;
    std::shared_ptr<const Image> indicator_;
    bool indicatorResolved_ = false;
    bool indicatorRightToLeft_ = false;

    // One hosted view's wrapper: whether it is hosted, its alpha and its frame. Without an animator
    // changes apply at once; with one, a newly hosted view starts at alpha 0 and fades in, a removed one
    // fades to 0 and leaves, and a hosted one moves its frame, alpha and blur together, on the bar's
    // default spring.
    struct HostedWrapper {
        bool hosted = false;
        std::weak_ptr<View> view;
        detail::animationKit::SpringAnimationState alpha{1};
        std::array<detail::animationKit::SpringAnimationState, 4> frame;
        double timestamp = -1;
    };

    void updateHostedView(
        HostedWrapper &wrapper, bool hosted, const std::shared_ptr<View> &view, ipr::Rect frame, bool animated
    );

    // Advances a wrapper's running springs: whether they still run, or nothing when none ran.
    std::optional<bool> advanceHostedView(HostedWrapper &wrapper, double timestamp);

    // Hosted view id 0, the title control or the title view, in its wrapper view inside the title's
    // content view, which the title transitions move.
    void applyHostedTitle();

    // Hosted view id 5, the inline large title control, in the title's content view.
    void applyHostedInlineLargeTitle();

    // Hosted view id 2, the subtitle view, or id 6, the inline large subtitle view. Each sits in the
    // title's content view and takes its own alpha.
    void applyHostedSubtitle(const HostedWrapper &wrapper, const std::shared_ptr<Label> &label);

    void ensureSubtitleLabels();

    // A change sets shouldAnimateNextLayout when animated and lays the content out again.
    void setRenderInlineLargeTitle(bool render, bool animated);

    // The title's font: with a subtitle, the appearance's titleTextWithSubtitleAttributes; without one,
    // defaultInlineTitleFont.
    void updateTitleFont(bool hasSubtitle);

    bool shouldAnimateNextLayout_ = false;
    // NavigationBarContentView.renderInlineLargeTitle, and whether this layout draws the item's title as
    // an inline large title (hosted view ids 5 and 6) instead of the title control (ids 0 and 2).
    bool renderInlineLargeTitle_ = false;
    bool inlineLargeTitle_ = false;
    HostedWrapper hostedTitle_;
    HostedWrapper hostedSubtitle_;
    HostedWrapper hostedInlineLargeTitle_;
    HostedWrapper hostedInlineLargeSubtitle_;
    std::shared_ptr<View> titleWrapperView_;
    std::shared_ptr<Label> titleLabel_;
    std::shared_ptr<Label> subtitleLabel_;
    std::shared_ptr<Label> inlineLargeTitleLabel_;
    std::shared_ptr<Label> inlineLargeSubtitleLabel_;
    std::shared_ptr<View> customTitle_;
    std::shared_ptr<View> displayedTitle_;
};
} // namespace uiui
