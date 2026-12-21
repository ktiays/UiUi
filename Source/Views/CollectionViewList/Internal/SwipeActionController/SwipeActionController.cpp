//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionViewList/Internal/SwipeActionController/SwipeActionController.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Application/Window.h"
#include "Source/Views/CollectionViewList/Internal/SwipeActionPanGestureRecognizer/SwipeActionPanGestureRecognizer.h"
#include "Source/Views/CollectionViewList/Internal/SwipeDismissalGestureRecognizer/SwipeDismissalGestureRecognizer.h"
#include "Source/Views/CollectionViewList/Internal/SwipeActionButtonView/SwipeActionButtonView.h"
#include "UiUi/Views/CollectionView/CollectionView.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace uiui::detail::list {
namespace {
constexpr double padding = 10;

std::shared_ptr<View> namedView(const char *name) {
    auto view = std::make_shared<View>();
    view->layer()->setName(name);
    return view;
}
} // namespace

SwipeActionController::SwipeActionController(Provider provider) : provider_(std::move(provider)) {}

void SwipeActionController::willMoveToView(const std::shared_ptr<View> &destination) {
    if (!destination && pan_) {
        auto owner = std::static_pointer_cast<CollectionView>(view());
        if (owner) {
            owner->panGestureRecognizer()->removeFailureRequirement(pan_);
            owner->removeGestureRecognizer(pan_);
            owner->removeGestureRecognizer(dismissal_);
        }
        reset();
    }
}

void SwipeActionController::didMoveToView(const std::shared_ptr<View> &destination) {
    if (!destination) {
        return;
    }
    const auto self = std::static_pointer_cast<SwipeActionController>(shared_from_this());
    const auto weak = std::weak_ptr(self);
    pan_ = std::make_shared<SwipeActionPanGestureRecognizer>();
    pan_->setShouldBegin([weak] {
        const auto self = weak.lock();
        return self && self->shouldBegin();
    });
    pan_->addTarget(self, &SwipeActionController::handlePan);
    destination->addGestureRecognizer(pan_);
    std::static_pointer_cast<CollectionView>(destination)->panGestureRecognizer()->requireFailureOf(pan_);
    dismissal_ = std::make_shared<SwipeDismissalGestureRecognizer>([weak](ipr::Point point, bool touchUp) {
        const auto self = weak.lock();
        const auto row = self ? self->cell() : nullptr;
        const auto window = row ? row->window() : nullptr;
        if (!window || self->performing_) {
            return false;
        }
        if (touchUp) {
            const auto hit = window->hitTest(point);
            return hit && !hit->isDescendantOfView(self->pull_);
        }
        const auto local = window->convertPointToView(point, row);
        return local && (local->y < 0 || local->y > row->bounds().size.height);
    });
    dismissal_->setEnabled(false);
    dismissal_->addTarget(self, &SwipeActionController::dismiss);
    destination->addGestureRecognizer(dismissal_);
}

bool SwipeActionController::shouldBegin() {
    const auto owner = std::static_pointer_cast<CollectionView>(view());
    const auto point = pan_->locationInView(owner);
    const auto velocity = pan_->velocity();
    const auto translation = pan_->translation();
    if (!owner || !point || std::abs(translation.x) < std::abs(translation.y) || velocity.x == 0 ||
        performing_) {
        return false;
    }
    const auto path = owner->indexPathForItemAtPoint(*point);
    const auto candidate = path ? owner->cellForItemAtIndexPath(*path) : nullptr;
    if (!candidate) {
        return false;
    }
    candidate_ = candidate;
    if (candidate == cell()) {
        return true;
    }
    const bool right = velocity.x > 0;
    const bool rtl =
        owner->effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    incoming_ = provider_(*path, right != rtl);
    return incoming_ && !incoming_->actions.empty() &&
           std::ranges::all_of(incoming_->actions, [](const auto &action) { return action != nullptr; }) &&
           view() == owner && owner->cellForItemAtIndexPath(*path) == candidate;
}

void SwipeActionController::handlePan() {
    const auto owner = view();
    if (!owner) {
        return;
    }
    const auto state = pan_->state();
    const auto velocity = pan_->velocity().x;
    if (state == GestureState::Began) {
        if (auto candidate = candidate_.lock(); candidate && candidate != cell() && incoming_) {
            auto configuration = std::move(*incoming_);
            reset();
            direction_ = velocity < 0 ? -1 : 1;
            showActions(candidate, std::move(configuration));
        }
        startOffset_ = target_;
        confirmationAdjustment_ = 0;
    }
    if (!decoration_) {
        return;
    }
    const double travel = direction_ * (pan_->translation().x + startOffset_);
    const double speed = direction_ * velocity;
    if (state == GestureState::Began || state == GestureState::Changed) {
        double distance = travel + confirmationAdjustment_;
        const auto open = openDistance();
        const auto limit = configuration_.performsFirstActionWithFullSwipe ? confirmationDistance() : open;
        confirms_ = configuration_.performsFirstActionWithFullSwipe && distance >= limit;
        if (!confirms_ && configuration_.performsFirstActionWithFullSwipe &&
            configuration_.actions.front()->style() == ContextualActionStyle::Destructive) {
            const double width = owner->bounds().size.width;
            const double edge = width >= 414 ? 90 : (width == 375 ? 75 : 50);
            const double fraction =
                std::clamp(std::abs(speed) / 2500, width >= 414 ? 0.5 : 0.66, width >= 414 ? 0.75 : 0.8);
            const auto location = pan_->locationInView(owner->window());
            const auto origin = owner->convertPointToView(owner->bounds().origin, owner->window());
            if (location && origin) {
                const double left = owner->flipsHorizontalAxis() ? origin->x - width : origin->x;
                const double x = location->x - left;
                if ((direction_ < 0 ? x < edge : x > width - edge) && distance > limit * fraction) {
                    confirms_ = true;
                    if (confirmationAdjustment_ == 0) {
                        confirmationAdjustment_ = limit - distance;
                        distance = limit;
                    }
                }
            }
        }
        if (distance > limit) {
            distance = limit + std::pow(distance - limit, 0.7f);
        }
        if (distance < 0) {
            distance = -std::pow(-distance, 0.7f);
        }
        moveTo(direction_ * distance, true);
    } else if (state == GestureState::Ended || state == GestureState::Cancelled) {
        if (state == GestureState::Ended && confirms_) {
            performAction(0);
            return;
        }
        const bool opens = std::abs(speed) > 50 ? speed > 50 : travel > openDistance() * 0.5;
        confirms_ = false;
        moveTo(opens ? direction_ * openDistance() : 0, false, velocity);
    }
}

double SwipeActionController::openDistance() const {
    double width = padding * (buttons_.size() + 1);
    for (const auto &button : buttons_) {
        width += button->preferredWidth();
    }
    return width;
}

double SwipeActionController::confirmationDistance() const {
    const double width = decoration_->bounds().size.width;
    if (configuration_.actions.front()->style() == ContextualActionStyle::Destructive) {
        return std::max(0.0, width - (direction_ < 0 ? 29 : 64));
    }
    return std::min(width, std::max(width * 0.525, direction_ * openDistance() + 20));
}

void SwipeActionController::showActions(
    const std::shared_ptr<CollectionViewCell> &cell, SwipeActionsConfiguration configuration
) {
    const auto owner = view();
    const auto weak = std::weak_ptr(std::static_pointer_cast<SwipeActionController>(shared_from_this()));
    cell_ = cell;
    dismissal_->setEnabled(true);
    cell->setSwiped(true);
    mask_ = std::make_shared<ipr::Layer>();
    mask_->setBackgroundColor({0, 0, 0, 1});
    mask_->setCornerCurve(ipr::CornerCurve::Continuous);
    mask_->setCornerRadii(cell->layer()->cornerRadii());
    previousMask_ = cell->layer()->mask();
    if (previousMask_) {
        cell->layer()->setMask(nullptr);
    }
    cell->layer()->setMask(mask_);
    configuration_ = std::move(configuration);
    decoration_ = namedView("CollectionViewListSwipeActionsView");
    decoration_->setFlipsHorizontalAxis(cell->flipsHorizontalAxis());
    decoration_->setFrame(cell->layoutAttributes()->frame());
    decoration_->setClipsToBounds(true);
    const auto &siblings = owner->subviews();
    owner->insertSubview(
        decoration_, std::distance(siblings.begin(), std::find(siblings.begin(), siblings.end(), cell))
    );
    pull_ = namedView("SwipeActionDynamicPullView");
    container_ = std::make_shared<View>();
    decoration_->addSubview(pull_);
    pull_->addSubview(container_);
    for (const auto &action : configuration_.actions) {
        auto wrapper = std::make_shared<SwipeActionButtonView>();
        container_->addSubview(wrapper);
        wrapper->configure(*action);
        const auto index = buttons_.size();
        wrapper->button()->addAction(
            [weak, index](const auto &) {
                if (auto self = weak.lock()) {
                    self->performAction(index);
                }
            },
            ControlEvent::TouchUpInside
        );
        buttons_.push_back(wrapper);
    }
    updateLayout();
}

void SwipeActionController::updateLayout() {
    const auto row = cell();
    if (!row || !decoration_ || !row->layoutAttributes()) {
        return;
    }
    const auto frame = row->layoutAttributes()->frame();
    if (!buttonTraits_ || *buttonTraits_ != row->traitCollection() || buttonRowSize_ != frame.size) {
        const bool open = buttonTraits_.has_value() && !tracking_ && target_ == direction_ * openDistance();
        SwipeActionButtonView::prepare(buttons_, frame.size, padding);
        buttonRowSize_ = frame.size;
        buttonTraits_ = row->traitCollection();
        if (open) {
            target_ = direction_ * openDistance();
            setNeedsAnimationUpdate();
        }
    }
    decoration_->setFrame(frame);
    const auto sign = view()->flipsHorizontalAxis() ? -1 : 1;
    row->setCenter(
        {frame.origin.x + frame.size.width / 2 + sign * offset_, frame.origin.y + frame.size.height / 2}
    );
    mask_->setBounds(row->bounds());
    mask_->setPosition({frame.size.width / 2 - offset_, frame.size.height / 2});
    const double reveal = std::max(0.0, direction_ * offset_);
    const double open = openDistance();
    const double pullWidth = std::max(open, reveal);
    pull_->setFrame({direction_ < 0 ? frame.size.width - pullWidth : 0, 0, pullWidth, frame.size.height});
    container_->setFrame(pull_->bounds());
    double cursor = padding;
    for (size_t i = 0; i < buttons_.size(); ++i) {
        const auto &wrapper = buttons_[i];
        const double preferredWidth = wrapper->preferredWidth();
        double width = preferredWidth;
        double x = cursor;
        double scale =
            reveal < cursor + width + padding
                ? std::clamp((reveal - cursor - 3 * padding) / std::max(1.0, width - 2 * padding), 0.0, 1.0)
                : 1;
        double opacity = scale < 0.3 ? 0 : scale;
        if (reveal > open) {
            if (!configuration_.performsFirstActionWithFullSwipe) {
                const double stretch = reveal / open;
                scale = std::min(stretch, 1.1);
                const double gaps = padding * (i + 1);
                x = (cursor - gaps + width / 2) * stretch + gaps * scale - width / 2;
            } else if (i == 0) {
                width =
                    confirms_ && configuration_.actions.front()->style() != ContextualActionStyle::Destructive
                        ? reveal - 2 * padding
                        : width + reveal - open;
            } else {
                const bool hide = confirms_ && configuration_.actions.front()->style() !=
                                                   ContextualActionStyle::Destructive;
                opacity =
                    hide ? 0
                         : std::lerp(1.0, 0.3, std::min(reveal / std::max(1.0, confirmationDistance()), 1.0));
                scale = hide ? 0 : 1;
            }
        }
        if (direction_ < 0) {
            x = std::max(open, reveal) - x - width;
        }
        wrapper->setBounds({0, 0, width, frame.size.height});
        wrapper->setCenter({x + width / 2, frame.size.height / 2});
        wrapper->setTransform(ipr::Transform3D::scale(scale, scale));
        wrapper->setAlpha(opacity);
        const bool expanded = confirms_ && i == 0 && width > preferredWidth &&
                              configuration_.performsFirstActionWithFullSwipe &&
                              configuration_.actions.front()->style() == ContextualActionStyle::Destructive;
        wrapper->setExpandedAlignment(
            expanded ? (direction_ < 0 ? ButtonHorizontalAlignment::Left : ButtonHorizontalAlignment::Right)
                     : ButtonHorizontalAlignment::Center
        );
        cursor += preferredWidth + padding;
    }
}

void SwipeActionController::performAction(size_t index) {
    if (performing_ || index >= buttons_.size()) {
        return;
    }
    performing_ = true;
    const auto action = configuration_.actions[index];
    const auto sourceView = buttons_[index];
    const auto weak = std::weak_ptr(std::static_pointer_cast<SwipeActionController>(shared_from_this()));
    const auto shown = std::weak_ptr(decoration_);
    auto complete = [weak, shown](bool) {
        if (auto self = weak.lock();
            self && self->performing_ && self->decoration_ && self->decoration_ == shown.lock()) {
            self->performing_ = false;
            self->dismiss();
        }
    };
    if (action->handler()) {
        action->handler()(*action, *sourceView, std::move(complete));
    } else {
        complete(false);
    }
}

void SwipeActionController::moveTo(double offset, bool tracking, double releaseVelocity) {
    target_ = offset;
    tracking_ = tracking;
    if (!tracking) {
        const double delta = target_ - offset_;
        constexpr double deltaTolerance = std::numeric_limits<float>::epsilon();
        velocity_ =
            std::abs(delta) > deltaTolerance ? delta * std::clamp(releaseVelocity / delta, 0.0, 200.0) : 0;
    }
    setNeedsAnimationUpdate();
}

bool SwipeActionController::advanceAnimations(double timestamp) {
    if (!decoration_) {
        return false;
    }
    const auto dt = lastTimestamp_ ? timestamp - *lastTimestamp_ : 0;
    lastTimestamp_ = timestamp;
    Spring::fromPhysical(2, tracking_ && target_ != 0 ? 400 : 200, 100)
        .update(offset_, velocity_, target_, std::max(dt, 0.0));
    const bool moving = std::abs(offset_ - target_) > 0.01 || std::abs(velocity_) > 0.01;
    if (!moving) {
        offset_ = target_;
        velocity_ = 0;
    }
    updateLayout();
    if (!moving && !tracking_ && target_ == 0 && !performing_) {
        reset();
    }
    if (!moving) {
        lastTimestamp_.reset();
    }
    return moving;
}

void SwipeActionController::dismiss() {
    confirms_ = false;
    moveTo(0, false);
}

void SwipeActionController::reset() {
    if (auto row = cell()) {
        row->setSwiped(false);
        if (row->layer()->mask() == mask_) {
            row->layer()->setMask(previousMask_);
        }
        if (row->layoutAttributes()) {
            row->setCenter(row->layoutAttributes()->center());
        }
    }
    if (decoration_) {
        decoration_->removeFromSuperview();
    }
    if (dismissal_) {
        dismissal_->setEnabled(false);
    }
    mask_.reset();
    previousMask_.reset();
    cell_.reset();
    candidate_.reset();
    incoming_.reset();
    decoration_.reset();
    pull_.reset();
    container_.reset();
    buttons_.clear();
    buttonTraits_.reset();
    configuration_ = {};
    lastTimestamp_.reset();
    startOffset_ = 0;
    confirmationAdjustment_ = 0;
    target_ = 0;
    offset_ = 0;
    velocity_ = 0;
    performing_ = false;
    tracking_ = false;
    confirms_ = false;
}
} // namespace uiui::detail::list
