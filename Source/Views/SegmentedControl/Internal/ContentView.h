//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Text/Font/Font.h"
#include "UiUi/Views/SegmentedControl/SegmentedControl.h"

namespace uiui::detail::segmentedControl {
class SegmentView;

// The system font at 13 points, medium when selected.
Font titleFont(bool selected);

// The title in the wider of its two fonts.
ipr::Size titleSize(const std::string &title);

class ContentView : public View {
    public:
    ContentView();

    ~ContentView() override;

    void setSegments(const std::vector<Segment> &segments);

    void layoutSegments(const std::vector<ipr::Rect> &frames);

    // The segment views in logical order.
    const std::vector<std::shared_ptr<SegmentView>> &segmentViews() const;

    std::shared_ptr<ipr::Layer> contentSource() const;

    protected:
    void layoutSubviews() override;

    void didMoveToWindow() override;

    private:
    void ensureRow();

    void resetCapture();

    struct Storage;
    std::unique_ptr<Storage> storage_;
};
} // namespace uiui::detail::segmentedControl
