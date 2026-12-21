//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Menus/DeferredMenuElement/DeferredMenuElement.h"

namespace uiui {
DeferredMenuElement::DeferredMenuElement(Provider provider, bool caches)
    : MenuElement({}, nullptr), provider_(std::make_shared<Provider>(std::move(provider))),
      cachesElements_(caches) {}

DeferredMenuElement::~DeferredMenuElement() = default;

std::shared_ptr<DeferredMenuElement> DeferredMenuElement::create(Provider provider) {
    return std::shared_ptr<DeferredMenuElement>(new DeferredMenuElement(std::move(provider), true));
}

std::shared_ptr<DeferredMenuElement> DeferredMenuElement::createUncached(Provider provider) {
    return std::shared_ptr<DeferredMenuElement>(new DeferredMenuElement(std::move(provider), false));
}

bool DeferredMenuElement::fulfill(std::function<void(DeferredMenuElement &)> didFulfill) {
    if (cachesElements_ && (fulfilled_ || requesting_)) {
        return false;
    }
    if (!cachesElements_) {
        fulfilled_ = false;
        fulfilledElements_.clear();
    }
    if (!provider_ || !*provider_) {
        fulfilled_ = true;
        if (didFulfill) {
            didFulfill(*this);
        }
        return true;
    }
    requesting_ = true;
    const uint64_t request = ++request_;
    const auto weak = std::weak_ptr(std::static_pointer_cast<DeferredMenuElement>(shared_from_this()));
    const auto provider = provider_;
    (*provider)([weak, request, didFulfill](std::vector<std::shared_ptr<MenuElement>> elements) {
        const auto self = weak.lock();
        if (!self || self->request_ != request || !self->requesting_) {
            return;
        }
        std::erase(elements, nullptr);
        self->requesting_ = false;
        self->fulfilled_ = true;
        self->fulfilledElements_ = std::move(elements);
        if (didFulfill) {
            didFulfill(*self);
        }
    });
    return true;
}

bool DeferredMenuElement::isVisible() const {
    // The loading row stands in for the elements until they arrive.
    if (!fulfilled_) {
        return true;
    }
    for (const auto &element : fulfilledElements_) {
        if (element->isVisible()) {
            return true;
        }
    }
    return false;
}

std::shared_ptr<MenuElement> DeferredMenuElement::copy() const {
    auto result = std::shared_ptr<DeferredMenuElement>(new DeferredMenuElement({}, cachesElements_));
    result->provider_ = provider_;
    if (cachesElements_ && fulfilled_) {
        result->fulfilled_ = true;
        result->fulfilledElements_ = fulfilledElements_;
    }
    return result;
}
} // namespace uiui
