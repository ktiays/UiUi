//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/NavigationBar/NavigationBar.h"
#include "Source/Views/NavigationBar/Internal/ContentView.h"
#include "Source/Views/NavigationBar/Internal/PlatterContainerView.h"
#include "Source/Views/NavigationBar/Internal/PlatformGlassInteractionView.h"
#include "Source/Views/NavigationBar/Internal/ButtonTransition.h"
#include "Source/Views/NavigationBar/Internal/ScalePulse.h"
#include "Source/Views/NavigationBar/Internal/TranslationKick.h"
#include "Source/Views/NavigationBar/Internal/FluidSpringProgress.h"
#include "Source/Views/NavigationBar/Internal/GlassContainerResolver.h"
#include "Source/Views/NavigationBar/Internal/GlassItemID.h"
#include "Source/Views/NavigationBar/Internal/ItemButton.h"
#include "Source/Menus/ContextMenu/Internal/ContextMenuView.h"
#include "UiUi/Application/Window.h"
#include <set>
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>
#include <unordered_set>

namespace uiui {
namespace {
// The height of the bar's row of items.
constexpr double rowHeight = 54;

// Bar content follows the text size from Large to Extra Extra Large (Accessibility Medium on visionOS,
// which UiUi does not target), so bar titles never shrink below and never grow past those sizes.
void barsSetAccessibilityLimits(View &view) {
    view.setMinimumContentSizeCategory(ContentSizeCategory::Large);
    view.setMaximumContentSizeCategory(ContentSizeCategory::ExtraExtraLarge);
}
} // namespace

struct NavigationBar::ButtonAnimation {
    using SpringValue = detail::navigationBar::SpringValue;
    using GlassItemID = detail::navigationBar::GlassItemID;

    // One bar item's glass element, keyed by its element ID. Its box keeps the item's own size and springs
    // between frames; its content sits top-leading at the box's origin.
    struct ItemEntry {
        std::array<SpringValue, 2> origin;
        ipr::Size size;
        // The match appearance's amount: 0 shown, 1 hidden. Opacity is 1 − amount and the blur 10 ·
        // amount: UIKit animates amount, opacity and blur between the same ends on one spring.
        SpringValue appearance;
        unsigned section = 0;
        detail::navigationBar::GlassUnionID unionID;
        // Whether the item appears or disappears inside a persisting glass entry rather than with its whole
        // entry. UiUi keys platters by position.
        bool itemLevel = false;
        bool removed = false;
        double scheduledDelay = 0;
        bool scheduled = false;
    };

    struct Platter {
        std::array<SpringValue, 4> frame;
        SpringValue opacity;
        detail::navigationBar::ScalePulse pulse;
        // Unit anchor point about which the scale pulse transforms.
        ipr::Point pulseAnchor{0.5, 0.5};
        detail::navigationBar::TranslationKick kick;
        // Whether the platter appears out of, or disappears into, a neighboring platter rather than
        // materializing in place.
        bool matched = false;
        // Whether the platter appears or disappears on its own; its items then take its opacity.
        bool transitioning = false;
        // Time remaining before the platter starts moving, and whether it then uses the scheduled spring.
        double scheduledDelay = 0;
        bool scheduled = false;
        // How far an interactive transition moved the platter's center from its items' layout.
        SpringValue stretch;
        std::set<GlassItemID> contents;
    };

    std::vector<std::shared_ptr<NavigationBarContentView>> contents;
    std::map<unsigned, Platter> platters;
    std::map<GlassItemID, ItemEntry> items;
    // Tracks completion of the container's latest animated update; removed platters remain until it settles.
    detail::navigationBar::FluidSpringProgress transaction;
    std::shared_ptr<NavigationBarContentView> selected;
    bool animated = false;
    bool interactive = false;
    double timestamp = -1;
};

NavigationBar::NavigationBar() : buttonAnimation_(std::make_unique<ButtonAnimation>()) {}

NavigationBar::~NavigationBar() = default;

std::shared_ptr<NavigationItem> NavigationBar::topItem() const {
    return items_.empty() ? nullptr : items_.back();
}

std::shared_ptr<NavigationItem> NavigationBar::backItem() const {
    return items_.size() < 2 ? nullptr : items_[items_.size() - 2];
}

void NavigationBar::setItems(std::vector<std::shared_ptr<NavigationItem>> items) {
    if (managed_) {
        throw std::logic_error("The navigation controller owns this navigation bar's items");
    }
    setManagedItems(std::move(items), false);
}

void NavigationBar::pushNavigationItem(const std::shared_ptr<NavigationItem> &item) {
    auto next = items_;
    next.push_back(item);

    setItems(std::move(next));
}

std::shared_ptr<NavigationItem> NavigationBar::popNavigationItem() {
    if (managed_) {
        throw std::logic_error("The navigation controller owns this navigation bar's items");
    }
    if (items_.size() < 2) {
        return nullptr;
    }
    auto removed = items_.back();

    auto next = items_;
    next.pop_back();

    setItems(std::move(next));

    return removed;
}

void NavigationBar::setManagedItems(std::vector<std::shared_ptr<NavigationItem>> items, bool transitioning) {
    std::unordered_set<NavigationItem *> unique;
    for (const auto &item : items) {
        if (!item || !unique.insert(item.get()).second) {
            throw std::invalid_argument("Navigation items must be nonnull and unique");
        }
    }
    if (items_ == items) {
        return;
    }
    dismissMenu(false);
    if (outgoingContent_) {
        completeTransition(true);
    }
    auto self = std::static_pointer_cast<NavigationBar>(shared_from_this());

    for (const auto &item : items) {
        item->observe(self);
    }
    previousItems_ = items_;
    if (transitioning && !items_.empty() && !items.empty() && items_.back() != items.back()) {
        transitionPush_ = std::find(items_.begin(), items_.end(), items.back()) == items_.end();
        ensureContent();
        outgoingContent_ = content_;
        outgoingContent_->setUserInteractionEnabled(false);
        content_.reset();
    } else if (content_) {
        content_->titleTransitionView()->removeFromSuperview();
        content_->removeFromSuperview();
        content_.reset();
    }
    items_ = std::move(items);

    transitionProgress_ = outgoingContent_ ? 0 : 1;
    ensureContent();

    if (!outgoingContent_) {
        previousItems_.clear();
    }
    if (!outgoingContent_) {
        selectButtonContent(content_, false);
    }
    setNeedsLayout();
}

void NavigationBar::ensureContent() {
    if (!underGlassContainer_) {
        underGlassContainer_ = std::make_shared<View>();
        underGlassContainer_->layer()->setName("NavigationBarUnderGlassContainer");
        insertSubview(underGlassContainer_, 0);
    }
    if (!platterContainer_) {
        platterContainer_ = std::make_shared<detail::navigationBar::PlatterContainerView>();
        insertSubview(platterContainer_, 1);
    }
    if (!content_ && !items_.empty()) {
        auto self = std::static_pointer_cast<NavigationBar>(shared_from_this());
        content_ = std::make_shared<NavigationBarContentView>(self, items_);
        underGlassContainer_->addSubview(content_->titleTransitionView());
        addSubview(content_);
        barsSetAccessibilityLimits(*content_);
        barsSetAccessibilityLimits(*content_->titleTransitionView());
        buttonAnimation_->contents.push_back(content_);
    }
}

bool NavigationBar::ownsButtonContent(const NavigationBarContentView *content) const {
    return !buttonAnimation_->selected || buttonAnimation_->selected.get() == content;
}

void NavigationBar::selectButtonContent(
    const std::shared_ptr<NavigationBarContentView> &content, bool animated
) {
    auto &state = *buttonAnimation_;
    state.selected = content;
    state.animated = animated;
    setNeedsLayout();
    setNeedsAnimationUpdate();
}

void NavigationBar::beginButtonTransition(bool interactive, bool animated) {
    updateButtonInteraction(interactive);
    selectButtonContent(interactive ? outgoingContent_ : content_, !interactive && animated);
}

void NavigationBar::updateButtonInteraction(bool interactive) {
    buttonAnimation_->interactive = interactive;
    for (const auto &content : buttonAnimation_->contents) {
        content->setItemContentClipped(interactive);
    }
}

void NavigationBar::endButtonInteraction(bool cancelled) {
    updateButtonInteraction(false);
    selectButtonContent(cancelled ? outgoingContent_ : content_, true);
}

namespace {
// Computes the appearance scale for a group at visibility `shown`: 1 + (1 - shown) * (s - 1).
// A materializing group starts up to 1.2x taller and at most 16 points wider when hidden; a group
// merging with a neighbor scales toward 0.2x.
ipr::Point appearanceScale(double shown, double width, bool matched) {
    const double hidden = 1 - shown;
    if (matched) {
        return {1 + (0.2 - 1) * hidden, 1 + (0.2 - 1) * hidden};
    }
    const double horizontal = width > 0 ? std::min(1.2, (width + 16) / width) : 1.2;
    return {1 + (horizontal - 1) * hidden, 1 + 0.2 * hidden};
}

// The platter transform: the pulse about the platter's transition anchor, times the appearance scale about
// its centre, moved by the translation kick.
ipr::Transform3D platterTransform(
    const detail::navigationBar::ScalePulse &pulse,
    ipr::Point anchor,
    ipr::Size size,
    ipr::Point appearance,
    ipr::Point kick
) {
    const double pulseX = pulse.scale(0, size.width);
    const double pulseY = pulse.scale(1, size.height);
    ipr::Transform3D transform;
    transform.m11 = pulseX * appearance.x;
    transform.m22 = pulseY * appearance.y;
    // Scaling about the anchor instead of the centre keeps the anchored edges in place.
    transform.m41 = (0.5 - anchor.x) * size.width * (pulseX - 1) + kick.x;
    transform.m42 = (0.5 - anchor.y) * size.height * (pulseY - 1) + kick.y;
    return transform;
}

double area(const ipr::Rect &rect) {
    return std::max(0.0, rect.size.width) * std::max(0.0, rect.size.height);
}

ipr::Rect unionRect(const ipr::Rect &a, const ipr::Rect &b) {
    const double minX = std::min(a.origin.x, b.origin.x);
    const double minY = std::min(a.origin.y, b.origin.y);
    const double maxX = std::max(a.origin.x + a.size.width, b.origin.x + b.size.width);
    const double maxY = std::max(a.origin.y + a.size.height, b.origin.y + b.size.height);
    return {minX, minY, maxX - minX, maxY - minY};
}

int transitionGroupIdentifier(unsigned key) {
    return key < 200 ? 0 : 2;
}

// The partner of a platter of one bar among another bar's platters: the platters of the same transition
// group, and of the same transition identifier, which UiUi's sections do not set; without one, the platter
// whose centre is horizontally nearest.
std::optional<unsigned>
interactivePartner(unsigned key, const ipr::Rect &frame, const std::map<unsigned, ipr::Rect> &candidates) {
    std::optional<unsigned> partner;
    double nearest = std::numeric_limits<double>::infinity();
    const double midX = frame.origin.x + frame.size.width / 2;
    for (const auto &[candidate, candidateFrame] : candidates) {
        if (transitionGroupIdentifier(candidate) != transitionGroupIdentifier(key)) {
            continue;
        }
        const double distance = std::abs(candidateFrame.origin.x + candidateFrame.size.width / 2 - midX);
        if (distance < nearest) {
            nearest = distance;
            partner = candidate;
        }
    }
    return partner;
}
} // namespace

bool NavigationBar::advanceAnimations(double timestamp) {
    auto &state = *buttonAnimation_;
    const double delta = state.timestamp < 0 ? 0 : std::max(0.0, timestamp - state.timestamp);
    state.timestamp = timestamp;
    const double duration = state.interactive ? 0.2 : 0.416;
    const Spring geometry(duration, state.interactive ? 0 : 0.25);
    // A scheduled element starts when its timer fires in a transaction with Animation.default and no
    // toolbar override, which GlassContainerResolvedTransaction.updateValue resolves to
    // TransitionSettings' default spring, 0.5 s with a 0.3 bounce.
    const Spring scheduledSpring(0.5, 0.3);
    bool pending = state.transaction.advance(delta);
    bool scheduling = false;
    // The step an element advances by this frame: nothing while its scheduled delay runs, then the
    // remainder of the frame on the scheduled animation, which restarts the container's transaction.
    const auto scheduledStep = [&](double &scheduledDelay, bool &scheduled) {
        if (scheduledDelay <= 0) {
            return delta;
        }
        scheduledDelay -= delta;
        if (scheduledDelay > 0) {
            scheduling = true;
            return 0.0;
        }
        const double step = -scheduledDelay;
        scheduledDelay = 0;
        scheduled = true;
        state.transaction = detail::navigationBar::FluidSpringProgress(
            scheduledSpring.response(), scheduledSpring.dampingRatio()
        );
        state.transaction.advance(step);
        return step;
    };
    for (auto &[key, animation] : state.platters) {
        const double step = scheduledStep(animation.scheduledDelay, animation.scheduled);
        const Spring &spring = animation.scheduled ? scheduledSpring : geometry;
        if (step > 0) {
            for (auto &value : animation.frame) {
                pending |= value.advance(spring, step);
            }
            pending |= animation.opacity.advance(spring, step);
        }
        pending |= animation.pulse.advance(delta);
        pending |= animation.kick.advance(delta);
        pending |= animation.stretch.advance(geometry, delta);
        if (animation.opacity.target == 1 && animation.opacity.value == 1 && animation.scheduledDelay <= 0) {
            animation.transitioning = false;
            animation.scheduled = false;
        }
    }
    for (auto &[id, entry] : state.items) {
        const double step = scheduledStep(entry.scheduledDelay, entry.scheduled);
        const Spring &spring = entry.scheduled ? scheduledSpring : geometry;
        if (step > 0) {
            for (auto &value : entry.origin) {
                pending |= value.advance(spring, step);
            }
            pending |= entry.appearance.advance(spring, step);
        }
    }
    pending |= scheduling;
    const bool settled = !state.transaction.isRunning() && !scheduling;
    // A removed element stays until the container's animations complete.
    if (settled) {
        std::erase_if(state.items, [](const auto &entry) { return entry.second.removed; });
        for (const auto &content : state.contents) {
            content->dropRetiredItems();
        }
    }
    // A content view that is no longer shown leaves with the elements it holds.
    for (auto it = state.contents.begin(); it != state.contents.end();) {
        const auto &view = *it;
        if (settled && view != content_ && view != outgoingContent_ && view != state.selected) {
            view->removeButtonGroups();
            view->removeFromSuperview();
            it = state.contents.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = state.platters.begin(); it != state.platters.end();) {
        auto &animation = it->second;
        auto platter = platters_.at(it->first);
        if (animation.opacity.target == 0 && settled) {
            for (const auto &content : state.contents) {
                if (const auto group = content->platterContentView(it->first);
                    group && group->superview() == platter) {
                    group->removeFromSuperview();
                }
            }
            platter->removeFromSuperview();
            platters_.erase(it->first);
            it = state.platters.erase(it);
        } else {
            const ipr::Size size{
                std::max(0.0, animation.frame[2].value), std::max(0.0, animation.frame[3].value)
            };
            platter->setBounds({0, 0, size.width, size.height});
            platter->setCenter(
                {animation.frame[0].value + size.width / 2, animation.frame[1].value + size.height / 2}
            );
            platter->setAlpha(std::clamp(animation.opacity.value, 0.0, 1.0));
            const auto appearance = appearanceScale(animation.opacity.value, size.width, animation.matched);
            platter->setTransform(platterTransform(
                animation.pulse, animation.pulseAnchor, size, appearance, animation.kick.translation()
            ));
            updatePlatterContentTransform(it->first);
            ++it;
        }
    }
    updateItemPresentations();
    updatePlatterGlass();
    if (!pending) {
        state.timestamp = -1;
        state.animated = false;
    }
    return pending;
}

void NavigationBar::setTransitionProgress(double progress) {
    transitionProgress_ = progress;

    setNeedsLayout();
}

void NavigationBar::completeTransition(bool completed) {
    if (outgoingContent_ && buttonAnimation_->selected != (completed ? content_ : outgoingContent_)) {
        selectButtonContent(completed ? content_ : outgoingContent_, true);
    }
    if (outgoingContent_) {
        if (completed) {
            outgoingContent_->titleTransitionView()->removeFromSuperview();
            // Button content may finish its own spring after the page transition.
        } else {
            if (content_) {
                content_->titleTransitionView()->removeFromSuperview();
                // Retain the disappearing buttons until their independent animation finishes.
            }
            content_ = outgoingContent_;
            items_ = previousItems_;
        }
        outgoingContent_.reset();
    }
    previousItems_.clear();

    transitionProgress_ = 1;
    if (content_) {
        content_->setUserInteractionEnabled(true);
    }
    setNeedsLayout();
    setNeedsAnimationUpdate();
}

void NavigationBar::layoutSubviews() {
    ensureContent();
    underGlassContainer_->setFrame(bounds());

    // Items stay in the top row; a large title row below it is laid out by the navigation controller.
    const auto size = bounds().size;
    const ipr::Rect row{0, 0, size.width, std::min(size.height, rowHeight)};
    for (const auto &content : buttonAnimation_->contents) {
        content->setFrame(row);
        content->setUserInteractionEnabled(content == content_ && !outgoingContent_);
        content->setNeedsLayout();
    }
    // The top item's title follows the large title; an outgoing item keeps the state it had.
    if (content_) {
        content_->setInlineTitleHidden(inlineTitleHidden_);
    }
    if (outgoingContent_) {
        outgoingContent_->setTitleTransition(true, transitionPush_, false, transitionProgress_);
    }
    if (content_) {
        content_->setTitleTransition(bool(outgoingContent_), transitionPush_, true, transitionProgress_);
    }
    layoutPlatters();
}

void NavigationBar::layoutPlatters() {
    using namespace detail::navigationBar;
    platterContainer_->setFrame(bounds());
    for (const auto &content : buttonAnimation_->contents) {
        content->layoutIfNeeded();
    }
    auto &state = *buttonAnimation_;
    const std::map<unsigned, ipr::Rect> empty;
    const auto &layout = state.selected ? state.selected->platterFrames() : empty;
    // The glass container spans the navigation bar row.
    const ipr::Size containerSize{bounds().size.width, std::min(bounds().size.height, rowHeight)};
    // While a transition is interactive, the bar shows the source's platters, each moved toward the union
    // of the destination platters that partner with it by half the transition's progress. The platter's
    // items follow its centre.
    auto current = layout;
    const bool stretching =
        state.interactive && outgoingContent_ && content_ && state.selected == outgoingContent_;
    if (stretching) {
        const auto &destination = content_->platterFrames();
        const double fraction = std::clamp(transitionProgress_, 0.0, 1.0) * 0.5;
        for (auto &[key, frame] : current) {
            std::optional<ipr::Rect> target;
            for (const auto &[otherKey, otherFrame] : destination) {
                if (interactivePartner(otherKey, otherFrame, layout) == key) {
                    target = target ? unionRect(*target, otherFrame) : otherFrame;
                }
            }
            if (target) {
                frame = {
                    frame.origin.x + (target->origin.x - frame.origin.x) * fraction,
                    frame.origin.y + (target->origin.y - frame.origin.y) * fraction,
                    frame.size.width + (target->size.width - frame.size.width) * fraction,
                    frame.size.height + (target->size.height - frame.size.height) * fraction
                };
            }
        }
    }
    // Resolve transitions between old and new platters: a removed platter merges into its nearest remaining
    // neighbor, an inserted one grows out of its nearest old neighbor, and matched entries configure scale
    // pulses, kicks, and delays. Platters keep identity by position and items by element ID.
    std::map<unsigned, ipr::Rect> previous;
    for (const auto &[key, animation] : state.platters) {
        if (animation.opacity.target == 1) {
            previous[key] = {
                animation.frame[0].target,
                animation.frame[1].target,
                animation.frame[2].target,
                animation.frame[3].target
            };
        }
    }
    // The resolver's maximum match distance is the container's spacing, the CASDFLayer smoothness: 12, the
    // spacing UiUi lays platters out with.
    constexpr double maxMatchDistance = 12;
    const double pixelScale = window() ? window()->traitCollection().displayScale : 0;
    bool changed = false;
    // The matched source pulses about its transition anchor; its content blurs when the two shapes' areas
    // differ by less than a factor of 3.
    const auto blursContent = [](const ipr::Rect &a, const ipr::Rect &b) {
        const double larger = std::max(area(a), area(b));
        const double smaller = std::min(area(a), area(b));
        return larger == 0 || smaller == 0 || larger / smaller < 3;
    };
    // One pulse per platter and update: the first request wins.
    std::set<unsigned> pulsed;
    const auto startPulse = [&](unsigned key, ipr::Point anchor, bool blur) {
        if (!pulsed.insert(key).second) {
            return;
        }
        auto &platter = state.platters[key];
        platter.pulseAnchor = anchor;
        platter.pulse.start(blur);
    };

    // The items, by element ID: the destination's layout and the previous update's model.
    std::map<GlassItemID, const NavigationBarContentView::ItemLayout *> layoutItems;
    if (state.selected) {
        for (const auto &item : state.selected->itemLayouts()) {
            if (!item.retired) {
                layoutItems[item.id] = &item;
            }
        }
    }
    std::map<GlassItemID, ipr::Rect> previousItems;
    std::map<GlassItemID, ipr::Rect> currentItems;
    for (const auto &[id, entry] : state.items) {
        if (!entry.removed) {
            previousItems[id] = {
                entry.origin[0].target, entry.origin[1].target, entry.size.width, entry.size.height
            };
        }
    }
    for (const auto &[id, item] : layoutItems) {
        currentItems[id] = item->box;
    }
    const auto rectOrigin = [](const ipr::Rect &rect) { return ipr::Point{rect.origin.x, rect.origin.y}; };
    // Removed items. Inside a platter that stays, the item alone disappears into its source (the nearest
    // new element): its box springs to the source's origin and its appearance to amount 1. A platter that
    // leaves takes its items with it.
    for (auto &[id, entry] : state.items) {
        if (entry.removed || currentItems.contains(id)) {
            continue;
        }
        entry.removed = true;
        entry.scheduled = false;
        entry.scheduledDelay = 0;
        if (!state.animated) {
            continue;
        }
        changed = true;
        entry.itemLevel = current.contains(entry.section) && previous.contains(entry.section);
        if (!entry.itemLevel) {
            continue;
        }
        const ipr::Rect frame = previousItems.at(id);
        entry.appearance.target = 1;
        const auto source =
            sourceElement(id, frame, currentItems, previousItems, maxMatchDistance, pixelScale);
        if (!source) {
            continue;
        }
        const auto &target = currentItems.at(*source);
        entry.origin[0].target = target.origin.x;
        entry.origin[1].target = target.origin.y;
        const bool sourceChanges = !previousItems.contains(*source);
        if (!sourceChanges) {
            const auto *sourceLayout = layoutItems.at(*source);
            startPulse(
                sourceLayout->section,
                transitionAnchor(target, containerSize),
                sourceLayout->unionID != entry.unionID && blursContent(frame, target)
            );
        }
        const auto result = geometryResult(target, frame, pixelScale);
        if (const auto delay = resolvedScheduledDelay(result, true, sourceChanges, containerSize)) {
            entry.scheduledDelay = *delay;
        }
    }
    // Inserted and kept items. An item inserted into a platter that stays grows out of its source (the
    // nearest old element), from amount 1.
    std::map<unsigned, ipr::Point> kicks;
    for (const auto &[id, item] : layoutItems) {
        auto found = state.items.find(id);
        const bool inserted = found == state.items.end() || found->second.removed;
        auto &entry = state.items[id];
        const bool wasRemoved = found != state.items.end() && found->second.removed;
        entry.section = item->section;
        entry.unionID = item->unionID;
        entry.size = item->box.size;
        entry.removed = false;
        // An unchanged element list adds no transaction: only a new target counts.
        const bool moved = std::abs(entry.origin[0].target - item->box.origin.x) > 1e-6 ||
                           std::abs(entry.origin[1].target - item->box.origin.y) > 1e-6;
        entry.origin[0].target = item->box.origin.x;
        entry.origin[1].target = item->box.origin.y;
        if (!state.animated) {
            entry.origin[0].reset(item->box.origin.x);
            entry.origin[1].reset(item->box.origin.y);
            entry.appearance.reset(0);
            entry.itemLevel = false;
            entry.scheduled = false;
            entry.scheduledDelay = 0;
            continue;
        }
        if (!inserted) {
            changed |= moved;
            continue;
        }
        changed = true;
        entry.scheduled = false;
        entry.scheduledDelay = 0;
        entry.appearance.target = 0;
        entry.itemLevel = current.contains(item->section) && previous.contains(item->section);
        if (wasRemoved) {
            // An element that returns before its removal completed animates back from where it is.
            continue;
        }
        entry.origin[0].reset(item->box.origin.x);
        entry.origin[1].reset(item->box.origin.y);
        if (!entry.itemLevel) {
            entry.appearance.reset(0);
            continue;
        }
        // SpringValue::reset also moves the target, so the targets are set again after each start.
        entry.appearance.reset(1);
        entry.appearance.target = 0;
        const auto source =
            sourceElement(id, item->box, previousItems, currentItems, maxMatchDistance, pixelScale);
        if (!source) {
            continue;
        }
        const auto &start = previousItems.at(*source);
        entry.origin[0].reset(start.origin.x);
        entry.origin[1].reset(start.origin.y);
        entry.origin[0].target = item->box.origin.x;
        entry.origin[1].target = item->box.origin.y;
        const bool sourceChanges = !currentItems.contains(*source);
        const auto result = geometryResult(start, item->box, pixelScale);
        if (!sourceChanges) {
            // The source stays, so the destination lays it out too: its platter and union are the new ones.
            const auto *sourceLayout = layoutItems.at(*source);
            const unsigned sourceSection = sourceLayout->section;
            const bool otherUnion = sourceLayout->unionID != item->unionID;
            startPulse(
                sourceSection,
                transitionAnchor(start, containerSize),
                otherUnion && blursContent(start, item->box)
            );
            // Apply the translation kick to an insertion source along the offset between disjoint shapes.
            if (result.offset) {
                kicks[sourceSection] = *result.offset;
                kicks[item->section] = *result.offset;
            }
        }
        if (const auto delay = resolvedScheduledDelay(result, false, sourceChanges, containerSize)) {
            entry.scheduledDelay = *delay;
        }
    }
    if (!state.animated) {
        std::erase_if(state.items, [](const auto &entry) { return entry.second.removed; });
        for (const auto &content : state.contents) {
            content->dropRetiredItems();
        }
    }
    // The element IDs of each destination platter, for canMatchEntry and the changed-platter pulse.
    std::map<unsigned, std::set<GlassItemID>> platterItems;
    for (const auto &[id, item] : layoutItems) {
        platterItems[item->section].insert(id);
    }

    for (auto &[key, animation] : state.platters) {
        if (current.contains(key)) {
            continue;
        }
        if (animation.opacity.target == 1 && state.animated) {
            changed = true;
            animation.transitioning = true;
            animation.scheduled = false;
            animation.scheduledDelay = 0;
            // CanMatchEntry: only a platter none of whose items stay in another one.
            const bool itemsRemain =
                std::any_of(animation.contents.begin(), animation.contents.end(), [&](const GlassItemID &id) {
                    return currentItems.contains(id);
                });
            const auto frame = previous.at(key);
            const auto source =
                itemsRemain ? std::nullopt
                            : sourceElement(key, frame, current, previous, maxMatchDistance, pixelScale);
            if (source) {
                const auto &target = current.at(*source);
                const std::array<double, 4> values{
                    target.origin.x, target.origin.y, target.size.width, target.size.height
                };
                for (size_t i = 0; i < values.size(); ++i) {
                    animation.frame[i].target = values[i];
                }
                animation.matched = true;
                startPulse(*source, transitionAnchor(target, containerSize), blursContent(frame, target));
                // A removed platter whose source is itself inserted waits the minimum delay.
                const auto result = geometryResult(target, frame, pixelScale);
                if (const auto delay =
                        resolvedScheduledDelay(result, true, !previous.contains(*source), containerSize)) {
                    animation.scheduledDelay = *delay;
                }
            } else {
                animation.matched = false;
            }
        }
        animation.opacity.target = 0;
    }
    for (const auto &[key, frame] : current) {
        auto &platter = platters_[key];
        const bool created = !platter;
        if (created) {
            platter = std::make_shared<PlatformGlassInteractionView>();
            platterContainer_->addSubview(platter);
            const auto weak = std::weak_ptr(std::static_pointer_cast<NavigationBar>(shared_from_this()));
            platter->configureFlex(weak, [weak, key] {
                if (auto bar = weak.lock()) {
                    bar->updatePlatterContentTransform(key);
                    bar->updatePlatterGlass();
                }
            });
        }
        auto &animation = state.platters[key];
        const auto &contents = platterItems[key];
        if (!created && state.animated && animation.contents != contents) {
            // PostProcess.adjustTransitionState: a changed platter pulses about its centre without
            // blurring its content.
            changed = true;
            startPulse(key, {0.5, 0.5}, false);
        }
        if (const auto kick = kicks.find(key); kick != kicks.end() && state.animated) {
            animation.kick.start(kick->second);
        }
        // An inserted platter grows out of its nearest old neighbour when it has one.
        std::optional<unsigned> insertionSource;
        if (!previous.contains(key) && state.animated) {
            changed = true;
            animation.transitioning = true;
            animation.scheduled = false;
            animation.scheduledDelay = 0;
            insertionSource = sourceElement(key, frame, previous, current, maxMatchDistance, pixelScale);
        }
        animation.contents = contents;
        if (!state.animated) {
            animation.pulse.reset();
            animation.kick.reset();
            animation.transitioning = false;
            animation.scheduled = false;
            animation.scheduledDelay = 0;
        }
        const std::array<double, 4> target{
            frame.origin.x, frame.origin.y, frame.size.width, frame.size.height
        };
        for (size_t i = 0; i < target.size(); ++i) {
            if (std::abs(animation.frame[i].target - target[i]) > 1e-6) {
                changed = true;
            }
            animation.frame[i].target = target[i];
            if (created || !state.animated) {
                animation.frame[i].reset(target[i]);
            }
        }
        const auto &itemFrame = layout.at(key);
        animation.stretch.target =
            stretching ? frame.origin.x + frame.size.width / 2 - itemFrame.origin.x - itemFrame.size.width / 2
                       : 0;
        if (!state.animated) {
            animation.stretch.reset(animation.stretch.target);
        }
        if (insertionSource) {
            // It starts on the neighbour's geometry at 0.2 of its size and springs to its own.
            const auto &source = previous.at(*insertionSource);
            const std::array<double, 4> start{
                source.origin.x, source.origin.y, source.size.width, source.size.height
            };
            for (size_t i = 0; i < start.size(); ++i) {
                animation.frame[i].value = start[i];
                animation.frame[i].velocity = 0;
            }
            animation.matched = true;
            animation.opacity.value = std::min(animation.opacity.value, 0.0);
            // Both the source and the inserted platter pulse about the source's transition anchor;
            // only the source's content blurs.
            const auto anchor = transitionAnchor(source, containerSize);
            startPulse(*insertionSource, anchor, blursContent(source, frame));
            startPulse(key, anchor, false);
            // Disjoint shapes kick both platters apart along the offset between their centres, and the
            // inserted platter waits unless its source leaves.
            const auto result = geometryResult(source, frame, pixelScale);
            if (result.offset) {
                state.platters[*insertionSource].kick.start(*result.offset);
                animation.kick.start(*result.offset);
            }
            if (const auto delay = resolvedScheduledDelay(
                    result, false, !current.contains(*insertionSource), containerSize
                )) {
                animation.scheduledDelay = *delay;
            }
        } else if (created) {
            animation.matched = false;
        }
        animation.opacity.target = 1;
        if (created) {
            animation.opacity.value = state.animated ? 0 : 1;
        }
        const ipr::Size size{
            std::max(0.0, animation.frame[2].value), std::max(0.0, animation.frame[3].value)
        };
        platter->setBounds({0, 0, size.width, size.height});
        platter->setCenter(
            {animation.frame[0].value + size.width / 2, animation.frame[1].value + size.height / 2}
        );
        if (!state.animated) {
            platter->setTransform({});
        } else if (created) {
            // A new group starts transparent, enlarged or on its neighbour at 0.2 of its size, and
            // springs to its size and opacity.
            const auto appearance = appearanceScale(animation.opacity.value, size.width, animation.matched);
            platter->setTransform(platterTransform(
                animation.pulse, animation.pulseAnchor, size, appearance, animation.kick.translation()
            ));
        }
        platter->setAlpha(animation.opacity.value);
    }
    if (!state.animated) {
        for (auto &[key, animation] : state.platters) {
            animation.opacity.reset(animation.opacity.target);
            platters_.at(key)->setAlpha(animation.opacity.value);
        }
    } else if (changed) {
        // Every animated update adds the transaction's animations to the container.
        const double duration = state.interactive ? 0.2 : 0.416;
        state.transaction = FluidSpringProgress(duration, state.interactive ? 1 : 0.75);
    }
    for (const auto &[key, platter] : platters_) {
        updatePlatterContentTransform(key);
    }
    updateItemPresentations();
    updatePlatterGlass();
    setNeedsAnimationUpdate();
}

void NavigationBar::updatePlatterContentTransform(unsigned key) {
    const auto found = platters_.find(key);
    if (found == platters_.end()) {
        return;
    }
    const auto &platter = found->second;
    const auto &animation = buttonAnimation_->platters.at(key);
    // The platter's glass interaction view hosts its items, so they take its geometry, pulse, kick, flex
    // and appearance scale with it. The groups lay their items out in the bar row's coordinates, placed so
    // that the row maps onto the platter's frame; an interactive stretch moves them with the platter's
    // centre.
    const double originX = animation.frame[0].value;
    const double originY = animation.frame[1].value;
    const auto appearance = animation.transitioning
                                ? std::optional<double>(std::clamp(animation.opacity.value, 0.0, 1.0))
                                : std::nullopt;
    for (const auto &content : buttonAnimation_->contents) {
        const auto group = content->platterContentView(key);
        if (!group) {
            continue;
        }
        if (group->superview() != platter) {
            platter->insertSubview(group, 0);
        }
        const auto size = content->bounds().size;
        group->setFrame({animation.stretch.value - originX, -originY, size.width, size.height});
        group->setUserInteractionEnabled(content == content_ && !outgoingContent_);
        content->setPlatterPresentation(key, animation.pulse.blurRadius(), appearance);
    }
}

void NavigationBar::updateItemPresentations() {
    using Presentation = NavigationBarContentView::ItemPresentation;
    auto &state = *buttonAnimation_;
    std::map<detail::navigationBar::GlassItemID, const NavigationBarContentView *> owners;
    if (state.selected) {
        for (const auto &item : state.selected->itemLayouts()) {
            if (!item.retired) {
                owners[item.id] = state.selected.get();
            }
        }
    }
    for (auto it = state.contents.rbegin(); it != state.contents.rend(); ++it) {
        for (const auto &item : (*it)->itemLayouts()) {
            owners.emplace(item.id, it->get());
        }
    }
    for (const auto &content : state.contents) {
        for (const auto &item : content->itemLayouts()) {
            const auto entry = state.items.find(item.id);
            Presentation presentation{item.box.origin, 0};
            if (entry != state.items.end() && owners[item.id] == content.get()) {
                const auto &value = entry->second;
                presentation.boxOrigin = {value.origin[0].value, value.origin[1].value};
                // An item that appears or disappears with its whole platter rides the platter's glass,
                // keeping its offset from the platter's origin.
                const auto platter = state.platters.find(item.section);
                if (!value.itemLevel && platter != state.platters.end() && platter->second.transitioning) {
                    presentation.boxOrigin = {
                        platter->second.frame[0].value + item.box.origin.x - item.sectionFrame.origin.x,
                        platter->second.frame[1].value + item.box.origin.y - item.sectionFrame.origin.y
                    };
                }
                if (value.itemLevel) {
                    // Matched item fade: scale toward 0.2 and blur up to radius 10 about the item's center.
                    const double amount = value.appearance.value;
                    presentation.opacity = std::clamp(1 - amount, 0.0, 1.0);
                    presentation.scale = 1 + amount * (0.2 - 1);
                    presentation.blurRadius = 10 * std::clamp(amount, 0.0, 1.0);
                } else {
                    presentation.opacity = 1;
                }
            }
            content->setItemPresentation(item.id, presentation);
        }
    }
}

void NavigationBar::navigationItemUpdatedLeftBarButtonItems(const NavigationItem &item, bool animated) {
    if (!outgoingContent_ && topItem().get() == &item) {
        updateContentForTopItem(animated);
    }
}

void NavigationBar::navigationItemUpdatedRightBarButtonItems(const NavigationItem &item, bool animated) {
    if (!outgoingContent_ && topItem().get() == &item) {
        updateContentForTopItem(animated);
    }
}

void NavigationBar::navigationItemUpdatedScrollEdgeProgress(const NavigationItem &item, bool interactive) {
    if (!outgoingContent_ && content_ && topItem().get() == &item) {
        content_->updateRenderInlineLargeTitle(interactive);
    }
}

void NavigationBar::updateContentForTopItem(bool animated) {
    buttonAnimation_->animated = animated;
    if (content_) {
        content_->setShouldAnimateNextLayout(animated);
        content_->setNeedsLayout();
    }
    setNeedsLayout();
    setNeedsAnimationUpdate();
}

std::shared_ptr<View> NavigationBar::glassInteractionView(unsigned key) const {
    const auto found = platters_.find(key);
    return found == platters_.end() ? nullptr : found->second;
}

std::shared_ptr<View> NavigationBar::glassInteractionHostView() const {
    return platterContainer_;
}

void NavigationBar::updatePlatterGlass() {
    if (!platterContainer_) {
        return;
    }
    // Each platter is one SDF element of the container's glass, matching its presented geometry with
    // appearance scale, pulse, kick, and flex applied. Merging or growing platters keep full opacity while
    // their content fades; standalone platters fade together with their glass. A presented menu hides its
    // group's glass.
    std::vector<detail::glass::GlassShape> shapes;
    std::vector<detail::navigationBar::PlatterContainerView::FadingPlatter> fading;
    for (const auto &[key, platter] : platters_) {
        if (menuGlassHiddenGroups_.contains(key)) {
            continue;
        }
        const auto size = platter->bounds().size;
        const auto origin = platter->convertDrawnPointToView({0, 0}, platterContainer_);
        const auto corner = platter->convertDrawnPointToView({size.width, size.height}, platterContainer_);
        if (!origin || !corner) {
            continue;
        }
        const ipr::Rect rect{
            std::min(origin->x, corner->x),
            std::min(origin->y, corner->y),
            std::abs(corner->x - origin->x),
            std::abs(corner->y - origin->y)
        };
        const detail::glass::GlassShape shape{rect, std::min(rect.size.height / 2, rect.size.width)};
        const auto animation = buttonAnimation_->platters.find(key);
        if (animation != buttonAnimation_->platters.end() && animation->second.transitioning &&
            !animation->second.matched) {
            const double opacity = std::clamp(animation->second.opacity.value, 0.0, 1.0);
            if (opacity > 0) {
                fading.push_back({shape, opacity, size});
            }
            continue;
        }
        shapes.push_back(shape);
    }
    // The glass resolves for the platters' laid-out size (every platter is one bar row high).
    ipr::Size materialSize;
    if (const auto &selected = buttonAnimation_->selected) {
        std::optional<ipr::Rect> resting;
        for (const auto &[key, frame] : selected->platterFrames()) {
            resting = resting ? unionRect(*resting, frame) : frame;
        }
        if (resting) {
            materialSize = resting->size;
        }
    }
    platterContainer_->setPlatterShapes(std::move(shapes), materialSize, std::move(fading));
}

bool NavigationBar::presentBackMenu(const std::shared_ptr<View> &view) {
    // The provider of the back item's uncached deferred menu element: the items below the top one, nearest
    // first; the walk stops after an item that hides its back button or replaces it with left items. Rows
    // have no images and one title line.
    if (items_.size() < 2) {
        return false;
    }
    const auto weak = std::weak_ptr(std::static_pointer_cast<NavigationBar>(shared_from_this()));
    std::vector<std::shared_ptr<MenuElement>> rows;
    for (size_t index = items_.size() - 1; index-- > 0;) {
        const auto &entry = items_[index];
        const auto weakItem = std::weak_ptr(entry);
        rows.push_back(Action::create(entry->backMenuTitle(), [weak, weakItem](Action &) {
            const auto bar = weak.lock();
            const auto target = weakItem.lock();
            if (bar && target && bar->popToItemAction_) {
                bar->popToItemAction_(target);
            }
        }));
        if (entry->hidesBackButton() ||
            (!entry->leftBarButtonItems().empty() && !entry->leftItemsSupplementBackButton())) {
            break;
        }
    }
    auto menu = Menu::create(std::move(rows));
    menu->setMaximumNumberOfTitleLines(1);
    if (!backMenuItem_) {
        backMenuItem_ = std::make_shared<BarButtonItem>();
    }
    backMenuItem_->setMenu(menu);
    return presentMenu(backMenuItem_, view, true);
}

bool NavigationBar::presentMenu(
    const std::shared_ptr<BarButtonItem> &item, const std::shared_ptr<View> &view, bool backButton
) {
    const auto window = this->window();
    const auto menu = item->menu();
    if (!window || !menu || !item->isEnabled() || outgoingContent_ || !content_) {
        return false;
    }
    const auto bindMenuUpdates = [&](const std::shared_ptr<detail::contextMenu::ContextMenuView> &target) {
        if (backButton) {
            return;
        }
        const auto weakTarget = std::weak_ptr(target);
        item->observeMenu(target, [weakTarget](const std::shared_ptr<Menu> &updated) {
            const auto active = weakTarget.lock();
            if (!active || active->isDismissing()) {
                return;
            }
            if (updated) {
                active->replaceMenu(updated);
            } else {
                active->dismiss(detail::contextMenu::DismissalReason::Programmatic, true);
            }
        });
    };
    if (auto current = menuView_.lock()) {
        if (!current->isDismissing()) {
            return false;
        }
        // Touching the item again while its menu shrinks back grows it again from there.
        if (current->sourceItem() == view && current->resumePresentation(menu)) {
            bindMenuUpdates(current);
            if (const auto button = std::dynamic_pointer_cast<detail::navigationBar::ItemButton>(view)) {
                button->setHoldsMenuPresentation(true);
            }
            return true;
        }
        current->dismiss(detail::contextMenu::DismissalReason::Programmatic, false);
    }
    const auto self = std::static_pointer_cast<NavigationBar>(shared_from_this());
    const auto toWindow = [&](const std::shared_ptr<View> &from, ipr::Rect rect) {
        const auto origin = from->convertPointToView(rect.origin, window);
        const auto corner = from->convertPointToView(
            {rect.origin.x + rect.size.width, rect.origin.y + rect.size.height}, window
        );
        if (!origin || !corner) {
            return rect;
        }
        return ipr::Rect{origin->x, origin->y, corner->x - origin->x, corner->y - origin->y};
    };
    detail::contextMenu::ContextMenuSource source;
    // The pivot is the bar button's bounds; UIKit's back button is its whole platter.
    source.itemRect = toWindow(view, view->bounds());
    source.groupRect = source.itemRect;
    source.presentedGroupRect = source.itemRect;
    const auto key = content_->platterKeyForView(view.get());
    if (key) {
        if (const auto frame = content_->platterFrames().find(*key);
            frame != content_->platterFrames().end()) {
            source.groupRect = toWindow(self, frame->second);
            source.presentedGroupRect = source.groupRect;
            // The group as presented now, flex included, captured once (resolvedSourcePreview):
            // its model size scaled about its presented centre, the width rounded and the height
            // floored to pixels.
            if (const auto platter = platters_.find(*key); platter != platters_.end()) {
                const auto transform = platter->second->outermostLayer()->transform();
                const auto center = platter->second->center();
                const auto parent = platter->second->superview();
                const auto windowCenter =
                    parent ? parent->convertPointToView(
                                 {center.x + transform.m41, center.y + transform.m42}, window
                             )
                           : std::nullopt;
                const double pixel = traitCollection().displayScale > 0 ? traitCollection().displayScale : 1;
                const double width =
                    std::round(frame->second.size.width * transform.m11 * pixel) / pixel;
                const double height =
                    std::floor(frame->second.size.height * transform.m22 * pixel) / pixel;
                if (windowCenter && width > 0 && height > 0) {
                    source.presentedGroupRect = {
                        windowCenter->x - width / 2, windowCenter->y - height / 2, width, height
                    };
                }
            }
            if (backButton) {
                source.itemRect = source.groupRect;
                source.backButtonOffset = 8;
            }
        }
    }
    if (key) {
        // The group item is the platter's glass interaction view, which holds the item content and the
        // flex glow; its bounds are the platter's, so the group's rectangle in it starts at its origin.
        // Its -_overrideReparentingContainer is its host, where the morph's bar-side reparenting view
        // goes.
        if (const auto interaction = glassInteractionView(*key)) {
            source.groupContent = interaction;
            source.groupContentOrigin = {};
            source.groupReparentingContainer = glassInteractionHostView();
        }
    }
    source.itemContent = view;
    // The group and item as laid out when the dismissal resolves them: the platter of the same
    // section and the item's bounds (the back button's whole platter), after the bar's pending
    // layout, so an action that changed the item is already reflected.
    {
        const auto weakBar = std::weak_ptr(self);
        const auto weakView = std::weak_ptr(view);
        source.resolveLayout = [weakBar,
                                weakView,
                                key,
                                backButton]() -> std::optional<detail::contextMenu::ContextMenuSourceLayout> {
            const auto bar = weakBar.lock();
            const auto item = weakView.lock();
            const auto window = bar ? bar->window() : nullptr;
            if (!bar || !item || !window || item->window() != window || !bar->content_) {
                return std::nullopt;
            }
            bar->layoutIfNeeded();
            const auto rectInWindow = [&](const std::shared_ptr<View> &from,
                                          ipr::Rect rect) -> std::optional<ipr::Rect> {
                const auto origin = from->convertPointToView(rect.origin, window);
                const auto corner = from->convertPointToView(
                    {rect.origin.x + rect.size.width, rect.origin.y + rect.size.height}, window
                );
                if (!origin || !corner) {
                    return std::nullopt;
                }
                return ipr::Rect{origin->x, origin->y, corner->x - origin->x, corner->y - origin->y};
            };
            const auto itemRect = rectInWindow(item, item->bounds());
            if (!itemRect) {
                return std::nullopt;
            }
            detail::contextMenu::ContextMenuSourceLayout layout{*itemRect, *itemRect};
            if (key) {
                const auto &frames = bar->content_->platterFrames();
                if (const auto frame = frames.find(*key); frame != frames.end()) {
                    if (const auto group = rectInWindow(bar, frame->second)) {
                        layout.groupRect = *group;
                        if (backButton) {
                            layout.itemRect = *group;
                        }
                    }
                }
            }
            return layout;
        };
    }
    // The back button's menu style allows immediate selection: its handoff hands the presenting touch to
    // the selection without a hysteresis; other bar button menus need the touch to move 10 points first.
    source.allowsImmediateSelection = backButton;
    source.rightToLeft = isRightToLeft();
    source.sender = view;
    const auto weak = std::weak_ptr(self);
    const auto group = key.value_or(~0u);
    source.setGlassHidden = [weak, group](bool hidden) {
        if (auto bar = weak.lock()) {
            bar->setMenuGlassHidden(group, hidden);
        }
    };
    auto menuView = std::make_shared<detail::contextMenu::ContextMenuView>(menu, std::move(source));
    bindMenuUpdates(menuView);
    // The button stays highlighted until the menu begins to dismiss (willEndMenu).
    if (const auto button = std::dynamic_pointer_cast<detail::navigationBar::ItemButton>(view)) {
        button->setHoldsMenuPresentation(true);
        const auto weakButton = std::weak_ptr(button);
        menuView->setWillDismiss([weakButton] {
            if (const auto held = weakButton.lock()) {
                held->setHoldsMenuPresentation(false);
            }
        });
    }
    menuView_ = menuView;
    window->addSubview(menuView);
    menuView->setFrame(window->bounds());
    menuView->present(true);
    return true;
}

void NavigationBar::setBarButtonOwnsTouch(bool owns) {
    if (owns) {
        ++barButtonTouchOwners_;
    } else if (barButtonTouchOwners_ > 0) {
        --barButtonTouchOwners_;
    }
}

void NavigationBar::cancelPlatterFlexContacts() {
    for (const auto &[key, platter] : platters_) {
        platter->cancelFlexContact();
    }
}

void NavigationBar::dismissMenu(bool animated) {
    if (auto menuView = menuView_.lock()) {
        menuView->dismiss(detail::contextMenu::DismissalReason::Programmatic, animated);
    }
}

// A presented menu hides its whole glass group. The menu's portal hides the group's items in place; the
// glass element leaves the container's glass while the view itself stays interactive so tapping it can
// reverse a dismissal.
void NavigationBar::setMenuGlassHidden(unsigned key, bool hidden) {
    // The glass element alone: the menu hides the glass interaction view in place, and its flex glow keeps
    // decaying inside the morph's replay of that view.
    if (hidden) {
        ++menuGlassHiddenGroups_[key];
    } else if (const auto found = menuGlassHiddenGroups_.find(key); found != menuGlassHiddenGroups_.end()) {
        if (--found->second == 0) {
            menuGlassHiddenGroups_.erase(found);
        }
    }
    updatePlatterGlass();
}

void NavigationBar::tintColorDidChange() {
    View::tintColorDidChange();
    setNeedsLayout();
}

void NavigationBar::setTranslucent(bool translucent) {
    translucent_ = translucent;
    if (auto parent = superview()) {
        parent->setNeedsLayout();
    }
}

void NavigationBar::setCompact(bool compact) {
    compact_ = compact;
    if (auto parent = superview()) {
        parent->setNeedsLayout();
    }
    setNeedsLayout();
}

ipr::Size NavigationBar::sizeThatFits(ipr::Size availableSize) const {
    return {availableSize.width, rowHeight + largeTitleHeight_};
}

void NavigationBar::setPrefersLargeTitles(bool prefers) {
    if (prefers == prefersLargeTitles_) {
        return;
    }
    prefersLargeTitles_ = prefers;
    if (auto parent = superview()) {
        parent->setNeedsLayout();
    }
    setNeedsLayout();
}

void NavigationBar::setLargeTitleHeight(
    double height, bool inlineTitleHidden, std::optional<double> scrollVelocity
) {
    height = std::max(0.0, height);
    if (height == largeTitleHeight_ && inlineTitleHidden == inlineTitleHidden_) {
        return;
    }
    largeTitleHeight_ = height;
    if (inlineTitleHidden != inlineTitleHidden_) {
        inlineTitleHidden_ = inlineTitleHidden;
        if (content_) {
            content_->setInlineTitleHidden(inlineTitleHidden, scrollVelocity);
        }
    }
    setNeedsLayout();
}

void NavigationBar::activateBackButton() {
    if (outgoingContent_) {
        return;
    }
    if (backAction_) {
        backAction_();
    } else {
        popNavigationItem();
    }
}
} // namespace uiui
