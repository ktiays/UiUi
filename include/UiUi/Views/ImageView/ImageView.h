//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Views/View/View.h"
#include "UiUi/Images/Image.h"

namespace uiui {
namespace detail {
class ImageContentLayout;
} // namespace detail

class ImageView : public View {
    public:
    explicit ImageView(std::shared_ptr<const Image> image = nullptr);

    ~ImageView() override;

    const std::shared_ptr<const Image> &image() const;

    void setImage(std::shared_ptr<const Image> image);

    ipr::Size sizeThatFits(ipr::Size size) const override;

    // Uses IPR's resize, aspect fit/fill and positional content gravity. As UIImageView, a symbol
    // image is drawn again at the size a resize, aspect fit or aspect fill gravity displays it at.
    void setContentGravity(ipr::ContentGravity gravity);

    void setBounds(ipr::Rect bounds) override;

    void setFrame(ipr::Rect frame) override;

    protected:
    void traitCollectionDidChange(const TraitCollection &previous) override;

    void tintColorDidChange() override;

    void monochromaticTreatmentStateDidChange() override;

    bool autoApplyMonochromaticVCM() const override;

    private:
    enum class ViewGeometryMetric { Frame, Bounds };

    void setViewGeometry(ipr::Rect rect, ViewGeometryMetric metric);

    void updateState();

    bool imageSupportsMaterials(const std::shared_ptr<const Image> &image) const;

    std::vector<VibrancyEffect> effectiveContentEffects(const std::shared_ptr<const Image> &image) const;

    void invalidateImageLayouts();

    std::shared_ptr<const Image> currentImage() const;

    void setImageViewContents(const std::shared_ptr<const Image> &image);

    const detail::ImageContentLayout &
    layoutForImage(const std::shared_ptr<const Image> &image, ipr::Size size);

    void applyImageLayout(const detail::ImageContentLayout &layout);

    // Sets the layer's allowsEdgeAntialiasing unless someone else changed it since the image view last set
    // it.
    void setLayerAllowsEdgeAntialiasing(bool allows);

    double preferredContentScaleFactor() const;

    std::shared_ptr<const Image> image_;
    std::shared_ptr<const Image> layoutImage_;
    std::unique_ptr<detail::ImageContentLayout> layout_;
    // the edge antialiasing the image view last gave its layer.
    bool layerAllowsEdgeAntialiasing_ = false;
    // the layer's edge antialiasing was changed by someone else.
    bool edgeAntialiasingSetExternally_ = false;
};
} // namespace uiui
