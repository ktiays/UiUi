//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Controllers/ViewController.h"
#include "UiUi/Views/View/LayoutStatistics.h"
#include "UiUi/Views/View/View.h"
#include <cmath>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

class CountingView : public uiui::View {
    public:
    int layouts_ = 0;
    int safeAreaChanges_ = 0;
    int marginChanges_ = 0;
    std::function<void()> duringLayout_;

    void safeAreaInsetsDidChange() override {
        ++safeAreaChanges_;
    }

    void layoutMarginsDidChange() override {
        ++marginChanges_;
    }

    protected:
    void layoutSubviews() override {
        ++layouts_;
        if (duringLayout_) {
            const auto action = duringLayout_;
            action();
        }
    }
};

// A container whose propagation policies change, as a scroll view's do.
class PolicyView : public CountingView {
    public:
    void setPropagatedSafeAreaEdges(uiui::ScreenEdge edges) {
        propagated_ = edges;
        invalidateLayoutEnvironment();
    }

    void setRequiredMarginEdges(uiui::ScreenEdge edges) {
        required_ = edges;
        invalidateLayoutEnvironment();
    }

    /// A subclass defect: the policy changes without invalidating the environment.
    void setPropagatedSafeAreaEdgesWithoutInvalidation(uiui::ScreenEdge edges) {
        propagated_ = edges;
    }

    void invalidate() {
        invalidateLayoutEnvironment();
    }

    protected:
    uiui::ScreenEdge edgesPropagatingSafeAreaInsetsToSubviews() const override {
        return propagated_;
    }

    uiui::ScreenEdge edgesRequiringLayoutMarginPropagationToSubviews() const override {
        return required_;
    }

    private:
    uiui::ScreenEdge propagated_ = uiui::ScreenEdge::All;
    uiui::ScreenEdge required_ = uiui::ScreenEdge::None;
};

class RecordingController : public uiui::ViewController {
    public:
    std::vector<std::string> *events_ = nullptr;

    protected:
    void viewWillLayoutSubviews() override {
        events_->push_back("viewWillLayoutSubviews");
    }

    void viewDidLayoutSubviews() override {
        events_->push_back("viewDidLayoutSubviews");
    }
};

struct Fixture {
    std::shared_ptr<uiui::WindowScene> scene = std::make_shared<uiui::WindowScene>();
    std::shared_ptr<uiui::Window> window = std::make_shared<uiui::Window>();

    Fixture() {
        scene->setBounds({0, 0, 400, 800});
        scene->setSafeAreaInsets({50, 0, 30, 0});
        scene->addWindow(window);
        window->setFrame({0, 0, 400, 800});
        window->makeKeyAndVisible();
        settle();
    }

    void settle() const {
        window->layoutIfNeeded();
        window->layoutIfNeeded();
    }
};

struct Counts {
    uiui::LayoutStatistics start = uiui::layoutStatistics();

    uint64_t visits() const {
        return uiui::layoutStatistics().visits - start.visits;
    }

    uint64_t skipped() const {
        return uiui::layoutStatistics().skippedSubviews - start.skippedSubviews;
    }
};

template <class T = CountingView>
std::shared_ptr<T> addView(const std::shared_ptr<uiui::View> &parent, ipr::Rect frame) {
    auto view = std::make_shared<T>();
    parent->addSubview(view);
    view->setFrame(frame);
    return view;
}

bool near(double a, double b) {
    return std::abs(a - b) < 1e-9;
}

// An invalid leaf is reached through its ancestors alone; its siblings and cousins are skipped.
void leafInvalidationVisitsTheAncestorChain() {
    Fixture f;
    auto a = addView(f.window, {0, 100, 400, 300});
    auto b = addView(f.window, {0, 400, 400, 300});
    std::vector<std::shared_ptr<CountingView>> leaves;
    for (int index = 0; index < 3; ++index) {
        leaves.push_back(addView(a, {0, 100.0 * index, 400, 100}));
        addView(b, {0, 100.0 * index, 400, 100});
    }
    f.settle();
    Counts clean;
    f.window->layoutIfNeeded();
    require(clean.visits() == 1, "A clean pass visits only the window");

    const int aLayouts = a->layouts_;
    const int siblingLayouts = leaves[0]->layouts_;
    const int leafLayouts = leaves[1]->layouts_;
    leaves[1]->setNeedsLayout();
    Counts counts;
    f.window->layoutIfNeeded();
    require(counts.visits() == 3, "A leaf invalidation visits the window, its parent and the leaf");
    require(counts.skipped() == 3, "The other subtree and the leaf's siblings are skipped");
    require(leaves[1]->layouts_ == leafLayouts + 1, "The leaf lays out");
    require(a->layouts_ == aLayouts && leaves[0]->layouts_ == siblingLayouts, "Nothing else lays out");
}

// A scene inset change reaches a deep descendant; a subtree whose own insets are unchanged is not
// entered.
void deepSafeAreaChanges() {
    Fixture f;
    std::shared_ptr<uiui::View> parent = f.window;
    std::shared_ptr<CountingView> deepest;
    for (int depth = 0; depth < 6; ++depth) {
        deepest = addView(parent, {0, 0, 400, 800});
        parent = deepest;
    }
    auto middle = addView(f.window, {0, 300, 400, 200});
    auto middleChild = addView(middle, {0, 0, 400, 200});
    f.settle();
    require(near(deepest->safeAreaInsets().top, 50), "The deepest view starts with the scene's inset");
    const int changes = deepest->safeAreaChanges_;
    const int middleLayouts = middleChild->layouts_;
    f.scene->setSafeAreaInsets({80, 0, 30, 0});
    Counts counts;
    f.window->layoutIfNeeded();
    require(near(deepest->safeAreaInsets().top, 80), "A deep view follows the scene's inset");
    require(deepest->safeAreaChanges_ == changes + 1, "The deep view is told once");
    require(middleChild->layouts_ == middleLayouts, "A view clear of the insets does not lay out");
    require(counts.skipped() >= 1, "The subtree of a view whose insets did not change is skipped");
}

// The frame follows the anchor point: moving it changes the overlap with the safe area.
void anchorPointChanges() {
    Fixture f;
    auto child = addView(f.window, {0, 0, 100, 100});
    f.settle();
    require(near(child->safeAreaInsets().top, 50), "The child overlaps the top inset");
    const int changes = child->safeAreaChanges_;
    child->layer()->setAnchorPoint({0, 0});
    f.window->layoutIfNeeded();
    require(near(child->safeAreaInsets().top, 0), "An anchor point change moves the view clear of the inset");
    require(child->safeAreaChanges_ == changes + 1, "The anchor point change is observed by the pass");
}

void marginPolicyChanges() {
    Fixture f;
    auto container = addView(f.window, {0, 100, 400, 300});
    container->setLayoutMargins({0, 40, 0, 40});
    auto child = addView(container, {0, 0, 400, 100});
    child->setLayoutMargins({0, 0, 0, 0});
    f.settle();
    require(near(child->layoutMargins().left, 0), "A child keeps its own margins");
    child->setPreservesSuperviewLayoutMargins(true);
    const int layouts = child->layouts_;
    f.window->layoutIfNeeded();
    require(near(child->layoutMargins().left, 40), "Preserving takes the superview's margins");
    require(child->layouts_ == layouts + 1, "The margin change lays the child out");
    child->setPreservesSuperviewLayoutMargins(false);
    f.window->layoutIfNeeded();
    require(near(child->layoutMargins().left, 0), "Turning preservation off restores the child's margins");
}

// Margins passed on change with the safe area unchanged: children that take them lay out again,
// the others are not visited; a required-edge policy that turns on and off reaches every child that
// depends on it now or did before.
void marginPropagationPolicyChanges() {
    Fixture f;
    auto parent = addView<PolicyView>(f.window, {0, 200, 400, 300});
    parent->setLayoutMargins({0, 40, 0, 40});
    auto dependent = addView(parent, {0, 0, 400, 100});
    dependent->setLayoutMargins({0, 0, 0, 0});
    dependent->setPreservesSuperviewLayoutMargins(true);
    auto independent = addView(parent, {0, 100, 400, 100});
    independent->setLayoutMargins({0, 0, 0, 0});
    f.settle();
    const auto safe = parent->safeAreaInsets();

    int dependentLayouts = dependent->layouts_;
    int independentLayouts = independent->layouts_;
    parent->setLayoutMargins({0, 60, 0, 60});
    Counts counts;
    f.window->layoutIfNeeded();
    require(parent->safeAreaInsets() == safe, "The parent's safe area is unchanged");
    require(near(dependent->layoutMargins().left, 60), "A preserving child takes the new margins");
    require(dependent->layouts_ == dependentLayouts + 1, "The dependent child lays out again");
    require(independent->layouts_ == independentLayouts, "The independent child does not lay out");
    require(counts.skipped() >= 1, "The independent child is not visited");

    independentLayouts = independent->layouts_;
    parent->setRequiredMarginEdges(uiui::ScreenEdge::All);
    f.window->layoutIfNeeded();
    require(near(independent->layoutMargins().left, 60), "A required edge passes the margins to every child");
    require(independent->layouts_ == independentLayouts + 1, "The newly dependent child lays out");

    independentLayouts = independent->layouts_;
    parent->setRequiredMarginEdges(uiui::ScreenEdge::None);
    f.window->layoutIfNeeded();
    require(near(independent->layoutMargins().left, 0), "A child that depended on the policy recomputes");
    require(independent->layouts_ == independentLayouts + 1, "The formerly dependent child lays out");

    independentLayouts = independent->layouts_;
    dependentLayouts = dependent->layouts_;
    parent->setLayoutMargins({0, 20, 0, 20});
    f.window->layoutIfNeeded();
    require(dependent->layouts_ == dependentLayouts + 1, "The preserving child follows again");
    require(independent->layouts_ == independentLayouts, "The child is independent again");
}

// The safe area changes while the margins do not, and the other way round.
void safeAreaAndMarginsChangeSeparately() {
    Fixture f;
    auto parent = addView(f.window, {0, 0, 400, 400});
    parent->setInsetsLayoutMarginsFromSafeArea(false);
    parent->setLayoutMargins({10, 10, 10, 10});
    auto child = addView(parent, {0, 0, 400, 200});
    child->setPreservesSuperviewLayoutMargins(true);
    child->setInsetsLayoutMarginsFromSafeArea(false);
    child->setLayoutMargins({0, 0, 0, 0});
    f.settle();
    const auto margins = parent->layoutMargins();
    f.scene->setSafeAreaInsets({70, 0, 30, 0});
    f.window->layoutIfNeeded();
    require(parent->layoutMargins() == margins, "The parent's margins ignore the safe area");
    require(near(child->safeAreaInsets().top, 70), "The child's safe area follows");

    const auto safe = child->safeAreaInsets();
    parent->setLayoutMargins({10, 30, 10, 30});
    f.window->layoutIfNeeded();
    require(child->safeAreaInsets() == safe, "The child's safe area is unchanged");
    require(near(child->layoutMargins().left, 30), "The child's margins follow the parent's");
}

// The parent's insets stay the same while its bounds origin, its size or a propagation policy
// changes; the children that depended on them recompute.
void parentGeometryAndPolicyChanges() {
    Fixture f;
    auto controller = std::make_shared<uiui::ViewController>();
    auto parent = std::make_shared<PolicyView>();
    controller->setView(parent);
    controller->setAdditionalSafeAreaInsets({0, 0, 40, 0});
    f.window->addSubview(parent);
    parent->setFrame({0, 0, 400, 600});
    auto top = addView(parent, {0, 0, 400, 100});
    auto bottom = addView(parent, {0, 450, 400, 100});
    f.settle();
    const auto parentSafe = parent->safeAreaInsets();
    require(near(parentSafe.top, 50) && near(parentSafe.bottom, 40), "The parent's insets");
    require(near(top->safeAreaInsets().top, 50), "The top child overlaps the top inset");

    parent->setBounds({0, 20, 400, 600});
    f.window->layoutIfNeeded();
    require(parent->safeAreaInsets() == parentSafe, "A bounds origin change keeps the parent's insets");
    require(near(top->safeAreaInsets().top, 70), "The child's overlap follows the bounds origin");
    parent->setBounds({0, 0, 400, 600});

    f.window->layoutIfNeeded();
    require(near(bottom->safeAreaInsets().bottom, 0), "The bottom child is clear of the bottom inset");
    parent->setFrame({0, 0, 400, 500});
    f.window->layoutIfNeeded();
    require(parent->safeAreaInsets() == parentSafe, "A size change keeps the parent's insets");
    require(near(bottom->safeAreaInsets().bottom, 90), "The child's overlap follows the parent's size");

    parent->setPropagatedSafeAreaEdges(uiui::ScreenEdge::None);
    f.window->layoutIfNeeded();
    require(parent->safeAreaInsets() == parentSafe, "A policy change keeps the parent's insets");
    require(near(top->safeAreaInsets().top, 0), "A policy that turns off reaches the children");
    // Only the part of the child outside its superview's bounds remains.
    require(near(bottom->safeAreaInsets().bottom, 50), "Every child that inherited recomputes");
}

// Geometry set on the backing layer directly, and a sublayer order changed directly, are seen by
// the pass and by hit testing.
void directBackingLayerChanges() {
    Fixture f;
    auto child = addView(f.window, {0, 0, 100, 100});
    f.settle();
    child->layer()->setPosition({50, 150});
    f.window->layoutIfNeeded();
    require(near(child->safeAreaInsets().top, 0), "A position set on the layer is observed");

    auto container = addView(f.window, {0, 400, 200, 200});
    auto regular = addView(container, {0, 0, 200, 200});
    auto effect = std::make_shared<CountingView>();
    container->addPrivateSubview(effect);
    f.settle();
    require(container->hitTest({100, 100}) == effect, "The private subview is above the content layer");
    container->outermostLayer()->addSublayer(container->layer());
    require(container->hitTest({100, 100}) == regular, "A direct sublayer reorder changes the order");
    f.window->layoutIfNeeded();
}

// A horizontal flip set on the backing layer directly mirrors the view's insets, as the view's own
// setter does.
void directBackingLayerFlip() {
    Fixture f;
    f.scene->setSafeAreaInsets({50, 30, 30, 0});
    auto child = addView(f.window, {0, 300, 100, 100});
    f.settle();
    require(
        near(child->safeAreaInsets().left, 30) && near(child->safeAreaInsets().right, 0), "The left inset"
    );
    const int changes = child->safeAreaChanges_;
    child->layer()->setFlipsHorizontalAxis(true);
    f.window->layoutIfNeeded();
    require(
        near(child->safeAreaInsets().left, 0) && near(child->safeAreaInsets().right, 30),
        "A flip set on the layer mirrors the insets"
    );
    require(child->safeAreaChanges_ == changes + 1, "The flip is observed by the pass");
}

// A view that outlives its controller no longer takes the controller's additional insets.
void releasedControllerLeavesItsView() {
    Fixture f;
    auto view = std::make_shared<CountingView>();
    {
        auto controller = std::make_shared<uiui::ViewController>();
        controller->setView(view);
        controller->setAdditionalSafeAreaInsets({40, 0, 0, 0});
        f.window->addSubview(view);
        view->setFrame({0, 0, 400, 400});
        f.settle();
        require(near(view->safeAreaInsets().top, 90), "The controller adds its inset");
    }
    const int changes = view->safeAreaChanges_;
    f.window->layoutIfNeeded();
    require(near(view->safeAreaInsets().top, 50), "The released controller's inset is gone");
    require(view->safeAreaChanges_ == changes + 1, "The view is told once");
}

// A child that outlives its superview no longer takes the superview's margins.
void releasedSuperviewLeavesItsChild() {
    std::shared_ptr<CountingView> child;
    {
        auto parent = std::make_shared<CountingView>();
        parent->setFrame({0, 0, 400, 300});
        parent->setLayoutMargins({0, 40, 0, 40});
        child = addView(parent, {0, 0, 400, 100});
        child->setLayoutMargins({0, 0, 0, 0});
        child->setPreservesSuperviewLayoutMargins(true);
        parent->layoutIfNeeded();
        require(near(child->layoutMargins().left, 40), "The child takes its superview's margins");
    }
    require(!child->superview(), "The superview is gone");
    child->layoutIfNeeded();
    require(near(child->layoutMargins().left, 0), "The released superview's margins are gone");
}

// A window that outlives its scene no longer takes the scene's safe area.
void releasedSceneLeavesItsWindow() {
    auto window = std::make_shared<uiui::Window>();
    {
        auto scene = std::make_shared<uiui::WindowScene>();
        scene->setBounds({0, 0, 400, 800});
        scene->setSafeAreaInsets({20, 0, 0, 0});
        scene->addWindow(window);
        window->setFrame({0, 0, 400, 800});
        window->layoutIfNeeded();
        require(near(window->safeAreaInsets().top, 20), "The window takes the scene's safe area");
    }
    require(!window->windowScene(), "The scene is gone");
    window->layoutIfNeeded();
    require(near(window->safeAreaInsets().top, 0), "The released scene's safe area is gone");
}

class ThrowingTraitsView : public CountingView {
    public:
    bool throws_ = false;

    protected:
    void traitCollectionDidChange(const uiui::TraitCollection &) override {
        if (throws_) {
            throw std::runtime_error("trait callback failure");
        }
    }
};

// Releasing a controller never runs its view's trait callback inside the destructor: a throwing
// override reaches the caller of the next layout pass, which drops the controller's overrides. The
// interrupted propagation stays pending, so a later pass still brings the subviews up to date.
void releasedControllerDefersTraitCallbacks() {
    Fixture f;
    auto view = std::make_shared<ThrowingTraitsView>();
    auto child = std::make_shared<ThrowingTraitsView>();
    view->addSubview(child);
    {
        auto controller = std::make_shared<uiui::ViewController>();
        controller->setView(view);
        uiui::TraitCollection overrides;
        overrides.userInterfaceStyle = uiui::UserInterfaceStyle::Dark;
        controller->setTraitOverrides(overrides);
        f.window->addSubview(view);
        view->setFrame({0, 0, 400, 400});
        child->setFrame({0, 0, 100, 100});
        f.settle();
        require(
            view->traitCollection().userInterfaceStyle == uiui::UserInterfaceStyle::Dark,
            "The controller's override reaches its view"
        );
        require(
            child->traitCollection().userInterfaceStyle == uiui::UserInterfaceStyle::Dark,
            "The controller's override reaches its view's subviews"
        );
        view->throws_ = true;
    }
    bool thrown = false;
    try {
        f.window->layoutIfNeeded();
    } catch (const std::runtime_error &) {
        thrown = true;
    }
    require(thrown, "The trait callback's exception reaches the layout pass's caller");
    view->throws_ = false;
    require(
        view->traitCollection().userInterfaceStyle != uiui::UserInterfaceStyle::Dark,
        "The released controller's override is gone"
    );
    f.window->layoutIfNeeded();
    f.window->layoutIfNeeded();
    require(
        view->traitCollection().userInterfaceStyle != uiui::UserInterfaceStyle::Dark,
        "The view keeps its updated traits"
    );
    require(
        child->traitCollection().userInterfaceStyle != uiui::UserInterfaceStyle::Dark,
        "The next pass propagates the interrupted update to the subviews"
    );
}

// A subview's throwing trait callback leaves its own subviews for the next pass, and its later
// siblings, without running the callbacks of the views already updated again.
void interruptedTraitPropagationResumes() {
    Fixture f;
    auto root = std::make_shared<ThrowingTraitsView>();
    auto first = std::make_shared<ThrowingTraitsView>();
    auto grandchild = std::make_shared<ThrowingTraitsView>();
    auto second = std::make_shared<ThrowingTraitsView>();
    f.window->addSubview(root);
    root->addSubview(first);
    first->addSubview(grandchild);
    root->addSubview(second);
    f.settle();
    first->throws_ = true;
    bool thrown = false;
    try {
        root->setOverrideUserInterfaceStyle(uiui::UserInterfaceStyle::Dark);
    } catch (const std::runtime_error &) {
        thrown = true;
    }
    require(thrown, "The subview's trait callback exception reaches the caller");
    first->throws_ = false;
    require(
        first->traitCollection().userInterfaceStyle == uiui::UserInterfaceStyle::Dark,
        "The throwing subview has its new traits"
    );
    require(
        grandchild->traitCollection().userInterfaceStyle != uiui::UserInterfaceStyle::Dark &&
            second->traitCollection().userInterfaceStyle != uiui::UserInterfaceStyle::Dark,
        "The interrupted propagation has not reached the remaining views"
    );
    f.window->layoutIfNeeded();
    require(
        grandchild->traitCollection().userInterfaceStyle == uiui::UserInterfaceStyle::Dark,
        "The next pass updates the throwing subview's subviews"
    );
    require(
        second->traitCollection().userInterfaceStyle == uiui::UserInterfaceStyle::Dark,
        "The next pass updates the later siblings"
    );
}

void reentrancyAndExceptions() {
    Fixture f;
    auto first = addView(f.window, {0, 100, 400, 100});
    auto second = addView(f.window, {0, 200, 400, 100});
    auto third = addView(f.window, {0, 300, 400, 100});
    f.settle();

    // A view that throws leaves its later siblings for the next pass.
    bool throws = true;
    first->duringLayout_ = [&] {
        if (throws) {
            throw std::runtime_error("layout failure");
        }
    };
    first->setNeedsLayout();
    third->setNeedsLayout();
    bool thrown = false;
    try {
        f.window->layoutIfNeeded();
    } catch (const std::runtime_error &) {
        thrown = true;
    }
    require(thrown, "The exception reaches the caller");
    require(third->needsLayout(), "A sibling after the failure is still invalid");
    throws = false;
    f.window->layoutIfNeeded();
    require(!first->needsLayout() && !third->needsLayout(), "The next pass completes both");

    // Invalidating an earlier sibling from a callback survives to the next pass; a later one is
    // laid out in the same pass.
    second->duringLayout_ = [&] {
        first->setNeedsLayout();
        third->setNeedsLayout();
    };
    second->setNeedsLayout();
    const int thirdLayouts = third->layouts_;
    f.window->layoutIfNeeded();
    require(third->layouts_ == thirdLayouts + 1, "A later sibling is laid out in the same pass");
    require(first->needsLayout(), "An earlier sibling stays invalid");
    second->duringLayout_ = nullptr;
    f.window->layoutIfNeeded();
    require(!first->needsLayout(), "The next pass reaches it");
}

void removalAndReparentingInCallbacks() {
    Fixture f;
    auto parent = addView(f.window, {0, 100, 400, 400});
    auto other = addView(f.window, {0, 500, 400, 200});
    auto removed = addView(parent, {0, 0, 400, 100});
    auto moved = addView(parent, {0, 100, 400, 100});
    f.settle();
    parent->duringLayout_ = [&] {
        removed->removeFromSuperview();
        other->addSubview(moved);
        moved->setFrame({0, 0, 400, 100});
    };
    parent->setNeedsLayout();
    f.window->layoutIfNeeded();
    parent->duringLayout_ = nullptr;
    require(!removed->superview() && moved->superview() == other, "The hierarchy changed in the callback");
    f.window->layoutIfNeeded();
    require(!moved->needsLayout(), "The moved view is laid out in its new superview");
    require(near(moved->safeAreaInsets().top, 0), "The moved view takes its new superview's environment");
}

void controllerOrder() {
    Fixture f;
    std::vector<std::string> events;
    auto controller = std::make_shared<RecordingController>();
    controller->events_ = &events;
    auto view = std::make_shared<CountingView>();
    controller->setView(view);
    view->duringLayout_ = [&] { events.push_back("layoutSubviews"); };
    f.window->addSubview(view);
    view->setFrame({0, 0, 400, 400});
    f.settle();
    events.clear();
    view->setNeedsLayout();
    f.window->layoutIfNeeded();
    require(
        events ==
            std::vector<std::string>{"viewWillLayoutSubviews", "layoutSubviews", "viewDidLayoutSubviews"},
        "The controller brackets its view's layout"
    );
    events.clear();
    f.window->layoutIfNeeded();
    require(events.empty(), "A clean pass calls neither the view nor its controller");
}

} // namespace

static void verificationReportsAMissedInvalidation() {
    Fixture f;
    auto parent = addView<PolicyView>(f.window, {0, 0, 400, 400});
    auto child = addView<CountingView>(parent, {0, 0, 400, 100});
    f.window->layoutIfNeeded();
    require(near(child->safeAreaInsets().top, 50), "The child inherits the top inset");

    const uint64_t before = uiui::layoutStatistics().verificationFailures;
    parent->setPropagatedSafeAreaEdgesWithoutInvalidation(uiui::ScreenEdge::None);
    f.window->layoutIfNeeded();
    require(
        uiui::layoutStatistics().verificationFailures > before,
        "A policy change that bypasses invalidation leaves a stale inset that verification reports"
    );

    parent->invalidate();
    f.window->layoutIfNeeded();
    const uint64_t after = uiui::layoutStatistics().verificationFailures;
    require(near(child->safeAreaInsets().top, 0), "Invalidation brings the child up to date");
    f.window->layoutIfNeeded();
    require(
        uiui::layoutStatistics().verificationFailures == after, "An up-to-date hierarchy verifies cleanly"
    );
}

int main() {
    uiui::setLayoutVerificationEnabled(true);
    try {
        const uint64_t expectedFailures = [] {
            const uint64_t before = uiui::layoutStatistics().verificationFailures;
            verificationReportsAMissedInvalidation();
            return uiui::layoutStatistics().verificationFailures - before;
        }();
        leafInvalidationVisitsTheAncestorChain();
        deepSafeAreaChanges();
        anchorPointChanges();
        marginPolicyChanges();
        marginPropagationPolicyChanges();
        safeAreaAndMarginsChangeSeparately();
        parentGeometryAndPolicyChanges();
        directBackingLayerChanges();
        directBackingLayerFlip();
        releasedControllerLeavesItsView();
        releasedSuperviewLeavesItsChild();
        releasedSceneLeavesItsWindow();
        releasedControllerDefersTraitCallbacks();
        interruptedTraitPropagationResumes();
        reentrancyAndExceptions();
        removalAndReparentingInCallbacks();
        controllerOrder();
        require(
            uiui::layoutStatistics().verificationFailures == expectedFailures,
            "Verification found a stale layout result"
        );
        std::cout << "UiUi layout invalidation tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
