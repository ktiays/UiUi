//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionView/CollectionViewCell.h"
#include "UiUi/Views/CollectionView/CollectionView.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "Source/Views/BackgroundConfiguration/Internal/SystemBackgroundView.h"
#include "UiUi/Views/CollectionViewList/ListLayoutAttributes.h"
#include <algorithm>

namespace uiui {
namespace {

void animateCellState(bool animated, const std::function<void()> &changes) {
    if (!animated) {
        View::performWithoutAnimation(changes);
        return;
    }
    View::animateSpring(0.3, 0, 0, 0, {}, changes);
}

} // namespace

CollectionViewCell::CollectionViewCell() {
    layer()->setName("CollectionViewCell");
}

CollectionViewCell::~CollectionViewCell() = default;

std::shared_ptr<View> CollectionViewCell::contentView() {
    if (!contentView_) {
        contentView_ = std::make_shared<View>();
        const auto size = bounds().size;
        View::performWithoutAnimation([&] { contentView_->setFrame({0, 0, size.width, size.height}); });
        addSubview(contentView_);
    }
    return contentView_;
}

void CollectionViewCell::installContentView(std::shared_ptr<View> view) {
    // The configuration's view takes the content view's place above the backgrounds.
    if (contentView_) {
        contentView_->removeFromSuperview();
    }
    contentView_ = std::move(view);
    const auto size = bounds().size;
    View::performWithoutAnimation([&] { contentView_->setFrame({0, 0, size.width, size.height}); });
    addSubview(contentView_);
}

void CollectionViewCell::setContentConfiguration(std::shared_ptr<const ContentConfiguration> configuration) {
    contentConfiguration_ = configuration;
    if (!configuration) {
        return;
    }
    if (auto current = std::dynamic_pointer_cast<ContentView>(contentView_);
        current && current->supportsConfiguration(*configuration)) {
        current->setConfiguration(std::move(configuration));
        setNeedsLayout();
        return;
    }
    installContentView(configuration->makeContentView());
    setNeedsLayout();
}

void CollectionViewCell::setBackgroundConfiguration(std::optional<BackgroundConfiguration> configuration) {
    backgroundConfiguration_ = std::move(configuration);
    updateSystemBackground(configurationState());
}

std::optional<BackgroundConfiguration> CollectionViewCell::automaticBackgroundConfiguration() const {
    return std::nullopt;
}

void CollectionViewCell::updateSystemBackground(const CellConfigurationState &state) {
    std::optional<BackgroundConfiguration> effective = backgroundConfiguration_;
    if (!effective) {
        if (auto automatic = automaticBackgroundConfiguration()) {
            effective = automatic->updated(state);
        }
    }
    auto view = std::dynamic_pointer_cast<detail::SystemBackgroundView>(backgroundView_);
    if (!effective) {
        if (view) {
            setBackgroundView(nullptr);
        }
        appliedFill_.reset();
        normalFill_.reset();
        return;
    }
    if (!view) {
        view = std::make_shared<detail::SystemBackgroundView>();
        setSelectedBackgroundView(nullptr);
        setBackgroundView(view);
    }
    view->setConfiguration(*effective);
    view->setMaskedCorners(swiped_ ? CornerMask::All : listMaskedCorners_, listCornerRadius_);
    view->setOwnerLayoutMargins(layoutMargins());

    // A new fill tells the collection view, whose list layout hides the separators around a filled row.
    const auto fill = effective->resolvedBackgroundColor(Color::tintColor());
    if (!state.isHighlighted && !state.isSelected && !state.isSwiped) {
        normalFill_ = fill;
    } else if (!normalFill_) {
        CellConfigurationState normalState = state;
        normalState.isHighlighted = false;
        normalState.isSelected = false;
        normalState.isSwiped = false;
        if (backgroundConfiguration_) {
            const auto normal = automaticallyUpdatesBackgroundConfiguration_
                                    ? backgroundConfiguration_->updated(normalState)
                                    : *backgroundConfiguration_;
            normalFill_ = normal.resolvedBackgroundColor(Color::tintColor());
        } else if (auto automatic = automaticBackgroundConfiguration()) {
            normalFill_ = automatic->updated(normalState).resolvedBackgroundColor(Color::tintColor());
        }
    }
    const bool changed = appliedFill_ && *appliedFill_ != fill;
    appliedFill_ = fill;
    if (changed) {
        for (auto ancestor = superview(); ancestor; ancestor = ancestor->superview()) {
            if (const auto collectionView = std::dynamic_pointer_cast<CollectionView>(ancestor)) {
                collectionView->cellBackgroundChangedForSelectionOrHighlight(*this);
                break;
            }
        }
    }
}

bool CollectionViewCell::backgroundFillIsCustomized() const {
    if (!highlighted_ && !selected_ && !swiped_) {
        return false;
    }
    if (selectedBackgroundView_) {
        return !selectedBackgroundView_->isHidden() && selectedBackgroundView_->alpha() > 0;
    }
    return appliedFill_ && normalFill_ && *appliedFill_ != *normalFill_;
}

ipr::Size CollectionViewCell::sizeThatFits(ipr::Size size) const {
    return contentView_ ? contentView_->sizeThatFits(size) : CollectionReusableView::sizeThatFits(size);
}

void CollectionViewCell::applyLayoutAttributes(const CollectionViewLayoutAttributes &attributes) {
    CollectionReusableView::applyLayoutAttributes(attributes);
    const auto &list = attributes.listAttributes();
    listMaskedCorners_ = list ? list->maskedCorners : CornerMask::All;
    listCornerRadius_ = list ? std::optional<double>(list->cornerRadius) : std::nullopt;
    if (auto view = std::dynamic_pointer_cast<detail::SystemBackgroundView>(backgroundView_)) {
        view->setMaskedCorners(swiped_ ? CornerMask::All : listMaskedCorners_, listCornerRadius_);
    }
}

void CollectionViewCell::setBackgroundView(std::shared_ptr<View> view) {
    if (view == backgroundView_) {
        return;
    }
    if (backgroundView_) {
        backgroundView_->removeFromSuperview();
    }
    backgroundView_ = std::move(view);
    if (backgroundView_) {
        const auto size = bounds().size;
        View::performWithoutAnimation([&] { backgroundView_->setFrame({0, 0, size.width, size.height}); });
        insertSubview(backgroundView_, 0);
    }
}

void CollectionViewCell::setSelectedBackgroundView(std::shared_ptr<View> view) {
    if (view == selectedBackgroundView_) {
        return;
    }
    if (selectedBackgroundView_) {
        selectedBackgroundView_->removeFromSuperview();
    }
    selectedBackgroundView_ = std::move(view);
    if (!selectedBackgroundView_) {
        return;
    }
    // Alpha from the selected bit only, inserted above the background view.
    const auto size = bounds().size;
    View::performWithoutAnimation([&] {
        selectedBackgroundView_->setFrame({0, 0, size.width, size.height});
        selectedBackgroundView_->setAlpha(selected_ ? 1 : 0);
    });
    size_t index = 0;
    if (backgroundView_) {
        const auto children = subviews();
        const auto position = std::find(children.begin(), children.end(), backgroundView_);
        if (position != children.end()) {
            index = static_cast<size_t>(position - children.begin()) + 1;
        }
    }
    insertSubview(selectedBackgroundView_, index);
}

void CollectionViewCell::setSelected(bool selected) {
    const bool shown = selected_ || highlighted_;
    if (selected != selected_) {
        selected_ = selected;
        setNeedsUpdateConfiguration();
    }
    if ((selected_ || highlighted_) != shown) {
        updateBackgroundView();
    }
}

void CollectionViewCell::setHighlighted(bool highlighted) {
    const bool shown = selected_ || highlighted_;
    if (highlighted != highlighted_) {
        highlighted_ = highlighted;
        setNeedsUpdateConfiguration();
    }
    if ((selected_ || highlighted_) != shown) {
        updateBackgroundView();
    }
}

void CollectionViewCell::updateSelected(bool selected, bool animated) {
    animateCellState(animated, [&] { setSelected(selected); });
}

void CollectionViewCell::updateHighlighted(bool highlighted, bool animated) {
    animateCellState(animated, [&] { setHighlighted(highlighted); });
}

ipr::Point CollectionViewCell::centerForLayoutInsets() const {
    return swiped_ && layoutAttributes() ? layoutAttributes()->center() : center();
}

void CollectionViewCell::setSwiped(bool swiped) {
    if (swiped_ != swiped) {
        swiped_ = swiped;
        setNeedsUpdateConfiguration();
    }
}

void CollectionViewCell::setEditing(bool editing) {
    if (editing == editing_) {
        return;
    }
    editing_ = editing;
    setNeedsUpdateConfiguration();
}

void CollectionViewCell::updateBackgroundView() {
    // The selected background view cross-fades through its alpha, animated when the change is inside an
    // animation scope.
    if (selectedBackgroundView_) {
        selectedBackgroundView_->setAlpha(selected_ || highlighted_ ? 1 : 0);
    }
}

CellConfigurationState CollectionViewCell::configurationState() const {
    CellConfigurationState state;
    state.traitCollection = traitCollection();
    state.isDisabled = !isUserInteractionEnabled();
    state.isHighlighted = highlighted_;
    state.isSelected = selected_;
    state.isEditing = editing_;
    state.isSwiped = swiped_;
    return state;
}

void CollectionViewCell::setNeedsUpdateConfiguration() {
    // Inside an animation the update runs now; otherwise UIKit defers it to the update-properties pass
    // that precedes layout.
    needsConfigurationUpdate_ = true;
    if (detail::ViewAnimationState::isCapturing()) {
        performConfigurationUpdate();
        return;
    }
    setNeedsLayout();
    if (const auto view = collectionView()) {
        view->cellNeedsConfigurationUpdate(*this);
    }
}

void CollectionViewCell::updateConfigurationIfNeeded() {
    if (needsConfigurationUpdate_) {
        performConfigurationUpdate();
    }
}

void CollectionViewCell::performConfigurationUpdate() {
    needsConfigurationUpdate_ = false;
    const auto lifetime = shared_from_this();
    const auto state = configurationState();
    // The system configurations follow the state before the subclass and the handler see it.
    if (automaticallyUpdatesContentConfiguration_ && contentConfiguration_) {
        setContentConfiguration(contentConfiguration_->updated(state));
    }
    if (automaticallyUpdatesBackgroundConfiguration_ && backgroundConfiguration_) {
        backgroundConfiguration_ = backgroundConfiguration_->updated(state);
    }
    updateSystemBackground(state);
    updateConfiguration(state);
    if (configurationUpdateHandler_) {
        const auto handler = configurationUpdateHandler_;
        handler(*this, state);
    }
}

void CollectionViewCell::updateConfiguration(const CellConfigurationState &) {}

void CollectionViewCell::setConfigurationUpdateHandler(ConfigurationUpdateHandler handler) {
    configurationUpdateHandler_ = std::move(handler);
    setNeedsUpdateConfiguration();
}

void CollectionViewCell::prepareForReuse() {
    CollectionReusableView::prepareForReuse();
    appliedFill_.reset();
    normalFill_.reset();
    View::performWithoutAnimation([&] {
        setHighlighted(false);
        setSelected(false);
    });
    setNeedsUpdateConfiguration();
}

void CollectionViewCell::layoutSubviews() {
    updateConfigurationIfNeeded();
    const auto size = bounds().size;
    const ipr::Rect rect{0, 0, size.width, size.height};
    // The content view fills the bounds.
    for (const auto &view : {backgroundView_, selectedBackgroundView_, contentView_}) {
        if (view) {
            view->setFrame(rect);
        }
    }
}

void CollectionViewCell::traitCollectionDidChange(const TraitCollection &previous) {
    CollectionReusableView::traitCollectionDidChange(previous);
    setNeedsUpdateConfiguration();
}

} // namespace uiui
