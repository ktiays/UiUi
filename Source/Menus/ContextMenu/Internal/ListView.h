//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Menus/DeferredMenuElement/DeferredMenuElement.h"
#include "UiUi/Menus/Menu/Menu.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include <functional>
#include <optional>
#include <set>
#include <utility>

namespace uiui::detail::contextMenu {
namespace metrics {
// The menu is this wide whatever its titles, except at accessibility sizes.
inline constexpr double defaultMenuWidth = 250;
inline constexpr double maximumMenuHeight = 520;
inline constexpr double cornerRadius = 32;
inline constexpr double sectionInset = 10;
inline constexpr double separatorInset = 24;
inline constexpr double separatorHeight = 1;
// menuItemInternalPadding {0, 28, 0, 28}: the cells' unscaled leading and trailing padding.
inline constexpr double menuItemInternalPadding = 28;
// The selection (checkmark) column a menu with a selected element adds to its leading margin.
inline constexpr double leadingIndentationWidth = 15;
// The leading image column: its box, the offset of its centre and the gap to the text.
inline constexpr double dynamicImageBoxWidth = 40;
inline constexpr double leadingImageOffset = -8;
inline constexpr double minIntraItemSpacing = 4;
inline constexpr double maximumImageWidth = 36;
inline constexpr double leadingDecorationViewOffset = 6;
inline constexpr double trailingDecorationViewOffset = 11;
// menuGutterWidth, set only by the base metrics.
inline constexpr double menuGutterWidth = 12;
inline constexpr double itemTopToFirstBaseline = 27;
inline constexpr double itemBaselineToBaseline = 19;
inline constexpr double itemLastBaselineToBottom = 15;
inline constexpr double itemLastBaselineToBottomWithSubtitle = 14;
// MenuTitlePadding {20, 24, 8, 24} and headerPadding {12, 24, 16, 24}: the menu title's and a section
// title's top and bottom margins; their leading margins follow the rows' (alignMenuHeaderAndItemContents).
inline constexpr double menuTitleTop = 20;
inline constexpr double menuTitleBottom = 8;
inline constexpr double headerTop = 12;
inline constexpr double headerBottom = 16;
// Default height of a menu row without a title or subtitle.
inline constexpr double emptyRowHeight = 44;
// The icon centred (41 + 15) / 2 points down, the caption's first baseline 41 + 15 points down and 21
// points below its last; captions keep 2 points from the item's sides.
inline constexpr double mediumItemTopToFirstBaseline = 41;
inline constexpr double mediumItemBaselineToBaseline = 15;
inline constexpr double mediumItemLastBaselineToBottom = 21;
inline constexpr double mediumItemMinimumHorizontalMargin = 2;
inline constexpr double smallRowHeight = 52;
inline constexpr double groupHorizontalInset = 8;
inline constexpr double highlightInset = 10;
inline constexpr double largeItemCornerRadius = 22;
inline constexpr double mediumItemCornerRadius = 24;
inline constexpr double paletteItemHighlightInset = 8;
inline constexpr double paletteItemCornerRadius = 8;
// A one-line title shrinks to 90% before it truncates.
inline constexpr double titleMinimumScaleFactor = 0.9;
} // namespace metrics

// Where a large row draws its text, its leading image and its selection indicator, for a submenu's
// title that expands from it.
struct RowLeading {
    double textLeading = 0;
    std::optional<double> imageCenterX;
    double selectionCenterX = 0;
};

// One level of a displayed menu: header, sections and rows, without the glass behind it.
class ListView final : public View {
    public:
    // A submenu shows its title as an expanded header with a downward chevron.
    ListView(std::shared_ptr<Menu> menu, bool submenu, bool rightToLeft);

    ~ListView() override;

    const std::shared_ptr<Menu> &menu() const {
        return menu_;
    }

    void setMenu(std::shared_ptr<Menu> menu);

    // The list laid out at the menu's width: that width and the rows' height, up to the maximum menu
    // height.
    ipr::Size preferredSize(double width) const;

    // Whether the rows reserve the selection column: an element on display is selected.
    bool reservesSelectionColumn() const {
        return reservesSelection_;
    }

    // The centre of a row's selection indicator from the list's leading edge, and of the child
    // indicator from its trailing edge, for the list's traits.
    double selectionIndicatorCenterX() const;

    double childIndicatorCenterFromTrailing() const;

    // Where an element's large row draws its text and its leading image, from the leading edge.
    std::optional<RowLeading> rowLeading(const MenuElement &element) const;

    // The parent row a submenu's title expands from (its row-style copy draws it there).
    void setExpansionSource(const RowLeading &leading);

    // The highlightable element at a point in the receiver, or null.
    std::shared_ptr<MenuElement> elementAtPoint(ipr::Point point) const;

    // The row of an element in the receiver's coordinates.
    std::optional<ipr::Rect> rectForElement(const MenuElement &element) const;

    std::shared_ptr<MenuElement> highlightedElement() const {
        return highlighted_.lock();
    }

    void setHighlightedElement(const std::shared_ptr<MenuElement> &element);

    // Removes the highlight at once, without its fade.
    void clearHighlightImmediately();

    // Whether the rows are taller than the list and scroll.
    bool scrollsContent() const {
        return scrollView_ != nullptr;
    }

    // Shows the scroll indicator briefly when the rows scroll.
    void flashScrollIndicators() {
        if (scrollView_) {
            scrollView_->flashScrollIndicators();
        }
    }

    // The highlightable elements in display order, for keyboard navigation.
    std::vector<std::shared_ptr<MenuElement>> highlightableElements() const;

    // Scrolls the least distance that shows an element's row.
    void scrollToElement(const MenuElement &element);

    // The submenu header row, which navigates back when selected.
    bool isHeaderPoint(ipr::Point point) const;

    // Content alpha multiplier while a submenu covers this list. A covered parent list disables its scroll
    // view's pan; the menu view fades its content.
    void setEmphasized(bool emphasized);

    void setContentAlpha(double alpha);

    // A submenu's title expansion from the parent's row (0) to the title (1). The other rows fade
    // with it only while collapsing.
    void setTitleExpansion(double progress, bool collapsing);

    void setConcealedElement(const std::shared_ptr<MenuElement> &element);

    const std::shared_ptr<MenuElement> &concealedElement() const {
        return concealed_;
    }

    // Rebuilds rows after element state or deferred fulfillment changes.
    void reloadData();

    // Called when a deferred element of this list fulfills.
    void setDeferredElementHandler(std::function<void()> handler) {
        deferredHandler_ = std::move(handler);
    }

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    void didMoveToWindow() override;

    private:
    // Row geometry for the list's traits: the title font's scaled metrics, rounded to pixels.
    struct Layout;

    const Layout &layout() const;

    struct RowParts {
        std::shared_ptr<View> title;
        ipr::Rect titleFrame;
        std::shared_ptr<View> chevron;
    };

    struct Row;
    void buildRows();

    void requestDeferredElements();

    void ensureViews();

    void measureRows(double width) const;

    // The space a large row keeps after its text.
    double trailingInset(const Row &row) const;

    // Where a row draws its text and its leading image.
    RowLeading leadingForRow(const Row &row) const;

    // Where a submenu's title row draws its text and its image.
    RowLeading titleLeading() const;

    // The highlight and selection background shape of a grouped item in row coordinates.
    std::pair<ipr::Rect, double> groupItemHighlightShape(const Row &row, size_t index) const;

    std::shared_ptr<View>
    makeRowView(const Row &row, double width, bool rowStyle = false, RowParts *parts = nullptr) const;

    void applyTitleExpansion();

    double mirroredX(double x, double width, double containerWidth) const {
        return rightToLeft_ ? containerWidth - x - width : x;
    }

    std::shared_ptr<Menu> menu_;
    bool submenu_ = false;
    bool rightToLeft_ = false;
    mutable std::vector<std::unique_ptr<Row>> rows_;
    std::shared_ptr<ScrollView> scrollView_;
    std::shared_ptr<View> contentView_;
    std::shared_ptr<View> selectionView_;
    std::weak_ptr<MenuElement> highlighted_;
    std::function<void()> deferredHandler_;
    mutable double contentHeight_ = 0;
    mutable double measuredWidth_ = -1;
    double builtWidth_ = -1;
    double titleExpansion_ = 1;
    bool titleCollapsing_ = false;
    std::shared_ptr<MenuElement> concealed_;
    bool reservesSelection_ = false;
    // A row opens a submenu, so the trailing margins keep the disclosure gutter.
    bool hasSubmenus_ = false;
    std::optional<RowLeading> expansionSource_;
    mutable std::unique_ptr<Layout> layout_;
    // The uncached deferred elements this list requested; their elements are current.
    std::set<const DeferredMenuElement *> requestedElements_;
    bool requestsPending_ = false;
};
} // namespace uiui::detail::contextMenu
