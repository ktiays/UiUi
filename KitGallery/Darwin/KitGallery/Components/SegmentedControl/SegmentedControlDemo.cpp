//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Components/SegmentedControl/SegmentedControlDemo.h"
#include "UiUi/Views/SegmentedControl/SegmentedControl.h"
#include <algorithm>
#include <array>
#include <cstdio>

namespace {
class DemoIconSource final : public ipr::ImageSource {
    public:
    DemoIconSource(size_t kind, size_t width) : kind_(kind), width_(width) {}

    ipr::Size pixelSize() const override {
        return {double(width_ * 3), 54};
    }

    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override {
        if (width < width_ * 3 || height < 54 || contentSize != pixelSize() || width > SIZE_MAX / 4 ||
            height > SIZE_MAX / (width * 4)) {
            return false;
        }
        pixels.assign(width * height * 4, 0);
        for (size_t y = 0; y < 54; ++y) {
            for (size_t x = 0; x < width_ * 3; ++x) {
                const double pointX = (x + 0.5) / 3;
                const double pointY = (y + 0.5) / 3;
                bool filled = false;
                if (kind_ == 0) {
                    filled = pointX >= 1 && pointX < width_ - 1 &&
                             ((pointY >= 2 && pointY < 5) || (pointY >= 7.5 && pointY < 10.5) ||
                              (pointY >= 13 && pointY < 16));
                } else if (kind_ == 1) {
                    filled = ((pointX >= 1 && pointX < width_ / 2.0 - 1) ||
                              (pointX >= width_ / 2.0 + 1 && pointX < width_ - 1)) &&
                             ((pointY >= 2 && pointY < 8) || (pointY >= 10 && pointY < 16));
                } else {
                    const double dx = pointX - width_ / 2.0;
                    const double dy = pointY - 9;
                    filled = dx * dx + dy * dy < 49;
                }
                if (filled) {
                    pixels[(y * width + x) * 4 + 3] = 255;
                }
            }
        }
        return true;
    }

    private:
    size_t kind_;
    size_t width_;
};

std::shared_ptr<const uiui::Image> demoIcon(size_t kind, size_t width = 18) {
    return uiui::Image::fromSource(std::make_shared<DemoIconSource>(kind, width), 3);
}

class SegmentedControlDemoScene final : public uiui::View {
    public:
    void configure() {
        setBackgroundColor(uiui::Color::systemGroupedBackground());
        const ipr::Color colors[] = {
            {0.74, 0.83, 0.98, 1}, {0.80, 0.92, 0.85, 1}, {0.95, 0.84, 0.76, 1}, {0.87, 0.80, 0.95, 1}
        };
        for (size_t index = 0; index < controls_.size(); ++index) {
            auto panel = std::make_shared<uiui::View>();
            panel->setBackgroundColor(uiui::Color(colors[index]));
            panel->layer()->setCornerRadius(18);
            panel->setUserInteractionEnabled(false);
            addSubview(panel);
            panels_[index] = panel;
            auto control = std::make_shared<uiui::SegmentedControl>();
            control->addAction(
                [index](const std::shared_ptr<uiui::Control> &sender) {
                    const auto segmented = std::static_pointer_cast<uiui::SegmentedControl>(sender);
                    if (const auto selected = segmented->selectedSegmentIndex()) {
                        std::fprintf(stderr, "Segmented control row %zu selected %zu\n", index, *selected);
                    }
                },
                uiui::ControlEvent::ValueChanged
            );
            addSubview(control);
            controls_[index] = control;
        }
        controls_[0]->setSegments({{"", demoIcon(0)}, {"", demoIcon(1)}, {"", demoIcon(2)}});
        controls_[0]->setSelectedSegmentIndex(1);
        controls_[1]->setSegments({{"", demoIcon(0)}, {"", demoIcon(1, 30)}, {"", demoIcon(0, 54)}});
        controls_[1]->setApportionsSegmentWidthsByContent(true);
        controls_[1]->setSelectedSegmentIndex(0);
        controls_[2]->setSegments({{"", demoIcon(0)}, {"", demoIcon(1), false}, {"", demoIcon(2)}});
        controls_[2]->setSelectedSegmentIndex(0);
        controls_[3]->setSegments({{"", demoIcon(0)}, {"", demoIcon(1)}, {"", demoIcon(2)}});
        controls_[3]->setMomentary(true);
    }

    protected:
    void layoutSubviews() override {
        const double width = std::max(0.0, std::min(440.0, bounds().size.width - 64));
        const double left = (bounds().size.width - width) / 2;
        const double top = std::max(24.0, (bounds().size.height - 328) / 2);
        for (size_t index = 0; index < controls_.size(); ++index) {
            const double y = top + index * 88;
            panels_[index]->setFrame({left - 12, y, width + 24, 64});
            controls_[index]->setFrame({left, y + 16, width, 32});
        }
    }

    private:
    std::array<std::shared_ptr<uiui::SegmentedControl>, 4> controls_;
    std::array<std::shared_ptr<uiui::View>, 4> panels_;
};
} // namespace

std::shared_ptr<uiui::View> makeSegmentedControlDemo() {
    auto scene = std::make_shared<SegmentedControlDemoScene>();
    scene->configure();
    return scene;
}
