//
//  Created by ktiays on 2026/11/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/PickerView/Internal/PickerWheel.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace uiui::detail {
namespace {
struct WheelGeometry {
    explicit WheelGeometry(double viewportHeight, double rowHeight) {
        const double tableHeight = viewportHeight + 75;
        radius_ = tableHeight * 1.05 / std::numbers::pi;
        anglePerRow_ = 2 * std::numbers::pi / std::ceil(2 * tableHeight / rowHeight);
    }

    double radius_;
    double anglePerRow_;
};

constexpr size_t centerRegion = 1;
} // namespace

std::shared_ptr<PickerWheel> PickerWheel::create(const std::shared_ptr<PickerView> &picker, int component) {
    auto wheel = std::make_shared<PickerWheel>();
    wheel->component_ = component;
    wheel->picker_ = picker;
    wheel->setDelegate(
        std::shared_ptr<ScrollViewDelegate>(wheel, static_cast<ScrollViewDelegate *>(wheel.get()))
    );
    wheel->setShowsHorizontalScrollIndicator(false);
    wheel->setShowsVerticalScrollIndicator(false);
    wheel->topEdgeEffect().setHidden(true);
    wheel->setContentInsetAdjustmentBehavior(ScrollViewContentInsetAdjustmentBehavior::Never);
    wheel->setScrollsToTop(false);
    wheel->setSupportsPointerDragScrolling(true);
    for (size_t i = 0; i < wheel->regions_.size(); ++i) {
        auto &region = wheel->regions_[i];
        region.clip_ = std::make_shared<View>();
        region.clip_->setClipsToBounds(true);
        region.clip_->setUserInteractionEnabled(false);
        wheel->addSubview(region.clip_);
        if (i != centerRegion) {
            region.mask_ = std::make_shared<ipr::GradientLayer>();
            region.mask_->setColors(
                {{0, 0, 0, 0}, {0, 0, 0, .71f}, {0, 0, 0, .8f}, {0, 0, 0, .8f}, {0, 0, 0, .71f}, {0, 0, 0, 0}}
            );
            region.clip_->layer()->setMask(region.mask_);
        }
    }
    auto tap = std::make_shared<TapGestureRecognizer>();
    tap->addTarget(wheel, &PickerWheel::tapped);
    tap->requireFailureOf(wheel->panGestureRecognizer());
    wheel->addGestureRecognizer(tap);
    wheel->feedback_ = SelectionFeedbackGenerator::create(wheel);
    return wheel;
}

void PickerWheel::reload(int rows, std::optional<double> width, std::optional<double> height) {
    const int selected = selectedRow();
    userScrolling_ = false;
    configuring_ = true;
    setContentOffset(contentOffset());
    count_ = std::max(0, rows);
    selection_ = count_ ? std::clamp(selected, 0, count_ - 1) : selected;
    width_ = width;
    height_ = height;
    rowHeight_ = 0;
    for (auto &region : regions_) {
        for (auto &[index, row] : region.rows_) {
            row.holder_->removeFromSuperview();
        }
        region.rows_.clear();
        region.reusable_.clear();
    }
    configuring_ = false;
}

double PickerWheel::columnWidth(double defaultWidth) const {
    return std::max(0.0, std::floor(width_.value_or(defaultWidth)));
}

double PickerWheel::requestedHeight(double defaultHeight) const {
    return height_.value_or(defaultHeight);
}

void PickerWheel::layoutWheel(ipr::Rect newFrame, double height, double bandHeight, double pickerWidth) {
    const bool resize = bounds().size != newFrame.size ||
                        center().x != newFrame.origin.x + newFrame.size.width / 2 || height != rowHeight_;
    configuring_ = true;
    if (resize) {
        const int selected = selectedRow();
        userScrolling_ = false;
        setFrame(newFrame);
        rowHeight_ = height;
        setContentSize({newFrame.size.width, newFrame.size.height + std::max(0, count_ - 1) * height});
        setContentOffset({0, count_ ? selected * height : 0});
        selection_ = selected;
    }
    bandHeight_ = bandHeight;
    pickerWidth_ = pickerWidth;
    configuring_ = false;
    updateRows();
}

int PickerWheel::nearestRow(double offset) const {
    if (!count_ || rowHeight_ <= 0) {
        return selection_;
    }
    return static_cast<int>(
        std::clamp(std::round(offset / rowHeight_), 0.0, static_cast<double>(count_ - 1))
    );
}

int PickerWheel::selectedRow() const {
    return userScrolling_ ? nearestRow(contentOffset().y) : selection_;
}

void PickerWheel::select(int row, bool animated) {
    if (row < 0 || row >= count_) {
        return;
    }
    userScrolling_ = false;
    selection_ = row;
    if (rowHeight_ > 0) {
        setContentOffset({0, row * rowHeight_}, animated);
    }
}

void PickerWheel::configureRow(Row &row, int index, bool center) {
    const auto picker = picker_.lock();
    if (!picker) {
        return;
    }
    const auto provider = picker->delegate();
    if (!row.holder_) {
        row.holder_ = std::make_shared<View>();
    }
    auto custom = provider ? provider->viewForRow(*picker, index, component_, row.custom_) : nullptr;
    if (row.custom_ && custom != row.custom_) {
        row.custom_->removeFromSuperview();
    }
    if (custom) {
        const auto size = custom->bounds().size;
        row.fillsRow_ = size.width <= 0 || size.height <= 0 ||
                        (custom == row.custom_ && row.fillsRow_ && size == row.holder_->bounds().size);
    }
    row.custom_ = custom;
    if (custom) {
        if (row.label_) {
            row.label_->removeFromSuperview();
            row.label_.reset();
        }
        if (custom->superview() != row.holder_) {
            row.holder_->addSubview(custom);
        }
        return;
    }
    if (!row.label_) {
        row.label_ = std::make_shared<Label>();
        row.label_->setTextAlignment(TextAlignment::Center);
        row.label_->setFont(Font::systemFont(center ? 23.5 : 21));
        row.holder_->addSubview(row.label_);
    }
    auto attributed = provider ? provider->attributedTitleForRow(*picker, index, component_) : std::nullopt;
    if (attributed) {
        row.label_->setAttributedText(std::move(attributed));
    } else {
        row.label_->setText(provider ? provider->titleForRow(*picker, index, component_) : std::string{});
    }
}

void PickerWheel::updateRows() {
    if (configuring_ || rowHeight_ <= 0 || picker_.expired()) {
        return;
    }
    const auto size = bounds().size;
    const double offset = contentOffset().y;
    const double middle = size.height / 2;
    const double top = middle - bandHeight_ / 2;
    const double bottom = middle + bandHeight_ / 2;
    const double columnX = center().x - pickerWidth_ / 2;
    const double bias = std::floor(size.width) > std::ceil(pickerWidth_ / 3) ? -columnX / 10 : 0;
    const WheelGeometry wheel(size.height, rowHeight_);
    const double position = offset / rowHeight_;
    const double extent = std::numbers::pi / (2 * wheel.anglePerRow_);
    const std::array<double, 4> edges{0, top, bottom, size.height};
    for (size_t i = 0; i < regions_.size(); ++i) {
        auto &region = regions_[i];
        const bool center = i == centerRegion;
        region.clip_->setFrame({0, offset + edges[i], size.width, edges[i + 1] - edges[i]});
        if (region.mask_) {
            region.mask_->setFrame({0, 10 - edges[i], size.width, std::max(0.0, size.height - 20)});
        }
        // Only the front half of the cylinder can draw. Include a row straddling either clip edge.
        const double bandRows = bandHeight_ / (2 * rowHeight_);
        double low = center ? position - bandRows - .5 : position - extent;
        double high = center ? position + bandRows + .5 : position + extent;
        if (i == 0) {
            high = position - bandRows + .5;
        }
        if (i == 2) {
            low = position + bandRows - .5;
        }
        const int first = static_cast<int>(std::clamp(std::ceil(low), 0.0, static_cast<double>(count_)));
        const int last =
            static_cast<int>(std::clamp(std::floor(high), -1.0, static_cast<double>(count_ - 1)));
        for (auto it = region.rows_.begin(); it != region.rows_.end();) {
            if (it->first >= first && it->first <= last) {
                ++it;
                continue;
            }
            it->second.holder_->removeFromSuperview();
            region.reusable_.push_back(std::move(it->second));
            it = region.rows_.erase(it);
        }
        for (int index = first; index <= last; ++index) {
            auto [it, added] = region.rows_.try_emplace(index);
            auto &row = it->second;
            if (added) {
                if (!region.reusable_.empty()) {
                    row = std::move(region.reusable_.back());
                    region.reusable_.pop_back();
                }
                configureRow(row, index, center);
                region.clip_->addSubview(row.holder_);
            }
            const ipr::Rect bounds{0, 0, size.width, rowHeight_};
            row.holder_->setBounds(bounds);
            if (row.custom_) {
                if (row.fillsRow_) {
                    auto customBounds = row.custom_->bounds();
                    customBounds.size = bounds.size;
                    row.custom_->setBounds(customBounds);
                }
                const auto customSize = row.custom_->bounds().size;
                // Center a delegate view with its frame origin rounded to whole points.
                row.custom_->setCenter({
                    std::round((size.width - customSize.width) / 2) + customSize.width / 2,
                    std::round((rowHeight_ - customSize.height) / 2) + customSize.height / 2,
                });
            } else {
                row.label_->setFrame({9, 0, std::max(0.0, size.width - 18), rowHeight_});
            }
            const double delta = (index - position) * rowHeight_;
            ipr::Transform3D transform;
            double y = delta;
            double x = size.width / 2;
            if (!center) {
                const double angle =
                    std::abs(delta) <= rowHeight_ / 2 ? 0 : -(index - position) * wheel.anglePerRow_;
                const double sine = std::sin(angle);
                const double cosine = std::cos(angle);
                const double depth = wheel.radius_ * (cosine - 1);
                if (angle != 0) {
                    y = -wheel.radius_ * sine;
                }
                // Project about the picker center, shared by all wheels. Each point's w is 1 - z/900.
                x -= columnX;
                transform.m22 = cosine;
                transform.m24 = -sine / 900;
                transform.m41 = columnX + bias;
                transform.m42 = y;
                transform.m44 = 1 - depth / 900;
                y = 0;
            }
            row.holder_->setCenter({x, middle - edges[i] + y});
            row.holder_->setTransform(transform);
            const double outerAlpha =
                traitCollection().accessibilityContrast == AccessibilityContrast::High ? .56 : .447;
            row.holder_->setAlpha(center ? 1 : outerAlpha);
        }
    }
}

std::shared_ptr<View> PickerWheel::customView(int row) const {
    for (auto i : {1, 0, 2}) {
        const auto &rows = regions_[i].rows_;
        if (const auto it = rows.find(row); it != rows.end()) {
            return it->second.custom_;
        }
    }
    return nullptr;
}

void PickerWheel::tapped(TapGestureRecognizer &tap) {
    const auto location = tap.locationInView(shared_from_this());
    if (!location || !count_ || rowHeight_ <= 0) {
        return;
    }
    // Row views can be tilted in perspective. Measure the tap against their projected vertical
    // spans, including the gaps above the first row and below the last row.
    double nearestDistance = std::numeric_limits<double>::infinity();
    int target = -1;
    for (const auto &region : regions_) {
        const double clipTop = region.clip_->center().y - region.clip_->bounds().size.height / 2;
        const double clipBottom = clipTop + region.clip_->bounds().size.height;
        for (const auto &[index, row] : region.rows_) {
            const auto &matrix = row.holder_->transform();
            const double center = clipTop + row.holder_->center().y;
            const auto project = [&](double y) {
                return center + (y * matrix.m22 + matrix.m42) / (y * matrix.m24 + matrix.m44);
            };
            const double top = std::max(clipTop, project(-rowHeight_ / 2));
            const double bottom = std::min(clipBottom, project(rowHeight_ / 2));
            if (top > bottom) {
                continue;
            }
            const double distance = std::abs(location->y - std::clamp(location->y, top, bottom));
            if (distance < nearestDistance) {
                nearestDistance = distance;
                target = index;
            }
        }
    }
    if (target < 0 || target * rowHeight_ == contentOffset().y) {
        return;
    }
    userScrolling_ = false;
    setContentOffset(contentOffset());
    userScrolling_ = true;
    lastTick_ = nearestRow(contentOffset().y);
    setContentOffset({0, target * rowHeight_}, true);
}

void PickerWheel::scrollViewDidScroll(ScrollView &) {
    updateRows();
    if (userScrolling_) {
        const int row = nearestRow(contentOffset().y);
        if (row != lastTick_) {
            lastTick_ = row;
            feedback_->selectionChanged();
        }
    }
}

void PickerWheel::scrollViewWillBeginDragging(ScrollView &) {
    lastTick_ = nearestRow(contentOffset().y);
    userScrolling_ = true;
    feedback_->prepare();
}

void PickerWheel::scrollViewWillEndDragging(ScrollView &, ipr::Point, ipr::Point &target) {
    target = {0, std::max(0, nearestRow(target.y)) * rowHeight_};
}

void PickerWheel::finishSelection() {
    if (!userScrolling_) {
        return;
    }
    userScrolling_ = false;
    const int row = nearestRow(contentOffset().y);
    if (!count_ || row < 0 || row == selection_) {
        return;
    }
    selection_ = row;
    if (const auto picker = picker_.lock()) {
        if (const auto provider = picker->delegate()) {
            provider->didSelectRow(*picker, row, component_);
        }
    }
}

void PickerWheel::scrollViewDidEndDragging(ScrollView &, bool decelerates) {
    if (!decelerates) {
        finishSelection();
    }
}

void PickerWheel::scrollViewDidEndDecelerating(ScrollView &) {
    finishSelection();
}

void PickerWheel::scrollViewDidEndScrollingAnimation(ScrollView &) {
    finishSelection();
}

} // namespace uiui::detail
