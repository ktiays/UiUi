#include "Source/Application/Internal/GlobalState.h"
#include <stdexcept>

namespace uiui::detail {
GlobalState &GlobalState::shared() {
    static GlobalState state;
    return state;
}

void GlobalState::setGlassTintAmount(double amount) {
    // Written so that a NaN is rejected too.
    if (!(amount >= 0 && amount <= 1)) {
        throw std::invalid_argument("A glass tint amount must be between 0 and 1");
    }
    if (amount == glassTintAmount_) {
        return;
    }
    glassTintAmount_ = amount;
    // Observers may subscribe and unsubscribe while they run, so they run from a copy of the list. The lock
    // skips an observer that has ended since and keeps the one that runs alive until it returns.
    const auto observers = glassTintAmountObservers_;
    for (const auto &observer : observers) {
        if (const auto callback = observer.lock()) {
            (*callback)();
        }
    }
}

Subscription GlobalState::observeGlassTintAmount(std::function<void()> callback) {
    std::erase_if(glassTintAmountObservers_, [](const auto &observer) { return observer.expired(); });
    const auto registered = std::make_shared<const std::function<void()>>(std::move(callback));
    glassTintAmountObservers_.push_back(registered);
    return Subscription(registered);
}
} // namespace uiui::detail
