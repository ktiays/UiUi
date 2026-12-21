//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Animation/ViewAnimation/ViewAnimation.h"
#include "UiUi/Colors/Color.h"
#include "UiUi/Events/PointerEvent.h"
#include "UiUi/Events/Responder.h"
#include "UiUi/Events/InputEvents.h"
#include "Scene/Layer.h"
#include "UiUi/Views/View/MultiLayer.h"
#include "UiUi/Views/View/EdgeInsets.h"
#include "UiUi/Views/View/CornerMask.h"
#include "UiUi/Traits/TraitCollection.h"
#include "UiUi/VisualEffects/VibrancyEffect.h"
#include <memory>
#include <optional>
#include <vector>

namespace ipr {
class VibrantColorMatrixFilter;
} // namespace ipr

namespace uiui {

class GestureRecognizer;
class EventDispatcher;
class Interaction;
class ViewController;
class WindowScene;

// How a view's content relates to the layout direction, as UISemanticContentAttribute. Playback
// and Spatial content, and ForceLeftToRight, keep a left-to-right arrangement.
enum class SemanticContentAttribute { Unspecified, Playback, Spatial, ForceLeftToRight, ForceRightToLeft };

// A resolved horizontal direction, as UIUserInterfaceLayoutDirection.
enum class UserInterfaceLayoutDirection { LeftToRight, RightToLeft };

// Construct with shared ownership and serialize operations on the UI thread.
class View : public Responder {
    public:
    std::shared_ptr<View> shared_from_this() {
        return std::static_pointer_cast<View>(Responder::shared_from_this());
    }

    std::shared_ptr<const View> shared_from_this() const {
        return std::static_pointer_cast<const View>(Responder::shared_from_this());
    }

    std::weak_ptr<View> weak_from_this() {
        return std::static_pointer_cast<View>(Responder::weak_from_this().lock());
    }

    std::weak_ptr<const View> weak_from_this() const {
        return std::static_pointer_cast<const View>(Responder::weak_from_this().lock());
    }

    std::shared_ptr<Responder> nextResponder() const override;

    std::shared_ptr<Window> window() const override;

    bool isMultipleTouchEnabled() const {
        return multipleTouchEnabled_;
    }

    void setMultipleTouchEnabled(bool enabled) {
        multipleTouchEnabled_ = enabled;
    }

    bool isExclusiveTouch() const {
        return exclusiveTouch_;
    }

    // A touch that begins on an exclusive-touch view while no other touch is in the window makes the view
    // the window's exclusive-touch view until every touch of the window ends: meanwhile a touch that begins
    // elsewhere in the window reaches no view, and only recognizers on the exclusive-touch view and its
    // ancestors receive touches. A touch that begins on it while another touch is in the window reaches no
    // view.
    void setExclusiveTouch(bool exclusiveTouch) {
        exclusiveTouch_ = exclusiveTouch;
    }

    virtual bool appliesExclusiveTouchToSubviewTree() const {
        return false;
    }

    // The view or an ancestor applies exclusive touch to its subview tree and is exclusive-touch.
    bool isInExclusiveTouchSubviewTree() const;

    // The view is exclusive-touch or in an exclusive-touch subview tree.
    bool shouldApplyExclusiveTouch() const;

    void touchesBegan(const Touches &touches, const Event &event) override;

    void touchesMoved(const Touches &touches, const Event &event) override;

    void touchesEnded(const Touches &touches, const Event &event) override;

    void touchesCancelled(const Touches &touches, const Event &event) override;

    // Only supported View setters inside this explicit scope become animations.
    // Values outside the scope always change immediately. See ViewAnimation.md.
    static ViewAnimation animate(
        double duration, const std::function<void()> &animations, ViewAnimation::Completion completion = {}
    );

    static ViewAnimation animate(
        double duration,
        double delay,
        AnimationOptions options,
        const std::function<void()> &animations,
        ViewAnimation::Completion completion = {}
    );

    static ViewAnimation animate(
        double duration,
        double delay,
        double dampingRatio,
        double initialSpringVelocity,
        AnimationOptions options,
        const std::function<void()> &animations,
        ViewAnimation::Completion completion = {}
    );

    static ViewAnimation animateSpring(
        double springDuration,
        double bounce,
        double initialSpringVelocity,
        double delay,
        AnimationOptions options,
        const std::function<void()> &animations,
        ViewAnimation::Completion completion = {}
    );

    static void performWithoutAnimation(const std::function<void()> &changes);

    View();

    virtual ~View();

    View(const View &) = delete;

    View &operator=(const View &) = delete;

    std::shared_ptr<ipr::Layer> layer() const {
        return layer_;
    }

    // The complete backing composition; layer() always retains its original identity.
    std::shared_ptr<ipr::Layer> outermostLayer() const;

    std::vector<std::shared_ptr<ipr::Layer>> allSublayers() const;

    std::vector<std::shared_ptr<View>> allSubviews() const;

    void addPrivateSubview(std::shared_ptr<View> view);

    // Index in the outermost layer's children, including the original layer slot.
    void insertPrivateSubview(std::shared_ptr<View> view, size_t index);

    std::shared_ptr<MultiLayerAssertion> takeMultiLayerAssertion();

    void addMultiLayerObserver(const std::shared_ptr<MultiLayerObserver> &observer);

    void removeMultiLayerObserver(const std::shared_ptr<MultiLayerObserver> &observer);

    // Also useful after removing manually installed outer-layer effects.
    void unwrapMultiLayerIfPossible();

    std::shared_ptr<View> superview() const {
        return superview_.lock();
    }

    std::vector<std::shared_ptr<View>> subviews() const {
        return subviews_;
    }

    void addSubview(std::shared_ptr<View> view);

    void insertSubview(std::shared_ptr<View> view, size_t index);

    void removeFromSuperview();

    bool isDescendantOfView(const std::shared_ptr<View> &view) const;

    std::shared_ptr<View> mask() const;

    // The view whose alpha masks this view's content and subviews. The mask view is added as a subview, so
    // it is taken from its superview, or from the view it masked, and its superview becomes this view; its
    // layer then becomes this view's outermost layer's mask, which takes it out of the subviews. Its frame
    // is in this view's bounds coordinates. The previous mask view, while its layer is still the mask, is
    // removed from its superview. nullptr removes the mask. Setting the mask view as a subview of this
    // view while it is the mask throws, as UIKit's assertion does.
    void setMask(std::shared_ptr<View> mask);

    uint64_t attachmentRevision() const {
        return attachmentRevision_;
    }

    ipr::Rect bounds() const {
        return layer_->bounds();
    }

    virtual void setBounds(ipr::Rect bounds);

    virtual void setFrame(ipr::Rect frame);

    ipr::Point center() const {
        return outermostLayer()->position();
    }

    void setCenter(ipr::Point center);

    double alpha() const {
        return outermostLayer()->opacity();
    }

    void setAlpha(double alpha);

    ipr::Transform3D transform() const {
        return interactionBaseTransform_.value_or(outermostLayer()->transform());
    }

    void setTransform(ipr::Transform3D transform);

    bool clipsToBounds() const {
        return layer_->clipToBounds();
    }

    void setClipsToBounds(bool clips) {
        layer_->setClipToBounds(clips);
    }

    bool isHidden() const {
        return !outermostLayer()->compositesInParent();
    }

    virtual void setHidden(bool hidden);

    bool isUserInteractionEnabled() const {
        return userInteractionEnabled_;
    }

    void setUserInteractionEnabled(bool enabled) {
        userInteractionEnabled_ = enabled;
    }

    // The color set by setBackgroundColor, clear by default. A dynamic color is resolved with
    // the view's trait collection, again whenever the traits change.
    const Color &backgroundColor() const {
        return backgroundColor_;
    }

    void setBackgroundColor(Color color);

    // UIView.tintColor: the view's own tint, else the one it inherits from its superview, else the default
    // tint. tintAdjustmentMode is not modeled, so the tint is never dimmed.
    Color tintColor() const;

    void setTintColor(std::optional<Color> color);

    // Whether the view has its own tint.
    bool definesTintColor() const {
        return interactionTintColor_.has_value();
    }

    // The traits this view resolves colors with, as UIView.traitCollection: its superview's (a window's
    // come from its scene), with its view controller's and then its own overrides applied. A new view
    // starts with the current fallback environment's traits; a detached view keeps the traits it last
    // inherited.
    const TraitCollection &traitCollection() const {
        return traitCollection_;
    }

    // Traits that replace the inherited ones for this view and its subviews, as
    // UIView.traitOverrides. Unspecified traits are inherited.
    const TraitCollection &traitOverrides() const {
        return traitOverrides_;
    }

    void setTraitOverrides(TraitCollection overrides);

    // The smallest and largest preferred content size category this view and its subviews see, as
    // UIView.minimumContentSizeCategory and maximumContentSizeCategory. Unspecified sets no limit. A
    // minimum above the maximum is lowered to the maximum.
    ContentSizeCategory minimumContentSizeCategory() const {
        return minimumContentSizeCategory_;
    }

    void setMinimumContentSizeCategory(ContentSizeCategory category);

    ContentSizeCategory maximumContentSizeCategory() const {
        return maximumContentSizeCategory_;
    }

    void setMaximumContentSizeCategory(ContentSizeCategory category);

    UserInterfaceStyle overrideUserInterfaceStyle() const {
        return traitOverrides_.userInterfaceStyle;
    }

    // The preferred treatment.
    MonochromaticTreatment monochromaticTreatment() const;

    // Sets the preferred treatment, suppressed when it is set from none, so that a later
    // setEnableMonochromaticTreatment(true) turns it on.
    void setMonochromaticTreatment(MonochromaticTreatment treatment);

    bool enableMonochromaticTreatment() const;

    void setEnableMonochromaticTreatment(bool enable);

    MonochromaticTreatment preferredMonochromaticTreatment() const;

    void setPreferredMonochromaticTreatment(MonochromaticTreatment treatment);

    bool suppressMonochromaticTreatment() const;

    void setSuppressMonochromaticTreatment(bool suppress);

    // A treatment is stored, not suppressed, and the view supports it.
    bool shouldRenderWithMonochromatic() const;

    // For the vibrant color matrix treatment, the vibrancy effect its labels and images apply, none
    // without the Vibrant vibrancy.
    std::optional<VibrancyEffect> monochromaticContentEffect() const;

    // Applies the stored inputs again, after what the view supports may have changed.
    void reevaluateSupportedMonochromaticTreatment();

    bool shouldAdaptToMaterials() const {
        return shouldAdaptToMaterials_;
    }

    void setShouldAdaptToMaterials(bool adapts) {
        shouldAdaptToMaterials_ = adapts;
    }

    const std::vector<VibrancyEffect> &contentEffects() const {
        return contentEffects_;
    }

    void setContentEffects(std::vector<VibrancyEffect> effects);

    std::optional<Color> contentEffectTintColor() const;

    // Whether descendant labels inside this view's subtree render their text in `tintColor` instead of
    // `textColor`.
    bool textShouldRenderWithTintColor() const {
        return textShouldRenderWithTintColor_;
    }

    void setTextShouldRenderWithTintColor(bool renders);

    virtual bool stopsVisualEffectSubviewTintPropagation() const {
        return false;
    }

    void setOverrideUserInterfaceStyle(UserInterfaceStyle style);

    // As UIView.semanticContentAttribute. It applies to this view only: subviews keep their own
    // attribute and resolve against the inherited layout direction trait. Views that lay out
    // directional content in subviews override the setter to pass it on, as UIKit's controls do.
    SemanticContentAttribute semanticContentAttribute() const {
        return semanticContentAttribute_;
    }

    virtual void setSemanticContentAttribute(SemanticContentAttribute attribute);

    // Whether the backing layer mirrors this view's own space, its content and its subviews, horizontally
    // across the middle of its bounds. A collection view whose layout mirrors for right to left sets it on
    // itself and on its cells, so the cells read unmirrored at mirrored positions.
    bool flipsHorizontalAxis() const;

    virtual void setFlipsHorizontalAxis(bool flips);

    // Whether the view's own space appears mirrored on screen: an odd number of it and its ancestors flip
    // their horizontal axis.
    bool isRenderedHorizontallyFlipped() const;

    // The view controller of this view or of its nearest ancestor that has one.
    std::shared_ptr<ViewController> viewControllerForAncestor() const;

    // The status bar's scroll to top reaching a view its window registered
    // (-_scrollToTopFromTouchAtScreenLocation:resultHandler:, which UIKit sends to any registered
    // view). Returns whether the view handled it; a plain view does not.
    virtual bool scrollToTopFromTouchAtScreenLocation(ipr::Point location);

    // The direction this view lays out its content in: its semantic content attribute resolved against its
    // layout direction trait.
    UserInterfaceLayoutDirection effectiveUserInterfaceLayoutDirection() const;

    static UserInterfaceLayoutDirection userInterfaceLayoutDirection(
        SemanticContentAttribute attribute, TraitEnvironmentLayoutDirection layoutDirection
    );

    // UIView's cached view flag. A new view takes it from
    // the application's direction; -setSemanticContentAttribute: and every trait change set it from the
    // effective direction.
    bool shouldReverseLayoutDirection() const {
        return shouldReverseLayoutDirection_;
    }

    // Conversion supports invertible 2D affine backing-layer transforms.
    // Disconnected trees, singular transforms and 3D transforms return no value.
    // As UIView's convertPoint:toView:, it uses each view's model transform, without the transforms
    // its interactions contribute (Flex); hit testing and touch locations use it.
    std::optional<ipr::Point> convertPointToView(ipr::Point point, const std::shared_ptr<View> &view) const;

    // convertPointToView through each view's drawn transform: its model transform followed by the
    // transforms its interactions contribute, which is the transform its outermost IPR layer holds
    // and draws. For geometry that follows what is drawn (glass shapes, portals, Flex's own position
    // sample). UIKit reads such geometry from presentation layers that carry Flex's presentation
    // modifier; UiUi and IPR have neither.
    std::optional<ipr::Point>
    convertDrawnPointToView(ipr::Point point, const std::shared_ptr<View> &view) const;

    virtual bool pointInside(ipr::Point point) const;

    virtual std::shared_ptr<View> hitTest(ipr::Point point);

    std::optional<ipr::Point> convertPointToSuperview(ipr::Point point) const;

    std::optional<ipr::Point> convertPointFromSuperview(ipr::Point point) const;
    // Return true to consume the event; false continues along the captured parent chain.
    virtual bool handlePointerEvent(const PointerEvent &event);

    bool handleKeyEvent(const KeyEvent &event) override;

    void addGestureRecognizer(std::shared_ptr<GestureRecognizer> recognizer);

    void removeGestureRecognizer(const std::shared_ptr<GestureRecognizer> &recognizer);

    std::vector<std::shared_ptr<GestureRecognizer>> gestureRecognizers() const {
        return gestures_;
    }

    // Asked before any recognizer that receives a touch hit-tested to this view begins, whichever
    // view the recognizer is attached to, provided the recognizer cancels touches in its view.
    // Returning false fails the recognizer.
    virtual bool gestureRecognizerShouldBegin(const GestureRecognizer &gestureRecognizer);

    virtual std::shared_ptr<View> parentGestureRecognizerContainer() const;

    std::vector<std::shared_ptr<View>> childGestureRecognizerContainers() const;

    // 1 when this container is deeper than `other`, -1 when it is shallower, 0 when they are equal or
    // unordered.
    int compareGestureRecognizerContainer(const View &other) const;

    void addInteraction(std::shared_ptr<Interaction> interaction);

    void removeInteraction(const std::shared_ptr<Interaction> &interaction);

    void setInteractions(std::vector<std::shared_ptr<Interaction>> interactions);

    std::vector<std::shared_ptr<Interaction>> interactions() const {
        return interactions_;
    }

    void setNeedsAnimationUpdate();

    bool hasPendingAnimations() const;

    void updateAnimations(double timestamp);

    bool needsLayout() const {
        return needsLayout_;
    }

    void setNeedsLayout();

    void layoutIfNeeded();

    EdgeInsets safeAreaInsets() const;

    virtual void safeAreaInsetsDidChange();

    double containerConcentricRadiusForCorner(CornerMask corner) const;

    // The effective layout margins, as UIView's layoutMargins: the margins set on the view (8 on
    // each edge unless set, 0 for a view controller's root view, which also takes the controller's
    // system minimum margins), plus the view's safe area on the edges that inset from it, and at
    // least the superview's margins reaching into the view when it preserves them.
    EdgeInsets layoutMargins() const;

    void setLayoutMargins(EdgeInsets margins);

    // The effective margins by leading and trailing edge. UiUi lays out left to right.
    DirectionalEdgeInsets directionalLayoutMargins() const;

    void setDirectionalLayoutMargins(DirectionalEdgeInsets margins);

    bool preservesSuperviewLayoutMargins() const {
        return preservesSuperviewLayoutMargins_;
    }

    void setPreservesSuperviewLayoutMargins(bool preserves);

    // Whether the safe area adds to the margins; true by default.
    bool insetsLayoutMarginsFromSafeArea() const {
        return insetsLayoutMarginsFromSafeArea_;
    }

    void setInsetsLayoutMarginsFromSafeArea(bool insets);

    // Whether the horizontal margins widen to keep lines of body text readable.
    bool layoutMarginsFollowReadableWidth() const {
        return layoutMarginsFollowReadableWidth_;
    }

    void setLayoutMarginsFollowReadableWidth(bool follows);

    // The frame of readableContentGuide in the view's bounds: the margins' area, narrowed to the
    // readable width of the body font and centered in it.
    ipr::Rect readableContentFrame() const;

    // Called when the effective layout margins change, before the view lays out again.
    virtual void layoutMarginsDidChange();

    protected:
    // The edges of this view's safe area its subviews inherit; all of them by default. A subclass
    // whose answer changes calls invalidateLayoutEnvironment().
    virtual ScreenEdge edgesPropagatingSafeAreaInsetsToSubviews() const;

    // Edges on which subviews take this view's margins even when they do not preserve them, as
    // _edgesRequiringLayoutMarginPropagationToSubviews; none by default. A subclass whose answer
    // changes calls invalidateLayoutEnvironment().
    virtual ScreenEdge edgesRequiringLayoutMarginPropagationToSubviews() const;

    // Tells the next layout pass that an input of this view's safe area or margins, or of what it
    // passes to its subviews, changed outside the inputs View observes itself.
    void invalidateLayoutEnvironment();

    public:
    virtual ipr::Size sizeThatFits(ipr::Size availableSize) const;

    protected:
    virtual void layoutSubviews();

    // Called when the trait collection changes, after the view's background is resolved again
    // and before its subviews receive their changes. Override to resolve the dynamic colors a
    // view applies to its own layers or content.
    virtual void traitCollectionDidChange(const TraitCollection &previous);

    virtual void tintColorDidChange();

    virtual void didMoveToWindow();

    virtual void
    didMoveFromWindow(const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow);

    virtual bool advanceAnimations(double timestamp);

    virtual void outermostLayerDidChange();

    // Sent when the supported treatment changes. UIView does nothing; UILabel and UIImageView update their
    // content.
    virtual void monochromaticTreatmentStateDidChange();

    virtual MonochromaticTreatment supportedTreatmentForTreatment(MonochromaticTreatment treatment) const;

    // Whether the vibrant color matrix treatment filters the view's own layer. UILabel and UIImageView
    // answer false and apply monochromaticContentEffect to their content instead.
    virtual bool autoApplyMonochromaticVCM() const;

    // Override for effects that manage their own local geometry or clipping.
    virtual void updatePrivateSubviewGeometry(ipr::Rect bounds);

    virtual void updatePrivateSubviewClipping(const std::shared_ptr<ipr::Layer> &source);

    // Whether a change of `property` inside an animation scope animates. Every property but the layer's
    // contents does; a view whose images crossfade answers true for Contents too, as UISegmentLabel,
    // UIButtonLabel and UITabBarButtonLabel do.
    virtual bool shouldAnimateProperty(AnimatableProperty property) const;

    // Sets the backing layer's contents, as assigning CALayer.contents. Inside an animation scope
    // a view that animates its contents crossfades from the displayed image to `contents` over the
    // scope's duration and curve.
    void setLayerContents(std::shared_ptr<ipr::LayerContent> contents);

    virtual void ancestorVisualEffectTintModeDidChange();

    private:
    bool textShouldRenderWithTintColor_ = false;
    friend class detail::ViewAnimationState;
    std::vector<std::shared_ptr<detail::ViewAnimationState>> propertyAnimations_;

    friend class ViewController;
    friend class Interaction;
    friend class WindowScene;
    friend class EventDispatcher;

    // The dispatcher that serves this view as its root (set by EventDispatcher::create and by a Window's
    // dispatcher).
    std::weak_ptr<EventDispatcher> eventDispatcher_;

    // The topmost ancestor when it is a Window or an event dispatcher serves it: the window, in the sense of
    // didMoveFromWindow.
    std::shared_ptr<View> eventWindow() const;

    void privateWillMoveToWindow(const std::shared_ptr<View> &newWindow);

    void willMoveToWindowWithAncestorView(
        const std::shared_ptr<View> &newWindow, const std::shared_ptr<View> &ancestorView
    );

    // Sends privateWillMoveToWindow or willMoveToWindowWithAncestorView (addition) to the view and its
    // subviews, as -_makeSubtreePerformSelector:withObject:withObject:copySublayers: does.
    void subtreeWillMoveToWindow(
        const std::shared_ptr<View> &newWindow, const std::shared_ptr<View> &ancestorView
    );

    // Sends didMoveFromWindow to the view and its subviews.
    void
    subtreeDidMoveFromWindow(const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow);
    std::vector<std::shared_ptr<Interaction>> interactions_;
    std::optional<ipr::Transform3D> interactionBaseTransform_;
    std::vector<std::pair<std::weak_ptr<Interaction>, ipr::Transform3D>> interactionTransforms_;

    void updateInteractionTransform(
        const std::shared_ptr<Interaction> &interaction, std::optional<ipr::Transform3D> transform
    );

    void applyInteractionTransforms();

    friend class MultiLayerAssertion;

    void ensureMultiLayer();

    void synchronizeBacking(bool clientBoundsChanged = false);

    void notifyOutermostLayerChange();

    void attachSubview(std::shared_ptr<View> view, bool isPrivate, size_t index);

    void releaseMultiLayerAssertion();

    void removePrivateSubviewClipping(const std::shared_ptr<ipr::Layer> &source);

    void applyMonochromaticInputs(MonochromaticTreatment preferred, bool suppress);

    // The stored treatment's apply step.
    void applyMonochromaticData();

    // Tears down the stored monochromatic treatment.
    void removeMonochromaticData();

    void updateContentEffects();

    // Re-applies the effects whose values depend on the traits after a trait change.
    void updateMonochromaticTraits(const TraitCollection &previous);

    struct MonochromaticData {
        MonochromaticTreatment preferred = MonochromaticTreatment::None;
        bool suppress = false;
        MonochromaticTreatment supported = MonochromaticTreatment::None;
    };

    std::optional<MonochromaticData> monochromaticData_;
    std::shared_ptr<ipr::VibrantColorMatrixFilter> monochromaticVCMFilter_;
    std::vector<VibrancyEffect> contentEffects_;
    std::shared_ptr<ipr::VibrantColorMatrixFilter> contentEffectFilter_;
    std::shared_ptr<MultiLayerAssertion> contentEffectsAssertion_;
    bool shouldAdaptToMaterials_ = true;

    std::shared_ptr<MultiLayer> multiLayer_;
    std::vector<std::shared_ptr<View>> privateSubviews_;
    std::vector<std::weak_ptr<MultiLayerObserver>> multiLayerObservers_;
    size_t multiLayerAssertions_ = 0;
    bool updatingBacking_ = false;
    ipr::Rect observedOuterBounds_;

    std::weak_ptr<ViewController> controller_;
    bool multipleTouchEnabled_ = false;
    bool exclusiveTouch_ = false;

    // Resolves the inherited traits again and propagates a change through the subtree.
    void updateTraitCollection();

    // Stores the view's new traits and runs its own trait change callbacks.
    void applyTraitCollection(const TraitCollection &traits);

    ContentSizeCategory limitedContentSizeCategoryWithBaseValue(ContentSizeCategory base) const;

    TraitCollection inheritedTraitCollection_;
    TraitCollection traitOverrides_;
    TraitCollection traitCollection_;
    SemanticContentAttribute semanticContentAttribute_ = SemanticContentAttribute::Unspecified;
    ContentSizeCategory minimumContentSizeCategory_ = ContentSizeCategory::Unspecified;
    ContentSizeCategory maximumContentSizeCategory_ = ContentSizeCategory::Unspecified;
    bool shouldReverseLayoutDirection_ = false;
    Color backgroundColor_;

    Color normalInheritedTintColor() const;

    Color ancestorTintColor() const;

    void dispatchTintColorVisitor();

    void updateTintColorAfterMove(const Color &previous);

    void visitTintColorChange(bool original);

    // The tint set on this view.
    std::optional<Color> interactionTintColor_;

    void notifyWindowChange();

    std::weak_ptr<Window> notifiedWindow_;
    bool notifiedWindowAttached_ = false;
    bool animationPending_ = false;
    std::vector<std::shared_ptr<GestureRecognizer>> gestures_;

    void removeAllGestureRecognizers();
    std::shared_ptr<ipr::Layer> layer_;
    std::weak_ptr<View> superview_;
    std::vector<std::shared_ptr<View>> subviews_;

    std::weak_ptr<View> maskView_;

    // The mask view while its superview is this view. UIKit's layer retains its view, and the masked layer
    // retains its mask layer; IPR layers retain no view, so the masked view retains its mask view instead.
    // Released when the mask view leaves this view.
    std::shared_ptr<View> retainedMaskView_;

    // a mask is being set.
    bool settingMask_ = false;

    // this view is the mask of
    // its superview's MultiLayer, whose space starts at zero instead of at the superview's bounds origin.
    bool isMaskingIntermediateLayer_ = false;

    ipr::Point intermediateLayerMaskFrameOrigin_;

    // Places this mask view's outermost layer so that its frame origin is intermediateLayerMaskFrameOrigin_
    // in its superview's bounds coordinates: in the superview's MultiLayer space while masking it, in the
    // superview's own layer space otherwise. It sets the position directly, so a transformed mask view
    // keeps its transform.
    void applyIntermediateLayerMaskFrameOrigin();

    // The frame origin of this view's outermost layer in its superlayer's space, from its position,
    // anchor point and bounds size.
    ipr::Point outermostLayerFrameOrigin() const;
    ipr::Rect observedBounds_;
    uint64_t attachmentRevision_ = 0;
    bool userInteractionEnabled_ = true;
    bool needsLayout_ = true;
    bool layingOut_ = false;
    EdgeInsets observedSafeAreaInsets_;
    // safeAreaInsets with the superview's value already known; nullptr computes it.
    EdgeInsets safeAreaInsets(const EdgeInsets *superviewInsets) const;

    // A swiping cell continues to lay out its contents within the insets of its resting frame.
    virtual ipr::Point centerForLayoutInsets() const {
        return center();
    }

    // layoutIfNeeded for a subview during its superview's pass, which has the superview's safe area.
    void layoutIfNeeded(const EdgeInsets *superviewInsets);
    // Margins set on each edge; unset edges take the default (_rawLayoutMargins).
    std::optional<double> rawMargins_[4];
    EdgeInsets observedLayoutMargins_;
    bool preservesSuperviewLayoutMargins_ = false;
    bool insetsLayoutMarginsFromSafeArea_ = true;
    bool layoutMarginsFollowReadableWidth_ = false;

    EdgeInsets computeLayoutMargins(
        unsigned safeEdges, const EdgeInsets *safe = nullptr, const EdgeInsets *inherited = nullptr
    ) const;

    // The horizontal readable insets.
    std::pair<double, double> readableHorizontalInsets(EdgeInsets safe, EdgeInsets resolved) const;

    // Whether the margins may depend on the superview's, so each layout pass checks them.
    bool dependsOnSuperviewMargins() const;

    // Layout invalidation. A pass visits a subview only when it or a descendant needs layout, an input
    // of its own safe area or margins changed, or the environment its superview passes on changed
    // since it last consumed it.
    bool subtreeNeedsLayout_ = false;
    bool environmentNeedsUpdate_ = true;
    // A trait update not yet propagated through the subtree: one a destructor could not run (a
    // released controller's view), or one a throwing traitCollectionDidChange interrupted. The next
    // layout visit runs it, so traitCollectionDidChange never runs inside a destructor.
    bool traitCollectionNeedsUpdate_ = false;
    // Set while a pass visits this view's subviews: before that, the pass still reaches any
    // subview invalidated by this view's own layout.
    bool visitingSubviews_ = false;
    // Bumped when what the subviews inherit changes: this view's safe area as passed on, its
    // bounds and its propagation policies; and for margins, the margins it passes on.
    uint64_t childSafeAreaEnvironmentVersion_ = 1;
    uint64_t childMarginsEnvironmentVersion_ = 1;
    // The superview's versions this view last consumed, and whether it then used the superview's
    // margins.
    uint64_t consumedSafeAreaEnvironmentVersion_ = 0;
    uint64_t consumedMarginsEnvironmentVersion_ = 0;
    bool consumedSuperviewMargins_ = false;
    // What the subviews received at the last pass.
    EdgeInsets propagatedSafeAreaInsets_;
    ipr::Rect propagatedBounds_;
    unsigned propagatedSafeAreaEdges_ = ~0u;
    unsigned propagatedMarginEdges_ = ~0u;
    bool propagatedInsetsFromSafeArea_ = true;
    std::optional<EdgeInsets> propagatedLayoutMargins_;
    // A controller's view: the system minimum margins at the last pass, which child controllers'
    // views inherit.
    std::optional<DirectionalEdgeInsets> observedMinimumMargins_;

    // The geometry of the backing layers the safe area and margins read.
    struct EnvironmentGeometry {
        ipr::Point position;
        ipr::Point anchorPoint;
        ipr::Rect bounds;
        bool flipsHorizontalAxis = false;
        bool operator==(const EnvironmentGeometry &) const = default;
    };

    EnvironmentGeometry observedEnvironmentGeometry_;

    // Values the public queries return while the layout environment generation is unchanged.
    mutable uint64_t cachedSafeAreaGeneration_ = 0;
    mutable EdgeInsets cachedSafeAreaInsets_;
    mutable uint64_t cachedLayoutMarginsGeneration_ = 0;
    mutable EdgeInsets cachedLayoutMargins_;

    // The subviews in drawing order, as allSubviews() returns them; kept until the view or the
    // layers of its MultiLayer structure change their children.
    mutable std::shared_ptr<const std::vector<std::shared_ptr<View>>> subviewSnapshot_;

    std::shared_ptr<const std::vector<std::shared_ptr<View>>> orderedSubviewSnapshot() const;

    void invalidateSubviewSnapshot() {
        subviewSnapshot_.reset();
    }

    // Marks this view's environment for the next pass; `requestsRedraw` asks the host for one.
    void setEnvironmentNeedsUpdate(bool requestsRedraw = true);

    // Sets subtreeNeedsLayout_ on the superview chain, up to a view that already has it or that is
    // laying out and has yet to visit its subviews.
    void setSuperviewsSubtreeNeedsLayout();

    // Compares the observed backing geometry and marks the environment when it changed.
    void updateEnvironmentGeometry();

    // Whether the superview's pass must visit this view.
    bool needsLayoutVisit(const View &superview) const;

    // Marks the environment of every descendant with a view controller, whose system minimum
    // margins follow an ancestor controller's.
    void invalidateControllerViewEnvironments();

    // UIUI_LAYOUT_VERIFY: recomputes the safe area and margins of this subtree without caches and
    // counts every difference from a cached or skipped result.
    void verifyLayoutEnvironment() const;

    void verifyLayoutEnvironment(
        const EdgeInsets &safe, const std::optional<EdgeInsets> &inherited, bool pending
    ) const;

    EdgeInsets uncachedSafeAreaInsets() const;
};

bool isDescendantOfContainer(
    const std::shared_ptr<const View> &container,
    const std::shared_ptr<const View> &ancestor,
    std::vector<std::shared_ptr<const View>> *ancestors
);

// 1 when `container` is deeper than `otherContainer`, -1 when shallower, 0 when equal or unordered.
int gestureRecognizerContainerCompare(
    const std::shared_ptr<const View> &container,
    const std::shared_ptr<const View> &otherContainer,
    bool otherIsNotView
);

} // namespace uiui
