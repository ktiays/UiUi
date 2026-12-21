//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionView.h"
#include <map>
#include <memory>

namespace uiui::detail {

class OrthogonalScrollView;

// Owns one nested scroll view per section that scrolls across the layout's scroll direction, configures it
// from the layout's section descriptor on every layout pass, and reports its scrolling back to the layout.
// The scroll views are subviews of the collection view placed over their sections, with base content
// insets that make their content coordinates equal the collection view's content coordinates, so the cells
// they host use their layout attributes unchanged.
class OrthogonalScrollerSectionController
    : public std::enable_shared_from_this<OrthogonalScrollerSectionController> {
    public:
    explicit OrthogonalScrollerSectionController(CollectionView &collectionView);

    ~OrthogonalScrollerSectionController();

    // IsElementInOrthogonalScrollingSectionWithLayoutAttributes:: cells and item supplementary views of an
    // orthogonal section scroll with it; boundary items, backgrounds and global elements stay in the
    // collection view.
    bool isElementInOrthogonalSection(const CollectionViewLayoutAttributes &attributes) const;

    // _scrollViewForSection:createIfNecessary:.
    std::shared_ptr<ScrollView> scrollViewForSection(size_t section, bool create);

    // LayoutScrollViews: configures the scroll views of orthogonal sections and removes the others.
    void layoutScrollViews();

    // Removes every scroll view, for a layout without orthogonal sections.
    void removeAllScrollViews();

    // The position of the first scroll view among the collection view's subviews: background decorations
    // go below it.
    std::optional<size_t> firstScrollViewIndex() const;

    bool isScrollView(const View *view) const;

    private:
    friend class OrthogonalScrollView;

    void configure(OrthogonalScrollView &scrollView, const OrthogonalSectionDescriptor &descriptor);

    void scrollViewDidScroll(OrthogonalScrollView &scrollView);

    void scrollViewWillEndDragging(OrthogonalScrollView &scrollView, ipr::Point &targetContentOffset);

    std::optional<OrthogonalSectionDescriptor> descriptorForSection(size_t section) const;

    CollectionView &collectionView_;
    std::map<size_t, std::shared_ptr<OrthogonalScrollView>> scrollViews_;
    std::map<size_t, OrthogonalSectionDescriptor> descriptors_;
};

} // namespace uiui::detail
