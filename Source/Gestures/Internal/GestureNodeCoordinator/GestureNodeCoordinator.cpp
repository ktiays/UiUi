//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/Internal/GestureNodeCoordinator/GestureNodeCoordinator.h"
#include <algorithm>
#include <set>

namespace uiui::detail {
namespace {
bool isTerminal(const GesturePhase &phase) {
    return phase.kind == GesturePhaseKind::Ended || phase.kind == GesturePhaseKind::Failed;
}

template <typename Element>
void appendUnique(std::vector<std::shared_ptr<Element>> &list, const std::shared_ptr<Element> &element) {
    if (std::find(list.begin(), list.end(), element) == list.end()) {
        list.push_back(element);
    }
}

template <typename Precedes>
void sortNodes(std::vector<std::shared_ptr<GestureNode>> &nodes, Precedes precedes) {
    for (size_t index = 1; index < nodes.size(); ++index) {
        for (size_t current = index; current > 0 && precedes(*nodes[current], *nodes[current - 1]);
             --current) {
            std::swap(nodes[current], nodes[current - 1]);
        }
    }
}

GestureNodeRelationType relationType(GestureRelationType type, GestureRelationDirection direction) {
    return static_cast<GestureNodeRelationType>(static_cast<int>(type) * 2 + static_cast<int>(direction));
}

GestureRelationDirection inverse(GestureRelationDirection direction) {
    return direction == GestureRelationDirection::Outgoing ? GestureRelationDirection::Incoming
                                                           : GestureRelationDirection::Outgoing;
}
} // namespace

// Orders two gesture nodes: within the same container by index, across containers with deeper containers
// first, and nodes without a container before nodes with one.
bool gestureNodePrecedes(const GestureNode &first, const GestureNode &second) {
    const auto firstContainer = first.container();
    const auto secondContainer = second.container();
    if (firstContainer && secondContainer) {
        if (firstContainer == secondContainer) {
            return firstContainer->indexOfGestureNode(first) < firstContainer->indexOfGestureNode(second);
        }
        return secondContainer->isDeeperThanContainer(*firstContainer, first);
    }
    return !firstContainer && secondContainer;
}

GestureNodeCoordinator::GestureNodeCoordinator(UpdateHandler willUpdate, UpdateHandler didUpdate)
    : willUpdate_(std::move(willUpdate)), didUpdate_(std::move(didUpdate)) {}

// -[GestureNodeCoordinatorShim dealloc] clears the coordinator of every attached node's shim, with no
// callback and no phase change. A node left active fails with coordinatorChanged when it next joins a
// coordinator.
GestureNodeCoordinator::~GestureNodeCoordinator() {
    for (const auto &node : nodes_) {
        node->detachFromCoordinator();
    }
}

std::shared_ptr<GestureNode> GestureNodeCoordinator::nodeWithIdentifier(uint64_t identifier) const {
    for (const auto &node : nodes_) {
        if (node->identifier() == identifier) {
            return node;
        }
    }
    return nullptr;
}

void GestureNodeCoordinator::enqueueUpdates(
    const std::vector<std::shared_ptr<GestureNode>> &nodes, const std::function<void(GestureNode &)> &closure
) {
    const auto retained = weak_from_this().lock();
    enqueueUpdatesForNodes(nodes, closure);
    processUpdates();
}

void GestureNodeCoordinator::enqueueUpdatesForNodes(
    const std::vector<std::shared_ptr<GestureNode>> &nodes, const std::function<void(GestureNode &)> &closure
) {
    const auto retained = weak_from_this().lock();
    const bool enqueueing = std::exchange(enqueueing_, true);
    for (const auto &node : nodes) {
        if (node->coordinator_ != this) {
            addNode(node);
        }
    }
    for (const auto &node : nodes) {
        if (node->coordinator_ == this && closure) {
            closure(*node);
        }
    }
    enqueueing_ = enqueueing;
}

void GestureNodeCoordinator::requestUpdateIfNeeded() {
    if (updateRequested_ && !processing_ && immediateDepth_ == 0 && !enqueueing_ &&
        (!queue_.empty() || !finished_.empty() || passPending_)) {
        updateRequested_();
    }
}

void GestureNodeCoordinator::removeNodeOfDestroyedRecognizer(GestureNode &node) {
    const auto matches = [&](const std::shared_ptr<GestureNode> &candidate) {
        return candidate.get() == &node;
    };
    if (std::any_of(queue_.begin(), queue_.end(), matches) ||
        std::any_of(finished_.begin(), finished_.end(), matches)) {
        passPending_ = true;
    }
    removeNode(node);
    requestUpdateIfNeeded();
}

void GestureNodeCoordinator::addNode(const std::shared_ptr<GestureNode> &node) {
    if (node->coordinator_ && node->coordinator_ != this) {
        node->coordinator_->removeNode(*node);
    }
    node->coordinator_ = this;
    nodes_.push_back(node);
    if (node->phase_.kind == GesturePhaseKind::Idle) {
        node->begin();
    } else {
        node->fail(GestureFailureReason::CoordinatorChanged);
    }
}

void GestureNodeCoordinator::removeNode(GestureNode &node) {
    const auto identifier = node.identifier();
    const auto dependents = failureDependents(node);
    const auto matches = [&](const std::shared_ptr<GestureNode> &candidate) {
        return candidate.get() == &node;
    };
    std::erase_if(queue_, matches);
    std::erase_if(finished_, matches);
    std::erase_if(waiting_, [&](const auto &weak) {
        const auto candidate = weak.lock();
        return !candidate || candidate.get() == &node;
    });
    // A failure subgraph that waited may have waited for this node: its members are examined again by the
    // next reset pass (see waiting_).
    for (const auto &weak : std::exchange(waiting_, {})) {
        if (const auto member = weak.lock(); member && member->coordinator_ == this) {
            appendUnique(finished_, member);
        }
    }
    std::erase_if(exclusionNodes_, [&](const auto &weak) {
        const auto candidate = weak.lock();
        return !candidate || candidate.get() == &node;
    });
    std::erase_if(exclusionCache_, [&](const auto &entry) { return std::get<0>(entry.first) == identifier; });
    requirements_.erase(identifier);
    for (auto &[dependent, requirements] : requirements_) {
        std::erase(requirements, identifier);
    }
    for (const auto &dependent : dependents) {
        if (dependent->isBlocked()) {
            markNodeForUpdate(*dependent);
        }
    }
    node.detachFromCoordinator();
    std::erase_if(nodes_, matches);
    requestUpdateIfNeeded();
}

void GestureNodeCoordinator::markNodeForUpdate(GestureNode &node) {
    appendUnique(queue_, node.shared_from_this());
}

void GestureNodeCoordinator::nodeDidEnqueuePhase(GestureNode &node, bool immediate) {
    const auto retained = weak_from_this().lock();
    markNodeForUpdate(node);
    updateExclusionContext(node);
    if (immediate && !processing_ && immediateDepth_ == 0) {
        processImmediately(node);
    }
    requestUpdateIfNeeded();
}

void GestureNodeCoordinator::nodeDidProcessQueue(GestureNode &node) {
    if (node.phase_.kind == GesturePhaseKind::Idle) {
        removeNode(node);
    } else if (isTerminal(node.phase_)) {
        propagateFailure(node);
        appendUnique(finished_, node.shared_from_this());
    }
}

void GestureNodeCoordinator::nodeDidAddRelation(GestureNode &node, const GestureRelation &relation) {
    if (relation.type != GestureRelationType::FailureRequirement) {
        std::erase_if(exclusionCache_, [&](const auto &entry) {
            return std::get<0>(entry.first) == node.identifier() ||
                   std::get<1>(entry.first) == node.identifier();
        });
        return;
    }
    const auto nodes = nodes_;
    for (const auto &other : nodes) {
        if (other.get() != &node) {
            resolveFailureDependency(node, *other, [&](const GestureRelation &candidate) {
                return candidate == relation;
            });
        }
    }
}

void GestureNodeCoordinator::nodeDidRemoveRelation(GestureNode &node, const GestureRelation &relation) {
    if (relation.type != GestureRelationType::FailureRequirement) {
        std::erase_if(exclusionCache_, [&](const auto &entry) {
            return std::get<0>(entry.first) == node.identifier() ||
                   std::get<1>(entry.first) == node.identifier();
        });
        return;
    }
    const auto nodes = nodes_;
    for (const auto &other : nodes) {
        if (other.get() == &node || !relationMatches(node, relation, *other)) {
            continue;
        }
        if (relation.direction == GestureRelationDirection::Outgoing) {
            removeFailureDependency(node.identifier(), other->identifier());
            propagateFailure(*other, node);
        } else {
            removeFailureDependency(other->identifier(), node.identifier());
            propagateFailure(node, *other);
        }
    }
    requestUpdateIfNeeded();
}

void GestureNodeCoordinator::processImmediately(GestureNode &node) {
    const auto retained = weak_from_this().lock();
    const auto lifetime = node.shared_from_this();
    ++immediateDepth_;
    std::erase(queue_, lifetime);
    if (isTerminal(node.latestPhase())) {
        propagateFailure(node);
    }
    node.processQueue();
    --immediateDepth_;
}

void GestureNodeCoordinator::processUpdates() {
    if (processing_ || (queue_.empty() && finished_.empty() && !passPending_) || immediateDepth_ > 0) {
        return;
    }
    const auto retained = weak_from_this().lock();
    processing_ = true;
    passPending_ = false;
    if (willUpdate_) {
        willUpdate_();
    }
    resolveJoiningNodes();
    while (!queue_.empty() || !finished_.empty()) {
        std::erase_if(exclusionNodes_, [](const auto &weak) { return weak.expired(); });
        if (exclusionDirty_ && exclusionNodes_.size() >= 2) {
            exclusionDirty_ = false;
            std::vector<std::shared_ptr<GestureNode>> members;
            for (const auto &weak : exclusionNodes_) {
                members.push_back(weak.lock());
            }
            sortNodes(members, gestureNodePrecedes);
            excludeNodes(members);
        }
        std::vector<std::shared_ptr<GestureNode>> processed;
        while (!queue_.empty()) {
            const auto batch = std::exchange(queue_, {});
            for (const auto &node : batch) {
                appendUnique(processed, node);
                if (node->coordinator_ == this && isTerminal(node->latestPhase())) {
                    propagateFailure(*node);
                }
            }
        }
        sortNodes(processed, [](const GestureNode &first, const GestureNode &second) {
            const auto ordered = [](const GestureNode &node) {
                const auto kind = node.latestPhase().kind;
                return kind == GesturePhaseKind::Active || kind == GesturePhaseKind::Ended ||
                       kind == GesturePhaseKind::Failed;
            };
            return ordered(first) && ordered(second) && gestureNodePrecedes(first, second);
        });
        for (const auto &node : processed) {
            if (node->coordinator_ == this) {
                node->processQueue();
            }
        }
        if (queue_.empty() && !finished_.empty()) {
            // A failure subgraph that waits leaves the finished set; the loop ends when a reset pass
            // resets nothing. Nodes such a pass requeued (blocked dependents of a waiting subgraph) are
            // processed by the next update.
            if (!resetFinishedNodes(std::exchange(finished_, {}))) {
                break;
            }
        }
    }
    if (didUpdate_) {
        didUpdate_();
    }
    processing_ = false;
}

void GestureNodeCoordinator::resolveJoiningNodes() {
    std::vector<std::shared_ptr<GestureNode>> joining;
    for (const auto &node : queue_) {
        if (node->coordinator_ == this && node->phase_.kind == GesturePhaseKind::Idle &&
            node->latestPhase().kind != GesturePhaseKind::Failed) {
            joining.push_back(node);
        }
    }
    std::set<const GestureNode *> resolved;
    for (const auto &node : joining) {
        const auto nodes = nodes_;
        for (const auto &other : nodes) {
            const bool otherJoining = std::find(joining.begin(), joining.end(), other) != joining.end();
            if (other == node || (otherJoining && !resolved.contains(other.get()))) {
                continue;
            }
            resolveFailureDependencies(*node, *other);
        }
        resolved.insert(node.get());
    }
}

void GestureNodeCoordinator::resolveFailureDependencies(GestureNode &first, GestureNode &second) {
    if (&first == &second || first.latestPhase().kind == GesturePhaseKind::Failed ||
        second.latestPhase().kind == GesturePhaseKind::Failed) {
        return;
    }
    const auto all = [](const GestureRelation &) { return true; };
    resolveFailureDependency(first, second, all);
    resolveFailureDependency(second, first, all);
}

void GestureNodeCoordinator::resolveFailureDependency(
    GestureNode &node, GestureNode &relatedNode, const std::function<bool(const GestureRelation &)> &matching
) {
    const auto relations = node.relations();
    for (const auto &relation : relations) {
        if (relation.type != GestureRelationType::FailureRequirement || !matching(relation) ||
            !relationMatches(node, relation, relatedNode)) {
            continue;
        }
        auto role = relation.role;
        if (!role) {
            if (const auto receiver = node.delegate()) {
                role =
                    receiver->gestureNode(node, relationType(relation.type, relation.direction), relatedNode);
            }
        }
        if (role != GestureRelationRole::Regular) {
            continue;
        }
        const auto inverseRole =
            roleForRelations(relatedNode, relation.type, inverse(relation.direction), node);
        if (inverseRole == GestureRelationRole::Blocking) {
            continue;
        }
        if (relation.direction == GestureRelationDirection::Outgoing) {
            addFailureDependency(node, relatedNode);
        } else {
            addFailureDependency(relatedNode, node);
        }
    }
}

void GestureNodeCoordinator::addFailureDependency(GestureNode &dependent, GestureNode &requirement) {
    if (&dependent == &requirement) {
        return;
    }
    auto &requirements = requirements_[dependent.identifier()];
    if (std::find(requirements.begin(), requirements.end(), requirement.identifier()) == requirements.end()) {
        requirements.push_back(requirement.identifier());
    }
}

void GestureNodeCoordinator::removeFailureDependency(uint64_t dependent, uint64_t requirement) {
    if (const auto it = requirements_.find(dependent); it != requirements_.end()) {
        std::erase(it->second, requirement);
    }
}

bool GestureNodeCoordinator::isFailureRequirement(
    const GestureNode &dependent, const GestureNode &requirement
) const {
    const auto it = requirements_.find(dependent.identifier());
    return it != requirements_.end() &&
           std::find(it->second.begin(), it->second.end(), requirement.identifier()) != it->second.end();
}

std::shared_ptr<GestureNode> GestureNodeCoordinator::blockingRequirement(const GestureNode &node) const {
    const auto it = requirements_.find(node.identifier());
    if (it == requirements_.end()) {
        return nullptr;
    }
    for (const auto identifier : it->second) {
        const auto requirement = nodeWithIdentifier(identifier);
        if (!requirement) {
            continue;
        }
        const auto kind = requirement->latestPhase().kind;
        if (kind == GesturePhaseKind::Blocked || kind == GesturePhaseKind::Active ||
            kind == GesturePhaseKind::Possible) {
            return requirement;
        }
    }
    return nullptr;
}

std::vector<std::shared_ptr<GestureNode>>
GestureNodeCoordinator::failureRequirements(const GestureNode &node) const {
    std::vector<std::shared_ptr<GestureNode>> result;
    if (const auto it = requirements_.find(node.identifier()); it != requirements_.end()) {
        for (const auto identifier : it->second) {
            if (auto requirement = nodeWithIdentifier(identifier)) {
                result.push_back(std::move(requirement));
            }
        }
    }
    return result;
}

std::vector<std::shared_ptr<GestureNode>>
GestureNodeCoordinator::failureDependents(const GestureNode &node) const {
    std::vector<std::shared_ptr<GestureNode>> result;
    for (const auto &[dependent, requirements] : requirements_) {
        if (std::find(requirements.begin(), requirements.end(), node.identifier()) != requirements.end()) {
            if (auto candidate = nodeWithIdentifier(dependent)) {
                result.push_back(std::move(candidate));
            }
        }
    }
    return result;
}

bool GestureNodeCoordinator::relationMatches(
    const GestureNode &node, const GestureRelation &relation, const GestureNode &relatedNode
) const {
    if (&node == &relatedNode) {
        return false;
    }
    if (relation.target && *relation.target != relatedNode.identifier()) {
        return false;
    }
    return relation.position == GestureRelationPosition::Any || isSameBranch(node, relatedNode);
}

bool GestureNodeCoordinator::isSameBranch(const GestureNode &first, const GestureNode &second) const {
    if (first.isGloballyScoped() || second.isGloballyScoped()) {
        return true;
    }
    const auto firstContainer = first.container();
    const auto secondContainer = second.container();
    if (!firstContainer || !secondContainer) {
        return false;
    }
    return firstContainer == secondContainer ||
           firstContainer->isDescendantOfContainer(*secondContainer, second) ||
           secondContainer->isDescendantOfContainer(*firstContainer, first);
}

std::optional<GestureRelationRole> GestureNodeCoordinator::roleForRelations(
    GestureNode &node, GestureRelationType type, GestureRelationDirection direction, GestureNode &relatedNode
) const {
    std::optional<GestureRelationRole> result;
    const auto relations = node.relations();
    for (const auto &relation : relations) {
        if (relation.type != type || relation.direction != direction ||
            !relationMatches(node, relation, relatedNode)) {
            continue;
        }
        auto role = relation.role;
        if (!role) {
            if (const auto receiver = node.delegate()) {
                role = receiver->gestureNode(node, relationType(type, direction), relatedNode);
            }
        }
        if (role == GestureRelationRole::Blocking) {
            return role;
        }
        if (role) {
            result = role;
        }
    }
    return result;
}

void GestureNodeCoordinator::updateExclusionContext(GestureNode &node) {
    std::erase_if(exclusionNodes_, [](const auto &weak) { return weak.expired(); });
    const auto it = std::find_if(exclusionNodes_.begin(), exclusionNodes_.end(), [&](const auto &weak) {
        return weak.lock().get() == &node;
    });
    if (node.latestPhase().kind == GesturePhaseKind::Idle) {
        if (it != exclusionNodes_.end()) {
            exclusionNodes_.erase(it);
        }
    } else if (it == exclusionNodes_.end()) {
        exclusionNodes_.push_back(node.weak_from_this());
    }
    exclusionDirty_ = true;
}

bool GestureNodeCoordinator::sharesTrackedEvents(const GestureNode &first, const GestureNode &second) {
    const auto &firstEvents = first.trackedEvents();
    const auto &secondEvents = second.trackedEvents();
    return std::any_of(firstEvents.begin(), firstEvents.end(), [&](const auto &identifier) {
        return secondEvents.contains(identifier);
    });
}

bool GestureNodeCoordinator::canExclude(GestureNode &excluder, GestureNode &target) {
    if (&excluder == &target || !excluder.latestPhase().isActivation()) {
        return false;
    }
    if (!sharesTrackedEvents(excluder, target) || isFailureRequirement(excluder, target)) {
        return false;
    }
    const auto targetKind = target.phase().kind;
    const auto type = targetKind == GesturePhaseKind::Active || targetKind == GesturePhaseKind::Ended
                          ? GestureRelationType::ActiveExclusion
                          : GestureRelationType::Exclusion;
    if (excluder.disallowsExclusionWithUnresolvedFailureRequirements() && blockingRequirement(excluder)) {
        return false;
    }
    return exclusionAllowed(excluder, target, type);
}

bool GestureNodeCoordinator::exclusionAllowed(
    GestureNode &excluder, GestureNode &target, GestureRelationType type
) {
    const auto key = std::make_tuple(excluder.identifier(), target.identifier(), type);
    if (const auto it = exclusionCache_.find(key); it != exclusionCache_.end()) {
        return it->second;
    }
    const auto outgoing = roleForRelations(excluder, type, GestureRelationDirection::Outgoing, target);
    const auto incoming = roleForRelations(target, type, GestureRelationDirection::Incoming, excluder);
    bool allowed = false;
    if (outgoing != GestureRelationRole::Blocking && incoming != GestureRelationRole::Blocking) {
        allowed = outgoing == GestureRelationRole::Regular || incoming == GestureRelationRole::Regular;
    }
    exclusionCache_[key] = allowed;
    return allowed;
}

void GestureNodeCoordinator::excludeNodes(const std::vector<std::shared_ptr<GestureNode>> &nodes) {
    const size_t count = nodes.size();
    std::vector<std::vector<bool>> edges(count, std::vector<bool>(count, false));
    for (size_t excluder = 0; excluder < count; ++excluder) {
        for (size_t target = 0; target < count; ++target) {
            edges[excluder][target] = canExclude(*nodes[excluder], *nodes[target]);
        }
    }
    const auto inDegree = [&](size_t index) {
        size_t degree = 0;
        for (size_t other = 0; other < count; ++other) {
            degree += edges[other][index] ? 1 : 0;
        }
        return degree;
    };
    const auto outDegree = [&](size_t index) {
        return static_cast<size_t>(std::count(edges[index].begin(), edges[index].end(), true));
    };
    const auto exclude = [&](size_t excluder, size_t target) {
        if (nodes[target]->latestPhase().kind != GesturePhaseKind::Failed) {
            nodes[target]->fail(GestureFailureReason::Excluded, nodes[excluder]->identifier());
        }
        std::fill(edges[target].begin(), edges[target].end(), false);
    };
    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t excluder = 0; excluder < count; ++excluder) {
            if (inDegree(excluder) != 0 || outDegree(excluder) == 0) {
                continue;
            }
            for (size_t target = 0; target < count; ++target) {
                if (edges[excluder][target]) {
                    edges[excluder][target] = false;
                    exclude(excluder, target);
                    changed = true;
                }
            }
        }
    }
    for (size_t excluder = count; excluder-- > 1;) {
        if (inDegree(excluder) == 0) {
            continue;
        }
        for (size_t target = excluder; target-- > 0;) {
            if (edges[excluder][target]) {
                edges[excluder][target] = false;
                exclude(excluder, target);
            }
        }
    }
}

void GestureNodeCoordinator::propagateFailure(GestureNode &requirement) {
    for (const auto &dependent : failureDependents(requirement)) {
        propagateFailure(requirement, *dependent);
    }
}

void GestureNodeCoordinator::propagateFailure(GestureNode &requirement, GestureNode &dependent) {
    if (dependent.latestPhase().kind == GesturePhaseKind::Failed) {
        return;
    }
    if (requirement.latestPhase().kind == GesturePhaseKind::Ended) {
        dependent.fail(GestureFailureReason::FailureDependency, requirement.identifier());
    } else if (dependent.isBlocked()) {
        markNodeForUpdate(dependent);
    }
}

bool GestureNodeCoordinator::resetFinishedNodes(const std::vector<std::shared_ptr<GestureNode>> &finished) {
    for (const auto &node : finished) {
        if (node->coordinator_ == this && isTerminal(node->phase_)) {
            propagateFailure(*node);
        }
    }
    bool reset = false;
    std::set<uint64_t> visited;
    for (const auto &start : finished) {
        if (start->coordinator_ != this || visited.contains(start->identifier())) {
            continue;
        }
        std::vector<std::shared_ptr<GestureNode>> group{start};
        visited.insert(start->identifier());
        for (size_t index = 0; index < group.size(); ++index) {
            auto neighbours = failureRequirements(*group[index]);
            const auto dependents = failureDependents(*group[index]);
            neighbours.insert(neighbours.end(), dependents.begin(), dependents.end());
            for (const auto &neighbour : neighbours) {
                if (visited.insert(neighbour->identifier()).second) {
                    group.push_back(neighbour);
                }
            }
        }
        const bool waits = std::any_of(group.begin(), group.end(), [](const auto &member) {
            const auto kind = member->latestPhase().kind;
            return member->isBlocked() || kind == GesturePhaseKind::Active ||
                   kind == GesturePhaseKind::Possible;
        });
        if (waits) {
            for (const auto &member : group) {
                if (std::find(finished.begin(), finished.end(), member) != finished.end()) {
                    const bool listed = std::any_of(waiting_.begin(), waiting_.end(), [&](const auto &weak) {
                        return weak.lock() == member;
                    });
                    if (!listed) {
                        waiting_.push_back(member);
                    }
                }
            }
            continue;
        }
        for (const auto &member : group) {
            if (isTerminal(member->latestPhase())) {
                member->reset();
                reset = true;
            }
        }
    }
    return reset;
}

} // namespace uiui::detail
