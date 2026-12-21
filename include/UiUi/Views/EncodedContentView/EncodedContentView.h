//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Animation/UpdateLink/UpdateLink.h"
#include "UiUi/Views/View/View.h"
#include "Scene/EncodedContent.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>

namespace uiui {

// A view whose content client code draws with the platform's GPU API, the role a view backed by a
// CAMetalLayer plays in a UIKit app. The view's layer shows an `ipr::EncodedContent`: each frame IPR runs the
// encoder registered under `encoder()` for the renderer's device (Metal: `ipr::metal::registerContentEncoder`
// with the Apple host's `device`; WebGPU: `ipr::webgpu::registerContentEncoder` with `CanvasHost::device()`)
// in a render pass of its own, then composites the result like any layer content, so the view's opacity,
// clips, masks, filters, and mesh transforms apply to it.
//
// The encoder draws from the parameter block alone (`setParameters`): the block is the content's only
// per-frame input, and a renderer on its own thread reads the block a commit took. A new block redraws the
// view. The update handler is the view's display link: while the view is in a window and not paused, it is
// called on the UI thread once per display update of the window's scene (`WindowScene::createUpdateLink`),
// and it typically advances the client's state and sets the next block.
class EncodedContentView : public View {
    public:
    using UpdateHandler = std::function<void(EncodedContentView &view, const UpdateInfo &info)>;

    explicit EncodedContentView(std::string encoder);

    ~EncodedContentView() override;

    // The identifier of the encoder that draws the view's content.
    const std::string &encoder() const {
        return content_->encoder();
    }

    // The content the view's layer shows.
    const std::shared_ptr<ipr::EncodedContent> &content() const {
        return content_;
    }

    // CAMetalLayer.pixelFormat: BGRA8Unorm (the default), RGB10A2Unorm, RG16Float (luminance and
    // alpha) or RGBA16Float. False, and nothing changes, for another format.
    ipr::PixelFormat pixelFormat() const {
        return content_->pixelFormat();
    }

    bool setPixelFormat(ipr::PixelFormat format) {
        return content_->setPixelFormat(format);
    }

    // Whether every pixel is drawn opaque, as a CAMetalLayer's `opaque`. Default false. An RGB10A2Unorm
    // content is always opaque.
    bool isContentOpaque() const {
        return content_->alpha() == ipr::EncodedContentAlpha::Opaque;
    }

    void setContentOpaque(bool opaque) {
        content_->setAlpha(
            opaque ? ipr::EncodedContentAlpha::Opaque : ipr::EncodedContentAlpha::Premultiplied
        );
    }

    // CAMetalLayer.drawableSize, in pixels: nothing (the default) for the bounds at the display's scale.
    // An explicit size is shown at the display's scale where the content gravity places it by size; under
    // the default gravity it is stretched over the bounds. False, and nothing changes, for a side outside
    // [1, 16384].
    std::optional<ipr::Size> drawableSize() const {
        return content_->pixelSize();
    }

    bool setDrawableSize(std::optional<ipr::Size> size) {
        return content_->setPixelSize(size);
    }

    // Replaces the parameter block the next frame draws with.
    void setParameters(const void *bytes, size_t size) {
        content_->setParameters(bytes, size);
    }

    template <typename Value>
        requires std::is_trivially_copyable_v<Value>
    void setParameters(const Value &value) {
        setParameters(&value, sizeof(Value));
    }

    // Called once per display update while the view is in a window and not paused; empty by default.
    void setUpdateHandler(UpdateHandler handler);

    // Stops and resumes the update handler, as MTKView.paused. Default false.
    bool isPaused() const {
        return paused_;
    }

    void setPaused(bool paused);

    // Whether the view's display link is attached: a handler, a window and not paused.
    bool hasUpdateLink() const {
        return updateLink_ != nullptr;
    }

    protected:
    void didMoveToWindow() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    private:
    // Attaches the display link to the window's scene, or drops it.
    void updateUpdateLink();

    std::shared_ptr<ipr::EncodedContent> content_;
    UpdateHandler updateHandler_;
    std::shared_ptr<UpdateLink> updateLink_;
    std::weak_ptr<WindowScene> linkedScene_;
    bool paused_ = false;
};

} // namespace uiui
