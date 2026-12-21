//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/Internal/GestureNode/GestureNode.h"
#include "UiUi/Gestures/Internal/GestureNodeCoordinator/GestureNodeCoordinator.h"
#include <algorithm>
#include <atomic>

namespace uiui::detail {

bool gestureFailureTypeIsTerminated(GestureFailureReason reason) {
    switch (reason) {
        case GestureFailureReason::Disabled:
        case GestureFailureReason::RemovedFromContainer:
        case GestureFailureReason::Aborted:
        case GestureFailureReason::CoordinatorChanged:
            return true;
        case GestureFailureReason::Excluded:
        case GestureFailureReason::FailureDependency:
        case GestureFailureReason::ActivationDenied:
        case GestureFailureReason::Custom:
            return false;
    }
    return false;
}

bool gesturePhaseCanTransition(const GesturePhase &from, const GesturePhase &to) {
    switch (from.kind) {
        case GesturePhaseKind::Idle:
            return to.kind == GesturePhaseKind::Possible;
        case GesturePhaseKind::Possible:
        case GesturePhaseKind::Blocked:
            return to.isActivation() || to.kind == GesturePhaseKind::Failed;
        case GesturePhaseKind::Active:
            return to.kind == GesturePhaseKind::Active || to.kind == GesturePhaseKind::Ended ||
                   to.kind == GesturePhaseKind::Failed;
        case GesturePhaseKind::Ended:
        case GesturePhaseKind::Failed:
            return to.kind == GesturePhaseKind::Idle;
    }
    return false;
}

namespace {
uint64_t nextNodeIdentifier() {
    static std::atomic<uint64_t> counter{0};
    return ++counter;
}
} // namespace

GestureNode::GestureNode() : identifier_(nextNodeIdentifier()) {}

std::shared_ptr<GestureNode> GestureNode::create() {
    auto node = std::shared_ptr<GestureNode>(new GestureNode());
    for (const auto type :
         {GestureRelationType::Exclusion,
          GestureRelationType::ActiveExclusion,
          GestureRelationType::FailureRequirement}) {
        for (const auto direction :
             {GestureRelationDirection::Outgoing, GestureRelationDirection::Incoming}) {
            node->relations_.push_back(
                {type, direction, std::nullopt, std::nullopt, GestureRelationPosition::SameBranch}
            );
        }
    }
    return node;
}

GestureNode::~GestureNode() {
    if (coordinator_) {
        coordinator_->removeNode(*this);
    }
}

void GestureNode::setDisabled(bool disabled) {
    if (disabled_ == disabled) {
        return;
    }
    disabled_ = disabled;
    fail(GestureFailureReason::Disabled, 0, true);
}

void GestureNode::setContainer(std::weak_ptr<GestureNodeContainer> container) {
    container_ = std::move(container);
    if (coordinator_ && container_.expired()) {
        fail(GestureFailureReason::RemovedFromContainer, 0, true);
    }
}

void GestureNode::update(bool isFinalUpdate) {
    enqueue(isFinalUpdate ? GesturePhase::ended() : GesturePhase::active(), false);
}

void GestureNode::fail(GestureFailureReason reason, uint64_t relatedNode, bool immediate) {
    enqueue(GesturePhase::failed(reason, relatedNode), immediate);
}

void GestureNode::abort() {
    const auto kind = latestPhase().kind;
    if (kind == GesturePhaseKind::Failed || kind == GesturePhaseKind::Idle) {
        return;
    }
    attachToStoredCoordinator();
    fail(GestureFailureReason::Aborted, 0, true);
}

void GestureNode::updateWithValue(bool isFinal) {
    const auto kind = latestPhase().kind;
    if (kind == GesturePhaseKind::Ended || kind == GesturePhaseKind::Failed) {
        return;
    }
    attachToStoredCoordinator();
    update(isFinal);
}

void GestureNode::failWithReason() {
    const auto kind = latestPhase().kind;
    if (kind == GesturePhaseKind::Failed || kind == GesturePhaseKind::Idle) {
        return;
    }
    attachToStoredCoordinator();
    fail(GestureFailureReason::Custom);
}

void GestureNode::attachToStoredCoordinator() {
    const auto stored = storedCoordinator_.lock();
    if (!stored) {
        return;
    }
    insideUpdateCallback_ = false;
    if (latestPhase().kind == GesturePhaseKind::Idle && coordinator_ != stored.get()) {
        stored->addNode(shared_from_this());
    }
}

void GestureNode::ensureUpdated() {
    if (queue_.empty() && phase_.isActivation()) {
        enqueue(GesturePhase::active(), false);
    }
}

void GestureNode::begin() {
    enqueue(GesturePhase::possible(), false);
}

void GestureNode::reset() {
    enqueue(GesturePhase::idle(), false);
}

void GestureNode::addRelation(const GestureRelation &relation) {
    relations_.push_back(relation);
    if (coordinator_) {
        coordinator_->nodeDidAddRelation(*this, relation);
    }
}

void GestureNode::removeRelation(const GestureRelation &relation) {
    const auto it = std::find(relations_.begin(), relations_.end(), relation);
    if (it == relations_.end()) {
        return;
    }
    relations_.erase(it);
    if (coordinator_) {
        coordinator_->nodeDidRemoveRelation(*this, relation);
    }
}

void GestureNode::startTrackingEvents(const std::set<GestureEventIdentifier> &identifiers) {
    trackedEvents_.insert(identifiers.begin(), identifiers.end());
}

void GestureNode::stopTrackingEvents(const std::set<GestureEventIdentifier> &identifiers) {
    for (const auto identifier : identifiers) {
        trackedEvents_.erase(identifier);
    }
}

void GestureNode::enqueue(GesturePhase phase, bool immediate) {
    const auto lifetime = shared_from_this();
    if (phase.isActivation() && latestPhase().kind == GesturePhaseKind::Possible) {
        if (const auto receiver = delegate(); receiver && !receiver->gestureNodeShouldActivate(*this)) {
            phase = GesturePhase::failed(GestureFailureReason::ActivationDenied);
        }
    }
    if (!appendPhase(phase)) {
        return;
    }
    if (coordinator_) {
        coordinator_->nodeDidEnqueuePhase(*this, immediate);
    }
    // The shim's didEnqueue handler.
    if (phase.kind == GesturePhaseKind::Active && activePhasesEnqueued_ < 2) {
        ++activePhasesEnqueued_;
    }
}

bool GestureNode::appendPhase(const GesturePhase &phase) {
    if (phase.kind == GesturePhaseKind::Active && !queue_.empty() &&
        queue_.back().kind == GesturePhaseKind::Active) {
        const auto queuedActive = std::count_if(queue_.begin(), queue_.end(), [](const auto &queued) {
            return queued.kind == GesturePhaseKind::Active;
        });
        if (phase_.kind == GesturePhaseKind::Active || queuedActive >= 2) {
            queue_.back() = phase;
            return true;
        }
    }
    if (phase.kind == GesturePhaseKind::Failed) {
        if (phase_.kind == GesturePhaseKind::Active) {
            if (!queue_.empty() && queue_.back().kind == GesturePhaseKind::Ended) {
                queue_.pop_back();
            }
        } else {
            std::erase_if(queue_, [](const auto &queued) { return queued.isActivation(); });
        }
    }
    if (!gesturePhaseCanTransition(latestPhase(), phase)) {
        return false;
    }
    if (queue_.size() == 5) {
        queue_.pop_front();
    }
    queue_.push_back(phase);
    return true;
}

void GestureNode::processQueue() {
    const auto lifetime = shared_from_this();
    bool askedForBlockingRequirement = false;
    std::shared_ptr<GestureNode> blockingRequirement;
    while (coordinator_ && !queue_.empty()) {
        const auto next = queue_.front();
        if (next.isActivation()) {
            if (!askedForBlockingRequirement) {
                blockingRequirement = coordinator_->blockingRequirement(*this);
                askedForBlockingRequirement = true;
            }
            if (blockingRequirement &&
                (phase_.kind == GesturePhaseKind::Possible || phase_.kind == GesturePhaseKind::Blocked)) {
                phase_ = GesturePhase::blocked(blockingRequirement->identifier());
                break;
            }
        }
        queue_.pop_front();
        applyPhase(next);
    }
    if (coordinator_) {
        coordinator_->nodeDidProcessQueue(*this);
    }
}

void GestureNode::applyPhase(const GesturePhase &phase) {
    const auto previous = phase_;
    phase_ = phase;
    if (phase.kind == GesturePhaseKind::Idle) {
        trackedEvents_.clear();
    }
    const auto receiver = delegate();
    if (receiver && previous.kind == GesturePhaseKind::Blocked && phase.kind != GesturePhaseKind::Blocked) {
        receiver->gestureNodeWillUnblock(*this);
    }
    if (receiver) {
        insideUpdateCallback_ = true;
        receiver->gestureNode(*this, phase);
        insideUpdateCallback_ = false;
    }
    if (phase.kind == GesturePhaseKind::Active || phase.kind == GesturePhaseKind::Ended) {
        beganReported_ = true;
    } else if (phase.kind == GesturePhaseKind::Idle) {
        beganReported_ = false;
        activePhasesEnqueued_ = 0;
    }
}

void GestureNode::detachFromCoordinator() {
    coordinator_ = nullptr;
}

} // namespace uiui::detail
