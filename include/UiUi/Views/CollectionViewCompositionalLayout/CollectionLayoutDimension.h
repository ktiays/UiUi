//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

namespace uiui {

// One extent of a compositional layout element, NSCollectionLayoutDimension: an absolute length, a
// fraction of the container's width or height, or an estimate the element's view refines.
class CollectionLayoutDimension {
    public:
    enum class Semantic { Absolute, FractionalWidth, FractionalHeight, Estimated, UniformAcrossSiblings };

    static CollectionLayoutDimension absolute(double value) {
        return {value, Semantic::Absolute};
    }

    static CollectionLayoutDimension fractionalWidth(double value) {
        return {value, Semantic::FractionalWidth};
    }

    static CollectionLayoutDimension fractionalHeight(double value) {
        return {value, Semantic::FractionalHeight};
    }

    static CollectionLayoutDimension estimated(double value) {
        return {value, Semantic::Estimated};
    }

    // An estimate shared by all siblings, which take the largest measured value.
    static CollectionLayoutDimension uniformAcrossSiblings(double estimate) {
        return {estimate, Semantic::UniformAcrossSiblings};
    }

    double dimension() const {
        return dimension_;
    }

    Semantic semantic() const {
        return semantic_;
    }

    bool isAbsolute() const {
        return semantic_ == Semantic::Absolute;
    }

    bool isFractionalWidth() const {
        return semantic_ == Semantic::FractionalWidth;
    }

    bool isFractionalHeight() const {
        return semantic_ == Semantic::FractionalHeight;
    }

    bool isEstimated() const {
        return semantic_ == Semantic::Estimated || semantic_ == Semantic::UniformAcrossSiblings;
    }

    bool isUniformAcrossSiblings() const {
        return semantic_ == Semantic::UniformAcrossSiblings;
    }

    bool operator==(const CollectionLayoutDimension &) const = default;

    private:
    CollectionLayoutDimension(double dimension, Semantic semantic)
        : dimension_(dimension), semantic_(semantic) {}

    double dimension_;
    Semantic semantic_;
};

// NSCollectionLayoutSize.
struct CollectionLayoutSize {
    CollectionLayoutDimension widthDimension;
    CollectionLayoutDimension heightDimension;

    bool operator==(const CollectionLayoutSize &) const = default;
};

} // namespace uiui
