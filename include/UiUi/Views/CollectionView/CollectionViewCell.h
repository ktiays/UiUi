//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/BackgroundConfiguration/BackgroundConfiguration.h"
#include "UiUi/Views/CollectionView/CellConfigurationState.h"
#include "UiUi/Views/CollectionView/CollectionReusableView.h"
#include "UiUi/Views/ContentConfiguration/ContentConfiguration.h"
#include "UiUi/Views/View/CornerMask.h"
#include <functional>
#include <optional>

namespace uiui {
namespace detail::list {
class SwipeActionController;
}

// A collection view item, UICollectionViewCell. Add content to contentView(), or describe it with a
// content configuration, whose view then becomes the content view. The background view sits below
// the selected background view, which sits below the content view; the selected background view
// shows while the cell is selected or highlighted. A background configuration replaces both.
// Configurations follow the cell's state on every configuration update. Cells size themselves with
// their content view's sizeThatFits.
class CollectionViewCell : public CollectionReusableView {
    public:
    using ConfigurationUpdateHandler =
        std::function<void(CollectionViewCell &, const CellConfigurationState &)>;

    CollectionViewCell();

    ~CollectionViewCell() override;

    // Created on first access and sized to the cell's bounds.
    std::shared_ptr<View> contentView();

    // The content view if it exists, without creating it.
    const std::shared_ptr<View> &contentViewIfLoaded() const {
        return contentView_;
    }

    const std::shared_ptr<View> &backgroundView() const {
        return backgroundView_;
    }

    void setBackgroundView(std::shared_ptr<View> view);

    const std::shared_ptr<View> &selectedBackgroundView() const {
        return selectedBackgroundView_;
    }

    void setSelectedBackgroundView(std::shared_ptr<View> view);

    bool isSelected() const {
        return selected_;
    }

    virtual void setSelected(bool selected);

    bool isHighlighted() const {
        return highlighted_;
    }

    virtual void setHighlighted(bool highlighted);

    // The traits and states the next configuration update receives.
    virtual CellConfigurationState configurationState() const;

    // Requests a configuration update. Inside an animation scope the update runs immediately, so
    // its changes animate; otherwise it runs before the cell's next layout.
    void setNeedsUpdateConfiguration();

    // Runs any pending configuration update now.
    void updateConfigurationIfNeeded();

    // Called with the current state for each configuration update; the handler runs afterwards.
    virtual void updateConfiguration(const CellConfigurationState &state);

    const ConfigurationUpdateHandler &configurationUpdateHandler() const {
        return configurationUpdateHandler_;
    }

    void setConfigurationUpdateHandler(ConfigurationUpdateHandler handler);

    // MARK: Configurations

    const std::shared_ptr<const ContentConfiguration> &contentConfiguration() const {
        return contentConfiguration_;
    }

    // Shows the configuration in the content view, replacing the content view when it cannot.
    void setContentConfiguration(std::shared_ptr<const ContentConfiguration> configuration);

    bool automaticallyUpdatesContentConfiguration() const {
        return automaticallyUpdatesContentConfiguration_;
    }

    void setAutomaticallyUpdatesContentConfiguration(bool updates) {
        automaticallyUpdatesContentConfiguration_ = updates;
    }

    const std::optional<BackgroundConfiguration> &backgroundConfiguration() const {
        return backgroundConfiguration_;
    }

    // Draws the configuration in place of the background views.
    void setBackgroundConfiguration(std::optional<BackgroundConfiguration> configuration);

    bool automaticallyUpdatesBackgroundConfiguration() const {
        return automaticallyUpdatesBackgroundConfiguration_;
    }

    void setAutomaticallyUpdatesBackgroundConfiguration(bool updates) {
        automaticallyUpdatesBackgroundConfiguration_ = updates;
    }

    // The content view's fitting size.
    ipr::Size sizeThatFits(ipr::Size size) const override;

    void prepareForReuse() override;

    protected:
    void layoutSubviews() override;

    void applyLayoutAttributes(const CollectionViewLayoutAttributes &attributes) override;

    // The background drawn while no background configuration is set; none by default. List cells
    // return their list's default, as UIKit uses defaultBackgroundConfiguration when
    // backgroundConfiguration is nil.
    virtual std::optional<BackgroundConfiguration> automaticBackgroundConfiguration() const;

    // Draws the set or automatic background configuration for the state.
    void updateSystemBackground(const CellConfigurationState &state);

    // The corners of the cell a list rounds, from its layout attributes.
    CornerMask listMaskedCorners() const {
        return listMaskedCorners_;
    }

    void traitCollectionDidChange(const TraitCollection &previous) override;

    private:
    friend class CollectionView;
    friend class CollectionViewLayout;
    friend class detail::list::SwipeActionController;

    void setSwiped(bool swiped);

    ipr::Point centerForLayoutInsets() const override;

    // The cell is highlighted or selected and its fill differs from the fill of its normal state, or its
    // selected background view shows.
    bool backgroundFillIsCustomized() const;

    // A 0.3 second spring without bounce when animated.
    void updateSelected(bool selected, bool animated);

    void updateHighlighted(bool highlighted, bool animated);

    void setEditing(bool editing);

    void updateBackgroundView();

    void performConfigurationUpdate();

    void installContentView(std::shared_ptr<View> view);

    std::shared_ptr<View> contentView_;
    std::shared_ptr<const ContentConfiguration> contentConfiguration_;
    std::optional<BackgroundConfiguration> backgroundConfiguration_;
    bool automaticallyUpdatesContentConfiguration_ = true;
    bool automaticallyUpdatesBackgroundConfiguration_ = true;
    CornerMask listMaskedCorners_ = CornerMask::All;
    std::optional<double> listCornerRadius_;
    std::shared_ptr<View> backgroundView_;
    std::shared_ptr<View> selectedBackgroundView_;
    // The fill the background configuration last drew, and the one it drew in the normal state
    // (_lastNormalBackgroundViewConfiguration).
    std::optional<Color> appliedFill_;
    std::optional<Color> normalFill_;
    ConfigurationUpdateHandler configurationUpdateHandler_;
    bool swiped_ = false;
    bool selected_ = false;
    bool highlighted_ = false;
    bool editing_ = false;
    bool needsConfigurationUpdate_ = true;
};

} // namespace uiui
