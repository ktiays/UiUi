//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Components/Button/ButtonDemo.h"
#include "UiUi/Views/Button/Button.h"
#include "UiUi/Resources/ResourceBundle.h"

std::shared_ptr<uiui::View> makeButtonDemo() {
    using namespace uiui;
    auto root = std::make_shared<View>();
    root->setBackgroundColor(Color::systemGroupedBackground());
    auto custom = std::make_shared<Button>();
    custom->setTitle("Custom");
    custom->setTitle("Pressed", ControlState::Highlighted);
    custom->setTitleColor(Color::label());
    custom->setFrame({40, 40, 170, 48});
    root->addSubview(custom);
    auto system = std::make_shared<Button>(ButtonType::System);
    system->setTitle("System action");
    system->setFrame({240, 40, 180, 48});
    root->addSubview(system);
    for (int index = 0; index < 4; ++index) {
        auto b = std::make_shared<Button>(ButtonType::System);
        ButtonConfiguration c;
        c.style = static_cast<ButtonConfiguration::Style>(index);
        c.title = std::array{"Plain", "Gray", "Tinted", "Filled"}[index];
        c.subtitle = "Configuration";
        c.titlePadding = 3;
        c.cornerRadius = 10;
        b->setConfiguration(c);
        b->setFrame({40.0 + (index % 2) * 250, 125.0 + (index / 2) * 95, 210, 66});
        root->addSubview(b);
    }
    auto toggle = std::make_shared<Button>(ButtonType::System);
    ButtonConfiguration c;
    c.style = ButtonConfiguration::Style::Tinted;
    c.title = "Select";
    toggle->setConfiguration(c);
    toggle->setChangesSelectionAsPrimaryAction(true);
    toggle->setConfigurationUpdateHandler([](auto b) {
        auto c = *b->configuration();
        c.title = b->isSelected() ? "Selected" : "Select";
        c.style = b->isSelected() ? ButtonConfiguration::Style::Filled : ButtonConfiguration::Style::Tinted;
        b->setConfiguration(c);
    });
    toggle->setFrame({40, 325, 210, 48});
    root->addSubview(toggle);
    auto disabled = std::make_shared<Button>(ButtonType::System);
    c.title = "Disabled";
    c.style = ButtonConfiguration::Style::Filled;
    disabled->setConfiguration(c);
    disabled->setEnabled(false);
    disabled->setFrame({290, 325, 210, 48});
    root->addSubview(disabled);
    return root;
}
