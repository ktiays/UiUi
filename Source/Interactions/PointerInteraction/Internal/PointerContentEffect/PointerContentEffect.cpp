//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Interactions/PointerInteraction/Internal/PointerContentEffect/PointerContentEffect.h"
#include "Source/Animation/ViewAnimation/InProcessAnimationHost.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerArbiter/PointerArbiter.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerEffectPlatterView/PointerEffectPlatterView.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerGeometry.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace uiui::detail {
namespace {
using namespace pointerInteraction;

constexpr double epsilon = std::numeric_limits<double>::epsilon();

// The lens moves with a spring of damping ratio 1 and response 0.12 while it is visible.
constexpr double lensGeometryDampingRatio = 1;
constexpr double lensGeometryResponse = 0.12;
// The presented opacity below which the lens is placed without animation.
constexpr double lensVisibleOpacity = 0.05;

ipr::Transform3D transformFromAffine(const ipr::AffineTransform &t) {
    return ipr::Transform3D::affine(t);
}

// The rotation of the transform between two views, and its scale on each axis.
struct ViewMapping {
    double rotation = 0;
    double scaleX = 1;
    double scaleY = 1;
};

ViewMapping mappingBetweenViews(const View &from, const std::shared_ptr<View> &to) {
    ViewMapping mapping;
    const auto origin = convertPoint(from, {0, 0}, to);
    const auto unitX = convertPoint(from, {1, 0}, to);
    const auto unitY = convertPoint(from, {0, 1}, to);
    if (!origin || !unitX || !unitY) {
        return mapping;
    }
    const double ax = unitX->x - origin->x;
    const double ay = unitX->y - origin->y;
    const double bx = unitY->x - origin->x;
    const double by = unitY->y - origin->y;
    mapping.rotation = std::atan2(ay, ax);
    mapping.scaleX = std::hypot(ax, ay);
    mapping.scaleY = std::hypot(bx, by);
    return mapping;
}
} // namespace

PointerContentEffect::PointerContentEffect(
    const PointerStyle &style,
    const std::shared_ptr<PointerRegion> &region,
    const std::shared_ptr<PointerArbiter> &arbiter
)
    : style_(style), region_(region), arbiter_(arbiter) {
    if (style.type() != PointerStyleType::Effect || !style.pointerEffect()) {
        throw std::invalid_argument("Attempting to create a content effect with an incompatible style");
    }
}

PointerContentEffect::~PointerContentEffect() {
    if (platterView_) {
        platterView_->removeFromSuperview();
    }
}

void PointerContentEffect::setStyle(const PointerStyle &style) {
    if (style == style_) {
        return;
    }
    style_ = style;
    updatePlatterViewForStyle(platterView_.get(), style_);
}

void PointerContentEffect::setStyleAndRegion(
    const PointerStyle &style, const std::shared_ptr<PointerRegion> &region
) {
    setStyle(style);
    region_ = region;
    if (state_ == State::Active) {
        commitPointerStyleToArbiter({});
    }
}

void PointerContentEffect::updatePlatterViewForStyle(
    PointerEffectPlatterView *platter, const PointerStyle &style
) {
    if (!platter || !style.targetedPreview()) {
        return;
    }
    const auto &preview = *style.targetedPreview();
    platter->setTargetedPreview(preview);
    if ((style.options() & pointerStyleOption::TintTakesPointerShape) != 0 && style.pointerShape()) {
        const auto frame = rectCenteredAboutPoint(preview.size(), preview.target().center);
        const auto &shape = *style.pointerShape();
        if (shape.path()) {
            auto path = *shape.path();
            path.applyTransform(1, 0, 0, 1, -frame.origin.x, -frame.origin.y);
            platter->setTintViewShape(PointerShape::shapeWithPath(std::move(path)));
        } else {
            auto rect = shape.rect();
            rect.origin.x -= frame.origin.x;
            rect.origin.y -= frame.origin.y;
            platter->setTintViewShape(PointerShape::shapeWithRoundedRect(rect, shape.cornerRadius()));
        }
    }
    if ((style.options() & pointerStyleOption::TintOverlay) != 0) {
        platter->setTintMode(1);
    } else if ((style.options() & pointerStyleOption::TintUnderlay) != 0) {
        platter->setTintMode(2);
    }
    platter->setUseSoftShadow(style.pointerEffect()->useSoftShadow());
}

void PointerContentEffect::begin() {
    const auto lifetime = shared_from_this();
    const auto previous = state_;
    state_ = State::Active;
    updateFromState(previous, state_);
}

void PointerContentEffect::end(bool willEnterNewRegion) {
    const auto lifetime = shared_from_this();
    const auto previous = state_;
    state_ = willEnterNewRegion ? State::EndingIntoNewRegion : State::Inactive;
    updateFromState(previous, state_);
}

void PointerContentEffect::setPressed(bool pressed, bool animated) {
    if (pressed_ == pressed) {
        return;
    }
    const auto lifetime = shared_from_this();
    pressed_ = pressed;
    if (platterView_) {
        // The platter's press changes only its tint view (not built), in a 0.2 s animation when animated.
        (void)animated;
        platterView_->setPressed(pressed);
    }
    updateFromState(state_, state_);
}

void PointerContentEffect::setLiftProgress(double progress) {
    if (std::abs(progress - liftProgress_) <= epsilon) {
        return;
    }
    liftProgress_ = progress;
    // The lift progress property's presented value follows at once; its presentation change updates the
    // effect.
    if (liftProgressProperty_ != progress) {
        const auto lifetime = shared_from_this();
        liftProgressProperty_ = progress;
        updateFromState(state_, state_);
    }
}

double PointerContentEffect::currentAnimatedLiftProgress() const {
    return pressed_ ? 0 : liftProgressProperty_;
}

void PointerContentEffect::setHoverLocation(ipr::Point location) {
    if (location == hoverLocation_) {
        return;
    }
    const auto lifetime = shared_from_this();
    hoverLocation_ = location;
    updateFromState(state_, state_);
}

void PointerContentEffect::addCompletion(Completion completion) {
    completions_.push_back(std::move(completion));
}

void PointerContentEffect::updateFromState(State from, State to) {
    const auto lifetime = shared_from_this();
    if (to == State::Active && !platterView_) {
        createAndInstallPlatterView();
    }
    const auto platter = platterView_;
    const auto arbiter = arbiter_.lock();
    // The lens's presented opacity before this update decides whether its geometry springs.
    const bool lensWasVisible = arbiter && arbiter->lens().presentedAlpha >= lensVisibleOpacity;
    ++animationCount_;
    const auto &effect = *style_.pointerEffect();
    const auto &settings = effect.settings();
    ipr::AffineTransform transform;
    double tintScale = 1;
    ipr::Point slip;
    if (to == State::Active) {
        if (platter) {
            if (const auto *preview = style_.targetedPreview()) {
                anchorPlatterView(*platter, *preview, false);
            }
        }
        const auto rubberband = settings.plasmaRubberbandFactor;
        const auto center = region_ ? rectCenter(region_->rect()) : ipr::Point{};
        slip = {rubberband.x * (hoverLocation_.x - center.x), rubberband.y * (hoverLocation_.y - center.y)};
        const double progress = currentAnimatedLiftProgress();
        const double scale = 1 - progress + progress * style_.contentScale();
        if ((style_.options() & pointerStyleOption::SystemPointer) != 0) {
            // CGAffineTransformTranslate(CGAffineTransformMakeScale(s, s), slip × lens parallax): the slip is
            // scaled with the content.
            const double parallax = settings.plasmaLensParallaxFactor;
            transform = {scale, 0, 0, scale, slip.x * parallax * scale, slip.y * parallax * scale};
        } else {
            ipr::Point offset;
            if (!style_.pointerMergesWithContent() && style_.pointerShape() &&
                initialEffectPlatterPosition_) {
                const auto shapeCenter = rectCenter(style_.pointerShape()->bounds());
                offset = {
                    shapeCenter.x - initialEffectPlatterPosition_->x,
                    shapeCenter.y - initialEffectPlatterPosition_->y
                };
            }
            // A scale about the shape's offset from the platter: translate(-o) · scale(s) · translate(o).
            transform = {scale, 0, 0, scale, offset.x - offset.x * scale, offset.y - offset.y * scale};
        }
        tintScale = (style_.options() & pointerStyleOption::TintScalesInversely) != 0 ? 1 / scale : 1;
    }
    platterTransform_ = transform;
    tintViewScale_ = tintScale;
    slip_ = slip;
    const std::weak_ptr<PointerContentEffect> weak = weak_from_this();
    const auto finished = [weak](bool) {
        if (const auto strong = weak.lock()) {
            strong->animationDidFinish();
        }
    };
    const auto entrance = entranceAnimator_;
    const auto exit = exitAnimator_;
    animateUsingSpringBehavior(
        {settings.scaleUpAnimationDampingRatio, settings.scaleUpAnimationResponse},
        false,
        [&] {
            ++animationCount_;
            if (platter) {
                platter->setTransform(transformFromAffine(transform));
                platter->setTintViewScale(tintScale);
            }
            if (from != to) {
                if (to == State::Active) {
                    if (exit) {
                        exit->performAllCompletions(false);
                    }
                    if (entrance) {
                        entrance->performAllAnimations();
                    }
                } else {
                    if (entrance) {
                        entrance->performAllCompletions(false);
                    }
                    if (exit) {
                        exit->performAllAnimations();
                    }
                }
            }
        },
        finished
    );
    animateUsingSpringBehavior(
        {settings.dampedAnimationDampingRatio, settings.dampedAnimationResponse},
        false,
        [&] {
            ++animationCount_;
            updateDampedValues(to);
        },
        finished
    );
    if ((style_.options() & pointerStyleOption::Lens) != 0 && arbiter) {
        arbiter->lens().animatesGeometry = lensWasVisible;
        updateLensGeometry(to, slip);
    }
    if (arbiter) {
        arbiter->lensDidChange();
    }
    const auto completion = [weak] {
        if (const auto strong = weak.lock()) {
            strong->animationDidFinish();
        }
    };
    const auto reference = region_ ? region_->referenceView() : nullptr;
    if (reference && PointerArbiter::arbiterForView(*reference) && from != State::Active &&
        to == State::Active) {
        commitPointerStyleToArbiter(completion);
        return;
    }
    if (from != State::Active || to == State::Active || !arbiter) {
        completion();
    } else {
        arbiter->exitRegion(region_, to == State::Inactive, completion);
    }
}

void PointerContentEffect::animationDidFinish() {
    const auto lifetime = shared_from_this();
    --animationCount_;
    if (animationCount_ != 0) {
        return;
    }
    if (state_ == State::Active) {
        if (entranceAnimator_) {
            entranceAnimator_->performAllCompletions(true);
        }
        return;
    }
    if (exitAnimator_) {
        exitAnimator_->performAllCompletions(true);
    }
    tearDownPlatterView();
    const auto completions = completions_;
    for (const auto &completion : completions) {
        completion(*this);
    }
}

void PointerContentEffect::updateDampedValues(State to) {
    const auto arbiter = arbiter_.lock();
    double shadowAlpha = 0;
    if (to != State::Active) {
        if (arbiter) {
            arbiter->lens().alpha = 0;
        }
    } else {
        if ((style_.options() & pointerStyleOption::Shadow) != 0) {
            shadowAlpha = liftProgress_;
        }
        if ((style_.options() & pointerStyleOption::Lens) != 0 && arbiter) {
            arbiter->lens().alpha = 1;
            if (const auto *preview = style_.targetedPreview()) {
                if (const auto view = preview->view()) {
                    arbiter->lens().tintColor = view->tintColor();
                }
            }
        }
    }
    const auto &settings = style_.pointerEffect()->settings();
    if (arbiter) {
        arbiter->lens().alphaDampingRatio = settings.dampedAnimationDampingRatio;
        arbiter->lens().alphaResponse = settings.dampedAnimationResponse;
    }
    if (platterView_) {
        // A preview view of resolved background glass (_isResolvedBackgroundGlass) shows no shadow; UiUi does
        // not resolve it.
        platterView_->setShadowAlpha(shadowAlpha);
        platterView_->setTintDisabled(to != State::Active);
    }
}

void PointerContentEffect::updateLensGeometry(State to, ipr::Point slip) {
    const auto arbiter = arbiter_.lock();
    const auto *preview = style_.targetedPreview();
    if (!arbiter || !preview || !style_.pointerShape()) {
        return;
    }
    const auto container = preview->container();
    const auto window = arbiter->rootView();
    if (!container || !window) {
        return;
    }
    auto &lens = arbiter->lens();
    const auto &shape = *style_.pointerShape();
    const auto rect = convertRect(*container, shape.rect(), window).value_or(ipr::Rect{});
    auto center = rectCenter(rect);
    double scale = 1;
    if (to == State::Active) {
        const auto mapping = mappingBetweenViews(*container, window);
        const double cosine = std::cos(mapping.rotation);
        const double sine = std::sin(mapping.rotation);
        const ipr::Point rotated{slip.x * cosine - slip.y * sine, slip.x * sine + slip.y * cosine};
        double radius = shape.effectiveCornerRadius();
        if (!rectIsEmpty(rect)) {
            const double factor = std::max(mapping.scaleX, mapping.scaleY);
            radius = std::max(std::min(radius * factor, std::min(rect.size.width, rect.size.height)), 0.0);
        }
        center = {center.x + rotated.x, center.y + rotated.y};
        lens.size = rect.size;
        lens.cornerRadius = radius;
        const double progress = currentAnimatedLiftProgress();
        scale = progress + (1 - progress) * (1 / style_.contentScale());
    }
    lens.center = center;
    lens.scale = scale;
}

void PointerContentEffect::commitPointerStyleToArbiter(const std::function<void()> &completion) {
    if ((style_.options() & pointerStyleOption::SkipsArbiter) != 0) {
        if (completion) {
            completion();
        }
        return;
    }
    if (const auto arbiter = arbiter_.lock()) {
        arbiter->applyStyle(style_, region_, completion);
    } else if (completion) {
        completion();
    }
}

void PointerContentEffect::createAndInstallPlatterView() {
    const auto *previewPointer = style_.targetedPreview();
    if (!previewPointer) {
        return;
    }
    const auto preview = *previewPointer;
    auto platter = std::make_shared<PointerEffectPlatterView>(preview);
    platter->setUp();
    const auto container = preview.container();
    const auto view = preview.view();
    if (!view || !preview.sourceViewIsInViewHierarchy()) {
        if (container) {
            container->addSubview(platter);
        }
        platter->setCenter(preview.target().center);
        initialEffectPlatterPosition_ = platter->center();
    } else {
        const auto reference = positionReferenceViewForPreview(preview);
        if (container) {
            if (reference) {
                const auto siblings = container->subviews();
                const auto it = std::find(siblings.begin(), siblings.end(), reference);
                const size_t index =
                    it == siblings.end() ? siblings.size() : static_cast<size_t>(it - siblings.begin()) + 1;
                container->insertSubview(platter, index);
            } else {
                container->addSubview(platter);
            }
        }
        // The z-position match property and the subtree, sublayer and bounds observations that keep the
        // platter ordered and sized have no UiUi counterpart.
        initialEffectPlatterPosition_.reset();
        anchorPlatterView(*platter, preview, false);
    }
    updatePlatterViewForStyle(platter.get(), style_);
    platter->setPressed(pressed_);
    platterView_ = platter;
}

void PointerContentEffect::tearDownPlatterView() {
    if (platterView_) {
        platterView_->removeFromSuperview();
    }
    platterView_.reset();
}

std::shared_ptr<View>
PointerContentEffect::positionReferenceViewForPreview(const TargetedPreview &preview) const {
    if (!preview.sourceViewIsInViewHierarchy()) {
        return nullptr;
    }
    const auto container = preview.container();
    for (auto view = preview.view(); view; view = view->superview()) {
        if (view->superview() == container) {
            return view;
        }
    }
    return nullptr;
}

void PointerContentEffect::anchorPlatterView(
    PointerEffectPlatterView &platter, const TargetedPreview &preview, bool updateBounds
) {
    const auto view = preview.view();
    const auto container = preview.container();
    if (!view || !container) {
        return;
    }
    const auto size = preview.size();
    ipr::Point center;
    if (preview.hasCustomTarget()) {
        center = container->convertPointToView(preview.target().center, view).value_or(ipr::Point{});
    } else if (const auto &path = preview.parameters().visiblePath) {
        center = rectCenter(path->boundingBox().value_or(ipr::Rect{}));
    } else {
        center = rectCenter(view->bounds());
    }
    (void)updateBounds;
    // The match-move places the platter on the view: its position is the view's point in the platter's
    // superview.
    const auto superview = platter.superview();
    const auto position = convertPoint(*view, center, superview ? superview : container);
    if (!position) {
        return;
    }
    platter.setBounds({0, 0, size.width, size.height});
    platter.setCenter(*position);
    if (!initialEffectPlatterPosition_) {
        // The initial position is the view's point in the target container.
        if (const auto initial = convertPoint(*view, center, container)) {
            initialEffectPlatterPosition_ = *initial;
        }
    }
}

} // namespace uiui::detail
