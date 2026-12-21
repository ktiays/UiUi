//
//  Created by ktiays on 2026/11/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Text/AttributedString/AttributedString.h"
#include "UiUi/Views/View/View.h"

namespace uiui {

class PickerView;

namespace detail {
class PickerWheel;
}

class PickerViewDataSource {
    public:
    virtual ~PickerViewDataSource() = default;

    virtual int numberOfComponents(PickerView &) = 0;

    virtual int numberOfRowsInComponent(PickerView &, int component) = 0;
};

class PickerViewDelegate {
    public:
    virtual ~PickerViewDelegate() = default;

    virtual std::optional<double> widthForComponent(PickerView &, int) {
        return std::nullopt;
    }

    virtual std::optional<double> rowHeightForComponent(PickerView &, int) {
        return std::nullopt;
    }

    virtual std::string titleForRow(PickerView &, int row, int component) {
        return {};
    }

    virtual std::optional<AttributedString> attributedTitleForRow(PickerView &, int row, int component) {
        return std::nullopt;
    }

    virtual std::shared_ptr<View>
    viewForRow(PickerView &, int row, int component, const std::shared_ptr<View> &reusingView) {
        return nullptr;
    }

    virtual void didSelectRow(PickerView &, int row, int component) {}
};

// Each component scrolls independently. The picker holds its delegate and data source weakly.
class PickerView : public View {
    public:
    PickerView();

    void setDataSource(const std::shared_ptr<PickerViewDataSource> &source);

    std::shared_ptr<PickerViewDataSource> dataSource() const;

    void setDelegate(const std::shared_ptr<PickerViewDelegate> &delegate);

    std::shared_ptr<PickerViewDelegate> delegate() const;

    // The selection band is always visible. This legacy flag stores the client's preference.
    bool showsSelectionIndicator() const {
        return showsSelectionIndicator_;
    }

    void setShowsSelectionIndicator(bool shows) {
        showsSelectionIndicator_ = shows;
    }

    int numberOfComponents() const;

    int numberOfRowsInComponent(int component) const;

    ipr::Size rowSizeForComponent(int component) const;

    void reloadAllComponents();

    void reloadComponent(int component);

    void selectRow(int row, int component, bool animated = false);

    int selectedRowInComponent(int component) const;

    // Returns the delegate's visible custom view. Title rows have no public row view.
    std::shared_ptr<View> viewForRow(int row, int component);

    std::shared_ptr<View> hitTest(ipr::Point point) override;

    ipr::Size sizeThatFits(ipr::Size size) const override;

    protected:
    void layoutSubviews() override;

    private:
    double defaultColumnWidth() const;

    double rowHeight() const;

    std::weak_ptr<PickerViewDataSource> dataSource_;
    std::weak_ptr<PickerViewDelegate> delegate_;
    std::vector<std::shared_ptr<detail::PickerWheel>> wheels_;
    std::shared_ptr<View> selectionBand_;
    bool showsSelectionIndicator_ = false;
};
} // namespace uiui
