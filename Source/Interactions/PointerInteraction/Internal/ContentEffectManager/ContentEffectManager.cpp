//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Interactions/PointerInteraction/Internal/ContentEffectManager/ContentEffectManager.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerContentEffect/PointerContentEffect.h"
#include <algorithm>

namespace uiui::detail {

bool canTransitionInPlaceToEffectWithDescriptor(const PointerStyle &style, const PointerStyle &descriptor) {
    if (style.type() != PointerStyleType::Effect || !style.targetedPreview() ||
        !descriptor.targetedPreview()) {
        return false;
    }
    const auto view = style.targetedPreview()->view();
    return view && view == descriptor.targetedPreview()->view();
}

std::shared_ptr<PointerContentEffect>
ContentEffectManager::objectForKeyedSubscript(const std::shared_ptr<PointerRegion> &key) const {
    if (!key) {
        return nullptr;
    }
    for (const auto &entry : entries_) {
        if (entry.key->isEqual(*key)) {
            return entry.effect;
        }
    }
    return nullptr;
}

void ContentEffectManager::setObjectForKeyedSubscript(
    const std::shared_ptr<PointerContentEffect> &effect, const std::shared_ptr<PointerRegion> &key
) {
    if (!key) {
        return;
    }
    std::erase_if(entries_, [&](const Entry &entry) { return entry.key->isEqual(*key); });
    if (effect) {
        // NSMutableDictionary copies its keys.
        entries_.push_back({key->copy(), effect});
    }
}

std::shared_ptr<PointerContentEffect> ContentEffectManager::compatibleEffectForKey(
    const std::shared_ptr<PointerRegion> &key,
    const PointerStyle &descriptor,
    const std::function<std::shared_ptr<PointerContentEffect>()> &constructor
) {
    auto effect = objectForKeyedSubscript(key);
    if (!effect) {
        std::shared_ptr<PointerRegion> previousKey;
        for (const auto &entry : entries_) {
            if (canTransitionInPlaceToEffectWithDescriptor(entry.effect->style(), descriptor)) {
                previousKey = entry.key;
                effect = entry.effect;
                break;
            }
        }
        if (previousKey) {
            setObjectForKeyedSubscript(nullptr, previousKey);
            setObjectForKeyedSubscript(effect, key);
        }
    }
    if (effect) {
        effect->setDescriptorAndKey(descriptor, key);
        return effect;
    }
    effect = constructor();
    effect->addCompletion([this](PointerContentEffect &finished) { stopManagingEffect(finished); });
    setObjectForKeyedSubscript(effect, key);
    return effect;
}

void ContentEffectManager::stopManagingEffect(const PointerContentEffect &effect) {
    std::erase_if(entries_, [&](const Entry &entry) { return entry.effect.get() == &effect; });
}

std::vector<std::shared_ptr<PointerContentEffect>> ContentEffectManager::effects() const {
    std::vector<std::shared_ptr<PointerContentEffect>> result;
    for (const auto &entry : entries_) {
        result.push_back(entry.effect);
    }
    return result;
}

} // namespace uiui::detail
