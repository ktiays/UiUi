//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Images/Image.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace uiui {
class Menu;

enum class MenuElementAttributes : uint32_t {
    None = 0,
    Disabled = 1 << 0,
    Destructive = 1 << 1,
    Hidden = 1 << 2,
    KeepsMenuPresented = 1 << 3,
};

constexpr MenuElementAttributes operator|(MenuElementAttributes a, MenuElementAttributes b) {
    return static_cast<MenuElementAttributes>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

constexpr MenuElementAttributes operator&(MenuElementAttributes a, MenuElementAttributes b) {
    return static_cast<MenuElementAttributes>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}

constexpr bool contains(MenuElementAttributes value, MenuElementAttributes flag) {
    return (value & flag) == flag && flag != MenuElementAttributes::None;
}

enum class MenuElementState { Off, On, Mixed };

enum class MenuElementSize { Small, Medium, Large, Automatic };

// Elements are shared objects used on the UI thread. A menu copies its elements when it is
// attached to a bar button item, so later changes to the original elements do not reach it.
class MenuElement : public std::enable_shared_from_this<MenuElement> {
    public:
    virtual ~MenuElement();

    MenuElement(const MenuElement &) = delete;

    MenuElement &operator=(const MenuElement &) = delete;

    const std::string &title() const {
        return title_;
    }

    const std::string &subtitle() const {
        return subtitle_;
    }

    void setSubtitle(std::string subtitle);

    std::shared_ptr<const Image> image() const {
        return image_;
    }

    virtual bool isLeaf() const = 0;

    // Leaves are hidden by their Hidden attribute; menus without a visible child are hidden.
    virtual bool isVisible() const = 0;

    // Leaves are highlightable unless disabled; menus always are.
    virtual bool canBeHighlighted() const = 0;

    // A deep copy: menus copy their children, actions copy their handler and state.
    virtual std::shared_ptr<MenuElement> copy() const = 0;

    protected:
    MenuElement(std::string title, std::shared_ptr<const Image> image);

    void setTitleValue(std::string title) {
        title_ = std::move(title);
    }

    void setImageValue(std::shared_ptr<const Image> image) {
        image_ = std::move(image);
    }

    private:
    friend class Menu;
    std::string title_;
    std::string subtitle_;
    std::shared_ptr<const Image> image_;
};
} // namespace uiui
