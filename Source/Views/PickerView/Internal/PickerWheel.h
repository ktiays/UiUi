//
//  Created by ktiays on 2026/11/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/PickerView/PickerView.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include "UiUi/Feedback/SelectionFeedbackGenerator/SelectionFeedbackGenerator.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include "UiUi/Views/Label/Label.h"
#include "Scene/GradientLayer.h"
#include <array>
#include <map>

namespace uiui::detail {
class PickerWheel final : public ScrollView, private ScrollViewDelegate {
    public:
    static std::shared_ptr<PickerWheel> create(const std::shared_ptr<PickerView> &picker, int component);

    void reload(int rows, std::optional<double> width, std::optional<double> height);

    std::optional<double> requestedWidth() const {
        return width_;
    }

    double columnWidth(double defaultWidth) const;

    double requestedHeight(double defaultHeight) const;

    void layoutWheel(ipr::Rect frame, double height, double bandHeight, double pickerWidth);

    int numberOfRows() const {
        return count_;
    }

    int selectedRow() const;

    void select(int row, bool animated);

    std::shared_ptr<View> customView(int row) const;

    private:
    struct Row {
        std::shared_ptr<View> holder_;
        std::shared_ptr<View> custom_;
        std::shared_ptr<Label> label_;
        bool fillsRow_ = false;
    };

    struct Region {
        std::shared_ptr<View> clip_;
        std::shared_ptr<ipr::GradientLayer> mask_;
        std::map<int, Row> rows_;
        std::vector<Row> reusable_;
    };

    std::weak_ptr<PickerView> picker_;
    int component_ = 0;
    int count_ = 0;
    int selection_ = 0;
    int lastTick_ = -1;
    bool userScrolling_ = false;
    bool configuring_ = false;
    std::optional<double> width_;
    std::optional<double> height_;
    double rowHeight_ = 0;
    double bandHeight_ = 0;
    double pickerWidth_ = 0;
    std::array<Region, 3> regions_;
    std::shared_ptr<SelectionFeedbackGenerator> feedback_;

    void updateRows();

    void configureRow(Row &row, int index, bool center);

    void tapped(TapGestureRecognizer &tap);

    int nearestRow(double offset) const;

    void finishSelection();

    void scrollViewDidScroll(ScrollView &) override;

    void scrollViewWillBeginDragging(ScrollView &) override;

    void scrollViewWillEndDragging(ScrollView &, ipr::Point, ipr::Point &target) override;

    void scrollViewDidEndDragging(ScrollView &, bool decelerates) override;

    void scrollViewDidEndDecelerating(ScrollView &) override;

    void scrollViewDidEndScrollingAnimation(ScrollView &) override;
};
} // namespace uiui::detail
