//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Animation/Spring.h"
#include "Tests/Animation/SpringReference.h"
#include <array>
#include <unordered_set>
#include <type_traits>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void near(double actual, double expected, double tolerance = 1e-8) {
    if (!std::isfinite(actual) || std::abs(actual - expected) > tolerance) {
        throw std::runtime_error("Spring numerical check failed");
    }
}

template <typename Function> void rejects(Function function) {
    try {
        function();
    } catch (const std::invalid_argument &) {
        return;
    }
    throw std::runtime_error("Spring accepted invalid input");
}
} // namespace

namespace {
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

// A client-defined vector uses the same protocol as scalar floating-point values.
struct Vector2 {
    double x = 0;
    double y = 0;

    Vector2 operator+(const Vector2 &other) const {
        return {x + other.x, y + other.y};
    }

    Vector2 operator-(const Vector2 &other) const {
        return {x - other.x, y - other.y};
    }

    Vector2 &operator+=(const Vector2 &other) {
        x += other.x;
        y += other.y;
        return *this;
    }

    double magnitudeSquared() const {
        return x * x + y * y;
    }

    void scale(double amount) {
        x *= amount;
        y *= amount;
    }
};
} // namespace

// Trait specialization also supports existing types with no arithmetic members.
struct NamedValue {
    double amount = 0;
};

template <> struct uiui::AdditiveArithmetic<NamedValue> {
    static NamedValue zero() {
        return {};
    }

    static NamedValue add(NamedValue lhs, NamedValue rhs) {
        return {lhs.amount + rhs.amount};
    }

    static NamedValue subtract(NamedValue lhs, NamedValue rhs) {
        return {lhs.amount - rhs.amount};
    }

    static void addAssign(NamedValue &lhs, NamedValue rhs) {
        lhs.amount += rhs.amount;
    }
};

template <> struct uiui::VectorArithmetic<NamedValue> : uiui::AdditiveArithmetic<NamedValue> {
    static double magnitudeSquared(NamedValue value) {
        return value.amount * value.amount;
    }

    static void scale(NamedValue &value, double factor) {
        value.amount *= factor;
    }
};

namespace {
void sameNumber(double actual, double expected, std::size_t row, std::size_t column) {
    if ((std::isnan(actual) && std::isnan(expected)) || actual == expected) {
        return;
    }
    if (std::isfinite(actual) && std::isfinite(expected) &&
        std::abs(actual - expected) <= 1e-10 * std::max(1.0, std::abs(expected))) {
        return;
    }
    std::cerr << "Reference row " << row << ", column " << column << ": " << actual << " != " << expected
              << '\n';
    throw std::runtime_error("Respring reference mismatch");
}

void referenceParity() {
    using uiui::Spring;
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const std::array springs{
        Spring(),
        Spring(0.7, 0.2),
        Spring(0.3, 1.2),
        Spring(0.7, -0.2),
        Spring(0.7, -1.2),
        Spring::fromResponse(0.4, 0.8),
        Spring::fromResponse(0.2, 1.8),
        Spring::fromResponse(1.3, -0.1),
        Spring::fromResponse(1, 1),
        Spring::fromPhysical(0.6, 120, 1.1),
        Spring::fromPhysical(0.6, 0.1, 10, true),
        Spring::fromPhysical(0, 50, 0.4),
        Spring::fromSettlingDuration(0.5, 0.3),
        Spring::fromSettlingDuration(0.4, 0.8),
        Spring::fromSettlingDuration(0.1, 0.1),
        Spring::fromSettlingDuration(0.456, 0.321),
        Spring::fromSettlingDuration(11, 0.9),
        Spring::fromSettlingDuration(2, 20),
        Spring::fromSettlingDuration(0, 0),
        Spring::fromSettlingDuration(inf, inf),
        Spring::fromSettlingDuration(nan, nan),
        Spring::fromSettlingDuration(-inf, -inf),
        Spring::fromSettlingDuration(-inf, inf),
        Spring::fromSettlingDuration(inf, -inf),
        Spring::fromSettlingDuration(0, inf),
        Spring::fromSettlingDuration(inf, 0),
        Spring::fromSettlingDuration(1e2, 1e3),
        Spring::fromSettlingDuration(0.7, 0.6, 0.02)
    };
    for (std::size_t row = 0; row < springs.size(); ++row) {
        const auto &s = springs[row];
        auto expected = springReference::samples[row];
        // Deliberate corrections: signed stiffness, and the derivative's constant term.
        if (expected[0] < 0) {
            const double stiffnessDifference = -2 * expected[2] * expected[0] * expected[0];
            expected[7] += stiffnessDifference;
            expected[10] -= 1.2;
            expected[11] += stiffnessDifference * (1.2 - 0.1);
        }
        const std::array actual{
            s.angularFrequency(),
            s.decayConstant(),
            s.mass(),
            s.duration(),
            s.bounce(),
            s.response(),
            s.dampingRatio(),
            s.stiffness(),
            s.damping(),
            s.value(1.2, 0.1, 0.2),
            s.velocity(1.2, 0.1, 0.2),
            s.force(1.2, 0.1, 0.2),
            s.settlingDuration(),
            s.settlingDuration(10.0, 1.0, 0.01)
        };
        for (std::size_t column = 0; column < actual.size(); ++column) {
            sameNumber(actual[column], expected[column], row, column);
        }
    }
    const Spring undamped(0.5, 1);
    require(std::isinf(undamped.settlingDuration()), "Undamped spring must have infinite settling duration");
    const Spring critical;
    near(critical.settlingDuration(0.0, 0.0, 0.001), 0);
    near(critical.value(1.2, 0.2), critical.value(1.2, 0.0, 0.2));
    near(critical.velocity(1.2, 0.2), critical.velocity(1.2, 0.0, 0.2));
    near(critical.settlingDuration(1.2, 0.01), critical.settlingDuration(1.2, 0.0, 0.01));
    near(Spring::fromResponse(1000, 1).settlingDuration(), 0);
}

void vectorArithmetic() {
    using namespace uiui;
    static_assert(VectorArithmeticValue<float>);
    static_assert(VectorArithmeticValue<double>);
    static_assert(VectorArithmeticValue<Vector2>);
    static_assert(VectorArithmeticValue<NamedValue>);
    static_assert(!VectorArithmeticValue<int>);
    static_assert(std::is_same_v<decltype(Spring().value(1.0f, 0.1)), float>);
    near(AdditiveArithmetic<int>::zero(), 0);
    near(AdditiveArithmetic<int>::add(2, 3), 5);
    near(AdditiveArithmetic<int>::subtract(2, 3), -1);
    int sum = 2;
    AdditiveArithmetic<int>::addAssign(sum, 3);
    near(sum, 5);
    near(VectorArithmetic<float>::magnitudeSquared(2.0f), 4);
    float scalar = 3;
    VectorArithmetic<float>::scale(scalar, 0.5);
    near(scalar, 1.5);
    near(scaled(2.0, 3), 6);
    const Vector2 start{1, 2};
    const Vector2 end{5, 10};
    auto midpoint = interpolated(start, end, 0.5);
    near(midpoint.x, 3);
    near(midpoint.y, 6);
    interpolate(midpoint, end, 2);
    near(midpoint.x, 7);
    near(midpoint.y, 14);
    near(start.x, 1);
    near(start.y, 2);
    for (double ratio : {0.0, 0.6, 1.0, 1.8}) {
        const auto s = Spring::fromResponse(0.5, ratio);
        const Vector2 target{10, -4};
        const Vector2 initialVelocity{-3, 2};
        for (double time : {0.0, 0.2, 0.7}) {
            const auto value = s.value(target, initialVelocity, time);
            const auto velocity = s.velocity(target, initialVelocity, time);
            near(value.x, s.value(10, -3, time));
            near(value.y, s.value(-4, 2, time));
            near(velocity.x, s.velocity(10, -3, time));
            near(velocity.y, s.velocity(-4, 2, time));
            const auto force = s.force(target, value, velocity);
            near(force.x, s.force(10, value.x, velocity.x));
            near(force.y, s.force(-4, value.y, velocity.y));
            near(s.value(10.0f, -3.0f, time), value.x, 1e-5);
            near(s.velocity(10.0f, -3.0f, time), velocity.x, 1e-4);
        }
        auto position = start;
        auto velocity = initialVelocity;
        double x = start.x;
        double vx = velocity.x;
        for (int i = 0; i < 20; ++i) {
            const Vector2 destination = i < 10 ? target : end;
            s.update(position, velocity, destination, 0.01);
            s.update(x, vx, destination.x, 0.01);
            near(position.x, x);
            near(velocity.x, vx);
        }
        const double vectorDuration = s.settlingDuration(Vector2{3, 4}, Vector2{0.6, 0.8}, 0.001);
        sameNumber(vectorDuration, s.settlingDuration(5, 1, 0.001), 0, 0);
        sameNumber(s.settlingDuration(Vector2{3, 4}), s.settlingDuration(5), 0, 0);
        near(s.value(target, 0.2).x, s.value(10, 0.2));
        near(s.velocity(target, 0.2).x, s.velocity(10, 0.2));
        near(s.value(NamedValue{2}, 0.2).amount, s.value(2, 0.2));
        NamedValue namedPosition{0};
        NamedValue namedVelocity{0};
        s.update(namedPosition, namedVelocity, NamedValue{2}, 0.2);
        near(namedPosition.amount, s.value(2, 0.2));
    }
}

void valueSemantics() {
    using uiui::Spring;
    const Spring original(0.5, 0.3);
    Spring copy = original;
    require(copy == original, "Spring copies must compare equal");
    require(std::hash<Spring>{}(copy) == std::hash<Spring>{}(original), "Equal springs must hash equally");
    copy = Spring::smooth();
    require(copy != original, "Changing a copy must not change the original");
    const std::unordered_set<Spring> values{original, original, copy};
    require(values.size() == 2, "Spring hashing must support unordered containers");
    const Spring raw(original.angularFrequency(), original.decayConstant(), original.mass());
    require(raw == original, "Raw parameter construction must retain representation");
    require(Spring(0.0, 1.0, 1.0) == Spring(-0.0, 1.0, 1.0), "Signed zero equality changed");
    require(
        std::hash<Spring>{}(Spring(0.0, 1.0, 1.0)) == std::hash<Spring>{}(Spring(-0.0, 1.0, 1.0)),
        "Signed zero hashes must match"
    );
    near(Spring::smooth(0.7, 0.1).bounce(), 0.1);
    near(Spring::snappy(0.7, 0.1).bounce(), 0.25);
    near(Spring::bouncy(0.7, 0.1).bounce(), 0.4);
}
} // namespace

int main() {
    using uiui::Spring;
    try {
        const Spring spring(0.5, 0.3);
        near(spring.stiffness(), 157.91367041742973);
        near(spring.damping(), 17.59291886010284);
        near(spring.duration(), 0.5);
        near(spring.bounce(), 0.3);
        near(Spring::smooth().bounce(), 0);
        near(Spring::snappy().bounce(), 0.15);
        near(Spring::bouncy().bounce(), 0.3);
        near(Spring(0.5, -0.5).dampingRatio(), 2);
        near(Spring::fromPhysical(2, 200, 80).dampingRatio(), 1);
        near(Spring::fromPhysical(100, 10).mass(), 1);
        const auto physical = Spring::fromPhysical(2, 200, 80, true);
        near(physical.mass(), 2);
        near(physical.stiffness(), 200);
        near(physical.damping(), 80);
        near(physical.bounce(), -0.5);
        for (double ratio : {0.0, 0.2, 0.7, 0.999999999, 1.0, 1.000000001, 2.0, 20.0}) {
            const auto s = Spring::fromResponse(0.5, ratio);
            near(s.value(3, -2, 0), 0);
            near(s.velocity(3, -2, 0), -2);
            for (double time : {0.01, 0.1, 0.5, 2.0}) {
                const double h = 1e-6;
                const double derivative = (s.value(3, -2, time + h) - s.value(3, -2, time - h)) / (2 * h);
                near(s.velocity(3, -2, time), derivative, 1e-5);
                const double acceleration =
                    (s.velocity(3, -2, time + h) - s.velocity(3, -2, time - h)) / (2 * h);
                near(s.force(3, s.value(3, -2, time), s.velocity(3, -2, time)), acceleration, 1e-4);
            }
            double value = 5;
            double velocity = -2;
            for (int i = 0; i < 60; ++i) {
                s.update(value, velocity, 8, 1.0 / 60);
            }
            near(value, 5 + s.value(3, -2, 1));
            near(velocity, s.velocity(3, -2, 1));
            const double oldValue = value;
            const double oldVelocity = velocity;
            s.update(value, velocity, -4, 0);
            near(value, oldValue);
            near(velocity, oldVelocity);
            s.update(value, velocity, -4, 0.05);
            near(value, oldValue + s.value(-4 - oldValue, oldVelocity, 0.05));
            if (ratio > 0) {
                near(s.value(3, -2, 100), 3);
                near(s.velocity(3, -2, 100), 0);
            }
        }
        const auto critical = Spring::fromResponse(2 * std::acos(-1.0), 1);
        near(critical.value(1, 0, 1), 1 - 2 / std::exp(1.0));
        near(critical.velocity(1, 0, 1), 1 / std::exp(1.0));
        const auto undamped = Spring::fromResponse(2 * std::acos(-1.0), 0);
        near(undamped.value(1, 0, std::acos(-1.0)), 2);
        referenceParity();
        vectorArithmetic();
        valueSemantics();
        rejects([&] {
            double state = 0;
            spring.update(state, state, 1, 0.1);
        });
        std::cout << "Spring tests passed\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
