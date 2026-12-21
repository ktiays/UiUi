//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/ScrollView/Internal/ScrollPhysics.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace uiui::detail {
namespace {

double decay(double exponent) {
    return std::exp(exponent);
}

constexpr double rubberBandCoefficient = 0.55;
constexpr double bounceResistancePerMillisecond = -0.01005;

} // namespace

double roundToPixel(double value, double scale) {
    if (scale <= 0) {
        return value;
    }
    if (scale == 1) {
        return std::round(value);
    }
    const double whole = std::floor(value);
    return whole + std::round((value - whole) * scale) / scale;
}

double rubberBandOffsetWithoutDecorationForOffset(
    double offset, double maxOffset, double minOffset, double range, bool &outside
) {
    maxOffset = std::max(minOffset, maxOffset);
    if (std::abs(range) < std::numeric_limits<double>::epsilon()) {
        return offset;
    }
    if (offset > maxOffset || offset < minOffset) {
        outside = true;
    }
    const double edge = std::clamp(offset, minOffset, maxOffset);
    const double distance = offset - edge;
    return edge + std::copysign(
                      range * (1 - 1 / (1 + std::abs(distance) * rubberBandCoefficient / range)), distance
                  );
}

double
offsetWithoutDecorationForRubberBandOffset(double offset, double maxOffset, double minOffset, double range) {
    maxOffset = std::max(minOffset, maxOffset);
    if (std::abs(range) < std::numeric_limits<double>::epsilon()) {
        return offset;
    }
    const double edge = std::clamp(offset, minOffset, maxOffset);
    const double distance = offset - edge;
    // Programmatic offsets can exceed the asymptote, unlike a rubber-banded drag.
    const double bounded = std::min(std::abs(distance), range * (1 - 1e-9));
    return edge + std::copysign(range * bounded / (range - bounded) / rubberBandCoefficient, distance);
}

void getStandardDecelerationOffset(
    double &offset,
    double timeInterval,
    double min,
    double max,
    double decelerationFactor,
    double decelerationLnFactor,
    double &velocity,
    double fastScrollMultiplier
) {
    max = std::max(min, max);
    const double factor = decay(timeInterval * decelerationLnFactor);
    offset = offset + fastScrollMultiplier *
                          (velocity * (decelerationFactor * ((1 - factor) / (1 - decelerationFactor))));
    velocity = factor * velocity;
    if (offset < min || offset > max) {
        offset = offset < min ? min : max;
        velocity = 0;
    }
}

bool getBouncingDecelerationOffset(
    double &offset,
    double timeInterval,
    double lastUpdateOffset,
    double min,
    double max,
    double decelerationFactor,
    double decelerationLnFactor,
    double &velocity,
    unsigned &fastScrollCount,
    double &fastScrollMultiplier
) {
    max = std::max(min, max);
    const auto travel = [&](double factor) {
        return decelerationFactor * ((1 - factor) / (1 - decelerationFactor));
    };
    double remaining = timeInterval;
    if (lastUpdateOffset >= min && lastUpdateOffset <= max) {
        remaining = 0;
        if (velocity != 0) {
            double factor = decay(timeInterval * decelerationLnFactor);
            double distance = travel(factor);
            offset = offset + fastScrollMultiplier * (velocity * distance);
            double elapsed = timeInterval;
            if (offset < min || offset > max) {
                // The step crosses an end: the part before the crossing decelerates inside.
                elapsed = offset >= min
                              ? timeInterval * (max - lastUpdateOffset) / (offset - lastUpdateOffset)
                              : timeInterval * (lastUpdateOffset - min) / (lastUpdateOffset - offset);
                remaining = timeInterval - elapsed;
            }
            if (elapsed > 0) {
                if (elapsed != timeInterval) {
                    factor = decay(decelerationLnFactor * elapsed);
                    distance = travel(factor);
                }
                offset = lastUpdateOffset + distance * velocity * fastScrollMultiplier;
                velocity = factor * velocity;
            }
        }
    }
    if (remaining > 0) {
        const double factor = decay(decelerationLnFactor * remaining);
        const double resistance = decay(remaining * bounceResistancePerMillisecond);
        const double edge = offset >= min ? max : min;
        offset = edge + resistance * (offset - edge);
        offset =
            offset + (1 - factor) * (decelerationFactor * resistance * velocity) / (1 - decelerationFactor);
        velocity = factor * resistance * velocity;
        fastScrollCount = 0;
        fastScrollMultiplier = 1;
    }
    if (offset <= min - 0.5 || offset >= max + 0.5) {
        fastScrollCount = 0;
        fastScrollMultiplier = 1;
        return true;
    }
    return false;
}

bool getPagingDecelerationOffset(
    ipr::Point &offset,
    double timeInterval,
    ipr::Point &velocity,
    ipr::Point pageDecelerationTarget,
    PagingDirection &horizontalDirection,
    PagingDirection &verticalDirection,
    double pagingSpringPull,
    double pagingFriction,
    double accuracy
) {
    if (timeInterval <= 0) {
        return false;
    }
    const auto axis = [&](double &position, double &speed, double target, PagingDirection &direction) {
        const auto passed = [&](double value) {
            switch (direction) {
                case PagingDirection::Decreasing:
                    return value < target;
                case PagingDirection::Increasing:
                    return value > target;
                case PagingDirection::None:
                    break;
            }
            return false;
        };
        const bool passedBefore = direction == PagingDirection::None || passed(position);
        const double original = position;
        double distance = 0;
        // A suspended host must not perform unbounded integration work.
        const unsigned steps = static_cast<unsigned>(std::min(timeInterval, 10000.0));
        for (unsigned i = 0; i < steps; ++i) {
            distance = target - position;
            speed = (speed + distance * pagingSpringPull) * pagingFriction;
            position += speed;
        }
        position = roundToPixel(position, accuracy);
        if (position != target && position == original && std::abs(speed) < 0.5) {
            position = roundToPixel(position + (distance < 0 ? -1 : 1) / accuracy, accuracy);
        }
        const bool settled =
            std::abs(speed) < 0.01 && std::abs(distance) <= 1 && std::abs(position - target) < 5;
        const bool crossed = !passedBefore && passed(position) && std::abs(speed) < 0.1;
        if (settled || crossed) {
            position = target;
            speed = 0;
            direction = PagingDirection::None;
            return true;
        }
        return false;
    };
    const bool horizontal = axis(offset.x, velocity.x, pageDecelerationTarget.x, horizontalDirection);
    const bool vertical = axis(offset.y, velocity.y, pageDecelerationTarget.y, verticalDirection);
    return horizontal && vertical;
}

} // namespace uiui::detail
