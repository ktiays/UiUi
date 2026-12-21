//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Animation/AdditiveArithmetic.h"
#include <concepts>

namespace uiui {
// Custom values provide magnitudeSquared() and scale(double), or specialize this
// trait along with AdditiveArithmetic. Copies must have independent value semantics.
template <typename T> struct VectorArithmetic : AdditiveArithmetic<T> {
    static double magnitudeSquared(const T &value)
        requires requires { value.magnitudeSquared(); }
    {
        return value.magnitudeSquared();
    }

    static void scale(T &value, double scalar)
        requires requires { value.scale(scalar); }
    {
        value.scale(scalar);
    }
};

template <std::floating_point T> struct VectorArithmetic<T> : AdditiveArithmetic<T> {
    static double magnitudeSquared(T value) {
        return static_cast<double>(value) * static_cast<double>(value);
    }

    static void scale(T &value, double scalar) {
        value *= static_cast<T>(scalar);
    }
};

template <typename T>
concept VectorArithmeticValue = std::copyable<T> && requires(T value, const T other, double scalar) {
    { VectorArithmetic<T>::zero() } -> std::same_as<T>;
    { VectorArithmetic<T>::add(value, other) } -> std::same_as<T>;
    { VectorArithmetic<T>::subtract(value, other) } -> std::same_as<T>;
    { VectorArithmetic<T>::addAssign(value, other) } -> std::same_as<void>;
    { VectorArithmetic<T>::magnitudeSquared(other) } -> std::convertible_to<double>;
    { VectorArithmetic<T>::scale(value, scalar) } -> std::same_as<void>;
};

template <VectorArithmeticValue T> T scaled(T value, double scalar) {
    VectorArithmetic<T>::scale(value, scalar);
    return value;
}

template <VectorArithmeticValue T> T interpolated(const T &value, const T &other, double amount) {
    using Arithmetic = VectorArithmetic<T>;
    return Arithmetic::add(value, scaled(Arithmetic::subtract(other, value), amount));
}

template <VectorArithmeticValue T> void interpolate(T &value, const T &other, double amount) {
    value = interpolated(value, other, amount);
}
} // namespace uiui
