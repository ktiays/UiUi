#pragma once

#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace uiui::detail {
// Keeps an observer registered. Destroying it, or assigning another one over it, unregisters the observer.
class [[nodiscard]] Subscription {
    public:
    Subscription() = default;

    Subscription(Subscription &&) noexcept = default;

    Subscription &operator=(Subscription &&) noexcept = default;

    // Whether it keeps an observer registered.
    explicit operator bool() const {
        return callback_ != nullptr;
    }

    private:
    friend class GlobalState;

    explicit Subscription(std::shared_ptr<const std::function<void()>> callback)
        : callback_(std::move(callback)) {}

    // The observer list only refers to the callback, so the callback is registered while this lives.
    std::shared_ptr<const std::function<void()>> callback_;
};

// The system's preferences that every scene and window of the process shares. The host supplies the values.
// It is used on the UI thread, where the observers also run.
class GlobalState {
    public:
    // The Liquid Glass slider's default, and the look of systems without the slider.
    static constexpr double defaultGlassTintAmount = 0.5;

    static GlobalState &shared();

    // Where Regular and Clear glass are between clear (0) and tinted (1): the Liquid Glass slider of iOS 27's
    // and macOS 27's settings.
    double glassTintAmount() const {
        return glassTintAmount_;
    }

    // Throws std::invalid_argument for an amount outside 0 to 1. Observers run only when the amount changes.
    void setGlassTintAmount(double amount);

    // Calls back after each change while the subscription lives. An observer may end any subscription, its
    // own included, during a call; an ended one is not called again.
    [[nodiscard]]
    Subscription observeGlassTintAmount(std::function<void()> callback);

    private:
    GlobalState() = default;

    double glassTintAmount_ = defaultGlassTintAmount;
    std::vector<std::weak_ptr<const std::function<void()>>> glassTintAmountObservers_;
};
} // namespace uiui::detail
