//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenu/Internal/ListView.h"
#include "Source/Animation/ViewAnimation/InProcessAnimationHost.h"
#include "Source/Menus/ContextMenu/Internal/SymbolFallback.h"
#include "UiUi/Menus/Action/Action.h"
#include "UiUi/Menus/DeferredMenuElement/DeferredMenuElement.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Text/StringLayout/StringLayout.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <tuple>

namespace uiui::detail::contextMenu {
namespace {
// Row titles and symbols use labelColor at 0.96 alpha, destructive rows use systemRedColor, and disabled
// rows use tertiaryLabelColor.
Color rowLabelColor() {
    static const Color color = Color::label().withAlphaComponent(0.96f);
    return color;
}

Color separatorColor() {
    static const Color color = Color::dynamic([](const TraitCollection &traits) {
        return Color::withWhite(traits.userInterfaceStyle == UserInterfaceStyle::Dark ? 1 : 0, 0.08f);
    });
    return color;
}

// Measuring text does not render it, so its color is irrelevant.
constexpr ipr::Color measurementColor{0, 0, 0, 1};
constexpr double unbounded = 100000;

double roundToPixel(double value, double scale) {
    return std::round(value * scale) / scale;
}

struct Text {
    std::shared_ptr<const Image> image;
    ipr::Size size;
    double firstBaseline = 0;
    double lastBaseline = 0;
    size_t lines = 0;
};

std::shared_ptr<const StringLayout> makeLayout(
    const std::string &string,
    const Font &font,
    ipr::Color color,
    double maximumWidth,
    size_t maximumLines,
    TextAlignment alignment
) {
    ParagraphStyle paragraph;
    paragraph.alignment = alignment;
    paragraph.lineBreakMode = LineBreakMode::TruncatingTail;
    TextAttributes attributes;
    attributes.font = font;
    attributes.foregroundColor = Color(color);
    attributes.paragraphStyle = paragraph;
    typeset::LayoutConstraints constraints;
    constraints.size = {maximumWidth, unbounded};
    constraints.maximumNumberOfLines = maximumLines;
    return StringLayout::create(AttributedString(string, attributes), {}, constraints);
}

// Lays out a menu label as UILabel does: up to `maximumLines` lines (0 for any number), the last one
// truncated at its tail; a one-line label with a minimum scale factor first shrinks its font. The image is
// drawn at `renderScale` pixels per point; 0 measures only.
Text makeText(
    const std::string &string,
    const Font &font,
    ipr::Color color,
    double maximumWidth,
    size_t maximumLines,
    double renderScale,
    TextAlignment alignment = TextAlignment::Natural,
    double minimumScaleFactor = 1
) {
    Text result;
    if (string.empty() || maximumWidth <= 0) {
        return result;
    }
    auto layout = makeLayout(string, font, color, maximumWidth, maximumLines, alignment);
    const auto fits = [](const StringLayout &candidate) {
        return !candidate.isTruncated() && !candidate.isOverflowing();
    };
    if (layout && maximumLines == 1 && minimumScaleFactor < 1 && !fits(*layout)) {
        const auto scaled = [&](double factor) {
            return makeLayout(
                string, font.withSize(font.pointSize() * factor), color, maximumWidth, maximumLines, alignment
            );
        };
        auto best = scaled(minimumScaleFactor);
        double low = minimumScaleFactor;
        double high = 1;
        for (int step = 0; step < 8 && best && fits(*best); ++step) {
            const double middle = (low + high) / 2;
            auto candidate = scaled(middle);
            if (candidate && fits(*candidate)) {
                low = middle;
                best = candidate;
            } else {
                high = middle;
            }
        }
        if (best) {
            layout = best;
        }
    }
    if (!layout || layout->lines().empty()) {
        return result;
    }
    const auto size = layout->size();
    result.size = {std::ceil(size.width), std::ceil(size.height)};
    // Centred lines sit within the full width; the image keeps it so that none is cut.
    if (alignment == TextAlignment::Center) {
        result.size.width = std::ceil(maximumWidth);
    }
    // As UILabel draws, the first baseline lies on a pixel of the label's pixel-aligned frame.
    const double firstBaseline = layout->lines().front().baseline.y;
    const double pixel = renderScale > 0 ? renderScale : 1;
    const double alignedBaseline = std::round(firstBaseline * pixel) / pixel;
    if (renderScale > 0) {
        result.size.height = std::ceil((size.height + alignedBaseline - firstBaseline) * pixel) / pixel;
        result.image = layout->image(result.size, renderScale, {0, alignedBaseline - firstBaseline});
    }
    result.firstBaseline = alignedBaseline;
    result.lastBaseline = layout->lines().back().baseline.y + alignedBaseline - firstBaseline;
    result.lines = layout->lines().size();
    return result;
}

std::shared_ptr<ImageView> makeImageView(const std::shared_ptr<const Image> &image, ipr::Rect frame) {
    auto view = std::make_shared<ImageView>(image);
    view->setUserInteractionEnabled(false);
    view->setFrame(frame);
    return view;
}

// Draws an image as a template in one color, as UIKit renders menu symbols. The tint is drawn into
// the image's coverage, as ImageView draws template images, so the row composites its icon
// directly wherever it is drawn, including through the morph's portals.
std::shared_ptr<ImageView>
makeTemplateImageView(const std::shared_ptr<const Image> &image, ipr::Rect frame, ipr::Color color) {
    const auto tinted = image->withTintColor(Color(color));
    return makeImageView(tinted ? tinted : image, frame);
}

// A view's frame before any transform: its bounds' size about its centre.
ipr::Rect untransformedFrame(const View &view) {
    const auto size = view.bounds().size;
    const auto center = view.center();
    return {center.x - size.width / 2, center.y - size.height / 2, size.width, size.height};
}

ipr::Size fittedImageSize(const std::shared_ptr<const Image> &image, double maximum) {
    const auto size = image->size();
    if (!(size.width > 0) || !(size.height > 0)) {
        return {};
    }
    const double scale = std::min({1.0, maximum / size.width, maximum / size.height});
    return {size.width * scale, size.height * scale};
}

std::shared_ptr<const Image> displayedImage(const MenuElement &element) {
    if (const auto *action = dynamic_cast<const Action *>(&element)) {
        if (action->state() == MenuElementState::On && action->selectedImage()) {
            return action->selectedImage();
        }
    }
    return element.image();
}

bool isDestructive(const MenuElement &element) {
    if (const auto *action = dynamic_cast<const Action *>(&element)) {
        return contains(action->attributes(), MenuElementAttributes::Destructive);
    }
    if (const auto *menu = dynamic_cast<const Menu *>(&element)) {
        return contains(menu->options(), MenuOptions::Destructive);
    }
    return false;
}

Color contentColor(const MenuElement &element) {
    if (!element.canBeHighlighted()) {
        return Color::tertiaryLabel();
    }
    return isDestructive(element) ? Color::systemRed() : rowLabelColor();
}

// Whether a glyph in `color` draws as a material on the menu glass. UIKit's rows are labels and image
// views whose colors resolve to a vibrant material: secondaryLabelColor, tertiaryLabelColor,
// systemRedColor and the unmodified labelColor do, labelColor at 0.96 alpha does not. UiUi's rows are
// image views showing rasters: a glyph with a material is drawn as a template in its color, so the image
// view takes the content-effect path (ImageView::effectiveContentEffects): it draws the coverage in white
// and its layer carries the material's vibrantColorMatrix. The color's alpha never reaches the coverage.
bool drawsAsMaterial(const Color &color, const TraitCollection &traits) {
    return color.resolvedMaterial(traits).has_value();
}

TraitCollection rowContentTraits() {
    TraitCollection traits;
    traits.vibrancy = UserInterfaceVibrancy::Vibrant;
    traits.userInterfaceRenderingMode = UserInterfaceRenderingMode::Materials;
    return traits;
}

// A template glyph in `color`: the image view's tint, which a material turns into a content effect.
std::shared_ptr<ImageView>
makeMaterialGlyphView(const std::shared_ptr<const Image> &image, ipr::Rect frame, const Color &color) {
    auto view = makeImageView(image->withRenderingMode(ImageRenderingMode::AlwaysTemplate), frame);
    view->setTintColor(color);
    return view;
}

// A symbol image at the icon font's size and the display scale; the image's own configuration keeps its
// other values.
std::shared_ptr<const Image> configureSymbolImage(
    std::shared_ptr<const Image> image, double pointSize, ImageSymbolWeight weight, double displayScale
) {
    if (!image || !image->isSymbolImage()) {
        return image;
    }
    auto configuration = ImageSymbolConfiguration::withPointSize(pointSize, weight);
    if (const auto *own = image->symbolConfiguration()) {
        configuration = configuration.applying(*own);
        if (weight != ImageSymbolWeight::Unspecified) {
            configuration.weight = weight;
        }
    }
    configuration.displayScale = displayScale;
    return image->applyingSymbolConfiguration(configuration);
}

MenuElementState stateOf(const MenuElement &element) {
    if (const auto *action = dynamic_cast<const Action *>(&element)) {
        return action->state();
    }
    // Outside SpringBoard, a submenu row shows only its own state.
    if (const auto *menu = dynamic_cast<const Menu *>(&element)) {
        return menu->state();
    }
    return MenuElementState::Off;
}

class SelectionView final : public View {
    public:
    SelectionView() {
        setUserInteractionEnabled(false);
        layer()->setName("ContextMenuSelection");
        layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        // View backgrounds do not follow the layer's corner radius; clipping rounds them.
        setClipsToBounds(true);
        layer()->setOpacity(0);
    }

    void moveTo(ipr::Rect frame, double cornerRadius) {
        const auto place = [&] {
            setFrame(frame);
            // UIShape clamps the radius to half the shorter side: a 42 point row is a capsule. UiUi's
            // view animations do not animate the corner radius (-_setCornerRadius:), so it changes at once.
            const double limit = std::max(0.0, std::min(frame.size.width, frame.size.height) / 2);
            layer()->setCornerRadius(std::clamp(cornerRadius, 0.0, limit));
        };
        if (alpha() < 0.01) {
            View::performWithoutAnimation(place);
        } else {
            detail::animateUsingSpringBehavior({1.0, 0.12}, false, place);
        }
        shown_ = true;
        detail::animateUsingSpringBehavior({1.0, 0.3}, false, [&] { setAlpha(1); });
    }

    void hide() {
        shown_ = false;
        detail::animateUsingSpringBehavior({1.0, 0.3}, false, [&] { setAlpha(0); });
    }

    // Clears the highlight without a fade (the dismissal's unHighlightItemAtIndexPath:).
    void hideImmediately() {
        shown_ = false;
        View::performWithoutAnimation([&] { setAlpha(0); });
    }

    bool isShown() const {
        return shown_;
    }

    private:
    bool shown_ = false;
};
} // namespace

struct ListView::Row {
    enum class Kind { Title, Separator, Large, Group, Loading, SectionTitle };

    Kind kind = Kind::Large;
    std::shared_ptr<MenuElement> element;
    std::vector<std::shared_ptr<MenuElement>> items;
    std::string text;
    MenuElementSize size = MenuElementSize::Large;
    bool palette = false;
    // Whether a large row without an image of its own keeps the image column: most large rows of its
    // section show an image.
    bool imageColumn = false;
    double y = 0;
    double height = 0;
    std::vector<ipr::Rect> itemRects;
    std::shared_ptr<View> view;
    // A submenu's title drawn as the parent's row, which the title expands from.
    std::shared_ptr<View> rowStyleView;
    // The title row's parts that animate on their own: the emphasized (semibold) and regular title
    // text, each stretched to the other's width, and the one child indicator, which rotates.
    RowParts titleParts;
    RowParts rowStyleParts;
};

struct ListView::Layout {
    // TitleFont UICTFontTextStyleShortBody (body with the tight leading), titleEmphasizedFont
    // UICTFontTextStyleShortEmphasizedBody, subtitleFont footnote, menuTitleFont and headerFont footnote
    // at weight 0.23, and mediumItemTitleFont caption 1 at weight 0.23, each at the traits' content size
    // category.
    Font title;
    Font emphasizedTitle;
    Font subtitle;
    Font header;
    Font mediumTitle;
    // decorationViewSymbolConfiguration and childIndicatorSymbolConfiguration: the subheadline
    // style, semibold, small scale. iconSymbolFont: the body style (the base metrics').
    double symbolPointSize = 15;
    double iconPointSize = 17;
    double childIndicatorWidth = 0;
    double renderScale = 1;
    // Accessibility sizes drop the image column and the title line limit, and turn titled medium sections
    // into large rows.
    bool accessibility = false;
    size_t titleLines = 3;
    double topToFirstBaseline = 0;
    double baselineToBaseline = 0;
    double lastBaselineToBottom = 0;
    double lastBaselineToBottomWithSubtitle = 0;
    double minimumRowHeight = 0;
    // ContentMargins and contentMarginsWithoutSelection leading, and their trailing.
    double contentLeading = 0;
    double contentLeadingWithoutSelection = 0;
    double contentTrailing = 0;
    double imageBoxWidth = 0;
    double selectionCenterX = 0;
    double childCenterFromTrailing = 0;
    double menuTitleTop = 0;
    double menuTitleBottom = 0;
    double headerTop = 0;
    double headerBottom = 0;
    double mediumIconCenterY = 0;
    double mediumCaptionBaseline = 0;
    double mediumCaptionBottom = 0;
    double paletteHighlightInset = 0;
};

const ListView::Layout &ListView::layout() const {
    if (layout_) {
        return *layout_;
    }
    const auto &traits = traitCollection();
    auto result = std::make_unique<Layout>();
    auto &l = *result;
    l.renderScale = traits.displayScale > 0 ? traits.displayScale : 1;
    const double pixel = l.renderScale;
    l.accessibility = isAccessibilityCategory(traits.preferredContentSizeCategory);
    l.title = Font::preferredFont(FontTextStyle::Body, traits).withTightLeading();
    l.emphasizedTitle = l.title.withWeight(FontWeight::Semibold);
    l.subtitle = Font::preferredFont(FontTextStyle::Footnote, traits);
    l.header = Font::preferredFont(FontTextStyle::Footnote, traits).withWeight(FontWeight::Medium);
    l.mediumTitle = Font::preferredFont(FontTextStyle::Caption1, traits).withWeight(FontWeight::Medium);
    l.symbolPointSize = Font::preferredFont(FontTextStyle::Subheadline, traits).pointSize();
    const auto body = Font::preferredFont(FontTextStyle::Body, traits);
    l.iconPointSize = body.pointSize();
    l.paletteHighlightInset =
        roundToPixel(body.scaledValueForValue(metrics::paletteItemHighlightInset), pixel);
    const size_t requestedLines = menu_ ? menu_->maximumNumberOfTitleLines() : 0;
    l.titleLines = requestedLines > 0 ? requestedLines : (l.accessibility ? 0 : 3);
    // Every length is the title font's _scaledValueForValue:, rounded to the view's pixels; the item
    // baseline spacing uses the language-aware variant, equal for these fonts.
    const auto scaled = [&](const Font &font, double value) {
        return roundToPixel(font.scaledValueForValue(value), pixel);
    };
    l.topToFirstBaseline = scaled(l.title, metrics::itemTopToFirstBaseline);
    l.baselineToBaseline = scaled(l.title, metrics::itemBaselineToBaseline);
    l.lastBaselineToBottom = scaled(l.title, metrics::itemLastBaselineToBottom);
    l.lastBaselineToBottomWithSubtitle = scaled(l.title, metrics::itemLastBaselineToBottomWithSubtitle);
    l.minimumRowHeight = scaled(l.title, metrics::itemTopToFirstBaseline + metrics::itemLastBaselineToBottom);
    l.contentLeadingWithoutSelection = metrics::menuItemInternalPadding;
    l.contentLeading = metrics::menuItemInternalPadding +
                       (reservesSelection_ ? scaled(l.title, metrics::leadingIndentationWidth) : 0);
    l.contentTrailing = metrics::menuItemInternalPadding + (hasSubmenus_ ? metrics::menuGutterWidth : 0);
    l.imageBoxWidth = scaled(l.title, metrics::dynamicImageBoxWidth);
    l.selectionCenterX = roundToPixel(
        l.contentLeading * 0.5 + l.title.scaledValueForValue(metrics::leadingDecorationViewOffset), pixel
    );
    l.childCenterFromTrailing = roundToPixel(
        l.title.scaledValueForValue(metrics::trailingDecorationViewOffset) +
            (metrics::menuItemInternalPadding + metrics::menuGutterWidth) * 0.5,
        pixel
    );
    l.menuTitleTop = scaled(l.header, metrics::menuTitleTop);
    l.menuTitleBottom = scaled(l.header, metrics::menuTitleBottom);
    l.headerTop = scaled(l.header, metrics::headerTop);
    l.headerBottom = scaled(l.header, metrics::headerBottom);
    l.mediumIconCenterY = scaled(
        l.title, (metrics::mediumItemTopToFirstBaseline + metrics::mediumItemBaselineToBaseline) * 0.5
    );
    l.mediumCaptionBaseline =
        scaled(l.title, metrics::mediumItemTopToFirstBaseline + metrics::mediumItemBaselineToBaseline);
    l.mediumCaptionBottom = scaled(l.title, metrics::mediumItemLastBaselineToBottom);
    const auto configuration = ImageSymbolConfiguration::withPointSize(
        l.symbolPointSize, ImageSymbolWeight::Semibold, ImageSymbolScale::Small
    );
    if (const auto chevron = Image::systemNamed("chevron.forward", configuration)) {
        l.childIndicatorWidth = chevron->size().width;
    } else {
        l.childIndicatorWidth = makeText(
                                    std::string(symbolFallbackText("chevron.forward")),
                                    Font::systemFont(l.symbolPointSize, FontWeight::Semibold),
                                    measurementColor,
                                    unbounded,
                                    1,
                                    0
        )
                                    .size.width;
    }
    layout_ = std::move(result);
    return *layout_;
}

double ListView::selectionIndicatorCenterX() const {
    return layout().selectionCenterX;
}

double ListView::childIndicatorCenterFromTrailing() const {
    return layout().childCenterFromTrailing;
}

RowLeading ListView::leadingForRow(const Row &row) const {
    const auto &l = layout();
    RowLeading result;
    result.textLeading = l.contentLeading;
    result.selectionCenterX = l.selectionCenterX;
    const bool image = row.element && displayedImage(*row.element) != nullptr;
    if (!l.accessibility && (image || row.imageColumn)) {
        result.imageCenterX = l.contentLeading + l.imageBoxWidth * 0.5 + metrics::leadingImageOffset;
        result.textLeading =
            l.contentLeading + l.imageBoxWidth + metrics::minIntraItemSpacing + metrics::leadingImageOffset;
    }
    return result;
}

RowLeading ListView::titleLeading() const {
    // The expanded title takes contentMarginsWithoutSelection and drops the section's image column,
    // while keeping a column for its own image.
    const auto &l = layout();
    RowLeading result;
    result.textLeading = l.contentLeadingWithoutSelection;
    result.selectionCenterX = l.selectionCenterX;
    if (!l.accessibility && menu_ && menu_->image()) {
        result.imageCenterX =
            l.contentLeadingWithoutSelection + l.imageBoxWidth * 0.5 + metrics::leadingImageOffset;
        result.textLeading = l.contentLeadingWithoutSelection + l.imageBoxWidth +
                             metrics::minIntraItemSpacing + metrics::leadingImageOffset;
    }
    return result;
}

std::pair<ipr::Rect, double> ListView::groupItemHighlightShape(const Row &row, size_t index) const {
    const auto &rect = row.itemRects[index];
    if (!row.palette) {
        const ipr::Rect frame{
            rect.origin.x + 2,
            rect.origin.y + metrics::highlightInset,
            std::max(0.0, rect.size.width - 4),
            std::max(0.0, rect.size.height - 2 * metrics::highlightInset)
        };
        return {frame, metrics::mediumItemCornerRadius};
    }
    // Inset by the body font's scaled 8 points, widened around the icon (or title) by 2 * inset and
    // clamped between that height and the cell's width, with corner radius 8.
    const auto &l = layout();
    const auto &item = *row.items[index];
    const double inset = l.paletteHighlightInset;
    const double height = std::max(0.0, rect.size.height - 2 * inset);
    double contentWidth = 0;
    if (const auto image = configureSymbolImage(
            displayedImage(item), l.iconPointSize, ImageSymbolWeight::Unspecified, l.renderScale
        )) {
        contentWidth = fittedImageSize(image, metrics::maximumImageWidth).width;
    } else if (!item.title().empty()) {
        contentWidth = makeText(
                           item.title(),
                           l.title,
                           measurementColor,
                           rect.size.width,
                           l.titleLines,
                           0,
                           TextAlignment::Natural,
                           metrics::titleMinimumScaleFactor
        )
                           .size.width;
    }
    const double width = std::min(rect.size.width, std::max(height, contentWidth + 2 * inset));
    const ipr::Rect frame{
        rect.origin.x + (rect.size.width - width) / 2,
        rect.origin.y + (rect.size.height - height) / 2,
        width,
        height
    };
    return {frame, metrics::paletteItemCornerRadius};
}

std::optional<RowLeading> ListView::rowLeading(const MenuElement &element) const {
    for (const auto &row : rows_) {
        if (row->kind == Row::Kind::Large && row->element.get() == &element) {
            return leadingForRow(*row);
        }
    }
    return std::nullopt;
}

void ListView::setExpansionSource(const RowLeading &leading) {
    expansionSource_ = leading;
    builtWidth_ = -1;
    setNeedsLayout();
}

ListView::ListView(std::shared_ptr<Menu> menu, bool submenu, bool rightToLeft)
    : menu_(std::move(menu)), submenu_(submenu), rightToLeft_(rightToLeft) {
    layer()->setName(submenu ? "ContextMenuSubmenuList" : "ContextMenuList");
    buildRows();
}

void ListView::ensureViews() {
    if (contentView_) {
        return;
    }
    contentView_ = std::make_shared<View>();
    contentView_->setUserInteractionEnabled(false);
    contentView_->setTraitOverrides(rowContentTraits());
    selectionView_ = std::make_shared<SelectionView>();
    selectionView_->setBackgroundColor(Color::tertiarySystemFill());
    selectionView_->setAlpha(0);
    contentView_->addSubview(selectionView_);
    addSubview(contentView_);
}

ListView::~ListView() = default;

void ListView::setMenu(std::shared_ptr<Menu> menu) {
    menu_ = std::move(menu);
    requestedElements_.clear();
    reloadData();
}

void ListView::buildRows() {
    for (const auto &row : rows_) {
        for (const auto &view : {row->view, row->rowStyleView, row->titleParts.chevron}) {
            if (view) {
                view->removeFromSuperview();
            }
        }
    }
    rows_.clear();
    reservesSelection_ = false;
    hasSubmenus_ = false;
    layout_.reset();
    const bool accessibility = isAccessibilityCategory(traitCollection().preferredContentSizeCategory);

    struct Section {
        std::string title;
        MenuElementSize size = MenuElementSize::Large;
        bool palette = false;
        std::vector<std::shared_ptr<MenuElement>> elements;
    };

    // How many leading elements of a section appear as compact items: four small or three medium ones; the
    // rest are large rows.
    const auto compactCount = [](MenuElementSize size) -> size_t {
        switch (size) {
            case MenuElementSize::Small:
                return 4;
            case MenuElementSize::Medium:
                return 3;
            default:
                return 0;
        }
    };
    std::vector<Section> sections(1);
    // _menuElementsPreparedForDisplay marks the menu when an element whose selection is tracked is on: a
    // visible leaf past the section's compact items, outside a palette. It also notes submenus, which
    // widen the trailing margins.
    std::function<void(const std::vector<std::shared_ptr<MenuElement>> &)> append;
    append = [&](const std::vector<std::shared_ptr<MenuElement>> &children) {
        size_t visibleIndex = 0;
        for (const auto &child : children) {
            if (auto deferred = std::dynamic_pointer_cast<DeferredMenuElement>(child)) {
                // An uncached element is requested again for every presentation: this list shows its
                // elements only once it requested them itself.
                if (deferred->isFulfilled() &&
                    (deferred->cachesElements() || requestedElements_.contains(deferred.get()))) {
                    append(deferred->fulfilledElements());
                } else {
                    sections.back().elements.push_back(deferred);
                }
                continue;
            }
            if (!child->isVisible()) {
                continue;
            }
            const auto menu = std::dynamic_pointer_cast<Menu>(child);
            if (!menu || !menu->displaysInline()) {
                const auto &section = sections.back();
                const bool tracked = !section.palette && visibleIndex >= compactCount(section.size);
                if (menu) {
                    hasSubmenus_ = true;
                }
                if (tracked && stateOf(*child) != MenuElementState::Off) {
                    reservesSelection_ = true;
                }
                ++visibleIndex;
                sections.back().elements.push_back(child);
                continue;
            }
            // An inline menu is a section of its own, separated from its siblings.
            if (!sections.back().elements.empty()) {
                sections.emplace_back();
            }
            sections.back().title = menu->title();
            sections.back().palette = contains(menu->options(), MenuOptions::DisplayAsPalette);
            sections.back().size =
                sections.back().palette ? MenuElementSize::Small : menu->preferredElementSize();
            append(menu->children());
            sections.emplace_back();
            visibleIndex = 0;
        }
    };
    if (menu_) {
        append(menu_->children());
    }
    std::erase_if(sections, [](const Section &section) { return section.elements.empty(); });
    const auto addRow = [&](Row::Kind kind) -> Row & {
        rows_.push_back(std::make_unique<Row>());
        rows_.back()->kind = kind;
        return *rows_.back();
    };
    if (submenu_) {
        // A submenu repeats its title as the first section, which navigates back.
        auto &title = addRow(Row::Kind::Large);
        title.element = menu_;
        if (!sections.empty()) {
            addRow(Row::Kind::Separator);
        }
    } else if (menu_ && !menu_->title().empty()) {
        addRow(Row::Kind::Title).text = menu_->title();
    }
    for (size_t index = 0; index < sections.size(); ++index) {
        const auto &section = sections[index];
        if (index > 0) {
            addRow(Row::Kind::Separator);
        }
        if (!section.title.empty()) {
            addRow(Row::Kind::SectionTitle).text = section.title;
        }
        auto size = section.size == MenuElementSize::Automatic ? MenuElementSize::Large : section.size;
        // A medium section with a titled compact item shows large rows at accessibility sizes.
        if (size == MenuElementSize::Medium && accessibility) {
            const size_t count = std::min(section.elements.size(), compactCount(size));
            for (size_t item = 0; item < count; ++item) {
                if (!section.elements[item]->title().empty()) {
                    size = MenuElementSize::Large;
                    break;
                }
            }
        }
        const size_t compact =
            section.palette ? section.elements.size() : std::min(section.elements.size(), compactCount(size));
        // Medium rows hold three elements side by side, small rows four; a palette groups all of
        // its elements that way.
        const size_t perRow = size == MenuElementSize::Medium ? 3 : 4;
        for (size_t start = 0; start < compact; start += perRow) {
            auto &row = addRow(Row::Kind::Group);
            row.size = size;
            row.palette = section.palette;
            const auto end = std::min(compact, start + perRow);
            row.items.assign(section.elements.begin() + start, section.elements.begin() + end);
        }
        // The section keeps an image column for its large rows when most of them show an image.
        size_t images = 0;
        for (size_t item = compact; item < section.elements.size(); ++item) {
            images += section.elements[item]->image() ? 1 : 0;
        }
        const bool imageColumn = images > section.elements.size() - compact - images;
        for (size_t item = compact; item < section.elements.size(); ++item) {
            const auto &element = section.elements[item];
            const bool loading = std::dynamic_pointer_cast<DeferredMenuElement>(element) != nullptr;
            auto &row = addRow(loading ? Row::Kind::Loading : Row::Kind::Large);
            row.element = element;
            row.imageColumn = imageColumn;
        }
    }
    measuredWidth_ = -1;
    builtWidth_ = -1;
    requestsPending_ = true;
    if (weak_from_this().lock()) {
        if (window()) {
            requestDeferredElements();
        }
        setNeedsLayout();
    }
}

void ListView::reloadData() {
    const auto highlighted = highlighted_.lock();
    buildRows();
    if (highlighted && rectForElement(*highlighted)) {
        highlighted_ = highlighted;
    } else {
        highlighted_.reset();
    }
}

void ListView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    const auto &traits = traitCollection();
    // Fonts, row geometry and the rasterized text follow the content size category, the legibility
    // weight and the display scale; accessibility sizes also change which rows are compact.
    if (previous.preferredContentSizeCategory != traits.preferredContentSizeCategory ||
        previous.legibilityWeight != traits.legibilityWeight ||
        previous.displayScale != traits.displayScale) {
        reloadData();
        return;
    }
    if (previous.hasDifferentColorAppearance(traits)) {
        builtWidth_ = -1;
        setNeedsLayout();
    }
}

void ListView::didMoveToWindow() {
    View::didMoveToWindow();
    if (window() && requestsPending_) {
        requestDeferredElements();
    }
}

void ListView::requestDeferredElements() {
    requestsPending_ = false;
    const auto weak = std::weak_ptr(std::static_pointer_cast<ListView>(shared_from_this()));
    std::vector<std::shared_ptr<DeferredMenuElement>> pending;
    for (const auto &row : rows_) {
        if (row->kind == Row::Kind::Loading) {
            pending.push_back(std::static_pointer_cast<DeferredMenuElement>(row->element));
        }
    }
    for (const auto &deferred : pending) {
        requestedElements_.insert(deferred.get());
        deferred->fulfill([weak](DeferredMenuElement &) {
            if (auto self = weak.lock()) {
                self->reloadData();
                if (self->deferredHandler_) {
                    self->deferredHandler_();
                }
            }
        });
    }
}

void ListView::measureRows(double width) const {
    if (measuredWidth_ == width) {
        return;
    }
    measuredWidth_ = width;
    const auto &l = layout();
    const double pixel = l.renderScale;
    const auto ceilToPixel = [pixel](double value) { return std::ceil(value * pixel - 1e-6) / pixel; };
    // Each section has 10 point insets above and below its rows, except that a compact (medium or small)
    // group section has none above, and none below when it ends with its groups. A separator is the 1
    // point boundary between two sections, with nothing around it.
    double y = 0;
    bool inSection = false;
    bool endsWithGroup = false;
    const auto beginSection = [&](size_t index) {
        if (inSection) {
            return;
        }
        inSection = true;
        bool compact = false;
        for (size_t next = index; next < rows_.size() && rows_[next]->kind != Row::Kind::Separator; ++next) {
            if (rows_[next]->kind == Row::Kind::Group) {
                compact = true;
                break;
            }
            if (rows_[next]->kind == Row::Kind::Large || rows_[next]->kind == Row::Kind::Loading) {
                break;
            }
        }
        y += compact ? 0 : metrics::sectionInset;
    };
    const auto endSection = [&] {
        if (inSection) {
            y += endsWithGroup ? 0 : metrics::sectionInset;
        }
        inSection = false;
    };
    // A header's label sits below its top margin and its last baseline above its bottom margin.
    const auto headerHeight = [&](const std::string &text, double top, double bottom) {
        const auto label =
            makeText(text, l.header, measurementColor, width - l.contentLeading - l.contentTrailing, 0, 0);
        return top + roundToPixel(label.lastBaseline, pixel) + bottom;
    };
    for (size_t index = 0; index < rows_.size(); ++index) {
        const auto &row = rows_[index];
        if (row->kind != Row::Kind::Separator && row->kind != Row::Kind::Title) {
            beginSection(index);
            endsWithGroup = row->kind == Row::Kind::Group;
        }
        switch (row->kind) {
            case Row::Kind::Title:
                row->y = y;
                row->height = headerHeight(row->text, l.menuTitleTop, l.menuTitleBottom);
                y += row->height;
                break;
            case Row::Kind::Separator:
                endSection();
                row->y = y;
                row->height = metrics::separatorHeight;
                y += row->height;
                break;
            case Row::Kind::SectionTitle:
                row->y = y;
                row->height = headerHeight(row->text, l.headerTop, l.headerBottom);
                y += row->height;
                break;
            case Row::Kind::Large: {
                const bool title = submenu_ && row->element == menu_;
                const double leading = title ? titleLeading().textLeading : leadingForRow(*row).textLeading;
                const double trailing = trailingInset(*row);
                const auto text = makeText(
                    row->element->title(),
                    title ? l.emphasizedTitle : l.title,
                    measurementColor,
                    width - leading - trailing,
                    l.titleLines,
                    0,
                    TextAlignment::Natural,
                    metrics::titleMinimumScaleFactor
                );
                double lastBaseline = l.topToFirstBaseline + (text.lastBaseline - text.firstBaseline);
                double bottom = l.lastBaselineToBottom;
                if (!row->element->subtitle().empty()) {
                    const auto subtitle = makeText(
                        row->element->subtitle(),
                        l.subtitle,
                        measurementColor,
                        width - leading - trailing,
                        l.titleLines,
                        0
                    );
                    lastBaseline += l.baselineToBaseline + (subtitle.lastBaseline - subtitle.firstBaseline);
                    bottom = l.lastBaselineToBottomWithSubtitle;
                }
                row->y = y;
                row->height = row->element->title().empty() && row->element->subtitle().empty()
                                  ? metrics::emptyRowHeight
                                  : std::max(l.minimumRowHeight, ceilToPixel(lastBaseline + bottom));
                y += row->height;
                break;
            }
            case Row::Kind::Loading:
                row->y = y;
                row->height = l.minimumRowHeight;
                y += row->height;
                break;
            case Row::Kind::Group: {
                row->y = y;
                // Items share the row inset 8 points on each side, floor(width / n) each, with the
                // remainder given to the middle item.
                const size_t count = std::max<size_t>(1, row->items.size());
                const double available = std::max(0.0, width - 2 * metrics::groupHorizontalInset);
                const double itemWidth = std::floor(available / count);
                const double remainder = available - itemWidth * count;
                const bool medium = row->size == MenuElementSize::Medium;
                row->height =
                    medium ? l.mediumCaptionBaseline + l.mediumCaptionBottom : metrics::smallRowHeight;
                row->itemRects.clear();
                double x = metrics::groupHorizontalInset;
                for (size_t item = 0; item < row->items.size(); ++item) {
                    const double widthOfItem = itemWidth + (item == count / 2 ? remainder : 0);
                    if (medium) {
                        // The caption takes up to two lines; each extra line adds to the row.
                        const auto caption = makeText(
                            row->items[item]->title(),
                            l.mediumTitle,
                            measurementColor,
                            widthOfItem - 2 * metrics::mediumItemMinimumHorizontalMargin,
                            2,
                            0,
                            TextAlignment::Center
                        );
                        row->height = std::max(
                            row->height,
                            ceilToPixel(
                                l.mediumCaptionBaseline + (caption.lastBaseline - caption.firstBaseline) +
                                l.mediumCaptionBottom
                            )
                        );
                    }
                    row->itemRects.push_back({mirroredX(x, widthOfItem, width), 0, widthOfItem, 0});
                    x += widthOfItem;
                }
                for (auto &rect : row->itemRects) {
                    rect.size.height = row->height;
                }
                y += row->height;
                break;
            }
        }
    }
    endSection();
    contentHeight_ = y;
}

double ListView::trailingInset(const Row &row) const {
    // A row that opens a submenu keeps its text 4 points before the child indicator; other rows keep the
    // internal padding.
    if (std::dynamic_pointer_cast<Menu>(row.element)) {
        const auto &l = layout();
        return l.childCenterFromTrailing + l.childIndicatorWidth / 2 + metrics::minIntraItemSpacing;
    }
    return metrics::menuItemInternalPadding;
}

ipr::Size ListView::preferredSize(double width) const {
    width = std::max(0.0, width);
    measureRows(width);
    return {width, std::min(contentHeight_, metrics::maximumMenuHeight)};
}

std::shared_ptr<View>
ListView::makeRowView(const Row &row, double width, bool rowStyle, RowParts *parts) const {
    auto view = std::make_shared<View>();
    view->setUserInteractionEnabled(false);
    view->setFrame({0, row.y, width, row.height});
    // Rows render their text and symbols in colors resolved for the list's traits; a change of
    // appearance builds them again.
    const auto &traits = traitCollection();
    // The traits the row's glyph views resolve their colors with, under the content view.
    const auto glyphTraits = traits.applying(rowContentTraits());
    const auto &l = layout();
    const double pixel = l.renderScale;
    const auto labelColor = rowLabelColor();
    const auto secondaryLabelColor = Color::secondaryLabel();
    const auto tertiaryLabelColor = Color::tertiaryLabel();
    // The color text is rendered in: a glyph drawn as a material is rendered opaque, as its coverage.
    const auto textColor = [&](const Color &color) {
        return drawsAsMaterial(color, glyphTraits) ? measurementColor : color.components(traits);
    };
    // A text raster, as a template in `color` when the color draws as a material; `flat` keeps the
    // rendered color (the submenu's title row, which cross-fades and stretches its titles).
    const auto placeText = [&](const Text &text,
                               double x,
                               double baseline,
                               const Color &color,
                               bool flat = false) -> std::shared_ptr<View> {
        if (!text.image) {
            return nullptr;
        }
        const ipr::Rect frame{
            mirroredX(x, text.size.width, width),
            baseline - text.firstBaseline,
            text.size.width,
            text.size.height
        };
        auto textView = !flat && drawsAsMaterial(color, glyphTraits)
                            ? makeMaterialGlyphView(text.image, frame, color)
                            : makeImageView(text.image, frame);
        view->addSubview(textView);
        return textView;
    };
    // A template image in the content colour.
    const auto placeImage = [&](const std::shared_ptr<const Image> &image,
                                ipr::Rect frame,
                                const Color &color,
                                bool flat = false) {
        if (!flat && drawsAsMaterial(color, glyphTraits)) {
            view->addSubview(makeMaterialGlyphView(image, frame, color));
            return;
        }
        view->addSubview(makeTemplateImageView(image, frame, color.components(traits)));
    };
    const auto iconImage = [&](std::shared_ptr<const Image> image, ImageSymbolWeight weight) {
        return configureSymbolImage(std::move(image), l.iconPointSize, weight, pixel);
    };
    const auto placeSymbol = [&](const std::string &name,
                                 double centerX,
                                 double centerY,
                                 const Color &color,
                                 bool flat = false) -> std::shared_ptr<View> {
        std::shared_ptr<View> placed;
        const bool material = !flat && drawsAsMaterial(color, glyphTraits);
        const auto place = [&](const std::shared_ptr<const Image> &image, ipr::Size size) {
            const ipr::Rect frame{
                mirroredX(centerX - size.width / 2, size.width, width),
                centerY - size.height / 2,
                size.width,
                size.height
            };
            placed = material ? makeMaterialGlyphView(image, frame, color) : makeImageView(image, frame);
            view->addSubview(placed);
        };
        auto configuration = ImageSymbolConfiguration::withPointSize(
            l.symbolPointSize, ImageSymbolWeight::Semibold, ImageSymbolScale::Small
        );
        configuration.displayScale = pixel;
        if (const auto symbol = Image::systemNamed(name, configuration)) {
            const auto image = material ? symbol : symbol->withTintColor(Color(color.components(traits)));
            place(image, image->size());
            return placed;
        }
        // Without system resources the decoration is drawn as text in the same style.
        const auto text = makeText(
            std::string(symbolFallbackText(name)),
            Font::systemFont(l.symbolPointSize, FontWeight::Semibold),
            material ? measurementColor : color.components(traits),
            unbounded,
            1,
            pixel
        );
        if (text.image) {
            place(text.image, text.size);
        }
        return placed;
    };
    switch (row.kind) {
        case Row::Kind::Title:
        case Row::Kind::SectionTitle: {
            const bool menuTitle = row.kind == Row::Kind::Title;
            const auto text = makeText(
                row.text,
                l.header,
                textColor(secondaryLabelColor),
                width - l.contentLeading - l.contentTrailing,
                l.accessibility ? 0 : 20,
                pixel
            );
            const double top = menuTitle ? l.menuTitleTop : l.headerTop;
            placeText(
                text, l.contentLeading, top + roundToPixel(text.firstBaseline, pixel), secondaryLabelColor
            );
            break;
        }
        case Row::Kind::Separator:
            view->setFrame(
                {metrics::separatorInset,
                 row.y,
                 std::max(0.0, width - 2 * metrics::separatorInset),
                 row.height}
            );
            view->setBackgroundColor(separatorColor());
            break;
        case Row::Kind::Loading: {
            const auto text = makeText(
                "Loading…",
                l.title,
                textColor(secondaryLabelColor),
                width - l.contentLeading - metrics::menuItemInternalPadding,
                1,
                pixel
            );
            placeText(text, l.contentLeading, l.topToFirstBaseline, secondaryLabelColor);
            break;
        }
        case Row::Kind::Large: {
            const auto &element = *row.element;
            const bool titleRow = submenu_ && row.element == menu_;
            const bool title = titleRow && !rowStyle;
            // The row style reproduces the parent's row the title expands from.
            RowLeading leading = titleRow ? titleLeading() : leadingForRow(row);
            if (rowStyle) {
                leading = expansionSource_.value_or(leading);
            }
            const bool submenuRow = std::dynamic_pointer_cast<Menu>(row.element) != nullptr;
            const double trailing = trailingInset(row);
            const auto color = title ? labelColor : contentColor(element);
            // The submenu's title row cross-fades and stretches its titles; it stays flat.
            const bool flat = titleRow;
            const auto text = makeText(
                element.title(),
                title ? l.emphasizedTitle : l.title,
                flat ? color.components(traits) : textColor(color),
                width - leading.textLeading - trailing,
                l.titleLines,
                pixel,
                TextAlignment::Natural,
                metrics::titleMinimumScaleFactor
            );
            const auto titleView = placeText(text, leading.textLeading, l.topToFirstBaseline, color, flat);
            if (parts) {
                parts->title = titleView;
            }
            const double lastTitleBaseline = l.topToFirstBaseline + (text.lastBaseline - text.firstBaseline);
            if (!element.subtitle().empty()) {
                const auto &subtitleColor =
                    element.canBeHighlighted() ? secondaryLabelColor : tertiaryLabelColor;
                const auto subtitle = makeText(
                    element.subtitle(),
                    l.subtitle,
                    flat ? subtitleColor.components(traits) : textColor(subtitleColor),
                    width - leading.textLeading - trailing,
                    l.titleLines,
                    pixel
                );
                placeText(
                    subtitle,
                    leading.textLeading,
                    lastTitleBaseline + l.baselineToBaseline,
                    subtitleColor,
                    flat
                );
            }
            // The leading image, the selection indicator and the child indicator are centred on the row.
            const double decorationCenter = row.height / 2;
            if (auto image = displayedImage(element); image && leading.imageCenterX) {
                // The emphasized title's icon uses iconEmphasizedSymbolFont,
                // UICTFontTextStyleEmphasizedBody.
                image =
                    iconImage(image, title ? ImageSymbolWeight::Semibold : ImageSymbolWeight::Unspecified);
                const auto size = fittedImageSize(image, metrics::maximumImageWidth);
                placeImage(
                    image,
                    {mirroredX(*leading.imageCenterX - size.width / 2, size.width, width),
                     decorationCenter - size.height / 2,
                     size.width,
                     size.height},
                    color,
                    flat
                );
            }
            const auto state = stateOf(element);
            if (!title && state != MenuElementState::Off) {
                placeSymbol(
                    state == MenuElementState::On ? "checkmark" : "minus",
                    leading.selectionCenterX,
                    decorationCenter,
                    color,
                    flat
                );
            }
            // A submenu's title has one child indicator, the forward chevron, which the title view
            // rotates as it expands; the row-style copy draws none. The indicator uses the
            // unmodified labelColor, whose vibrant material (gain 1, offset -1 light, 0.95 dark) draws
            // it nearly black or white.
            if (submenuRow && (!titleRow || title)) {
                const auto chevron = placeSymbol(
                    rightToLeft_ ? "chevron.backward" : "chevron.forward",
                    width - l.childCenterFromTrailing,
                    decorationCenter,
                    Color::label(),
                    flat
                );
                if (parts) {
                    parts->chevron = chevron;
                }
            }
            break;
        }
        case Row::Kind::Group:
            for (size_t index = 0; index < row.items.size(); ++index) {
                const auto &item = *row.items[index];
                const auto &rect = row.itemRects[index];
                const auto state = stateOf(item);
                const auto *action = dynamic_cast<const Action *>(&item);
                const bool suppressesSelectionHighlight =
                    row.palette && state == MenuElementState::On && action && action->selectedImage();
                if ((state == MenuElementState::On || state == MenuElementState::Mixed) &&
                    !suppressesSelectionHighlight) {
                    const auto [shapeFrame, shapeRadius] = groupItemHighlightShape(row, index);
                    auto selectedBackground = std::make_shared<View>();
                    selectedBackground->setUserInteractionEnabled(false);
                    selectedBackground->setBackgroundColor(Color::tertiarySystemFill());
                    selectedBackground->setClipsToBounds(true);
                    selectedBackground->setFrame(shapeFrame);
                    selectedBackground->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
                    const double limit =
                        std::max(0.0, std::min(shapeFrame.size.width, shapeFrame.size.height) / 2);
                    selectedBackground->layer()->setCornerRadius(std::clamp(shapeRadius, 0.0, limit));
                    view->addSubview(selectedBackground);
                }
                const auto color = contentColor(item);
                const bool medium = row.size == MenuElementSize::Medium;
                const double imageCenterY = medium ? l.mediumIconCenterY : row.height / 2;
                if (const auto image = iconImage(displayedImage(item), ImageSymbolWeight::Unspecified)) {
                    const auto size = fittedImageSize(image, metrics::maximumImageWidth);
                    placeImage(
                        image,
                        {rect.origin.x + (rect.size.width - size.width) / 2,
                         imageCenterY - size.height / 2,
                         size.width,
                         size.height},
                        color
                    );
                }
                if (medium) {
                    const auto text = makeText(
                        item.title(),
                        l.mediumTitle,
                        textColor(color),
                        rect.size.width - 2 * metrics::mediumItemMinimumHorizontalMargin,
                        2,
                        pixel,
                        TextAlignment::Center
                    );
                    if (text.image) {
                        const ipr::Rect frame{
                            rect.origin.x + (rect.size.width - text.size.width) / 2,
                            l.mediumCaptionBaseline - text.firstBaseline,
                            text.size.width,
                            text.size.height
                        };
                        view->addSubview(
                            drawsAsMaterial(color, glyphTraits)
                                ? makeMaterialGlyphView(text.image, frame, color)
                                : makeImageView(text.image, frame)
                        );
                    }
                }
            }
            break;
    }
    return view;
}

void ListView::layoutSubviews() {
    ensureViews();
    const auto size = bounds().size;
    measureRows(size.width);
    const bool scrolls = contentHeight_ > size.height + 0.5;
    if (scrolls && !scrollView_) {
        scrollView_ = std::make_shared<ScrollView>();
        scrollView_->setShowsHorizontalScrollIndicator(false);
        addSubview(scrollView_);
        scrollView_->addSubview(contentView_);
    } else if (!scrolls && scrollView_) {
        scrollView_->removeFromSuperview();
        scrollView_.reset();
        addSubview(contentView_);
    }
    if (scrollView_) {
        scrollView_->setFrame(bounds());
        scrollView_->setContentSize({size.width, contentHeight_});
        // The indicator keeps clear of the corners, r − 2 from each end for the clamped corner radius r.
        const double radius = std::min(metrics::cornerRadius, std::min(size.width, size.height) / 2);
        const double inset = std::max(0.0, radius - 2);
        scrollView_->setScrollIndicatorInsets({inset, 0, inset, 0});
    }
    contentView_->setFrame({0, 0, size.width, contentHeight_});
    if (builtWidth_ != size.width) {
        builtWidth_ = size.width;
        for (const auto &row : rows_) {
            if (row->view) {
                row->view->removeFromSuperview();
            }
            if (row->titleParts.chevron) {
                row->titleParts.chevron->removeFromSuperview();
            }
            if (row->rowStyleView) {
                row->rowStyleView->removeFromSuperview();
                row->rowStyleView.reset();
            }
            row->titleParts = {};
            row->rowStyleParts = {};
            const bool titleRow = submenu_ && row->kind == Row::Kind::Large && row->element == menu_;
            row->view = makeRowView(*row, size.width, false, titleRow ? &row->titleParts : nullptr);
            contentView_->addSubview(row->view);
            if (titleRow) {
                row->rowStyleView = makeRowView(*row, size.width, true, &row->rowStyleParts);
                contentView_->addSubview(row->rowStyleView);
                // The chevron belongs to neither copy: it stays opaque and only turns.
                if (const auto chevron = row->titleParts.chevron) {
                    auto frame = untransformedFrame(*chevron);
                    frame.origin.y += row->y;
                    chevron->removeFromSuperview();
                    chevron->setFrame(frame);
                    contentView_->addSubview(chevron);
                }
                for (auto *parts : {&row->titleParts, &row->rowStyleParts}) {
                    if (parts->title) {
                        parts->titleFrame = untransformedFrame(*parts->title);
                    }
                }
            }
        }
    }
    applyTitleExpansion();
    setConcealedElement(concealed_);
    setHighlightedElement(highlighted_.lock());
}

void ListView::setTitleExpansion(double progress, bool collapsing) {
    titleExpansion_ = std::clamp(progress, 0.0, 1.0);
    titleCollapsing_ = collapsing;
    applyTitleExpansion();
}

void ListView::applyTitleExpansion() {
    // The title starts as the parent's row, with its margins, and moves to the title margins without the
    // selection column. The regular and semibold titles cross-fade, each stretched about its leading edge
    // to the other's width; the icons cross-fade; the child indicator turns a quarter clockwise (counter-
    // clockwise right to left). The submenu's own rows are opaque from the start and fade only while
    // collapsing.
    const double p = titleExpansion_;
    const double direction = rightToLeft_ ? -1 : 1;
    // How far the parent's row draws its text after the title's: the margins' and the image
    // column's difference.
    const double shift = expansionSource_ ? expansionSource_->textLeading - titleLeading().textLeading : 0;
    const auto stretch = [&](const RowParts &parts, double scale) {
        if (!parts.title) {
            return;
        }
        const auto &frame = parts.titleFrame;
        const double leading = rightToLeft_ ? frame.origin.x + frame.size.width : frame.origin.x;
        parts.title->setCenter(
            {leading + direction * frame.size.width * scale / 2, frame.origin.y + frame.size.height / 2}
        );
        parts.title->setTransform(ipr::Transform3D::scale(scale, 1));
    };
    for (const auto &row : rows_) {
        if (!row->view) {
            continue;
        }
        if (row->rowStyleView) {
            ipr::Rect frame{0, row->y, builtWidth_, row->height};
            frame.origin.x = direction * shift * (1 - p);
            row->view->setFrame(frame);
            row->view->setAlpha(p);
            frame.origin.x = -direction * shift * p;
            row->rowStyleView->setFrame(frame);
            row->rowStyleView->setAlpha(1 - p);
            const double emphasized = row->titleParts.titleFrame.size.width;
            const double regular = row->rowStyleParts.titleFrame.size.width;
            if (emphasized > 0 && regular > 0) {
                stretch(row->titleParts, regular / emphasized + (1 - regular / emphasized) * p);
                stretch(row->rowStyleParts, 1 + (emphasized / regular - 1) * p);
            }
            if (const auto &chevron = row->titleParts.chevron) {
                const double angle = direction * std::numbers::pi / 2 * p;
                chevron->setTransform(ipr::Transform3D::rotation(angle, 0, 0, 1));
            }
        } else {
            row->view->setAlpha(titleCollapsing_ ? p : 1);
        }
    }
}

void ListView::setConcealedElement(const std::shared_ptr<MenuElement> &element) {
    // The row a displayed submenu expanded from is hidden beneath the submenu's title.
    concealed_ = element;
    for (const auto &row : rows_) {
        if (row->view && row->kind == Row::Kind::Large) {
            row->view->setHidden(element && row->element == element);
        }
    }
}

void ListView::setContentAlpha(double alpha) {
    ensureViews();
    contentView_->setAlpha(alpha);
}

std::shared_ptr<MenuElement> ListView::elementAtPoint(ipr::Point point) const {
    const auto size = bounds().size;
    if (point.x < 0 || point.y < 0 || point.x > size.width || point.y > size.height) {
        return nullptr;
    }
    measureRows(size.width);
    const double offset = scrollView_ ? scrollView_->contentOffset().y : 0;
    const double y = point.y + offset;
    for (const auto &row : rows_) {
        if (y < row->y || y >= row->y + row->height) {
            continue;
        }
        if (row->kind == Row::Kind::Large) {
            return row->element->canBeHighlighted() ? row->element : nullptr;
        }
        if (row->kind == Row::Kind::Group) {
            for (size_t index = 0; index < row->items.size(); ++index) {
                const auto &rect = row->itemRects[index];
                if (point.x >= rect.origin.x && point.x < rect.origin.x + rect.size.width) {
                    return row->items[index]->canBeHighlighted() ? row->items[index] : nullptr;
                }
            }
        }
        return nullptr;
    }
    return nullptr;
}

std::vector<std::shared_ptr<MenuElement>> ListView::highlightableElements() const {
    std::vector<std::shared_ptr<MenuElement>> result;
    for (const auto &row : rows_) {
        if (row->kind == Row::Kind::Large && row->element->canBeHighlighted()) {
            result.push_back(row->element);
        }
        if (row->kind == Row::Kind::Group) {
            for (const auto &item : row->items) {
                if (item->canBeHighlighted()) {
                    result.push_back(item);
                }
            }
        }
    }
    return result;
}

void ListView::scrollToElement(const MenuElement &element) {
    const auto rect = rectForElement(element);
    if (!scrollView_ || !rect) {
        return;
    }
    const double height = bounds().size.height;
    auto offset = scrollView_->contentOffset();
    if (rect->origin.y < 0) {
        offset.y += rect->origin.y;
    } else if (rect->origin.y + rect->size.height > height) {
        offset.y += rect->origin.y + rect->size.height - height;
    }
    offset.y = std::clamp(offset.y, 0.0, std::max(0.0, contentHeight_ - height));
    scrollView_->setContentOffset(offset);
    setHighlightedElement(highlighted_.lock());
}

bool ListView::isHeaderPoint(ipr::Point point) const {
    return submenu_ && elementAtPoint(point) == menu_;
}

std::optional<ipr::Rect> ListView::rectForElement(const MenuElement &element) const {
    const auto size = bounds().size;
    measureRows(size.width);
    const double offset = scrollView_ ? scrollView_->contentOffset().y : 0;
    for (const auto &row : rows_) {
        if ((row->kind == Row::Kind::Large || row->kind == Row::Kind::Loading) &&
            row->element.get() == &element) {
            return ipr::Rect{0, row->y - offset, size.width, row->height};
        }
        for (size_t index = 0; index < row->items.size(); ++index) {
            if (row->items[index].get() == &element) {
                auto rect = row->itemRects[index];
                rect.origin.y = row->y - offset;
                return rect;
            }
        }
    }
    return std::nullopt;
}

void ListView::clearHighlightImmediately() {
    highlighted_.reset();
    ensureViews();
    static_cast<SelectionView &>(*selectionView_).hideImmediately();
}

void ListView::setHighlightedElement(const std::shared_ptr<MenuElement> &element) {
    highlighted_ = element;
    ensureViews();
    std::optional<ipr::Rect> rect;
    if (element) {
        rect = rectForElement(*element);
    }
    auto &selection = static_cast<SelectionView &>(*selectionView_);
    if (!rect) {
        if (selection.isShown()) {
            selection.hide();
        }
        return;
    }
    const double offset = scrollView_ ? scrollView_->contentOffset().y : 0;
    ipr::Rect frame = *rect;
    frame.origin.y += offset;
    double radius = metrics::largeItemCornerRadius;
    bool grouped = false;
    for (const auto &row : rows_) {
        if (row->kind != Row::Kind::Group) {
            continue;
        }
        for (size_t index = 0; index < row->items.size(); ++index) {
            if (row->items[index].get() == element.get()) {
                std::tie(frame, radius) = groupItemHighlightShape(*row, index);
                frame.origin.y += row->y;
                grouped = true;
                break;
            }
        }
        if (grouped) {
            break;
        }
    }
    if (!grouped) {
        frame.origin.x += metrics::highlightInset;
        frame.size.width = std::max(0.0, frame.size.width - 2 * metrics::highlightInset);
    }
    selection.moveTo(frame, radius);
}

void ListView::setEmphasized(bool emphasized) {
    ensureViews();
    if (scrollView_) {
        if (const auto pan = scrollView_->panGestureRecognizer()) {
            pan->setEnabled(emphasized);
        }
    }
}
} // namespace uiui::detail::contextMenu
