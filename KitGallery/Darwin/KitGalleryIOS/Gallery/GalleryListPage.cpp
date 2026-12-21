//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGalleryIOS/Gallery/GalleryListPage.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionViewCompositionalLayout.h"
#include "UiUi/Views/NavigationItem/NavigationItem.h"
#include <algorithm>
#include <cmath>

using namespace uiui;

namespace {
// The space above and below a sample, as list rows leave around their text.
constexpr double sampleVerticalPadding = 12;

class SampleConfiguration final : public ContentConfiguration {
    public:
    SampleConfiguration(std::shared_ptr<View> sample, std::optional<double> height, bool fullBleed = false)
        : sample_(std::move(sample)), height_(height), fullBleed_(fullBleed) {}

    const std::shared_ptr<View> &sample() const {
        return sample_;
    }

    std::optional<double> height() const {
        return height_;
    }

    bool fullBleed() const {
        return fullBleed_;
    }

    std::shared_ptr<View> makeContentView() const override;

    std::shared_ptr<const ContentConfiguration> updated(const CellConfigurationState &) const override {
        return std::make_shared<SampleConfiguration>(*this);
    }

    private:
    std::shared_ptr<View> sample_;
    std::optional<double> height_;
    bool fullBleed_ = false;
};

// Holds the row's sample between the cell's layout margins (or edge-to-edge for a full-bleed card).
// The sample belongs to the page, so a reused cell hands it to the cell that shows its row next.
class SampleContentView final : public View, public ContentView {
    public:
    SampleContentView() {
        setPreservesSuperviewLayoutMargins(true);
    }

    std::shared_ptr<const ContentConfiguration> configuration() const override {
        return configuration_;
    }

    void setConfiguration(std::shared_ptr<const ContentConfiguration> configuration) override {
        auto sample = std::dynamic_pointer_cast<const SampleConfiguration>(configuration);
        if (!sample) {
            return;
        }
        if (configuration_ && configuration_->sample() != sample->sample() &&
            configuration_->sample()->superview().get() == this) {
            configuration_->sample()->removeFromSuperview();
        }
        configuration_ = std::move(sample);
        setClipsToBounds(configuration_->fullBleed());
        if (configuration_->sample()->superview().get() != this) {
            addSubview(configuration_->sample());
        }
        setNeedsLayout();
    }

    bool supportsConfiguration(const ContentConfiguration &configuration) const override {
        return dynamic_cast<const SampleConfiguration *>(&configuration) != nullptr;
    }

    ipr::Size sizeThatFits(ipr::Size size) const override {
        const double width = std::isfinite(size.width) && size.width > 0 ? size.width : bounds().size.width;
        if (!configuration_) {
            return {width, 0};
        }
        if (configuration_->fullBleed()) {
            const double height = configuration_->height().value_or(
                configuration_->sample()
                    ->sizeThatFits({width, std::numeric_limits<double>::infinity()})
                    .height
            );
            return {width, std::ceil(height)};
        }
        const auto margins = layoutMargins();
        const double sampleWidth = std::max(0.0, width - margins.left - margins.right);
        const double height = configuration_->height().value_or(
            configuration_->sample()
                ->sizeThatFits({sampleWidth, std::numeric_limits<double>::infinity()})
                .height
        );
        return {width, std::ceil(height) + sampleVerticalPadding * 2};
    }

    protected:
    void layoutSubviews() override {
        View::layoutSubviews();
        if (!configuration_) {
            return;
        }
        const auto size = bounds().size;
        if (configuration_->fullBleed()) {
            configuration_->sample()->setFrame({0, 0, size.width, size.height});
            return;
        }
        const auto margins = layoutMargins();
        configuration_->sample()->setFrame(
            {margins.left,
             sampleVerticalPadding,
             std::max(0.0, size.width - margins.left - margins.right),
             std::max(0.0, size.height - sampleVerticalPadding * 2)}
        );
    }

    private:
    std::shared_ptr<const SampleConfiguration> configuration_;
};

std::shared_ptr<View> SampleConfiguration::makeContentView() const {
    auto view = std::make_shared<SampleContentView>();
    view->setConfiguration(std::make_shared<SampleConfiguration>(*this));
    return view;
}

std::shared_ptr<CollectionViewCompositionalLayout> listLayout(const std::vector<GallerySection> &sections) {
    CollectionLayoutListConfiguration configuration(CollectionLayoutListAppearance::InsetGrouped);
    configuration.headerMode = CollectionLayoutListHeaderMode::Supplementary;
    const bool footers = std::any_of(sections.begin(), sections.end(), [](const GallerySection &section) {
        return !section.footer.empty();
    });
    if (footers) {
        configuration.footerMode = CollectionLayoutListFooterMode::Supplementary;
    }
    return CollectionViewCompositionalLayout::list(configuration);
}
} // namespace

GalleryRow GalleryRow::value(std::string text, std::shared_ptr<View> control) {
    GalleryRow row;
    row.style = Style::Value;
    row.text = std::move(text);
    row.view = std::move(control);
    return row;
}

GalleryRow GalleryRow::sample(std::shared_ptr<View> view, std::optional<double> height) {
    GalleryRow row;
    row.style = Style::Sample;
    row.view = std::move(view);
    row.height = height;
    return row;
}

GalleryRow GalleryRow::card(std::shared_ptr<View> view, double height) {
    GalleryRow row;
    row.style = Style::Card;
    row.view = std::move(view);
    row.height = height;
    return row;
}

GalleryRow GalleryRow::action(std::string text, std::function<void()> handler) {
    GalleryRow row;
    row.style = Style::Action;
    row.text = std::move(text);
    row.handler = std::move(handler);
    return row;
}

GalleryListPage::GalleryListPage(std::string title, std::vector<GallerySection> sections)
    : CollectionViewController(listLayout(sections)), sections_(std::move(sections)),
      cells_([](CollectionViewListCell &cell, const IndexPath &, const GalleryRow *const &row) {
          switch (row->style) {
              case GalleryRow::Style::Value: {
                  auto content = cell.defaultContentConfiguration();
                  content.text = row->text;
                  cell.setContentConfiguration(std::make_shared<ListContentConfiguration>(content));
                  cell.setAccessories(
                      {CellAccessory::customView(row->view, CellAccessoryPlacement::Trailing)}
                  );
                  break;
              }
              case GalleryRow::Style::Sample:
                  cell.setContentConfiguration(
                      std::make_shared<SampleConfiguration>(row->view, row->height, false)
                  );
                  cell.setAccessories({});
                  break;
              case GalleryRow::Style::Card:
                  cell.setContentConfiguration(
                      std::make_shared<SampleConfiguration>(row->view, row->height, true)
                  );
                  cell.setAccessories({});
                  break;
              case GalleryRow::Style::Action: {
                  auto content = cell.defaultContentConfiguration();
                  content.text = row->text;
                  content.textProperties.color = Color::tintColor();
                  cell.setContentConfiguration(std::make_shared<ListContentConfiguration>(content));
                  cell.setAccessories({});
                  break;
              }
          }
      }),
      headers_(
          CollectionElementKindSectionHeader,
          [this](CollectionViewListCell &cell, const std::string &, const IndexPath &indexPath) {
              auto content = cell.defaultContentConfiguration();
              content.text = sections_[indexPath.section].header;
              cell.setContentConfiguration(std::make_shared<ListContentConfiguration>(content));
          }
      ),
      footers_(
          CollectionElementKindSectionFooter,
          [this](CollectionViewListCell &cell, const std::string &, const IndexPath &indexPath) {
              auto content = cell.defaultContentConfiguration();
              content.text = sections_[indexPath.section].footer;
              cell.setContentConfiguration(std::make_shared<ListContentConfiguration>(content));
          }
      ) {
    setTitle(std::move(title));
    // Component pages use the bar's row, as detail pages do.
    navigationItem()->setLargeTitleDisplayMode(LargeTitleDisplayMode::Never);
    // The rows hold controls; a long press over them must not start moving the row.
    setInstallsStandardGestureForInteractiveMovement(false);
}

const GalleryRow &GalleryListPage::row(const IndexPath &indexPath) const {
    return sections_[indexPath.section].rows[indexPath.item];
}

size_t GalleryListPage::numberOfSections(CollectionView &) {
    return sections_.size();
}

size_t GalleryListPage::numberOfItemsInSection(CollectionView &, size_t section) {
    return sections_[section].rows.size();
}

std::shared_ptr<CollectionViewCell>
GalleryListPage::cellForItemAtIndexPath(CollectionView &collectionView, const IndexPath &indexPath) {
    return collectionView.dequeueConfiguredReusableCell(cells_, indexPath, &row(indexPath));
}

std::shared_ptr<CollectionReusableView> GalleryListPage::viewForSupplementaryElementOfKind(
    CollectionView &collectionView, const std::string &kind, const IndexPath &indexPath
) {
    if (kind == CollectionElementKindSectionHeader) {
        return collectionView.dequeueConfiguredReusableSupplementary(headers_, indexPath);
    }
    return collectionView.dequeueConfiguredReusableSupplementary(footers_, indexPath);
}

bool GalleryListPage::shouldHighlightItemAtIndexPath(CollectionView &, const IndexPath &indexPath) {
    // Only action rows respond to a tap; the others leave touches to their controls.
    return row(indexPath).style == GalleryRow::Style::Action;
}

void GalleryListPage::didSelectItemAtIndexPath(CollectionView &collectionView, const IndexPath &indexPath) {
    collectionView.deselectItemAtIndexPath(indexPath, true);
    if (const auto &handler = row(indexPath).handler) {
        handler();
    }
}
