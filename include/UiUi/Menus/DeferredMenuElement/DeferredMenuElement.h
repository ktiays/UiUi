//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Menus/MenuElement/MenuElement.h"
#include <functional>

namespace uiui {
// A placeholder whose elements are supplied when a menu containing it is displayed,
// the counterpart of UIDeferredMenuElement. A displayed menu shows a loading row until
// the provider calls its completion, which may happen later on the UI thread.
class DeferredMenuElement final : public MenuElement {
    public:
    using Completion = std::function<void(std::vector<std::shared_ptr<MenuElement>>)>;
    using Provider = std::function<void(Completion)>;

    // The provider runs once; later presentations reuse its elements.
    static std::shared_ptr<DeferredMenuElement> create(Provider provider);

    // The provider runs every time a menu containing the element is displayed.
    static std::shared_ptr<DeferredMenuElement> createUncached(Provider provider);

    ~DeferredMenuElement() override;

    bool cachesElements() const {
        return cachesElements_;
    }

    bool isFulfilled() const {
        return fulfilled_;
    }

    const std::vector<std::shared_ptr<MenuElement>> &fulfilledElements() const {
        return fulfilledElements_;
    }

    // Requests the elements unless they are cached. The callback runs when the provider
    // completes; a completion that arrives after another request began is ignored.
    // Returns false when cached elements make a request unnecessary.
    bool fulfill(std::function<void(DeferredMenuElement &)> didFulfill);

    bool isLeaf() const override {
        return false;
    }

    bool isVisible() const override;

    bool canBeHighlighted() const override {
        return false;
    }

    std::shared_ptr<MenuElement> copy() const override;

    private:
    DeferredMenuElement(Provider provider, bool caches);

    std::shared_ptr<Provider> provider_;
    std::vector<std::shared_ptr<MenuElement>> fulfilledElements_;
    uint64_t request_ = 0;
    bool requesting_ = false;
    bool cachesElements_ = true;
    bool fulfilled_ = false;
};
} // namespace uiui
