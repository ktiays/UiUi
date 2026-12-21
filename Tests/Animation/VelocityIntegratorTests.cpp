//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Animation/VelocityIntegrator/VelocityIntegrator.h"
#include "UiUi/Interactions/FlexInteraction/FlexInteraction.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void near(double actual, double expected) {
    if (std::abs(actual - expected) > 1e-6) {
        throw std::runtime_error("Unexpected motion derivative");
    }
}

void testMotion() {
    uiui::VelocityIntegrator generic;
    generic.sample({0, 0}, 1);
    near(generic.sample({10, 0}, 1.01).velocity.x, 1000);
    near(generic.sample({0, 0}, 1.02).velocity.x, 0);
    generic.reset();
    if (generic.hasVelocity() || generic.sampleCount() != 0) {
        throw std::runtime_error("Reset retained samples");
    }
    auto configuration = uiui::FlexInteraction::movementIntegratorConfiguration();
    uiui::VelocityIntegrator flex(configuration);
    flex.sample({0, 0}, 1);
    auto motion = flex.sample({10, 0}, 1.01);
    near(motion.velocity.x, 300);
    near(motion.acceleration.x, 30000);
    motion = flex.sample({30, 0}, 1.02);
    near(motion.velocity.x, 453);
    near(motion.acceleration.x, 25590);
    near(flex.sample({1000, 0}, 1.02).velocity.x, 453);
    near(flex.sample({1000, 0}, 1).velocity.x, 453);
    near(flex.sample({1000, 0}, 2).velocity.x, 0);
    near(flex.offset().x, 0);
    for (int i = 1; i < 20; ++i) {
        flex.sample({1000.0 + i, 0}, 2 + i * .01);
    }
    if (flex.sampleCount() > 5) {
        throw std::runtime_error("Sample window exceeded capacity");
    }
    configuration = {};
    configuration.useSampleWindowForDifferentiation = false;
    uiui::VelocityIntegrator signedMotion(configuration);
    signedMotion.sample({0, 0}, 1);
    signedMotion.sample({10, 0}, 1.01);
    near(signedMotion.sample({0, 0}, 1.02).acceleration.x, -200000);
    configuration.directionlessAcceleration = true;
    uiui::VelocityIntegrator directionless(configuration);
    directionless.sample({0, 0}, 1);
    directionless.sample({10, 0}, 1.01);
    near(directionless.sample({0, 0}, 1.02).acceleration.x, 0);
}
} // namespace

int main() {
    try {
        testMotion();
        std::cout << "Velocity integrator tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
