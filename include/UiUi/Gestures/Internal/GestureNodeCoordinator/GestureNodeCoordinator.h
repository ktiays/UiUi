//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/Internal/GestureNode/GestureNode.h"
#include <functional>
#include <map>
#include <tuple>

namespace uiui::detail {

// Coordinates attached gesture nodes: resolves failure dependencies, runs the exclusion pass, applies
// queued phases, and resets settled failure subgraphs. Its owner holds it in a shared_ptr because
// processing callbacks may destroy the owner mid-pass.
class GestureNodeCoordinator : public std::enable_shared_from_this<GestureNodeCoordinator> {
    public:
    using UpdateHandler = std::function<void()>;

    // Constructs a coordinator with optional pre-update and post-update callbacks.
    GestureNodeCoordinator(UpdateHandler willUpdate = {}, UpdateHandler didUpdate = {});

    // UiUi's counterpart of the coordinator's RunLoopUpdateDriver: UIKit processes updates in a
    // kCFRunLoopBeforeWaiting observer, so a phase enqueued outside an event is processed before the run
    // loop sleeps. UiUi has no run loop: when work is left outside processing (a phase enqueued, a node
    // removed, a relation removed), the coordinator calls this handler, and its owner requests the host's
    // next display update, which processes the updates. Departure: the work runs at the next display tick
    // or input, not before the current run-loop turn ends.
    void setUpdateRequestHandler(UpdateHandler handler) {
        updateRequested_ = std::move(handler);
    }

    GestureNodeCoordinator(const GestureNodeCoordinator &) = delete;

    GestureNodeCoordinator &operator=(const GestureNodeCoordinator &) = delete;

    ~GestureNodeCoordinator();

    // EnqueueUpdatesForNodes, then processUpdates. The reason string is not built.
    void enqueueUpdates(
        const std::vector<std::shared_ptr<GestureNode>> &nodes,
        const std::function<void(GestureNode &)> &closure
    );

    // Attaches the nodes that are not attached and runs `closure` for each attached one, without
    // processing.
    void enqueueUpdatesForNodes(
        const std::vector<std::shared_ptr<GestureNode>> &nodes,
        const std::function<void(GestureNode &)> &closure
    );

    // ProcessUpdates(reason:).
    void processUpdates();

    bool hasAttachedNodes() const {
        return !nodes_.empty();
    }

    const std::vector<std::shared_ptr<GestureNode>> &attachedNodes() const {
        return nodes_;
    }

    std::shared_ptr<GestureNode> blockingRequirement(const GestureNode &node) const;

    // The failure requirements of `node` in the failure graph (the nodes it waits for).
    std::vector<std::shared_ptr<GestureNode>> failureRequirements(const GestureNode &node) const;

    // FailureDependentsForNode:: the nodes that wait for `node`.
    std::vector<std::shared_ptr<GestureNode>> failureDependents(const GestureNode &node) const;

    // Removes a node from the coordinator: from its queues, the exclusion context and the failure graph,
    // requeuing blocked dependents. The node keeps its phases.
    void removeNode(GestureNode &node);

    // Removes the node of a destroyed recognizer (UiUi: the recognizer owns its node, and a destroyed
    // recognizer's node leaves at once). A node with queued phases or in the finished set would have
    // caused a processing pass in UIKit, whose didUpdate handler sends the touches the recognizer released
    // (_enqueueDelayedTouchesToSend from its failure or -dealloc); that pass stays pending here.
    void removeNodeOfDestroyedRecognizer(GestureNode &node);

    private:
    friend class GestureNode;

    std::shared_ptr<GestureNode> nodeWithIdentifier(uint64_t identifier) const;

    void addNode(const std::shared_ptr<GestureNode> &node);

    void markNodeForUpdate(GestureNode &node);

    void nodeDidEnqueuePhase(GestureNode &node, bool immediate);

    void nodeDidProcessQueue(GestureNode &node);

    void nodeDidAddRelation(GestureNode &node, const GestureRelation &relation);

    void nodeDidRemoveRelation(GestureNode &node, const GestureRelation &relation);

    void processImmediately(GestureNode &node);

    // Calls the update request handler when work is left outside processing.
    void requestUpdateIfNeeded();

    void resolveJoiningNodes();

    void resolveFailureDependencies(GestureNode &first, GestureNode &second);

    void resolveFailureDependency(
        GestureNode &node,
        GestureNode &relatedNode,
        const std::function<bool(const GestureRelation &)> &matching
    );

    void addFailureDependency(GestureNode &dependent, GestureNode &requirement);

    void removeFailureDependency(uint64_t dependent, uint64_t requirement);

    bool isFailureRequirement(const GestureNode &dependent, const GestureNode &requirement) const;

    bool relationMatches(
        const GestureNode &node, const GestureRelation &relation, const GestureNode &relatedNode
    ) const;

    bool isSameBranch(const GestureNode &first, const GestureNode &second) const;

    // The combined role of `node`'s relations of (type, direction) toward `relatedNode`: a stored role,
    // else the delegate's answer; any blocking answer wins over regular ones.
    std::optional<GestureRelationRole> roleForRelations(
        GestureNode &node,
        GestureRelationType type,
        GestureRelationDirection direction,
        GestureNode &relatedNode
    ) const;

    void updateExclusionContext(GestureNode &node);

    bool canExclude(GestureNode &excluder, GestureNode &target);

    static bool sharesTrackedEvents(const GestureNode &first, const GestureNode &second);

    bool exclusionAllowed(GestureNode &excluder, GestureNode &target, GestureRelationType type);

    void excludeNodes(const std::vector<std::shared_ptr<GestureNode>> &nodes);

    void propagateFailure(GestureNode &requirement);

    // The same propagation for one pair.
    void propagateFailure(GestureNode &requirement, GestureNode &dependent);

    bool resetFinishedNodes(const std::vector<std::shared_ptr<GestureNode>> &finished);

    UpdateHandler willUpdate_;
    UpdateHandler didUpdate_;
    UpdateHandler updateRequested_;
    bool enqueueing_ = false;
    std::vector<std::shared_ptr<GestureNode>> nodes_;
    std::vector<std::shared_ptr<GestureNode>> queue_;
    std::vector<std::shared_ptr<GestureNode>> finished_;
    std::vector<std::weak_ptr<GestureNode>> waiting_;
    std::vector<std::weak_ptr<GestureNode>> exclusionNodes_;
    bool exclusionDirty_ = false;
    // Failure graph: dependent → its requirements, in the order they were added.
    std::map<uint64_t, std::vector<uint64_t>> requirements_;
    std::map<std::tuple<uint64_t, uint64_t, GestureRelationType>, bool> exclusionCache_;
    bool processing_ = false;
    // A processing pass is owed to a destroyed recognizer's node (removeNodeOfDestroyedRecognizer).
    bool passPending_ = false;
    int immediateDepth_ = 0;
};

// Orders two gesture nodes by their container hierarchy and index.
bool gestureNodePrecedes(const GestureNode &first, const GestureNode &second);

} // namespace uiui::detail
