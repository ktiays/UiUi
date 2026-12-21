//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/NavigationBar/Internal/ContentView.h"
#include <limits>
#include "Source/Views/NavigationBar/Internal/HostedView.h"
#include "Source/Views/NavigationBar/Internal/LargeTitlePresentation.h"
#include "UiUi/Views/Label/Label.h"
#include "UiUi/Controllers/ViewController.h"
#include "Source/Views/NavigationBar/Internal/ItemButton.h"
#include "Scene/BlurFilter.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>

namespace uiui {
namespace {
void setButtonFrame(const std::shared_ptr<View> &view, ipr::Rect frame) {
    auto bounds = view->bounds();
    bounds.size = frame.size;
    const auto anchor = view->outermostLayer()->anchorPoint();
    view->setBounds(bounds);
    view->setCenter(
        {frame.origin.x + frame.size.width * anchor.x, frame.origin.y + frame.size.height * anchor.y}
    );
}

using BarSection = std::vector<std::shared_ptr<BarButtonItem>>;

// An item that requires its own section takes one; the others collect into a section until the next such
// item. Two collected items are also separated when their override glass differs; UiUi items have no
// override glass, so collected items stay together. UiUi has no space items, the other boundary.
std::vector<BarSection>
addImplicitTopBarSectionsFromItems(const std::vector<std::shared_ptr<BarButtonItem>> &items) {
    std::vector<BarSection> sections;
    BarSection current;
    const auto flush = [&] {
        if (!current.empty()) {
            sections.push_back(std::move(current));
            current = {};
        }
    };
    for (const auto &item : items) {
        if (item->requiresOwnSection()) {
            flush();
            sections.push_back({item});
        } else {
            current.push_back(item);
        }
    }
    flush();
    return sections;
}

// One element of the bar's width pass: its candidate widths, each with the level at which the
// resolver may take it and whether the element must jump to it rather than shrink part of the way.
struct NavigationBarContentWidthCandidate {
    int level;
    double width;
    bool allOrNothing;
};

struct NavigationBarContentWidthElement {
    std::vector<NavigationBarContentWidthCandidate> candidates;
};

// NavigationBarContentWidthResolver: every element starts at its first candidate; while the elements and
// the spacing after each nonempty element but the last exceed the available width, the remaining
// candidates are taken in level order (element order breaks ties). A candidate that recovers more than the
// deficit shrinks the element only by the deficit unless it is all-or-nothing.
std::vector<double> resolveNavigationBarContentWidths(
    const std::vector<NavigationBarContentWidthElement> &elements, double available, double spacing
) {
    std::vector<double> widths;
    for (const auto &element : elements) {
        widths.push_back(element.candidates.empty() ? 0 : element.candidates.front().width);
    }
    const auto spacingAfter = [&](size_t index, double width) {
        return index + 1 < elements.size() && width > 0 ? spacing : 0;
    };
    double deficit = -available;
    for (size_t index = 0; index < widths.size(); ++index) {
        deficit += widths[index] + spacingAfter(index, widths[index]);
    }

    struct Step {
        size_t element;
        NavigationBarContentWidthCandidate candidate;
    };

    std::vector<Step> steps;
    for (size_t index = 0; index < elements.size(); ++index) {
        for (size_t candidate = 1; candidate < elements[index].candidates.size(); ++candidate) {
            steps.push_back({index, elements[index].candidates[candidate]});
        }
    }
    std::stable_sort(steps.begin(), steps.end(), [](const Step &a, const Step &b) {
        return a.candidate.level < b.candidate.level;
    });
    for (const auto &step : steps) {
        if (deficit <= 0.0001) {
            break;
        }
        const double current = widths[step.element];
        if (step.candidate.width >= current) {
            continue;
        }
        const double recovered = current + spacingAfter(step.element, current) - step.candidate.width -
                                 spacingAfter(step.element, step.candidate.width);
        if (!step.candidate.allOrNothing && deficit < recovered) {
            widths[step.element] = current - deficit;
            deficit = 0;
        } else {
            widths[step.element] = step.candidate.width;
            deficit -= recovered;
        }
    }
    return widths;
}

class ButtonGroupView final : public View {
    public:
    void overridePlatterContentTraits() {
        TraitCollection overrides;
        overrides.suggestedMonochromaticTreatment = MonochromaticTreatment::VibrantColorMatrix;
        overrides.vibrancy = UserInterfaceVibrancy::Vibrant;
        overrides.userInterfaceRenderingMode = UserInterfaceRenderingMode::Materials;
        setTraitOverrides(overrides);
    }

    void setBlurRadius(double radius) {
        if (radius > 0) {
            if (!blur_) {
                blur_ = std::make_shared<ipr::BlurFilter>();
                layer()->setFilters({blur_});
            }
            blur_->setRadius(radius);
        } else if (blur_) {
            layer()->setFilters({});
            blur_.reset();
        }
    }

    std::shared_ptr<View> hitTest(ipr::Point point) override {
        auto result = View::hitTest(point);
        return result.get() == this ? nullptr : result;
    }

    private:
    std::shared_ptr<ipr::BlurFilter> blur_;
};

// The view that carries one item's match appearance: UIKit wraps the item view in a view of its size that
// takes the opacity, the scale about its centre and the Gaussian blur.
class ItemAppearanceView final : public View {
    public:
    void setBlurRadius(double radius) {
        if (radius > 0.001) {
            if (!blur_) {
                blur_ = std::make_shared<ipr::BlurFilter>();
                layer()->setFilters({blur_});
            }
            blur_->setRadius(radius);
        } else if (blur_) {
            layer()->setFilters({});
            blur_.reset();
        }
    }

    // The item's hit area (its slot in the platter) reaches past the box, so the item decides.
    bool pointInside(ipr::Point point) const override {
        for (const auto &child : subviews()) {
            const auto local = convertPointToView(point, child);
            if (local && child->pointInside(*local)) {
                return true;
            }
        }
        return false;
    }

    std::shared_ptr<View> hitTest(ipr::Point point) override {
        auto result = View::hitTest(point);
        return result.get() == this ? nullptr : result;
    }

    private:
    std::shared_ptr<ipr::BlurFilter> blur_;
};
} // namespace

void NavigationBarContentView::setPlatterPresentation(
    unsigned key, double pulseBlurRadius, std::optional<double> sectionOpacity
) {
    if (!buttonGroups_.contains(key)) {
        return;
    }
    auto &presentation = groupPresentations_[key];
    presentation.pulseBlurRadius = pulseBlurRadius;
    presentation.sectionOpacity = sectionOpacity;
    updateGroupBlur(key);
}

void NavigationBarContentView::removeButtonGroups() {
    for (const auto &[key, group] : buttonGroups_) {
        group->removeFromSuperview();
    }
}

void NavigationBarContentView::updateGroupBlur(unsigned key) {
    const auto group = buttonGroups_.find(key);
    if (group == buttonGroups_.end()) {
        return;
    }
    const auto &presentation = groupPresentations_[key];
    // A platter that appears or disappears as a whole blurs with its appearance, 10 · (1 − opacity).
    const double opacity =
        presentation.sectionOpacity ? std::clamp(*presentation.sectionOpacity, 0.0, 1.0) : 1;
    const double appearanceBlur = appearanceBlurRadius * (1 - opacity);
    // Gaussian blurs applied in sequence combine as the root of the summed squared radii.
    const double radius = std::hypot(appearanceBlur, presentation.pulseBlurRadius);
    std::static_pointer_cast<ButtonGroupView>(group->second)->setBlurRadius(radius > 0.001 ? radius : 0);
}

bool NavigationBarContentView::hostsItemView(const View &view) const {
    const auto parent = view.superview();
    if (!parent) {
        return false;
    }
    if (parent.get() == this) {
        return true;
    }
    const auto wrapper = appearanceViews_.find(&view);
    return wrapper != appearanceViews_.end() && wrapper->second == parent;
}

void NavigationBarContentView::setItemPresentation(
    const detail::navigationBar::GlassItemID &id, const ItemPresentation &presentation
) {
    itemPresentations_[id] = presentation;
    for (const auto &layout : itemLayouts_) {
        if (layout.id == id) {
            applyItemPresentation(layout);
        }
    }
}

void NavigationBarContentView::clearItemPresentations() {
    itemPresentations_.clear();
    for (const auto &layout : itemLayouts_) {
        applyItemPresentation(layout);
    }
}

void NavigationBarContentView::dropRetiredItems() {
    if (retiredLayouts_.empty()) {
        return;
    }
    for (const auto &layout : retiredLayouts_) {
        layout.view->removeFromSuperview();
        if (const auto wrapper = appearanceViews_.find(layout.view.get());
            wrapper != appearanceViews_.end()) {
            wrapper->second->removeFromSuperview();
            appearanceViews_.erase(wrapper);
        }
    }
    retiredLayouts_.clear();
    std::erase_if(itemLayouts_, [](const ItemLayout &layout) { return layout.retired; });
}

void NavigationBarContentView::setItemContentClipped(bool clipped) {
    if (itemContentClipped_ == clipped) {
        return;
    }
    itemContentClipped_ = clipped;
    for (const auto &layout : itemLayouts_) {
        applyItemPresentation(layout);
    }
}

std::shared_ptr<View> NavigationBarContentView::itemAppearanceView(const View *view) const {
    const auto found = appearanceViews_.find(view);
    return found == appearanceViews_.end() ? nullptr : found->second;
}

void NavigationBarContentView::applyItemPresentation(const ItemLayout &layout) {
    const auto wrapper = itemAppearanceView(layout.view.get());
    if (!wrapper) {
        return;
    }
    ItemPresentation presentation{layout.box.origin};
    if (const auto found = itemPresentations_.find(layout.id); found != itemPresentations_.end()) {
        presentation = found->second;
    }
    // The appearance view is the item's box: the item view sits centred in it (its platter padding
    // on both sides, centred in the row), so its centre is the item's centre.
    setButtonFrame(
        wrapper,
        {presentation.boxOrigin.x, presentation.boxOrigin.y, layout.box.size.width, layout.box.size.height}
    );
    wrapper->setTransform(ipr::Transform3D::scale(presentation.scale, presentation.scale));
    wrapper->setAlpha(std::clamp(presentation.opacity, 0.0, 1.0));
    std::static_pointer_cast<ItemAppearanceView>(wrapper)->setBlurRadius(presentation.blurRadius);
    wrapper->setClipsToBounds(itemContentClipped_);
    wrapper->layer()->setCornerRadius(
        itemContentClipped_ ? std::min(layout.box.size.width, layout.box.size.height) / 2 : 0
    );
}

std::shared_ptr<View> NavigationBarContentView::platterContentView(unsigned key) const {
    const auto it = buttonGroups_.find(key);
    return it == buttonGroups_.end() ? nullptr : it->second;
}

std::optional<unsigned> NavigationBarContentView::platterKeyForView(const View *view) const {
    for (const auto &[key, contents] : platterContents_) {
        if (contents.contains(const_cast<View *>(view))) {
            return key;
        }
    }
    return std::nullopt;
}

NavigationBarContentView::NavigationBarContentView(
    std::weak_ptr<NavigationBar> bar, std::vector<std::shared_ptr<NavigationItem>> items
)
    : bar_(std::move(bar)), items_(std::move(items)) {}

namespace {
ipr::Rect presentedFrame(const std::array<detail::animationKit::SpringAnimationState, 4> &frame) {
    return {
        frame[0].presented(),
        frame[1].presented(),
        std::max(0.0, frame[2].presented()),
        std::max(0.0, frame[3].presented())
    };
}
} // namespace

bool NavigationBarContentView::advanceAnimations(double timestamp) {
    bool titlePending = false;
    if (inlineTitleOpacity_.isRunning() || inlineTitleOffset_.isRunning() ||
        inlineTitleBlurRadius_.isRunning()) {
        const double titleDelta =
            inlineTitleTimestamp_ < 0 ? 0 : std::max(0.0, timestamp - inlineTitleTimestamp_);
        inlineTitleTimestamp_ = timestamp;
        // Settling: opacity as colorChannelFloat (0.01²), the blur radius and the offset within a pixel.
        const double scale = traitCollection().displayScale > 0 ? traitCollection().displayScale : 1;
        const double pixel = detail::animationKit::settling::scaledFloat(scale);
        titlePending |= inlineTitleOpacity_.advance(titleDelta, 0.01 * 0.01);
        titlePending |= inlineTitleOffset_.advance(titleDelta, pixel);
        titlePending |= inlineTitleBlurRadius_.advance(titleDelta, pixel);
        applyInlineTitleProgress();
        if (!titlePending) {
            inlineTitleTimestamp_ = -1;
        }
    }
    bool hostedPending = false;
    if (const auto pending = advanceHostedView(hostedTitle_, timestamp)) {
        hostedPending |= *pending;
        applyHostedTitle();
    }
    if (const auto pending = advanceHostedView(hostedInlineLargeTitle_, timestamp)) {
        hostedPending |= *pending;
        applyHostedInlineLargeTitle();
    }
    if (const auto pending = advanceHostedView(hostedSubtitle_, timestamp)) {
        hostedPending |= *pending;
        applyHostedSubtitle(hostedSubtitle_, subtitleLabel_);
    }
    if (const auto pending = advanceHostedView(hostedInlineLargeSubtitle_, timestamp)) {
        hostedPending |= *pending;
        applyHostedSubtitle(hostedInlineLargeSubtitle_, inlineLargeSubtitleLabel_);
    }
    return titlePending || hostedPending;
}

namespace {
constexpr double titleTransitionMaxScrollVelocity = 2000;
constexpr double titleTransitionBounceFactor = 0.4;
constexpr double titleTransitionMinDurationFactor = 0.5;
constexpr double titleTransitionMaxDurationFactor = 1.0;
constexpr double titleTransitionFastDuration = 0.45;
constexpr double titleTransitionSlowDuration = 0.7;
constexpr double titleTransitionBlurRadius = 4;
constexpr double titleTransitionHiddenYOffset = 15;

// Converts perceptual spring duration and bounce into (dampingRatio, response) parameters.
std::pair<double, double> springParameters(double duration, double bounce) {
    constexpr double tau = 2 * std::numbers::pi;
    double ratio = 1;
    if (bounce > 0) {
        ratio = 1 - std::min(bounce, 1.0);
    } else if (bounce < 0) {
        ratio = 1 / (1 + bounce);
    }
    const double x =
        bounce == 0 ? 0 : (ratio > 1 ? -1 : 1) * tau * std::sqrt(std::abs(1 - ratio * ratio)) / duration;
    const double y = bounce == 0 ? tau / duration : ratio * tau / duration;
    const double dampingRatio = ((0.5 * y) * (tau / std::sqrt(y * y + x * std::abs(x)))) / std::numbers::pi;
    const double response = tau / std::sqrt(x * std::abs(x) + y * y);
    return {dampingRatio, response};
}
} // namespace

void NavigationBarContentView::setInlineTitleHidden(bool hidden, std::optional<double> scrollVelocity) {
    const double opacity = hidden ? 0 : 1;
    if (inlineTitleOpacity_.model() == opacity) {
        return;
    }
    const double offset = hidden ? titleTransitionHiddenYOffset : 0;
    const double blurRadius = hidden ? titleTransitionBlurRadius : 0;
    if (!scrollVelocity) {
        inlineTitleOpacity_.reset(opacity);
        inlineTitleOffset_.reset(offset);
        inlineTitleBlurRadius_.reset(blurRadius);
        applyInlineTitleProgress();
        return;
    }
    auto spring = inlineTitleShowSpring_;
    if (hidden) {
        const double v = std::min(std::abs(*scrollVelocity) / titleTransitionMaxScrollVelocity, 1.0);
        const double bounce = v * titleTransitionBounceFactor;
        const double factor =
            (1 - v) * titleTransitionMaxDurationFactor + v * titleTransitionMinDurationFactor;
        spring = springParameters(titleTransitionSlowDuration * factor, bounce);
        inlineTitleShowSpring_ = springParameters(titleTransitionFastDuration * factor, bounce);
    }
    // Each change retargets a running animation, keeping its value and velocity.
    inlineTitleOpacity_.setTarget(opacity, spring.first, spring.second);
    inlineTitleOffset_.setTarget(offset, spring.first, spring.second);
    inlineTitleBlurRadius_.setTarget(blurRadius, spring.first, spring.second);
    inlineTitleTimestamp_ = -1;
    setNeedsAnimationUpdate();
}

void NavigationBarContentView::applyInlineTitleProgress() {
    const auto clipping = titleTransitionView();
    clipping->setAlpha(std::clamp(inlineTitleOpacity_.presented(), 0.0, 1.0));
    auto bounds = clipping->bounds();
    bounds.origin.y = -inlineTitleOffset_.presented();
    clipping->setBounds(bounds);
    // Clamp the presented blur radius at zero or above.
    const double radius = inlineTitleBlurRadius_.presented(0.0);
    if (radius > 0) {
        if (!inlineTitleBlur_) {
            inlineTitleBlur_ = std::make_shared<ipr::BlurFilter>();
            titleContentView_->layer()->setFilters({inlineTitleBlur_});
        }
        inlineTitleBlur_->setRadius(radius);
    } else if (inlineTitleBlur_) {
        titleContentView_->layer()->setFilters({});
        inlineTitleBlur_.reset();
    }
}

std::shared_ptr<View> NavigationBarContentView::hitTest(ipr::Point point) {
    auto result = View::hitTest(point);
    return result.get() == this ? nullptr : result;
}

std::shared_ptr<View> NavigationBarContentView::titleTransitionView() {
    if (!titleClippingView_) {
        titleClippingView_ = std::make_shared<View>();
        titleClippingView_->setClipsToBounds(true);
        titleClippingView_->layer()->setName("NavigationTitleClippingView");
        titleContentView_ = std::make_shared<View>();
        titleClippingView_->addSubview(titleContentView_);
        // The wrapper of hosted view id 0: the title or the title view, faded and placed as one.
        titleWrapperView_ = std::make_shared<View>();
        titleContentView_->addSubview(titleWrapperView_);
    }
    return titleClippingView_;
}

void NavigationBarContentView::setTitleTransition(bool active, bool push, bool incoming, double progress) {
    titleTransitionActive_ = active;
    titleTransitionPush_ = push;
    titleTransitionIncoming_ = incoming;
    titleTransitionProgress_ = progress;
    titleTransitionView()->setUserInteractionEnabled(!active);
    setNeedsLayout();
}

std::shared_ptr<View> NavigationBarContentView::itemView(const std::shared_ptr<BarButtonItem> &item) {
    auto &result = itemViews_[item];
    if (auto custom = item->customView()) {
        auto representation = custom;
        const auto bar = bar_.lock();
        if (bar && !bar->ownsButtonContent(this) && custom->superview() && !hostsItemView(*custom)) {
            auto portal = std::dynamic_pointer_cast<detail::navigationBar::HostedView>(result);
            if (!portal || portal->source() != custom) {
                portal = std::make_shared<detail::navigationBar::HostedView>(custom);
            }
            representation = portal;
        }
        if (result != representation) {
            if (result) {
                result->removeFromSuperview();
            }
            result = representation;
        }
    } else {
        auto button = std::dynamic_pointer_cast<detail::navigationBar::ItemButton>(result);
        if (!button) {
            if (result) {
                result->removeFromSuperview();
            }
            button = std::make_shared<detail::navigationBar::ItemButton>();
            button->setTitleFontWeight(FontWeight::Medium);
            result = button;
        }
        if (const double size = barButtonTitleFontSize(); button->titleFontSize() != size) {
            button->setTitleFontSize(size);
        }
        const auto weakItem = std::weak_ptr(item);
        const auto weakButton = std::weak_ptr(button);
        button->setAction([weakItem, weakButton](auto) {
            if (auto current = weakItem.lock()) {
                current->performActionWithSender(weakButton.lock());
            }
        });
        using Trigger = detail::navigationBar::ItemButton::MenuTrigger;
        button->setMenuTrigger(
            !item->menu()           ? Trigger::None
            : item->menuIsPrimary() ? Trigger::TouchDown
                                    : Trigger::LongPress
        );
        const auto weakBar = bar_;
        button->setMenuPresenter([weakBar, weakItem](detail::navigationBar::ItemButton &sender) {
            const auto bar = weakBar.lock();
            const auto current = weakItem.lock();
            return bar && current && bar->presentMenu(current, sender.shared_from_this());
        });
        button->setTouchOwnershipHandler([weakBar](bool owns) {
            if (auto bar = weakBar.lock()) {
                bar->setBarButtonOwnsTouch(owns);
            }
        });

        if (button->currentTitle() != item->title()) {
            button->setTitle(item->title());
        }
        if (button->currentImage() != item->image()) {
            button->setImage(item->image());
        }
        const double padding = item->hidesSharedBackground()            ? 7
                               : item->title().empty() && item->image() ? 2
                                                                        : 12;
        button->setContentEdgeInsets({0, padding, 0, padding});
        button->setEnabled(item->isEnabled());
        button->setEnableMonochromaticTreatmentOnImageAndTitle(item->isEnabled());
        if (auto bar = bar_.lock()) {
            if (button->tintColor() != bar->barButtonTintColor()) {
                button->setTintColor(bar->barButtonTintColor());
            }
            button->setSemanticContentAttribute(bar->semanticContentAttribute());
        }
    }
    if (!hostsItemView(*result)) {
        addSubview(result);
    }
    return result;
}

void NavigationBarContentView::layoutSubviews() {
    platterFrames_.clear();
    platterContents_.clear();
    const auto previousLayouts = std::move(itemLayouts_);
    itemLayouts_.clear();
    auto bar = bar_.lock();

    if (!bar || items_.empty()) {
        return;
    }
    const auto item = items_.back();

    const auto size = bounds().size;
    const double height = size.height;
    const bool rtl = bar->isRightToLeft();
    titleTransitionView();
    double contentX = 0;
    double clipX = 0;
    double clipWidth = size.width;
    if (titleTransitionActive_) {
        const double amount =
            titleTransitionIncoming_ ? 1 - titleTransitionProgress_ : titleTransitionProgress_;
        const bool trailingPage = titleTransitionPush_ == titleTransitionIncoming_;
        if (trailingPage) {
            contentX = (rtl ? -1 : 1) * size.width * amount;
            clipX = contentX;
        } else {
            contentX = (rtl ? 0.3 : -0.3) * size.width * amount;
            clipX = (rtl ? 1 : -0.3) * size.width * amount;
            clipWidth = size.width * (rtl ? 1 : 1 - 0.7 * amount);
        }
    }
    titleClippingView_->setFrame({clipX, 0, std::max(0.0, clipWidth), height});
    titleContentView_->setFrame({contentX - clipX, 0, size.width, height});

    const double platterHeight = std::min(44.0, height);
    const double rowY = 0;
    const double itemGap = 8;
    const double itemPadding = 4;
    const double sectionGap = 12;
    const double minimumItemWidth = 36;
    const double elementSpacing = 12;
    const double minimumTitleWidth = 75;
    const double buttonHeight = std::max(0.0, platterHeight - 2 * itemPadding);
    // The layout rect insets the bounds by the content view's layout margins plus any overlapped safe
    // area. The content margin comes from the nearest ancestor view controller's system minimum layout
    // margins (or 0 without one), centering secondary split-view titles to the right of the sidebar.
    const auto controller = bar->viewControllerForAncestor();
    const double contentMargin = controller ? controller->systemMinimumLayoutMargins().leading : 0;
    const auto safe = safeAreaInsets();
    const double layoutMinX = std::min(safe.left + contentMargin, size.width / 2);
    const double layoutMaxX = std::max(layoutMinX, size.width - safe.right - contentMargin);

    struct Slot {
        std::shared_ptr<View> view;
        unsigned key;
        ipr::Rect frame;
    };

    std::vector<Slot> slots;
    std::map<detail::navigationBar::BarButtonItemTransitionIdentity, int> occurrences;
    const auto place = [&](const std::shared_ptr<View> &view,
                           double x,
                           double width,
                           unsigned key,
                           double padding,
                           const detail::navigationBar::BarButtonItemTransitionIdentity &identity,
                           detail::navigationBar::NavigationButtonBarPosition position) {
        auto &group = buttonGroups_[key];
        if (!group) {
            auto created = std::make_shared<ButtonGroupView>();
            created->overridePlatterContentTraits();
            group = created;
            group->setFrame(bounds());
            addSubview(group);
        }
        auto &wrapper = appearanceViews_[view.get()];
        if (!wrapper) {
            wrapper = std::make_shared<ItemAppearanceView>();
            wrapper->layer()->setName("NavigationBarItemAppearance");
        }
        if (wrapper->superview() != group) {
            group->addSubview(wrapper);
        }
        if (view->superview() != wrapper) {
            wrapper->addSubview(view);
        }
        platterContents_[key].insert(view.get());
        const ipr::Rect target{
            rtl ? size.width - x - width : x,
            rowY + (platterHeight - buttonHeight) / 2,
            std::max(0.0, width),
            buttonHeight
        };
        slots.push_back({view, key, target});
        const ipr::Rect box{target.origin.x - padding, rowY, target.size.width + 2 * padding, platterHeight};
        setButtonFrame(
            view,
            {target.origin.x - box.origin.x,
             target.origin.y - box.origin.y,
             target.size.width,
             target.size.height}
        );
        // The item lives in a glass interaction view, outside the receiver's subtree, so the layout pass
        // may have visited it before the receiver configured it.
        view->layoutIfNeeded();
        detail::navigationBar::GlassItemID id{
            identity, occurrences[identity]++ + 100 * static_cast<int>(position)
        };
        itemLayouts_.push_back({id, {}, key, box, box, view});
        applyItemPresentation(itemLayouts_.back());
    };
    std::set<std::shared_ptr<BarButtonItem>, std::owner_less<std::shared_ptr<BarButtonItem>>> active;
    for (const auto &value : item->leftBarButtonItems()) {
        active.insert(value);
    }
    for (const auto &value : item->rightBarButtonItems()) {
        active.insert(value);
    }
    for (auto it = itemViews_.begin(); it != itemViews_.end();) {
        if (!active.contains(it->first)) {
            // The item's view stays, at its last box, while its element disappears (the bar drops it
            // once the element is gone, dropRetiredItems).
            const auto previous =
                std::find_if(previousLayouts.begin(), previousLayouts.end(), [&](const ItemLayout &layout) {
                    return layout.view == it->second;
                });
            if (previous != previousLayouts.end()) {
                auto retired = *previous;
                retired.retired = true;
                retiredLayouts_.push_back(std::move(retired));
            } else {
                it->second->removeFromSuperview();
                if (const auto wrapper = appearanceViews_.find(it->second.get());
                    wrapper != appearanceViews_.end()) {
                    wrapper->second->removeFromSuperview();
                    appearanceViews_.erase(wrapper);
                }
            }
            it = itemViews_.erase(it);
        } else {
            ++it;
        }
    }
    // One glass platter per section.
    const auto leadingSections = addImplicitTopBarSectionsFromItems(item->leftBarButtonItems());
    const auto trailingSections = addImplicitTopBarSectionsFromItems(item->rightBarButtonItems());
    // A section draws no platter when its single item hides the shared background; its items then have no
    // padding.
    const auto hasBackground = [](const BarSection &section) {
        return !(section.size() == 1 && section.front()->hidesSharedBackground());
    };
    const auto itemWidth = [&](const std::shared_ptr<BarButtonItem> &value) {
        return std::max(minimumItemWidth, itemView(value)->sizeThatFits(size).width);
    };
    const auto sectionWidth = [&](const BarSection &section) {
        const double padding = hasBackground(section) ? itemPadding : 0;
        double width = 0;
        for (size_t index = 0; index < section.size(); ++index) {
            width += (index > 0 ? itemGap : 0) + 2 * padding + itemWidth(section[index]);
        }
        return width;
    };
    const auto barWidth = [&](const std::vector<BarSection> &sections) {
        double width = 0;
        for (size_t index = 0; index < sections.size(); ++index) {
            width += (index > 0 ? sectionGap : 0) + sectionWidth(sections[index]);
        }
        return width;
    };
    // Lays a bar's sections out from `edge`, along the layout direction for the leading bar and
    // against it for the trailing bar, and returns the bar's far edge.
    const auto layoutBar =
        [&](const std::vector<BarSection> &sections, bool atLeading, double edge, unsigned key) {
            double cursor = edge;
            for (size_t sectionIndex = 0; sectionIndex < sections.size(); ++sectionIndex) {
                const auto &section = sections[sectionIndex];
                if (sectionIndex > 0) {
                    cursor += atLeading ? sectionGap : -sectionGap;
                }
                const bool glass = hasBackground(section);
                const double padding = glass ? itemPadding : 0;
                const double start = cursor;
                for (size_t index = 0; index < section.size(); ++index) {
                    if (index > 0) {
                        cursor += atLeading ? itemGap : -itemGap;
                    }
                    cursor += atLeading ? padding : -padding;
                    auto view = itemView(section[index]);
                    const double width = itemWidth(section[index]);
                    const auto identity =
                        detail::navigationBar::barButtonItemTransitionIdentity(*section[index]);
                    const auto position = key < 200
                                              ? detail::navigationBar::NavigationButtonBarPosition::Leading
                                              : detail::navigationBar::NavigationButtonBarPosition::Trailing;
                    if (atLeading) {
                        place(view, cursor, width, key, padding, identity, position);
                        cursor += width + padding;
                    } else {
                        cursor -= width;
                        place(view, cursor, width, key, padding, identity, position);
                        cursor -= padding;
                    }
                }
                const double x = atLeading ? start : cursor;
                const double width = atLeading ? cursor - start : start - cursor;
                if (glass && width > 0) {
                    platterFrames_[key] = {rtl ? size.width - x - width : x, rowY, width, platterHeight};
                }
                ++key;
            }
            return cursor;
        };
    const bool showsBack = items_.size() > 1 && !item->hidesBackButton() &&
                           (item->leftBarButtonItems().empty() || item->leftItemsSupplementBackButton());
    std::string backTitle;
    double backFittingWidth = 0;
    if (showsBack) {
        if (!backButton_) {
            // The back button is the effective back item's bar button: a tap pops, a long press shows the
            // navigation stack menu.
            auto button = std::make_shared<detail::navigationBar::ItemButton>();
            button->setTitleFontWeight(FontWeight::Medium);
            button->setMenuTrigger(detail::navigationBar::ItemButton::MenuTrigger::LongPress);
            button->setEnableMonochromaticTreatmentOnImageAndTitle(true);
            const auto weakBar = bar_;
            button->setAction([weakBar](auto) {
                if (auto current = weakBar.lock()) {
                    current->activateBackButton();
                }
            });
            button->setMenuPresenter([weakBar](detail::navigationBar::ItemButton &sender) {
                const auto current = weakBar.lock();
                return current && current->presentBackMenu(sender.shared_from_this());
            });
            button->setTouchOwnershipHandler([weakBar](bool owns) {
                if (auto current = weakBar.lock()) {
                    current->setBarButtonOwnsTouch(owns);
                }
            });
            backButton_ = button;
            addSubview(backButton_);
        }
        if (const double size = barButtonTitleFontSize(); backButton_->titleFontSize() != size) {
            backButton_->setTitleFontSize(size);
        }
        if (!indicatorResolved_ || indicatorRightToLeft_ != rtl) {
            indicatorResolved_ = true;
            indicatorRightToLeft_ = rtl;
            indicator_ = Image::systemNamed(
                rtl ? "chevron.forward" : "chevron.backward",
                ImageSymbolConfiguration::withPointSize(
                    17, ImageSymbolWeight::Semibold, ImageSymbolScale::Large
                )
            );
            backButton_->setImage(indicator_);
        }
        // Show the chevron alone unless the previous item sets an explicit back title.
        backTitle = items_[items_.size() - 2]->resolvedBackButtonTitle();
        if (!indicator_ && backTitle.empty()) {
            backTitle = "Back";
        }
    }
    const auto applyBackTitle = [&](const std::string &value) {
        if (backButton_->currentTitle() == value) {
            return;
        }
        backButton_->setTitle(value);
        if (value.empty() || !indicator_) {
            backButton_->setContentEdgeInsets({});
            backButton_->setTitleEdgeInsets({});
            return;
        }
        // The chevron's 16.33-point view starts 12 points into the platter, the title follows 6 points
        // after it and ends 17 points before the platter's end; the button sits 4 points inside its platter.
        const double inset = std::max(0.0, (16.33 - indicator_->size().width) / 2);
        const double gap = 6 + inset;
        backButton_->setContentEdgeInsets({0, 8 + inset, 0, 13 + gap});
        backButton_->setTitleEdgeInsets({0, gap, 0, -gap});
    };
    if (showsBack) {
        applyBackTitle(backTitle);
        backFittingWidth = backTitle.empty()
                               ? minimumItemWidth
                               : std::max(minimumItemWidth, backButton_->sizeThatFits(size).width);
    }
    // The title elements' preferred width: the title view's, or the title's in the bar's title font.
    // Inline draws the root item's title in the row in the large title style while its content is at the
    // scroll edge. A layout keeps the render flag the bar last set, or sets it without animation.
    updateRenderInlineLargeTitle(false);
    inlineLargeTitle_ = renderInlineLargeTitle_;
    const double titleWidth = navigationTitleWidth(item);
    std::vector<NavigationBarContentWidthElement> elements;
    std::optional<size_t> backElement;
    if (showsBack) {
        backElement = elements.size();
        const double platter = backFittingWidth + 2 * itemPadding;
        elements.push_back({{{0, std::max(platter, platterHeight), false}, {1, platterHeight, true}}});
    }
    if (!leadingSections.empty()) {
        const double width = barWidth(leadingSections);
        elements.push_back({{{0, width, false}, {4, width, false}, {10, width, true}}});
    }
    const size_t titleElement = elements.size();
    {
        NavigationBarContentWidthElement title{{{0, titleWidth, false}}};
        if (minimumTitleWidth < titleWidth) {
            title.candidates.push_back({6, minimumTitleWidth, false});
        }
        title.candidates.push_back({7, 0, minimumTitleWidth < titleWidth});
        elements.push_back(std::move(title));
    }
    if (!trailingSections.empty()) {
        const double width = barWidth(trailingSections);
        elements.push_back({{{0, width, false}, {2, width, false}, {9, width, true}}});
    }
    const auto resolved =
        resolveNavigationBarContentWidths(elements, layoutMaxX - layoutMinX, elementSpacing);
    const bool titleHidden = resolved[titleElement] <= 0;

    // The trailing bar ends at the layout rect's trailing edge.
    const double trailingBarMinX =
        trailingSections.empty() ? layoutMaxX : layoutBar(trailingSections, false, layoutMaxX, 200);
    double leading = layoutMinX;
    if (showsBack) {
        double width = minimumItemWidth;
        // The back button keeps its title only when the width pass keeps its fitting width; the
        // title is dropped, never truncated.
        if (!backTitle.empty() && resolved[*backElement] > platterHeight) {
            width = backFittingWidth;
        } else {
            applyBackTitle({});
        }
        if (backButton_->tintColor() != bar->barButtonTintColor()) {
            backButton_->setTintColor(bar->barButtonTintColor());
        }
        backButton_->setSemanticContentAttribute(bar->semanticContentAttribute());
        backButton_->setHidden(false);
        place(
            backButton_,
            leading + itemPadding,
            width,
            0,
            itemPadding,
            detail::navigationBar::backButtonTransitionIdentity(),
            detail::navigationBar::NavigationButtonBarPosition::Leading
        );
        platterFrames_[0] = {
            rtl ? size.width - leading - width - 2 * itemPadding : leading,
            rowY,
            width + 2 * itemPadding,
            platterHeight
        };
        leading += width + 2 * itemPadding + elementSpacing;
    } else if (backButton_) {
        backButton_->setHidden(true);
    }
    // The leading bar follows the back button; the title gap starts after the bar.
    double titleGapMinX = leading;
    if (!leadingSections.empty()) {
        titleGapMinX = layoutBar(leadingSections, true, leading, 100) + elementSpacing;
    }
    // A button's hit area covers its slot in the glass across the platter's full height, extending to
    // the platter's end and half the gap to a neighbor; the back button's covers its whole platter.
    for (const auto &slot : slots) {
        auto button = std::dynamic_pointer_cast<detail::navigationBar::ItemButton>(slot.view);
        if (!button) {
            continue;
        }
        const auto platter = platterFrames_.find(slot.key);
        if (platter == platterFrames_.end()) {
            button->setSlotOutsets({});
            continue;
        }
        const auto &frame = slot.frame;
        const auto &area = platter->second;
        double left = frame.origin.x - area.origin.x;
        double right = area.origin.x + area.size.width - frame.origin.x - frame.size.width;
        for (const auto &other : slots) {
            if (other.key != slot.key || other.view == slot.view) {
                continue;
            }
            const double otherMaxX = other.frame.origin.x + other.frame.size.width;
            if (otherMaxX <= frame.origin.x) {
                left = std::min(left, (frame.origin.x - otherMaxX) / 2);
            } else if (other.frame.origin.x >= frame.origin.x + frame.size.width) {
                right = std::min(right, (other.frame.origin.x - frame.origin.x - frame.size.width) / 2);
            }
        }
        button->setSlotOutsets({
            frame.origin.y - area.origin.y,
            std::max(0.0, left),
            area.origin.y + area.size.height - frame.origin.y - frame.size.height,
            std::max(0.0, right),
        });
    }
    // Each platter's elements share its union ID.
    {
        std::map<unsigned, std::vector<detail::navigationBar::GlassItemID>> sectionItems;
        for (const auto &layout : itemLayouts_) {
            sectionItems[layout.section].push_back(layout.id);
        }
        unsigned overflowCount = 0;
        std::map<unsigned, detail::navigationBar::GlassUnionID> unions;
        for (const auto &[section, ids] : sectionItems) {
            unions[section] = detail::navigationBar::sectionUnionID(ids, section, overflowCount);
        }
        for (auto &layout : itemLayouts_) {
            layout.unionID = unions[layout.section];
            const auto frame = platterFrames_.find(layout.section);
            layout.sectionFrame = frame != platterFrames_.end() ? frame->second : layout.box;
        }
    }
    // Retired items keep their views until their elements are gone; an item that returns takes its
    // element back with its new view.
    std::erase_if(retiredLayouts_, [&](const ItemLayout &retired) {
        const bool sameView =
            std::any_of(itemLayouts_.begin(), itemLayouts_.end(), [&](const ItemLayout &layout) {
                return layout.view == retired.view;
            });
        const bool sameID =
            std::any_of(itemLayouts_.begin(), itemLayouts_.end(), [&](const ItemLayout &layout) {
                return layout.id == retired.id;
            });
        if (sameID && !sameView) {
            retired.view->removeFromSuperview();
            if (const auto wrapper = appearanceViews_.find(retired.view.get());
                wrapper != appearanceViews_.end()) {
                wrapper->second->removeFromSuperview();
                appearanceViews_.erase(wrapper);
            }
        }
        return sameID || sameView;
    });
    for (const auto &retired : retiredLayouts_) {
        itemLayouts_.push_back(retired);
        applyItemPresentation(itemLayouts_.back());
    }
    // The title gap: from the leading elements to the trailing bar, 12 points clear of each, within the
    // title margins.
    const double titleGapMaxX =
        std::min(trailingBarMinX - (trailingSections.empty() ? 0 : elementSpacing), layoutMaxX);
    const double available = std::max(0.0, titleGapMaxX - titleGapMinX);
    // Title placement follows below: UiUi items have the navigator style and automatic title alignment,
    // the case that centres.

    if (!titleClippingView_->superview()) {
        return;
    }
    const bool animateHostedViews = std::exchange(shouldAnimateNextLayout_, false) && !titleTransitionActive_;
    auto customTitle = item->titleView();
    auto representation = customTitle;
    if (customTitle && titleTransitionActive_ && customTitle->superview() &&
        customTitle->superview() != titleWrapperView_) {
        auto portal = std::dynamic_pointer_cast<detail::navigationBar::HostedView>(displayedTitle_);
        if (!portal || portal->source() != customTitle) {
            portal = std::make_shared<detail::navigationBar::HostedView>(customTitle);
        }
        representation = portal;
    }
    if (displayedTitle_ != representation) {
        if (displayedTitle_ && displayedTitle_->superview() == titleWrapperView_) {
            displayedTitle_->removeFromSuperview();
        }
        displayedTitle_ = representation;
        if (displayedTitle_) {
            titleWrapperView_->addSubview(displayedTitle_);
        }
    }
    customTitle_ = customTitle;
    const auto &subtitle = item->subtitle();
    const bool hasSubtitle = !subtitle.empty();
    constexpr double unbounded = std::numeric_limits<double>::infinity();
    std::shared_ptr<View> shownTitle;
    double shownTitleWidth = 0;
    double titleHeight = platterHeight;
    if (customTitle_) {
        if (titleLabel_) {
            titleLabel_->setHidden(true);
        }
        const auto desired = customTitle_->sizeThatFits({available, platterHeight});
        shownTitleWidth = std::min(available, desired.width);
        titleHeight = std::min(platterHeight, desired.height);
        shownTitle = displayedTitle_;
    } else {
        updateTitleFont(hasSubtitle);
        const auto label = inlineLargeTitle_ ? inlineLargeTitleLabel_ : titleLabel_;
        label->setHidden(false);
        label->setText(item->title());
        shownTitleWidth = std::min(available, titleWidth);
        if (hasSubtitle) {
            titleHeight =
                std::min(platterHeight, std::ceil(label->sizeThatFits({unbounded, platterHeight}).height));
        }
        shownTitle = label;
    }
    double subtitleWidth = 0;
    double subtitleHeight = 0;
    std::shared_ptr<Label> shownSubtitle;
    if (hasSubtitle) {
        ensureSubtitleLabels();
        shownSubtitle = inlineLargeTitle_ ? inlineLargeSubtitleLabel_ : subtitleLabel_;
        shownSubtitle->setText(subtitle);
        subtitleHeight = titleHeight > 0 ? platterHeight * 0.45 : platterHeight;
        subtitleWidth =
            std::min(available, std::ceil(shownSubtitle->sizeThatFits({unbounded, subtitleHeight}).width));
    }
    const double centerY = rowY + platterHeight / 2;
    const double layoutMidX = (layoutMinX + layoutMaxX) / 2;
    const auto fitsCentered = [&](double width) {
        const double centered = layoutMidX - width / 2;
        return centered >= titleGapMinX && titleGapMaxX >= centered + width;
    };
    const bool centered = !inlineLargeTitle_ && fitsCentered(shownTitleWidth) &&
                          (subtitleWidth <= 0 || fitsCentered(subtitleWidth));
    const auto placedX = [&](double width) {
        const double x = centered ? layoutMidX - width / 2 : titleGapMinX;
        return rtl ? size.width - x - width : x;
    };
    const double titleY =
        subtitleWidth > 0 ? centerY - (titleHeight + subtitleHeight) / 2 : centerY - titleHeight / 2;
    const ipr::Rect titleFrame{placedX(shownTitleWidth), titleY, shownTitleWidth, titleHeight};
    // The title elements leave the hosted views when the width pass leaves them no width. A wrapper that
    // leaves keeps its frame while it fades.
    if (inlineLargeTitle_) {
        updateHostedView(
            hostedTitle_, false, titleLabel_, presentedFrame(hostedTitle_.frame), animateHostedViews
        );
        updateHostedView(hostedInlineLargeTitle_, !titleHidden, shownTitle, titleFrame, animateHostedViews);
    } else {
        updateHostedView(hostedTitle_, !titleHidden, shownTitle, titleFrame, animateHostedViews);
        if (inlineLargeTitleLabel_) {
            updateHostedView(
                hostedInlineLargeTitle_,
                false,
                inlineLargeTitleLabel_,
                presentedFrame(hostedInlineLargeTitle_.frame),
                animateHostedViews
            );
        }
    }
    applyHostedTitle();
    applyHostedInlineLargeTitle();
    if (subtitleLabel_) {
        const bool shown = !titleHidden && subtitleWidth > 0;
        const ipr::Rect subtitleFrame{
            placedX(subtitleWidth), titleY + titleHeight, subtitleWidth, subtitleHeight
        };
        const auto update = [&](HostedWrapper &wrapper, const std::shared_ptr<Label> &label, bool hosted) {
            updateHostedView(
                wrapper,
                hosted,
                label,
                hosted ? subtitleFrame : presentedFrame(wrapper.frame),
                animateHostedViews
            );
        };
        update(hostedSubtitle_, subtitleLabel_, shown && !inlineLargeTitle_);
        update(hostedInlineLargeSubtitle_, inlineLargeSubtitleLabel_, shown && inlineLargeTitle_);
        applyHostedSubtitle(hostedSubtitle_, subtitleLabel_);
        applyHostedSubtitle(hostedInlineLargeSubtitle_, inlineLargeSubtitleLabel_);
    }
}

void NavigationBarContentView::updateHostedView(
    HostedWrapper &wrapper, bool hosted, const std::shared_ptr<View> &view, ipr::Rect frame, bool animated
) {
    const std::array<double, 4> values{frame.origin.x, frame.origin.y, frame.size.width, frame.size.height};
    const bool sameView = wrapper.view.lock() == view;
    wrapper.view = view;
    if (!animated || !sameView) {
        wrapper.alpha.reset(hosted ? 1 : 0);
        for (size_t i = 0; i < values.size(); ++i) {
            wrapper.frame[i].reset(values[i]);
        }
        wrapper.hosted = hosted;
        return;
    }
    const auto [dampingRatio, response] = springParameters(0.416, 0.25);
    if (hosted && !wrapper.hosted) {
        // A new wrapper takes its model frame without animation and fades in from alpha 0.
        for (size_t i = 0; i < values.size(); ++i) {
            wrapper.frame[i].reset(values[i]);
        }
        wrapper.alpha.reset(0);
        wrapper.alpha.setTarget(1, dampingRatio, response);
    } else if (!hosted && wrapper.hosted) {
        // A removed wrapper keeps its frame and fades out.
        wrapper.alpha.setTarget(0, dampingRatio, response);
    } else if (hosted) {
        for (size_t i = 0; i < values.size(); ++i) {
            wrapper.frame[i].setTarget(values[i], dampingRatio, response);
        }
    }
    wrapper.hosted = hosted;
    wrapper.timestamp = -1;
    setNeedsAnimationUpdate();
}

std::optional<bool> NavigationBarContentView::advanceHostedView(HostedWrapper &wrapper, double timestamp) {
    if (!wrapper.alpha.isRunning() &&
        std::none_of(wrapper.frame.begin(), wrapper.frame.end(), [](const auto &value) {
            return value.isRunning();
        })) {
        return std::nullopt;
    }
    const double delta = wrapper.timestamp < 0 ? 0 : std::max(0.0, timestamp - wrapper.timestamp);
    wrapper.timestamp = timestamp;
    const double scale = traitCollection().displayScale > 0 ? traitCollection().displayScale : 1;
    const double pixel = detail::animationKit::settling::scaledFloat(scale);
    bool pending = wrapper.alpha.advance(delta, 0.01 * 0.01);
    for (auto &value : wrapper.frame) {
        pending |= value.advance(delta, pixel);
    }
    if (!pending) {
        wrapper.timestamp = -1;
    }
    return pending;
}

void NavigationBarContentView::applyHostedTitle() {
    // The wrapper of id 0 carries its alpha and frame; the title view fills it.
    titleWrapperView_->setAlpha(std::clamp(hostedTitle_.alpha.presented(), 0.0, 1.0));
    titleWrapperView_->setHidden(!hostedTitle_.hosted && !hostedTitle_.alpha.isRunning());
    const auto frame = presentedFrame(hostedTitle_.frame);
    titleWrapperView_->setFrame(frame);
    if (const auto view = hostedTitle_.view.lock()) {
        view->setFrame({0, 0, frame.size.width, frame.size.height});
    }
}

void NavigationBarContentView::applyHostedInlineLargeTitle() {
    if (!inlineLargeTitleLabel_) {
        return;
    }
    inlineLargeTitleLabel_->setAlpha(std::clamp(hostedInlineLargeTitle_.alpha.presented(), 0.0, 1.0));
    inlineLargeTitleLabel_->setHidden(
        !hostedInlineLargeTitle_.hosted && !hostedInlineLargeTitle_.alpha.isRunning()
    );
    inlineLargeTitleLabel_->setFrame(presentedFrame(hostedInlineLargeTitle_.frame));
}

void NavigationBarContentView::applyHostedSubtitle(
    const HostedWrapper &wrapper, const std::shared_ptr<Label> &label
) {
    if (!label) {
        return;
    }
    label->setAlpha(std::clamp(wrapper.alpha.presented(), 0.0, 1.0));
    label->setHidden(!wrapper.hosted && !wrapper.alpha.isRunning());
    label->setFrame(presentedFrame(wrapper.frame));
}

void NavigationBarContentView::ensureSubtitleLabels() {
    if (subtitleLabel_) {
        return;
    }
    const auto makeLabel = [&](Font font) {
        auto label = std::make_shared<Label>();
        label->setUserInteractionEnabled(false);
        label->setNumberOfLines(1);
        label->setFont(std::move(font));
        label->setAdjustsFontForContentSizeCategory(true);
        label->setTextColor(Color::secondaryLabel());
        label->setTextAlignment(TextAlignment::Center);
        label->setLineBreakMode(LineBreakMode::TruncatingTail);
        label->setHidden(true);
        titleContentView_->addSubview(label);
        return label;
    };
    const auto &traits = titleContentView_->traitCollection();
    // NavigationBarSubtitleView's label: one line, following the text size, its text in the appearance's
    // subtitleTextAttributes: defaultSubtitleFont, UICTFontTextStyleShortCaption1, in
    // defaultSubtitleColor, secondaryLabelColor. UiUi draws the label directly; the subtitle view around
    // it is UIKit's container for a custom subtitle view.
    subtitleLabel_ = makeLabel(Font::preferredFont(FontTextStyle::Caption1, traits).withTightLeading());
    // The inline large subtitle (id 6) takes the large subtitle attributes: defaultLargeSubtitleFont, the
    // second caption at UIFontWeightMedium, in secondaryLabelColor.
    inlineLargeSubtitleLabel_ =
        makeLabel(Font::preferredFont(FontTextStyle::Caption2, traits).withWeight(FontWeight::Medium));
}

void NavigationBarContentView::updateTitleFont(bool hasSubtitle) {
    ensureTitleLabel();
    const auto &traits = titleContentView_->traitCollection();
    const auto apply = [](Label &label, Font font) {
        if (label.font().pointSize() != font.pointSize() || label.font().weight() != font.weight() ||
            label.font().hasTightLeading() != font.hasTightLeading()) {
            label.setFont(std::move(font));
        }
    };
    // The short emphasized subheadline: the subheadline with the tight leading, semibold (UiUi's
    // reading of the emphasized short styles, as the menu's UICTFontTextStyleShortEmphasizedBody).
    apply(
        *titleLabel_,
        hasSubtitle ? Font::preferredFont(FontTextStyle::Subheadline, traits)
                          .withTightLeading()
                          .withWeight(FontWeight::Semibold)
                    : Font::preferredFont(FontTextStyle::Headline, traits)
    );
    // The inline large title takes the large title attributes: defaultLargeTitleFont,
    // UICTFontTextStyleEmphasizedTitle0, or with a subtitle defaultLargeTitleWithSubtitleFont,
    // UICTFontTextStyleEmphasizedTitle2, the emphasized styles taken bold as the large title view's.
    apply(
        *inlineLargeTitleLabel_,
        Font::preferredFont(hasSubtitle ? FontTextStyle::Title2 : FontTextStyle::LargeTitle, traits)
            .withWeight(FontWeight::Bold)
    );
}

void NavigationBarContentView::ensureTitleLabel() {
    if (titleLabel_) {
        return;
    }
    // UINavigationBar's standard title attributes, in labelColor.
    titleLabel_ = std::make_shared<Label>();
    titleLabel_->setUserInteractionEnabled(false);
    titleLabel_->setFont(Font::preferredFont(FontTextStyle::Headline, titleContentView_->traitCollection()));
    titleLabel_->setAdjustsFontForContentSizeCategory(true);
    titleLabel_->setTextAlignment(TextAlignment::Center);
    titleLabel_->setLineBreakMode(LineBreakMode::TruncatingTail);
    titleWrapperView_->addSubview(titleLabel_);
    // The inline large title control: control and content alpha 1, its title shrinking to fit the width
    // down to 0.6.
    inlineLargeTitleLabel_ = std::make_shared<Label>();
    inlineLargeTitleLabel_->setUserInteractionEnabled(false);
    inlineLargeTitleLabel_->setFont(
        Font::preferredFont(FontTextStyle::LargeTitle, titleContentView_->traitCollection())
            .withWeight(FontWeight::Bold)
    );
    inlineLargeTitleLabel_->setAdjustsFontForContentSizeCategory(true);
    inlineLargeTitleLabel_->setAdjustsFontSizeToFitWidth(true);
    inlineLargeTitleLabel_->setMinimumScaleFactor(0.6);
    inlineLargeTitleLabel_->setTextAlignment(TextAlignment::Center);
    inlineLargeTitleLabel_->setLineBreakMode(LineBreakMode::TruncatingTail);
    inlineLargeTitleLabel_->setHidden(true);
    titleContentView_->addSubview(inlineLargeTitleLabel_);
}

void NavigationBarContentView::updateRenderInlineLargeTitle(bool animated) {
    const auto bar = bar_.lock();
    if (!bar || items_.empty()) {
        return;
    }
    const bool inlineLarge =
        detail::navigationBar::largeTitlePresentation(
            items_,
            items_.size() - 1,
            bar->prefersLargeTitles() &&
                traitCollection().verticalSizeClass != UserInterfaceSizeClass::Compact,
            detail::navigationBar::hasSplitViewControllerContextPrimaryColumn(bar->traitCollection())
        ) == detail::navigationBar::LargeTitlePresentation::InlineLarge;
    setRenderInlineLargeTitle(
        inlineLarge && detail::navigationBar::rendersInlineLargeTitle(
                           items_.back()->manualScrollEdgeAppearanceProgress(), bar->managed_
                       ),
        animated
    );
}

void NavigationBarContentView::setRenderInlineLargeTitle(bool render, bool animated) {
    if (render == renderInlineLargeTitle_) {
        return;
    }
    renderInlineLargeTitle_ = render;
    if (animated) {
        shouldAnimateNextLayout_ = true;
    }
    setNeedsLayout();
}

double NavigationBarContentView::navigationTitleWidth(const std::shared_ptr<NavigationItem> &item) {
    constexpr double unbounded = std::numeric_limits<double>::infinity();
    if (const auto custom = item->titleView()) {
        return custom->sizeThatFits({unbounded, 44}).width;
    }
    updateTitleFont(!item->subtitle().empty());
    const auto &label = inlineLargeTitle_ ? inlineLargeTitleLabel_ : titleLabel_;
    if (label->text() != item->title()) {
        label->setText(item->title());
    }
    return std::ceil(label->sizeThatFits({unbounded, 44}).width);
}

void NavigationBarContentView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    if (previous.hasDifferentColorAppearance(traitCollection()) ||
        previous.preferredContentSizeCategory != traitCollection().preferredContentSizeCategory) {
        setNeedsLayout();
    }
}

double NavigationBarContentView::barButtonTitleFontSize() const {
    return Font::preferredFont(FontTextStyle::Body, traitCollection()).pointSize();
}
} // namespace uiui
