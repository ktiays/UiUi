//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

// Gesture node model: phase transitions, failure dependencies, and exclusion state.
namespace uiui::detail {

class GestureNode;
class GestureNodeCoordinator;

// GestureFailureReason, in the order of its NSError codes. UIKit's failWithReason: string is Custom.
enum class GestureFailureReason {
    Excluded,
    FailureDependency,
    Disabled,
    RemovedFromContainer,
    ActivationDenied,
    Aborted,
    CoordinatorChanged,
    Custom,
};

bool gestureFailureTypeIsTerminated(GestureFailureReason reason);

// Gesture arbitration phase kinds.
enum class GesturePhaseKind { Blocked, Active, Ended, Failed, Idle, Possible };

struct GesturePhase {
    GesturePhaseKind kind = GesturePhaseKind::Idle;
    // Blocked: the blocking node. Failed with Excluded or FailureDependency: the related node.
    uint64_t relatedNode = 0;
    GestureFailureReason failureReason = GestureFailureReason::Custom;

    static GesturePhase idle() {
        return {GesturePhaseKind::Idle};
    }

    static GesturePhase possible() {
        return {GesturePhaseKind::Possible};
    }

    static GesturePhase active() {
        return {GesturePhaseKind::Active};
    }

    static GesturePhase ended() {
        return {GesturePhaseKind::Ended};
    }

    static GesturePhase blocked(uint64_t blockingNode) {
        return {GesturePhaseKind::Blocked, blockingNode};
    }

    static GesturePhase failed(GestureFailureReason reason, uint64_t relatedNode = 0) {
        return {GesturePhaseKind::Failed, relatedNode, reason};
    }

    // Blocked, active or ended: the phases that ask for activation and may be blocked.
    bool isActivation() const {
        return kind == GesturePhaseKind::Blocked || kind == GesturePhaseKind::Active ||
               kind == GesturePhaseKind::Ended;
    }
};

// An entry of a node's tracked set. UIKit puts UIEvent pointers and 31-bit touch numbers in one set; UiUi
// tags the two kinds so an event and a touch never collide.
struct GestureEventIdentifier {
    enum class Kind { Event, Touch };

    Kind kind = Kind::Event;
    uint64_t value = 0;

    static GestureEventIdentifier event(uint64_t value) {
        return {Kind::Event, value};
    }

    static GestureEventIdentifier touch(uint64_t value) {
        return {Kind::Touch, value};
    }

    auto operator<=>(const GestureEventIdentifier &) const = default;
};

// The phase transition table.
bool gesturePhaseCanTransition(const GesturePhase &from, const GesturePhase &to);

enum class GestureRelationType { Exclusion, ActiveExclusion, FailureRequirement };

enum class GestureRelationDirection { Outgoing, Incoming };

enum class GestureRelationRole { Regular, Blocking };

enum class GestureRelationPosition { SameBranch, Any };

struct GestureRelation {
    GestureRelationType type = GestureRelationType::Exclusion;
    GestureRelationDirection direction = GestureRelationDirection::Outgoing;
    // No role: the delegate is asked (gestureNode:roleForRelationType:relatedNode:).
    std::optional<GestureRelationRole> role;
    // No target: any node.
    std::optional<uint64_t> target;
    GestureRelationPosition position = GestureRelationPosition::SameBranch;

    bool operator==(const GestureRelation &) const = default;
};

// The relation types UIKit answers in gestureNode:roleForRelationType:relatedNode:, mapped as type * 2 +
// direction.
enum class GestureNodeRelationType {
    CanExclude = 0,
    CanBeExcluded = 1,
    CanExcludeActive = 2,
    CanBeExcludedWhenActive = 3,
    RequiresFailure = 4,
    RequiredToFail = 5,
};

// The node's delegate protocol; UIKit's recognizer is its node's delegate.
class GestureNodeDelegate {
    public:
    virtual ~GestureNodeDelegate() = default;

    // gestureNode:roleForRelationType:relatedNode:. No value is no role.
    virtual std::optional<GestureRelationRole>
    gestureNode(GestureNode &node, GestureNodeRelationType relationType, GestureNode &relatedNode) = 0;

    // gestureNodeShouldActivate:, asked when an activation is enqueued on a possible node.
    virtual bool gestureNodeShouldActivate(GestureNode &node) = 0;

    // gestureNodeWillUnblock:, reported before the phase that leaves the blocked phase.
    virtual void gestureNodeWillUnblock(GestureNode &node) = 0;

    // gestureNode:didUpdatePhase:, for each phase the node applies.
    virtual void gestureNode(GestureNode &node, const GesturePhase &phase) = 0;
};

// The framework's container protocol; UIKit's recognizer is its node's container while it has a view.
class GestureNodeContainer {
    public:
    virtual ~GestureNodeContainer() = default;

    // indexOfGestureNode:
    virtual size_t indexOfGestureNode(const GestureNode &node) const = 0;

    // isDescendantOfContainer:referenceNode: (true for equal containers).
    virtual bool isDescendantOfContainer(
        const GestureNodeContainer &container, const GestureNode &referenceNode
    ) const = 0;

    // isDeeperThanContainer:referenceNode:
    virtual bool
    isDeeperThanContainer(const GestureNodeContainer &container, const GestureNode &referenceNode) const = 0;
};

// Node participating in gesture arbitration.
class GestureNode : public std::enable_shared_from_this<GestureNode> {
    public:
    // Creates a node with the default arbitration relations.
    static std::shared_ptr<GestureNode> create();

    GestureNode(const GestureNode &) = delete;

    GestureNode &operator=(const GestureNode &) = delete;

    ~GestureNode();

    // The process-wide node id.
    uint64_t identifier() const {
        return identifier_;
    }

    // Disabling a node fails it immediately.
    bool isDisabled() const {
        return disabled_;
    }

    void setDisabled(bool disabled);

    // Prevents exclusion while this node still has unresolved failure requirements.
    bool disallowsExclusionWithUnresolvedFailureRequirements() const {
        return disallowsExclusionWithUnresolvedFailureRequirements_;
    }

    void setDisallowsExclusionWithUnresolvedFailureRequirements(bool value) {
        disallowsExclusionWithUnresolvedFailureRequirements_ = value;
    }

    bool isGloballyScoped() const {
        return globallyScoped_;
    }

    void setGloballyScoped(bool value) {
        globallyScoped_ = value;
    }

    // GestureNode.tag: an optional string. The setter's change notification serves the tag matchers of
    // relations, which are not built.
    const std::string &tag() const {
        return tag_;
    }

    void setTag(std::string tag) {
        tag_ = std::move(tag);
    }

    std::shared_ptr<GestureNodeDelegate> delegate() const {
        return delegate_.lock();
    }

    void setDelegate(std::weak_ptr<GestureNodeDelegate> delegate) {
        delegate_ = std::move(delegate);
    }

    std::shared_ptr<GestureNodeContainer> container() const {
        return container_.lock();
    }

    // Clearing the container of an attached node fails it at once.
    void setContainer(std::weak_ptr<GestureNodeContainer> container);

    GestureNodeCoordinator *coordinator() const {
        return coordinator_;
    }

    // The applied phase.
    const GesturePhase &phase() const {
        return phase_;
    }

    // The last enqueued phase, else the applied one.
    const GesturePhase &latestPhase() const {
        return queue_.empty() ? phase_ : queue_.back();
    }

    const std::deque<GesturePhase> &queuedPhases() const {
        return queue_;
    }

    bool isBlocked() const {
        return phase_.kind == GesturePhaseKind::Blocked;
    }

    // Whether an active or ended phase has been reported since the node left idle.
    bool hasReportedBegan() const {
        return beganReported_;
    }

    bool hasEnqueuedChange() const {
        return activePhasesEnqueued_ >= 2;
    }

    // Whether a phase is currently being reported to the delegate.
    bool isInsideUpdateCallback() const {
        return insideUpdateCallback_;
    }

    // Enqueues an active phase, or ended when `isFinalUpdate` is true.
    void update(bool isFinalUpdate);

    void fail(GestureFailureReason reason, uint64_t relatedNode = 0, bool immediate = false);

    // No-op when the latest phase is failed or idle; otherwise attaches to the stored coordinator and
    // fails immediately with the Aborted reason.
    void abort();

    void updateWithValue(bool isFinal);

    void failWithReason();

    // The coordinator the shim keeps (unowned) for attachToStoredCoordinator. UIKit sets it when the
    // recognizer joins a gesture environment; it stays when the node leaves the coordinator at reset.
    void setStoredCoordinator(std::weak_ptr<GestureNodeCoordinator> coordinator) {
        storedCoordinator_ = std::move(coordinator);
    }

    std::shared_ptr<GestureNodeCoordinator> storedCoordinator() const {
        return storedCoordinator_.lock();
    }

    // The shim's ensureUpdated:: an active node with nothing queued enqueues another active phase.
    void ensureUpdated();

    void addRelation(const GestureRelation &relation);

    void removeRelation(const GestureRelation &relation);

    const std::vector<GestureRelation> &relations() const {
        return relations_;
    }

    // Inserts into or removes from the tracked set. The set is cleared when the node goes idle.
    void startTrackingEvents(const std::set<GestureEventIdentifier> &identifiers);

    void stopTrackingEvents(const std::set<GestureEventIdentifier> &identifiers);

    const std::set<GestureEventIdentifier> &trackedEvents() const {
        return trackedEvents_;
    }

    private:
    friend class GestureNodeCoordinator;

    GestureNode();

    void attachToStoredCoordinator();

    // Leaves idle by enqueueing possible.
    void begin();

    // Enqueues idle.
    void reset();

    void enqueue(GesturePhase phase, bool immediate);

    bool appendPhase(const GesturePhase &phase);

    void processQueue();

    void applyPhase(const GesturePhase &phase);

    // Clears the node's coordinator without callbacks. The node keeps its phases: a node that joins another
    // coordinator in a phase other than idle fails there with coordinatorChanged.
    void detachFromCoordinator();

    uint64_t identifier_ = 0;
    bool disabled_ = false;
    bool disallowsExclusionWithUnresolvedFailureRequirements_ = false;
    bool globallyScoped_ = false;
    std::string tag_;
    std::weak_ptr<GestureNodeDelegate> delegate_;
    std::weak_ptr<GestureNodeContainer> container_;
    GestureNodeCoordinator *coordinator_ = nullptr;
    std::weak_ptr<GestureNodeCoordinator> storedCoordinator_;
    std::vector<GestureRelation> relations_;
    std::set<GestureEventIdentifier> trackedEvents_;
    GesturePhase phase_;
    std::deque<GesturePhase> queue_;
    bool beganReported_ = false;
    int activePhasesEnqueued_ = 0;
    bool insideUpdateCallback_ = false;
};

} // namespace uiui::detail
