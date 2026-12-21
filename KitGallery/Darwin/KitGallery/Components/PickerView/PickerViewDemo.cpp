//
//  Created by ktiays on 2026/11/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Components/PickerView/PickerViewDemo.h"
#include "UiUi/Views/Label/Label.h"
#include "UiUi/Views/PickerView/PickerView.h"
#include "UiUi/Views/SegmentedControl/SegmentedControl.h"
#include <algorithm>
#include <array>
#include <chrono>

namespace {
using namespace uiui;

constexpr std::array weekdays{"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
constexpr std::array months{
    "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};
constexpr std::array<std::array<int, 4>, 4> initialRows{{{2}, {12, 30}, {10, 23, 6}, {1, 9, 8, 4}}};

enum class RowStyle { Title, Attributed, View };

class PickerSample final : public View, public PickerViewDataSource, public PickerViewDelegate {
    public:
    void configure() {
        setBackgroundColor(Color::systemBackground());
        const auto self = std::static_pointer_cast<PickerSample>(shared_from_this());
        picker_->setDataSource(self);
        picker_->setDelegate(self);
        columns_->setSegments({{"1 column"}, {"2 columns"}, {"3 columns"}, {"4 columns"}});
        columns_->setSelectedSegmentIndex(1);
        styles_->setSegments({{"Titles"}, {"Attributed"}, {"Views"}});
        styles_->setSelectedSegmentIndex(0);
        const std::weak_ptr<PickerSample> weak = self;
        columns_->setAction([weak](auto) {
            if (auto sample = weak.lock()) {
                sample->count_ = static_cast<int>(sample->columns_->selectedSegmentIndex().value()) + 1;
                sample->reload();
            }
        });
        styles_->setAction([weak](auto) {
            if (auto sample = weak.lock()) {
                sample->style_ = static_cast<RowStyle>(sample->styles_->selectedSegmentIndex().value());
                sample->reload();
            }
        });
        readout_->setTextAlignment(TextAlignment::Center);
        readout_->setFont(Font::preferredFont(FontTextStyle::Title2));
        readout_->setAdjustsFontForContentSizeCategory(true);
        addSubview(columns_);
        addSubview(styles_);
        addSubview(readout_);
        addSubview(picker_);
        reload();
    }

    int numberOfComponents(PickerView &) override {
        return count_;
    }

    int numberOfRowsInComponent(PickerView &, int component) override {
        switch (count_) {
            case 1:
                return weekdays.size();
            case 2:
                return component == 0 ? 24 : 60;
            case 3:
                if (component == 1) {
                    return daysInMonth();
                }
                return component == 0 ? 12 : 20;
            default:
                return 10;
        }
    }

    std::optional<double> widthForComponent(PickerView &, int component) override {
        if (count_ == 3) {
            constexpr std::array widths{90.0, 54.0, 84.0};
            return widths[component];
        }
        return std::nullopt;
    }

    std::optional<double> rowHeightForComponent(PickerView &, int) override {
        if (style_ == RowStyle::View) {
            return 40;
        }
        return std::nullopt;
    }

    std::string titleForRow(PickerView &, int row, int component) override {
        return title(row, component);
    }

    std::optional<AttributedString> attributedTitleForRow(PickerView &, int row, int component) override {
        if (style_ == RowStyle::Attributed) {
            return AttributedString(title(row, component), {.foregroundColor = Color::systemIndigo()});
        }
        return std::nullopt;
    }

    std::shared_ptr<View>
    viewForRow(PickerView &, int row, int component, const std::shared_ptr<View> &reuse) override {
        if (style_ != RowStyle::View) {
            return nullptr;
        }
        auto label = std::dynamic_pointer_cast<Label>(reuse);
        if (!label) {
            label = std::make_shared<Label>();
            label->setFont(Font::systemFont(17, FontWeight::Semibold));
            label->setTextAlignment(TextAlignment::Center);
            label->setBackgroundColor(Color::secondarySystemFill());
            label->layer()->setCornerRadius(7);
            label->setClipsToBounds(true);
        }
        label->setText(title(row, component));
        const auto width = label->sizeThatFits({300, 28}).width + 18;
        label->setBounds({0, 0, width, 28});
        return label;
    }

    void didSelectRow(PickerView &, int row, int component) override {
        auto &selection = rows_[count_ - 1];
        selection[component] = row;
        if (count_ == 3 && component != 1) {
            selection[1] = std::min(selection[1], daysInMonth() - 1);
            picker_->reloadComponent(1);
            picker_->selectRow(selection[1], 1);
        }
        updateReadout();
    }

    protected:
    void layoutSubviews() override {
        const auto size = bounds().size;
        const auto safe = safeAreaInsets();
        const double width = std::clamp(size.width - safe.left - safe.right, 0.0, 320.0);
        const double available = std::max(0.0, size.height - safe.top - safe.bottom);
        const double height = std::min(picker_->sizeThatFits(size).height, std::max(0.0, available - 124));
        const double x = safe.left + (size.width - safe.left - safe.right - width) / 2;
        const double y = safe.top + std::max(0.0, (available - height - 124) / 2);
        columns_->setFrame({x, y, width, 32});
        styles_->setFrame({x, y + 40, width, 32});
        readout_->setFrame({x, y + 80, width, 36});
        picker_->setFrame({x, y + 124, width, height});
    }

    private:
    int daysInMonth() const {
        const auto &date = rows_[2];
        const auto month = std::chrono::year{2020 + date[2]} / (date[0] + 1);
        return static_cast<unsigned>((month / std::chrono::last).day());
    }

    std::string title(int row, int component) const {
        switch (count_) {
            case 1:
                return weekdays[row];
            case 2:
                return (row < 10 ? "0" : "") + std::to_string(row);
            case 3:
                if (component == 0) {
                    return months[row];
                }
                return std::to_string(component == 1 ? row + 1 : 2020 + row);
            default:
                return std::to_string(row);
        }
    }

    void reload() {
        picker_->reloadAllComponents();
        for (int component = 0; component < count_; ++component) {
            picker_->selectRow(rows_[count_ - 1][component], component);
        }
        updateReadout();
    }

    void updateReadout() {
        const auto &selection = rows_[count_ - 1];
        std::string text = title(selection[0], 0);
        for (int component = 1; component < count_; ++component) {
            if (count_ == 2) {
                text += ":";
            } else if (count_ == 3) {
                text += component == 1 ? " " : ", ";
            }
            text += title(selection[component], component);
        }
        readout_->setText(text);
    }

    int count_ = 2;
    RowStyle style_ = RowStyle::Title;
    std::array<std::array<int, 4>, 4> rows_ = initialRows;
    std::shared_ptr<SegmentedControl> columns_ = std::make_shared<SegmentedControl>();
    std::shared_ptr<SegmentedControl> styles_ = std::make_shared<SegmentedControl>();
    std::shared_ptr<Label> readout_ = std::make_shared<Label>();
    std::shared_ptr<PickerView> picker_ = std::make_shared<PickerView>();
};
} // namespace

std::shared_ptr<uiui::View> makePickerViewDemo() {
    auto sample = std::make_shared<PickerSample>();
    sample->configure();
    return sample;
}
