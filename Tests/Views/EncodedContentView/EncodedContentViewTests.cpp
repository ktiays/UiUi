//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/EncodedContentView/EncodedContentView.h"
#include "UiUi/Application/WindowScene.h"
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace uiui;

namespace {
void require(bool value, const char *message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

struct Fixture {
    std::shared_ptr<WindowScene> scene_ = std::make_shared<WindowScene>();
    std::shared_ptr<Window> window_ = std::make_shared<Window>();
    std::shared_ptr<EncodedContentView> view_ = std::make_shared<EncodedContentView>("light");

    Fixture() {
        scene_->setBounds({0, 0, 400, 300});
        window_->setFrame({0, 0, 400, 300});
        scene_->addWindow(window_);
        window_->makeKeyAndVisible();
        view_->setFrame({0, 0, 400, 300});
    }
};

struct Uniforms {
    std::array<float, 2> resolution{};
    float time = 0;
    float power = 0;
};

// The view's layer shows its content, whose configuration the view forwards.
void contentConfiguration() {
    Fixture f;
    require(f.view_->layer()->content() == f.view_->content(), "the layer shows the view's content");
    require(f.view_->encoder() == "light", "the content names the view's encoder");
    require(f.view_->pixelFormat() == ipr::PixelFormat::BGRA8Unorm, "BGRA8Unorm by default, as CAMetalLayer");
    require(f.view_->setPixelFormat(ipr::PixelFormat::RG16Float), "RG16Float is admitted");
    require(!f.view_->setPixelFormat(ipr::PixelFormat::RGBA16Unorm), "RGBA16Unorm is not");
    require(f.view_->pixelFormat() == ipr::PixelFormat::RG16Float, "a refused format changes nothing");
    require(!f.view_->drawableSize(), "the drawable follows the bounds by default");
    require(f.view_->setDrawableSize(ipr::Size{50, 37.5}), "a drawable size in range is kept");
    require(
        f.view_->drawableSize() == std::optional<ipr::Size>(ipr::Size{50, 37}),
        "and truncated to whole pixels"
    );
    require(!f.view_->setDrawableSize(ipr::Size{0, 10}), "an empty side is ignored");
    f.view_->setContentOpaque(true);
    require(f.view_->isContentOpaque() && f.view_->content()->isOpaque(), "opaque content");
    const auto pixels = f.view_->content()->drawnPixelSize({400, 300}, 3);
    require(pixels[0] == 50 && pixels[1] == 37, "the explicit size wins over the bounds");
}

// A new parameter block is a content change the layer reports, with its bytes.
void parametersReachTheContent() {
    Fixture f;
    f.window_->addSubview(f.view_);
    int contentChanges = 0;
    f.view_->content()->addChangeObserver(&contentChanges, [&contentChanges](bool layoutOnly) {
        if (!layoutOnly) {
            ++contentChanges;
        }
    });
    Uniforms uniforms;
    uniforms.time = 1.5f;
    f.view_->setParameters(uniforms);
    const auto &block = f.view_->content()->parameters();
    require(block && block->size() == sizeof(Uniforms), "the block holds the uniforms");
    Uniforms read;
    std::memcpy(&read, block->data(), sizeof(read));
    require(read.time == 1.5f, "with their values");
    require(f.view_->content()->parametersRevision() == 1 && contentChanges == 1, "one change per block");
    f.view_->content()->removeChangeObserver(&contentChanges);
}

// The update handler runs once per display update while the view is in a window and not paused.
void updateHandlerFollowsWindowAndPause() {
    Fixture f;
    int updates = 0;
    double lastTarget = 0;
    f.view_->setUpdateHandler([&](EncodedContentView &view, const UpdateInfo &info) {
        ++updates;
        lastTarget = info.targetTimestamp;
        Uniforms uniforms;
        uniforms.time = static_cast<float>(info.targetTimestamp);
        view.setParameters(uniforms);
    });
    require(!f.view_->hasUpdateLink(), "no link outside a window");
    f.scene_->update(UpdateInfo{0, 1.0 / 60});
    require(updates == 0, "no update outside a window");

    f.window_->addSubview(f.view_);
    require(f.view_->hasUpdateLink() && f.scene_->hasPendingUpdates(), "a window attaches the link");
    f.scene_->update(UpdateInfo{1.0 / 60, 2.0 / 60});
    f.scene_->update(UpdateInfo{2.0 / 60, 3.0 / 60});
    require(updates == 2 && lastTarget == 3.0 / 60, "one call per display update");
    require(f.view_->content()->parametersRevision() == 2, "each update set a block");

    f.view_->setPaused(true);
    require(!f.view_->hasUpdateLink(), "pausing drops the link");
    f.scene_->update(UpdateInfo{3.0 / 60, 4.0 / 60});
    require(updates == 2, "no update while paused");
    f.view_->setPaused(false);
    f.scene_->update(UpdateInfo{4.0 / 60, 5.0 / 60});
    require(updates == 3, "resuming updates again");

    f.view_->removeFromSuperview();
    require(!f.view_->hasUpdateLink(), "leaving the window drops the link");
    f.scene_->update(UpdateInfo{5.0 / 60, 6.0 / 60});
    require(updates == 3, "no update outside a window");

    f.window_->addSubview(f.view_);
    f.view_->setUpdateHandler({});
    require(!f.view_->hasUpdateLink(), "clearing the handler drops the link");
}

// A released view stops updating: the link does not keep it alive.
void releasedViewsStopUpdating() {
    Fixture f;
    int updates = 0;
    std::weak_ptr<EncodedContentView> weak = f.view_;
    f.window_->addSubview(f.view_);
    f.view_->setUpdateHandler([&](EncodedContentView &, const UpdateInfo &) { ++updates; });
    f.scene_->update(UpdateInfo{0, 1.0 / 60});
    require(updates == 1, "the attached view updates");
    f.view_->removeFromSuperview();
    f.view_.reset();
    require(weak.expired(), "the link holds the view weakly");
    f.scene_->update(UpdateInfo{1.0 / 60, 2.0 / 60});
    require(updates == 1, "a released view does not update");
}

// An explicit drawable size is shown at the display's scale.
void contentScaleFollowsTheDisplay() {
    Fixture f;
    TraitCollection traits = f.scene_->traitCollection();
    traits.displayScale = 3;
    f.scene_->setTraitCollection(traits);
    f.window_->addSubview(f.view_);
    require(f.view_->content()->scale() == 3, "the content's scale is the display's");
}
} // namespace

int main() {
    try {
        contentConfiguration();
        parametersReachTheContent();
        updateHandlerFollowsWindowAndPause();
        releasedViewsStopUpdating();
        contentScaleFollowsTheDisplay();
        std::cout << "Encoded content view tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
