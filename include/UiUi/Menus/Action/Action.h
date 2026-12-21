//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Menus/MenuElement/MenuElement.h"
#include <functional>

namespace uiui {
class Responder;

// A menu leaf with a handler, the counterpart of UIAction.
class Action final : public MenuElement {
    public:
    using Handler = std::function<void(Action &)>;

    static std::shared_ptr<Action> create(
        std::string title,
        std::shared_ptr<const Image> image = nullptr,
        std::string identifier = {},
        Handler handler = {}
    );

    static std::shared_ptr<Action> create(std::string title, Handler handler) {
        return create(std::move(title), nullptr, {}, std::move(handler));
    }

    ~Action() override;

    void setTitle(std::string title) {
        setTitleValue(std::move(title));
    }

    void setImage(std::shared_ptr<const Image> image) {
        setImageValue(std::move(image));
    }

    // Displayed instead of image() while the state is On.
    std::shared_ptr<const Image> selectedImage() const {
        return selectedImage_;
    }

    void setSelectedImage(std::shared_ptr<const Image> image) {
        selectedImage_ = std::move(image);
    }

    const std::string &identifier() const {
        return identifier_;
    }

    const std::string &discoverabilityTitle() const {
        return discoverabilityTitle_;
    }

    void setDiscoverabilityTitle(std::string title) {
        discoverabilityTitle_ = std::move(title);
    }

    MenuElementAttributes attributes() const {
        return attributes_;
    }

    void setAttributes(MenuElementAttributes attributes) {
        attributes_ = attributes;
    }

    bool keepsMenuPresented() const {
        return contains(attributes_, MenuElementAttributes::KeepsMenuPresented);
    }

    MenuElementState state() const {
        return state_;
    }

    // Menus with single selection observe their leaves and turn off the other children.
    void setState(MenuElementState state);

    const Handler &handler() const {
        return handler_;
    }

    void setHandler(Handler handler) {
        handler_ = std::move(handler);
    }

    // The sender is available from sender() while the handler runs.
    std::shared_ptr<Responder> sender() const {
        return sender_.lock();
    }

    // Observing single-selection menus turn this action on first, as UIKit does.
    void performWithSender(const std::shared_ptr<Responder> &sender);

    bool isLeaf() const override {
        return true;
    }

    bool isVisible() const override;

    bool canBeHighlighted() const override;

    std::shared_ptr<MenuElement> copy() const override;

    private:
    friend class Menu;
    Action(std::string title, std::shared_ptr<const Image> image, std::string identifier, Handler handler);

    void setState(MenuElementState state, bool notifyingObservers);

    void addStateObserver(const std::shared_ptr<Menu> &menu);

    std::string identifier_;
    std::string discoverabilityTitle_;
    std::shared_ptr<const Image> selectedImage_;
    MenuElementAttributes attributes_ = MenuElementAttributes::None;
    MenuElementState state_ = MenuElementState::Off;
    Handler handler_;
    std::weak_ptr<Responder> sender_;
    std::vector<std::weak_ptr<Menu>> stateObservers_;
};
} // namespace uiui
