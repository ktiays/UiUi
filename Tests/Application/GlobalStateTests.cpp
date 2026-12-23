#include "Source/Application/Internal/GlobalState.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using uiui::detail::GlobalState;
using uiui::detail::Subscription;

void require(bool condition, const std::string &message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

GlobalState &state() {
    return GlobalState::shared();
}

void values() {
    require(state().glassTintAmount() == 0.5, "The amount must start at 0.5");
    int calls = 0;
    const auto subscription = state().observeGlassTintAmount([&] { ++calls; });
    require(calls == 0, "Observing must not call back");
    state().setGlassTintAmount(0.5);
    require(calls == 0, "The starting value again is no change");
    state().setGlassTintAmount(0);
    state().setGlassTintAmount(0);
    require(calls == 1 && state().glassTintAmount() == 0, "The same value again must not notify");
    state().setGlassTintAmount(1);
    require(calls == 2 && state().glassTintAmount() == 1, "A new value must notify once");
    for (const double amount : {-0.1, 1.1, std::nan("")}) {
        bool rejected = false;
        try {
            state().setGlassTintAmount(amount);
        } catch (const std::invalid_argument &) {
            rejected = true;
        }
        require(
            rejected && calls == 2 && state().glassTintAmount() == 1,
            "An amount outside 0 to 1 must change nothing"
        );
    }
}

void subscriptions() {
    state().setGlassTintAmount(0.5);
    int first = 0;
    int second = 0;
    Subscription kept;
    require(!kept, "An empty subscription observes nothing");
    {
        auto local = state().observeGlassTintAmount([&] { ++first; });
        kept = state().observeGlassTintAmount([&] { ++second; });
        require(local && kept, "A subscription must observe");
        state().setGlassTintAmount(0.1);
        require(first == 1 && second == 1, "Every observer must run");
    }
    state().setGlassTintAmount(0.2);
    require(first == 1 && second == 2, "A destroyed subscription must end");
    auto moved = std::move(kept);
    state().setGlassTintAmount(0.3);
    require(second == 3 && moved && !kept, "Moving a subscription must keep it");
    moved = state().observeGlassTintAmount([&] { ++first; });
    state().setGlassTintAmount(0.4);
    require(first == 2 && second == 3, "Assigning over a subscription must end it");
    moved = {};
    state().setGlassTintAmount(0.5);
    require(first == 2 && second == 3, "No observer must be left");
}

// Observers that change the subscriptions, or the amount, while they run.
void delivery() {
    state().setGlassTintAmount(0.5);
    std::vector<std::string> calls;
    Subscription early;
    Subscription own;
    Subscription late;
    Subscription added;
    early = state().observeGlassTintAmount([&] { calls.push_back("early"); });
    own = state().observeGlassTintAmount([&, name = std::string("an observer that ends itself")] {
        early = {};
        late = {};
        added = state().observeGlassTintAmount([&] { calls.push_back("added"); });
        own = {};
        // The callback, and what it captured, must outlive its own subscription.
        calls.push_back(name);
    });
    late = state().observeGlassTintAmount([&] { calls.push_back("late"); });
    state().setGlassTintAmount(0.6);
    require(
        calls == std::vector<std::string>{"early", "an observer that ends itself"},
        "An observer ended during a delivery must not run, nor one added during it"
    );
    calls.clear();
    state().setGlassTintAmount(0.7);
    require(calls == std::vector<std::string>{"added"}, "The next change must reach the new observer alone");

    std::vector<double> seen;
    const auto corrects = state().observeGlassTintAmount([] { state().setGlassTintAmount(1); });
    const auto reads = state().observeGlassTintAmount([&] { seen.push_back(state().glassTintAmount()); });
    state().setGlassTintAmount(0.8);
    require(!seen.empty(), "A change made by an observer must be delivered");
    for (const double amount : seen) {
        require(amount == 1, "Observers must read the latest value");
    }
}
} // namespace

int main() {
    try {
        values();
        subscriptions();
        delivery();
        std::cout << "UiUi global state tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
