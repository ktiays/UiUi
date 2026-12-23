//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Views/Control/Control.h"
#include "UiUi/Interactions/FlexInteraction/FlexInteraction.h"
#include "UiUi/Gestures/ContinuousSelectionGestureRecognizer/ContinuousSelectionGestureRecognizer.h"

namespace uiui {
namespace detail {
class Subscription;
} // namespace detail

namespace detail::tabBar {
class ContentView;
} // namespace detail::tabBar

namespace detail::glass {
class GlassGroupView;
} // namespace detail::glass
class TabBar;
class LiquidLensView;

struct TabBarItem {
    std::string identifier;
    std::string title;
    // Template icon and title, laid out in a 94 x 54 point cell by the native host.
    std::shared_ptr<ipr::LayerContent> content;
    bool enabled = true;
    // Optional selected-state template content using a different image or title weight.
    std::shared_ptr<ipr::LayerContent> selectedContent;
};

class TabBarDelegate {
    public:
    virtual ~TabBarDelegate() = default;

    virtual bool shouldSelectItem(TabBar &, size_t) {
        return true;
    }

    virtual void didSelectItem(TabBar &, size_t) {}
};

class TabBar : public View {
    public:
    TabBar();

    ~TabBar() override;

    void setItems(std::vector<TabBarItem> items);

    std::vector<TabBarItem> items() const {
        return items_;
    }

    std::optional<size_t> selectedIndex() const {
        return selectedIndex_;
    }

    std::optional<TabBarItem> selectedItem() const;

    void setSelectedIndex(size_t index, bool animated = false);

    void setDelegate(std::shared_ptr<TabBarDelegate> delegate) {
        delegate_ = delegate;
    }

    std::shared_ptr<TabBarDelegate> delegate() const {
        return delegate_.lock();
    }

    void setSelectionChanged(std::function<void(std::shared_ptr<TabBar>, size_t)> callback) {
        selectionChanged_ = std::move(callback);
    }

    bool isTrackingSelection() const {
        return tracking_;
    }

    std::optional<size_t> previewIndex() const;

    ipr::Rect selectionRect() const {
        return lensRect_;
    }

    FlexUpdate flexOutput() const;

    // The platter's contact effect is independent of the selection lens's movement effect.
    std::shared_ptr<FlexInteraction> flexInteraction() const {
        return flexInteraction_;
    }

    std::shared_ptr<ContinuousSelectionGestureRecognizer> selectionGestureRecognizer() const {
        return selectionGesture_;
    }

    std::vector<std::shared_ptr<Control>> itemViews() const {
        return buttons_;
    }

    std::shared_ptr<View> itemPlatterView() const;

    ipr::Size sizeThatFits(ipr::Size availableSize) const override;

    bool pointInside(ipr::Point point) const override;

    // A right-to-left bar places its first item at the right.
    void setSemanticContentAttribute(SemanticContentAttribute attribute) override;

    protected:
    void layoutSubviews() override;

    void didMoveToWindow() override;

    bool advanceAnimations(double timestamp) override;

    void safeAreaInsetsDidChange() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    private:
    void ensureSubviews();

    void bindGesture();

    void handleSelection(ContinuousSelectionGestureRecognizer &recognizer);

    bool acceptsTouch(const Touch &touch) const;

    void cancelSelection(bool animated);

    void requestLensRelease();

    void resetMotion();

    // Resolves the platter's regular glass for its size, color scheme and display scale.
    void updatePlatterGlass();

    void updateMaterial();

    void synchronizeSelection();

    void synchronizeLensContent();

    double itemCenter(size_t index) const;

    double itemWidth() const;

    // The item platter's frame in the bar without its Flex transform. Item centers, the lens and
    // the selection target are positioned in these layout coordinates.
    ipr::Rect platterFrame() const;

    // A location in the item platter's coordinates, which undo its Flex transform, in the bar's
    // layout coordinates. Touches are read there, so the lens follows the contact on the
    // transformed platter.
    ipr::Point layoutLocation(ipr::Point platterLocation) const;

    std::optional<size_t> itemAtPosition(double x) const;
    std::shared_ptr<View> itemPlatterView_;
    std::vector<TabBarItem> items_;
    std::vector<std::shared_ptr<Control>> buttons_;
    std::shared_ptr<detail::glass::GlassGroupView> glassGroupView_;
    std::unique_ptr<detail::Subscription> glassTintSubscription_;
    std::shared_ptr<detail::tabBar::ContentView> contentView_;
    std::shared_ptr<LiquidLensView> selectionLensView_;
    std::shared_ptr<FlexInteraction> flexInteraction_;
    std::shared_ptr<ContinuousSelectionGestureRecognizer> selectionGesture_;
    std::shared_ptr<GestureRecognizerDelegate> gestureDelegate_;
    std::weak_ptr<TabBarDelegate> delegate_;
    std::function<void(std::shared_ptr<TabBar>, size_t)> selectionChanged_;
    std::optional<size_t> selectedIndex_;
    std::optional<size_t> highlightedIndex_;
    std::optional<double> animationTime_;
    uint64_t itemsRevision_ = 0;
    ipr::Rect layoutBounds_;
    double position_ = 0;
    double positionVelocity_ = 0;
    double targetX_ = 0;
    double selectionInitialX_ = 0;
    double selectionAnchor_ = 0.5;
    bool shouldReselect_ = false;
    bool tracking_ = false;
    bool releaseLensWhenNearTarget_ = false;
    bool configured_ = false;
    ipr::Rect lensRect_;
};
} // namespace uiui
