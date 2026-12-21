//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Interactions/FlexInteraction/FlexInteraction.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "Tests/Support/TouchInput.h"

using namespace uiui;

void require(bool condition) {
    if (!condition) {
        throw std::runtime_error("Display update regression");
    }
}

int main() {
    auto scene = std::make_shared<WindowScene>();
    int count = 0;
    double last = 0;
    auto link = scene->createUpdateLink([&](const UpdateInfo &info) {
        ++count;
        last = info.targetTimestamp;
        scene->update(info); // Nested updates must not advance animations twice.
    });
    for (int i = 0; i < 120; ++i) {
        scene->update(UpdateInfo{i / 120.0, (i + 1) / 120.0});
    }
    require(count == 120 && last == 1);
    link->setEnabled(false);
    scene->update(2);
    require(count == 120);
    link->setEnabled(true);
    scene->update(3);
    require(count == 121);
    link.reset();
    scene->update(4);
    require(count == 121);
    std::shared_ptr<UpdateLink> second;
    auto first = scene->createUpdateLink([&](const UpdateInfo &) { second.reset(); });
    second = scene->createUpdateLink([](const UpdateInfo &) { require(false); });
    scene->update(5);
    first.reset();
    auto throwing = scene->createUpdateLink([](const UpdateInfo &) { throw std::runtime_error("Expected"); });
    try {
        scene->update(6);
    } catch (const std::runtime_error &) {
    }
    throwing.reset();
    auto recovered = scene->createUpdateLink([&](const UpdateInfo &) { ++count; });
    scene->update(7);
    require(count == 122);

    auto view = std::make_shared<View>();
    auto flex = std::make_shared<FlexInteraction>();
    view->setBounds({0, 0, 100, 100});
    view->addInteraction(flex);
    flex->activateIfPermitted();
    view->updateAnimations(10);
    view->updateAnimations(10.01);
    require(flex->currentUpdate().scale.x > 1);
    flex->deactivate();
    for (int i = 0; i < 1000; ++i) {
        view->updateAnimations(10.02 + i * .01);
    }
    require(!view->hasPendingAnimations());
    flex->activateIfPermitted();
    view->updateAnimations(1000);
    require(flex->currentUpdate().scale.x == 1);
    view->updateAnimations(1000.01);
    require(flex->currentUpdate().scale.x > 1 && flex->currentUpdate().scale.x < 1.16);
    auto inputScene = std::make_shared<WindowScene>();
    inputScene->setBounds({0, 0, 300, 300});
    auto window = std::make_shared<Window>();
    window->setFrame({0, 0, 300, 300});
    inputScene->addWindow(window);
    window->makeKeyAndVisible();
    auto targetView = std::make_shared<View>();
    targetView->setFrame({50, 50, 100, 100});
    window->addSubview(targetView);
    auto shortPress = std::make_shared<FlexInteraction>();
    targetView->addInteraction(shortPress);
    uiui::testing::sendTouch(inputScene, {1, PointerPhase::Began, {100, 100}, 20});
    uiui::testing::sendTouch(inputScene, {1, PointerPhase::Ended, {100, 100}, 20.001});
    inputScene->update(20.008);
    inputScene->update(20.016);
    require(shortPress->currentUpdate().scale.x > 1);
    for (int i = 0; i < 360; ++i) {
        inputScene->update(20.024 + i / 120.0);
    }
    require(!targetView->hasPendingAnimations());

    // A sub-refresh duplicate-target tick (such as a 60 Hz to 120 Hz display-link rate change) must not
    // feed VelocityIntegrator's fixed-weight position EMA a sub-millisecond dt and spike Flex scale.
    auto lensScene = std::make_shared<WindowScene>();
    lensScene->setMaximumFramesPerSecond(120);
    auto lensWindow = std::make_shared<Window>();
    lensWindow->setFrame({0, 0, 400, 400});
    lensScene->addWindow(lensWindow);
    lensWindow->makeKeyAndVisible();
    auto lensHost = std::make_shared<View>();
    lensHost->setFrame({100, 100, 110, 70});
    lensWindow->addSubview(lensHost);
    auto lensFlex = std::make_shared<FlexInteraction>();
    lensFlex->setPreferredActivationMode(FlexActivationMode::Manual);
    lensFlex->setPreferredFlexSources(FlexSources::Movement);
    lensFlex->setPreferredVariant(FlexVariant::LiquidLens);
    lensFlex->setGlowEnabled(false);
    lensFlex->setLiftEnabled(false);
    lensHost->addInteraction(lensFlex);
    lensFlex->activateIfPermitted();

    double lensTime = 10.0;
    double x = 155.0;
    lensScene->update(lensTime);
    for (int i = 0; i < 6; ++i) {
        lensTime += 1.0 / 60.0;
        x -= 0.75; // Gentle -45 pt/s drift, as from an enclosing platter lifting by ~5%.
        lensHost->setCenter({x, 135.0});
        lensScene->update(lensTime);
    }
    // Duplicate-target tick 0.25 ms later with negligible movement.
    lensTime += 0.00025;
    x -= 0.01;
    lensHost->setCenter({x, 135.0});
    lensScene->update(lensTime);
    double maxScaleX = 1.0;
    double minScaleY = 1.0;
    for (int i = 0; i < 30; ++i) {
        lensTime += 1.0 / 120.0;
        lensScene->update(lensTime);
        const auto output = lensFlex->currentUpdate();
        maxScaleX = std::max(maxScaleX, output.scale.x);
        minScaleY = std::min(minScaleY, output.scale.y);
    }
    require(maxScaleX < 1.02 && minScaleY > 0.97);
}
