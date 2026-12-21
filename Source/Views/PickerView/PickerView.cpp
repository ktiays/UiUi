//
//  Created by ktiays on 2026/11/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/PickerView/PickerView.h"
#include "Source/Views/PickerView/Internal/PickerWheel.h"
#include <algorithm>
#include <cmath>

namespace uiui {
namespace {
constexpr double sideInset = 9;
constexpr double columnSpacing = 5;
} // namespace

PickerView::PickerView() {
    layer()->setBounds({0, 0, 320, 216});
    layer()->setPosition({160, 108});
    setClipsToBounds(true);
}

void PickerView::setDataSource(const std::shared_ptr<PickerViewDataSource> &source) {
    dataSource_ = source;
    reloadAllComponents();
}

std::shared_ptr<PickerViewDataSource> PickerView::dataSource() const {
    return dataSource_.lock();
}

void PickerView::setDelegate(const std::shared_ptr<PickerViewDelegate> &delegate) {
    delegate_ = delegate;
    reloadAllComponents();
}

std::shared_ptr<PickerViewDelegate> PickerView::delegate() const {
    return delegate_.lock();
}

int PickerView::numberOfComponents() const {
    return static_cast<int>(wheels_.size());
}

int PickerView::numberOfRowsInComponent(int component) const {
    return wheels_.at(component)->numberOfRows();
}

double PickerView::defaultColumnWidth() const {
    const int count = numberOfComponents();
    if (count == 0) {
        return 0;
    }
    return std::max(
        0.0, std::floor((bounds().size.width - 2 * sideInset - (count - 1) * columnSpacing) / count)
    );
}

double PickerView::rowHeight() const {
    const double defaultHeight = bounds().size.height < 216 ? 24 : 32;
    double height = 0;
    for (const auto &wheel : wheels_) {
        height = std::max(height, wheel->requestedHeight(defaultHeight));
    }
    return height;
}

ipr::Size PickerView::rowSizeForComponent(int component) const {
    const auto &wheel = wheels_.at(component);
    if (wheel->numberOfRows() == 0) {
        return {};
    }
    return {wheel->columnWidth(defaultColumnWidth()), rowHeight()};
}

void PickerView::reloadAllComponents() {
    const auto source = dataSource();
    const int count = source ? std::max(0, source->numberOfComponents(*this)) : 0;
    while (numberOfComponents() > count) {
        wheels_.back()->removeFromSuperview();
        wheels_.pop_back();
    }
    while (numberOfComponents() < count) {
        auto wheel = detail::PickerWheel::create(
            std::static_pointer_cast<PickerView>(shared_from_this()), numberOfComponents()
        );
        insertSubview(wheel, wheels_.size());
        wheels_.push_back(std::move(wheel));
    }
    for (int i = 0; i < count; ++i) {
        reloadComponent(i);
    }
    setNeedsLayout();
}

void PickerView::reloadComponent(int component) {
    auto wheel = wheels_.at(component);
    const auto source = dataSource();
    const auto provider = delegate();
    wheel->reload(
        source ? source->numberOfRowsInComponent(*this, component) : 0,
        provider ? provider->widthForComponent(*this, component) : std::nullopt,
        provider ? provider->rowHeightForComponent(*this, component) : std::nullopt
    );
    setNeedsLayout();
}

void PickerView::selectRow(int row, int component, bool animated) {
    wheels_.at(component)->select(row, animated);
}

int PickerView::selectedRowInComponent(int component) const {
    return wheels_.at(component)->selectedRow();
}

std::shared_ptr<View> PickerView::viewForRow(int row, int component) {
    layoutIfNeeded();
    return wheels_.at(component)->customView(row);
}

std::shared_ptr<View> PickerView::hitTest(ipr::Point point) {
    auto hit = View::hitTest(point);
    if (hit.get() != this || wheels_.empty()) {
        return hit;
    }
    // The margins and gaps still operate the closest wheel.
    const auto distance = [&](const auto &wheel) {
        return std::max(0.0, std::abs(point.x - wheel->center().x) - wheel->bounds().size.width / 2);
    };
    return *std::min_element(wheels_.begin(), wheels_.end(), [&](const auto &a, const auto &b) {
        return distance(a) < distance(b);
    });
}

ipr::Size PickerView::sizeThatFits(ipr::Size) const {
    return {320, traitCollection().verticalSizeClass == UserInterfaceSizeClass::Compact ? 162.0 : 216.0};
}

void PickerView::layoutSubviews() {
    if (!selectionBand_) {
        selectionBand_ = std::make_shared<View>();
        selectionBand_->setUserInteractionEnabled(false);
        selectionBand_->setBackgroundColor(Color::quaternarySystemFill());
        selectionBand_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        addSubview(selectionBand_);
    }
    const auto size = bounds().size;
    double totalWidth = std::max(0, numberOfComponents() - 1) * columnSpacing;
    const double height = rowHeight();
    const double defaultWidth = defaultColumnWidth();
    for (const auto &wheel : wheels_) {
        totalWidth += std::max(0.0, wheel->requestedWidth().value_or(defaultWidth));
    }
    const double band = std::min(size.height, height + 2);
    selectionBand_->setHidden(wheels_.empty());
    selectionBand_->setFrame(
        {sideInset, (size.height - band) / 2, std::max(0.0, size.width - 2 * sideInset), band}
    );
    selectionBand_->layer()->setCornerRadius(band / 2);
    const bool customWidths = std::any_of(wheels_.begin(), wheels_.end(), [](const auto &wheel) {
        return wheel->requestedWidth().has_value();
    });
    const double leading = customWidths ? std::max(0.0, std::ceil((size.width - totalWidth) / 2)) : sideInset;
    const bool rtl = effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    double x = rtl ? size.width - leading : leading;
    double widthLeft = size.width - 2 * sideInset;
    int columnsLeft = numberOfComponents();
    for (const auto &wheel : wheels_) {
        const double width = wheel->columnWidth(defaultWidth);
        if (rtl) {
            // The leading position uses the remaining width per column before reserving the next gap.
            const double advance = customWidths ? width : std::round(widthLeft / columnsLeft);
            x -= advance;
        }
        wheel->layoutWheel({x, 0, width, size.height}, height, band, size.width);
        x += rtl ? -columnSpacing : width + columnSpacing;
        widthLeft -= width;
        if (columnsLeft != numberOfComponents()) {
            widthLeft -= columnSpacing;
        }
        --columnsLeft;
    }
}
} // namespace uiui
