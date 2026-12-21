//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionViewList/Internal/ListLayoutSection.h"
#include "Source/Views/CollectionViewList/Internal/ListSeparatorView.h"
#include "Source/Text/Font/Internal/TextStyleTable.h"
#include <algorithm>

namespace uiui {
CollectionLayoutListConfiguration::CollectionLayoutListConfiguration(
    CollectionLayoutListAppearance listAppearance
)
    : appearance(listAppearance), showsSeparators(listAppearance != CollectionLayoutListAppearance::Sidebar) {
}

std::shared_ptr<CollectionLayoutSection> CollectionLayoutSection::list(
    const CollectionLayoutListConfiguration &configuration, const CollectionLayoutEnvironment &environment
) {
    return detail::list::ListLayoutSection::make(configuration, environment);
}
} // namespace uiui

namespace uiui::detail::list {
namespace {
using Appearance = CollectionLayoutListAppearance;

bool isPlain(Appearance appearance) {
    return appearance == Appearance::Plain || appearance == Appearance::SidebarPlain;
}

bool isSidebar(Appearance appearance) {
    return appearance == Appearance::Sidebar || appearance == Appearance::SidebarPlain;
}

bool isGrouped(Appearance appearance) {
    return appearance == Appearance::Grouped || appearance == Appearance::InsetGrouped;
}

bool resolveVisibility(ListSeparatorVisibility visibility, bool automatic) {
    switch (visibility) {
        case ListSeparatorVisibility::Automatic:
            return automatic;
        case ListSeparatorVisibility::Visible:
            return true;
        case ListSeparatorVisibility::Hidden:
            return false;
    }
    return automatic;
}
} // namespace

Color defaultBackgroundColor(CollectionLayoutListAppearance appearance) {
    switch (appearance) {
        case Appearance::Plain:
        case Appearance::SidebarPlain:
            return Color::systemBackground();
        case Appearance::Grouped:
        case Appearance::InsetGrouped:
            return Color::systemGroupedBackground();
        case Appearance::Sidebar:
            return Color::secondarySystemBackground();
    }
    return Color::systemBackground();
}

double defaultRowHeight(CollectionLayoutListAppearance appearance, const TraitCollection &traits) {
    auto category = traits.preferredContentSizeCategory;
    if (category == ContentSizeCategory::Unspecified) {
        category = ContentSizeCategory::Large;
    }
    category = std::min(category, ContentSizeCategory::ExtraExtraExtraLarge);
    const double spacing = detail::font::textStyleFont(FontTextStyle::Body, category).lineSpacing;
    return isSidebar(appearance) ? 2 * spacing : spacing + 30;
}

std::shared_ptr<ListLayoutSection> ListLayoutSection::make(
    const CollectionLayoutListConfiguration &configuration, const CollectionLayoutEnvironment &environment
) {
    using Dimension = CollectionLayoutDimension;
    const auto appearance = configuration.appearance;
    const double row = defaultRowHeight(appearance, environment.traitCollection);
    auto item = CollectionLayoutItem::make({Dimension::fractionalWidth(1), Dimension::estimated(row)});
    auto group =
        CollectionLayoutGroup::vertical({Dimension::fractionalWidth(1), Dimension::estimated(row)}, {item});
    auto section = std::shared_ptr<ListLayoutSection>(new ListLayoutSection(std::move(group), configuration));

    const bool header = configuration.headerMode == CollectionLayoutListHeaderMode::Supplementary;
    const bool firstItemHeader =
        configuration.headerMode == CollectionLayoutListHeaderMode::FirstItemInSection;
    const bool footer = configuration.footerMode == CollectionLayoutListFooterMode::Supplementary;
    const bool first = environment.sectionIndex == 0;
    const bool last = environment.sectionIndex + 1 >= environment.sectionCount;
    const auto margins = environment.layoutMargins;
    // The section metrics: the top spacing, above the first row or header item, and the top padding above
    // a header view.
    DirectionalEdgeInsets insets;
    double metricsHeaderTopPadding = 0;
    switch (appearance) {
        case Appearance::Plain:
            insets.top = firstItemHeader ? 22 : 0;
            metricsHeaderTopPadding = 22;
            break;
        case Appearance::Grouped:
        case Appearance::InsetGrouped:
            insets.top = header || firstItemHeader ? 0 : (first ? 35 : 17.5);
            // 35 points above the first section, 17.5 between sections, and 20 below the last.
            insets.bottom = footer ? 0 : (last ? 20 : 17.5);
            break;
        case Appearance::Sidebar:
            insets.bottom = footer ? 0 : 10;
            break;
        case Appearance::SidebarPlain:
            insets.top = firstItemHeader ? 22 : 0;
            metricsHeaderTopPadding = 22;
            break;
    }
    // Without a header view the top spacing is the explicit header top padding, or, automatically, nothing
    // for the first section of a collection view whose navigation controller collapses its top spacing,
    // else the metrics'. A header view takes none. A plain sidebar adds 8 points above and below when it
    // has a header or a footer.
    if (header) {
        insets.top = 0;
    } else if (configuration.headerTopPadding) {
        insets.top = *configuration.headerTopPadding;
    } else if (first && environment.wantsCollapsedTopSpacing) {
        insets.top = 0;
    }
    if (appearance == Appearance::SidebarPlain && (header || firstItemHeader || footer)) {
        insets.top += 8;
        insets.bottom += 8;
    }
    if (appearance == Appearance::InsetGrouped || isSidebar(appearance)) {
        insets.leading = margins.leading;
        insets.trailing = margins.trailing;
    }
    section->setContentInsets(insets);
    section->setContentInsetsReference(ContentInsetsReference::None);

    std::vector<std::shared_ptr<CollectionLayoutBoundarySupplementaryItem>> boundaries;
    const bool pins = isPlain(appearance);
    if (header) {
        auto item = CollectionLayoutBoundarySupplementaryItem::make(
            {Dimension::fractionalWidth(1), Dimension::estimated(44)},
            CollectionElementKindSectionHeader,
            RectAlignment::Top
        );
        // The header top padding sits inside the header's space, above the header view: the explicit
        // value, or automatically none above the first section's header when the top spacing collapses,
        // else the metrics'.
        const double padding = configuration.headerTopPadding.value_or(
            first && environment.wantsCollapsedTopSpacing ? 0 : metricsHeaderTopPadding
        );
        item->setContentInsets({padding, 0, 0, 0});
        item->setPinToVisibleBounds(pins);
        item->setZIndex(200);
        boundaries.push_back(item);
    }
    if (footer) {
        auto item = CollectionLayoutBoundarySupplementaryItem::make(
            {Dimension::fractionalWidth(1), Dimension::estimated(30)},
            CollectionElementKindSectionFooter,
            RectAlignment::Bottom
        );
        item->setPinToVisibleBounds(pins);
        item->setZIndex(200);
        boundaries.push_back(item);
    }
    section->setBoundarySupplementaryItems(std::move(boundaries));
    section->setSupplementariesFollowContentInsets(appearance != Appearance::SidebarPlain);

    // Extend the first and last section backgrounds into their respective overscroll regions.
    auto background = CollectionLayoutDecorationItem::background(backgroundElementKind);
    const double overscroll = 2 * environment.container.contentSize.height;
    background->setContentInsets(
        {first ? -overscroll : 0, -insets.leading, last ? -overscroll : 0, -insets.trailing}
    );
    section->setDecorationItems({background});
    if (configuration.showsSeparators) {
        // Separators are 1-point-tall decorations placed at each row's bottom and top edges above cells.
        section->setItemDecorations({
            {bottomSeparatorElementKind, true, 1, 100},
            {topSeparatorElementKind, false, 1, 100},
        });
    }

    section->backgroundColor_ = configuration.backgroundColor.value_or(defaultBackgroundColor(appearance));
    // Rows keep their text at the list's margins; plain sidebar rows at 8 points. A cell adds the part of
    // the safe area it overlaps to its own margins, so it receives the list's margins outside the safe
    // area: a row spanning the safe area keeps its text at the list's margin, and an inset grouped row,
    // which the section already places inside the margins, is not inset by the safe area again.
    const auto &safeArea = environment.safeArea;
    section->cellMargins_ = appearance == Appearance::SidebarPlain
                                ? DirectionalEdgeInsets{0, 8, 0, 8}
                                : DirectionalEdgeInsets{
                                      0,
                                      std::max(0.0, margins.leading - safeArea.leading),
                                      0,
                                      std::max(0.0, margins.trailing - safeArea.trailing)
                                  };
    section->cornerRadius_ = appearance == Appearance::InsetGrouped ? 26 : 0;
    return section;
}

bool ListLayoutSection::isHeaderItem(size_t item) const {
    return configuration_.headerMode == CollectionLayoutListHeaderMode::FirstItemInSection && item == 0;
}

void ListLayoutSection::enrichLayoutAttributes(
    CollectionViewLayoutAttributes &attributes,
    size_t itemCount,
    const CollectionLayoutInteractionState &state
) const {
    auto list = std::make_shared<ListLayoutAttributes>();
    const auto appearance = configuration_.appearance;
    list->appearance = appearance;
    list->backgroundColor = backgroundColor_;
    list->separatorColor = configuration_.separatorConfiguration.color;
    list->layoutMargins = cellMargins_;
    switch (attributes.representedElementCategory()) {
        case CollectionElementCategory::Cell: {
            attributes.setZIndex(10);
            const size_t item = attributes.indexPath().item;
            const bool last = item + 1 == itemCount;
            const bool headerItem = isHeaderItem(item);
            list->styledAsHeader = headerItem;
            // _configureLayoutAttributesWithInsetGroupedMasking:stylesFirstItemAsHeader:.
            if (appearance == Appearance::InsetGrouped) {
                const bool firstRow =
                    configuration_.headerMode == CollectionLayoutListHeaderMode::FirstItemInSection
                        ? item == 1
                        : item == 0;
                list->maskedCorners = headerItem ? CornerMask::All
                                      : firstRow ? CornerMask::Top
                                                 : CornerMask::None;
                if (last && !headerItem) {
                    list->maskedCorners |= CornerMask::Bottom;
                }
                list->cornerRadius = cornerRadius_;
                // The same method sets the attributes' masking flag, their masked corners and
                // their radius, which the cell applies to its own layer: an inset grouped cell
                // clips its content to its rounded rectangle.
                attributes.setMasksToBounds(true);
                attributes.setMaskedCorners(list->maskedCorners);
                attributes.setCornerRadius(cornerRadius_);
            } else {
                list->maskedCorners = CornerMask::All;
            }
            break;
        }
        case CollectionElementCategory::SupplementaryView:
            list->styledAsHeader = attributes.representedElementKind() == CollectionElementKindSectionHeader;
            list->styledAsFooter = attributes.representedElementKind() == CollectionElementKindSectionFooter;
            break;
        case CollectionElementCategory::DecorationView:
            break;
    }
    attributes.setListAttributes(std::move(list));
    if (attributes.representedElementCategory() == CollectionElementCategory::DecorationView) {
        const auto &kind = attributes.representedElementKind();
        if (kind == bottomSeparatorElementKind || kind == topSeparatorElementKind) {
            configureSeparator(attributes, kind == bottomSeparatorElementKind, itemCount, state);
        }
    }
}

void ListLayoutSection::configureSeparator(
    CollectionViewLayoutAttributes &attributes,
    bool bottom,
    size_t itemCount,
    const CollectionLayoutInteractionState &state
) const {
    const auto appearance = configuration_.appearance;
    const auto &separators = configuration_.separatorConfiguration;
    const auto indexPath = attributes.indexPath();
    const size_t item = indexPath.item;
    const bool last = item + 1 == itemCount;
    const bool headerItem = isHeaderItem(item);
    const bool firstRow = configuration_.headerMode == CollectionLayoutListHeaderMode::FirstItemInSection
                              ? item == 1
                              : item == 0;
    const bool footer = configuration_.footerMode == CollectionLayoutListFooterMode::Supplementary;

    // At rest, rows are separated from each other; a plain list also closes its last row when no footer
    // follows, and a grouped list draws its edges full width. Plain lists open with an inset top
    // separator, grouped lists with a full-width one; inset grouped lists and sidebars omit edge
    // separators.
    const bool rests =
        !headerItem &&
        (bottom ? !last || (isPlain(appearance) && !footer) || appearance == Appearance::Grouped
                : firstRow && (appearance == Appearance::Grouped || appearance == Appearance::Plain));
    // A row with a highlighted or selected fill hides the separators around it; two adjacent filled rows
    // keep the separator between them. Only rows of the same section count.
    const auto hasFill = [&](size_t row) {
        return row < itemCount && !isHeaderItem(row) && state.hasBackgroundFill &&
               state.hasBackgroundFill({indexPath.section, row});
    };
    const bool filled = hasFill(item);
    const bool automaticHidden = !rests || (bottom ? filled != hasFill(item + 1) : filled);
    const auto visibility = bottom ? separators.bottomSeparatorVisibility : separators.topSeparatorVisibility;
    const bool hidden = headerItem || !resolveVisibility(visibility, !automaticHidden);
    attributes.setHidden(hidden);
    attributes.setAlpha(hidden ? 0 : 1);

    // The separator runs from the cell's text to its trailing margin; a grouped list's edges run full
    // width. Explicit insets replace both.
    auto insets = bottom ? separators.bottomSeparatorInsets : separators.topSeparatorInsets;
    if (!insets && appearance == Appearance::Grouped && (bottom ? last : firstRow)) {
        insets = DirectionalEdgeInsets{};
    }
    if (!insets && state.preferredSeparatorInsets) {
        insets = state.preferredSeparatorInsets({indexPath.section, item});
    }
    if (!insets) {
        insets = DirectionalEdgeInsets{0, cellMargins_.leading, 0, cellMargins_.trailing};
    }
    auto frame = attributes.frame();
    // Leading is the left: a right-to-left collection view mirrors the whole solution.
    frame.origin.x += insets->leading;
    frame.size.width = std::max(0.0, frame.size.width - insets->leading - insets->trailing);
    attributes.setFrame(frame);
}
} // namespace uiui::detail::list
