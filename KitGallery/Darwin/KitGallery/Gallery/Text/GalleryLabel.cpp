//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Gallery/Text/GalleryLabel.h"

std::shared_ptr<uiui::Label>
makeGalleryLabel(std::string text, double fontSize, bool emphasized, size_t lines) {
    auto label = std::make_shared<uiui::Label>();
    label->setFont(
        uiui::Font::systemFont(fontSize, emphasized ? uiui::FontWeight::Bold : uiui::FontWeight::Regular)
    );
    label->setNumberOfLines(lines);
    label->setText(std::move(text));
    return label;
}
