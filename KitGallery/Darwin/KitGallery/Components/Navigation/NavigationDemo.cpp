//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Components/Navigation/NavigationDemo.h"
#include "KitGallery/Darwin/KitGallery/Gallery/Text/GalleryLabel.h"
#include "UiUi/Menus/DeferredMenuElement/DeferredMenuElement.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include "UiUi/Controllers/Transition/TransitionCoordinator.h"
#include <algorithm>

namespace {
using namespace uiui;

class NavigationPage final : public ViewController {
    public:
    NavigationPage(unsigned depth, std::string title) : depth_(depth) {
        setTitle(std::move(title));
        navigationItem()->setBackButtonDisplayMode(BackButtonDisplayMode::Minimal);
    }

    protected:
    void viewDidLoad() override {
        view()->setBackgroundColor(
            depth_ % 2 ? Color::systemBackground() : Color::secondarySystemBackground()
        );
        scroll_ = std::make_shared<ScrollView>();
        scroll_->setAlwaysBounceVertical(true);
        view()->addSubview(scroll_);
        const std::array<ipr::Color, 6> colors{
            {{.60, .80, .98, 1},
             {.75, .67, .95, 1},
             {.97, .77, .57, 1},
             {.65, .86, .76, 1},
             {.92, .66, .73, 1},
             {.73, .79, .97, 1}}
        };
        for (const auto color : colors) {
            auto card = std::make_shared<View>();
            card->setBackgroundColor(Color(color));
            card->layer()->setCornerRadius(20);
            card->setUserInteractionEnabled(false);
            scroll_->addSubview(card);
            cards_.push_back(card);
        }
        label_ = makeGalleryLabel({}, 15, false, 0);
        scroll_->addSubview(label_);
        push_ = std::make_shared<Button>(ButtonType::System);
        push_->setTitle("Push next page");
        const auto weak = std::weak_ptr(std::static_pointer_cast<NavigationPage>(shared_from_this()));
        const auto pushNext = [weak] {
            if (auto page = weak.lock()) {
                if (auto navigation = page->navigationController();
                    navigation && !navigation->isTransitioning()) {
                    navigation->pushViewController(
                        std::make_shared<NavigationPage>(
                            page->depth_ + 1, "Page " + std::to_string(page->depth_ + 1)
                        )
                    );
                }
            }
        };
        push_->setAction([pushNext](auto) { pushNext(); });
        scroll_->addSubview(push_);
        auto more = std::make_shared<BarButtonItem>();
        // UIKit configures a bar button's image with the body style at medium weight and large
        // scale. Without system resources the item shows its title.
        if (auto image = Image::systemNamed(
                "ellipsis",
                ImageSymbolConfiguration::withPointSize(
                    17, ImageSymbolWeight::Medium, ImageSymbolScale::Large
                )
            )) {
            more->setImage(std::move(image));
        } else {
            more->setTitle("More");
        }
        more->setMenu(makeMenu());
        navigationItem()->setRightBarButtonItems(
            {more, std::make_shared<BarButtonItem>(depth_ % 2 ? "Next" : "Continue", pushNext)}
        );
        if (depth_ == 1) {
            // A pop-up button: the item mirrors the selected element (changesSelectionAsPrimaryAction).
            auto sort = std::make_shared<BarButtonItem>();
            sort->setMenu(Menu::create({action("Recents"), action("Name"), action("Size")}));
            sort->setChangesSelectionAsPrimaryAction(true);
            navigationItem()->setLeftBarButtonItem(sort);
            // Below another page, the pop-up button sits beside the back button.
            navigationItem()->setLeftItemsSupplementBackButton(true);
        }
        root_ = std::make_shared<Button>(ButtonType::System);
        root_->setTitle("Pop to first page");
        root_->setEnabled(depth_ > 1);
        root_->setAction([weak](auto) {
            const auto page = weak.lock();
            const auto navigation = page ? page->navigationController() : nullptr;
            if (!navigation || navigation->isTransitioning()) {
                return;
            }
            // The first page may sit above other controllers, such as the iOS gallery's list.
            for (const auto &controller : navigation->viewControllers()) {
                if (std::dynamic_pointer_cast<NavigationPage>(controller)) {
                    navigation->popToViewController(controller);
                    return;
                }
            }
        });
        scroll_->addSubview(root_);
    }

    std::shared_ptr<Action> action(const std::string &title, const char *symbol = nullptr) {
        const auto weak = std::weak_ptr(std::static_pointer_cast<NavigationPage>(shared_from_this()));
        return Action::create(
            title, symbol ? Image::systemNamed(symbol) : nullptr, {}, [weak](Action &performed) {
                if (auto page = weak.lock()) {
                    page->lastAction_ = performed.title();
                    page->view()->setNeedsLayout();
                }
            }
        );
    }

    std::shared_ptr<Menu> makeMenu() {
        auto share = action("Share", "square.and.arrow.up");
        share->setSubtitle("Send to a contact");
        const auto weak = std::weak_ptr(std::static_pointer_cast<NavigationPage>(shared_from_this()));
        auto favorite = Action::create(
            "Favorite", Image::systemNamed("heart"), {}, [weak](Action &performed) {
                performed.setState(
                    performed.state() == MenuElementState::On ? MenuElementState::Off
                                                              : MenuElementState::On
                );
                if (auto page = weak.lock()) {
                    page->lastAction_ = performed.title();
                    page->view()->setNeedsLayout();
                }
            }
        );
        favorite->setState(MenuElementState::On);
        favorite->setSelectedImage(Image::systemNamed("heart.fill"));
        auto pin = action("Keep Open", "pin");
        pin->setAttributes(MenuElementAttributes::KeepsMenuPresented);
        auto archive = action("Archive", "archivebox");
        archive->setAttributes(MenuElementAttributes::Disabled);
        auto remove = action("Delete", "trash");
        remove->setAttributes(MenuElementAttributes::Destructive);
        auto date = action("Date");
        date->setState(MenuElementState::On);
        auto edit = Menu::create(
            {},
            nullptr,
            {},
            MenuOptions::DisplayInline,
            {action("Cut", "scissors"),
             action("Paste", "doc.on.clipboard"),
             action("Duplicate", "plus.square.on.square")}
        );
        edit->setPreferredElementSize(MenuElementSize::Medium);
        auto recent = DeferredMenuElement::createUncached([this](DeferredMenuElement::Completion completion) {
            completion({action("Recent Item", "clock")});
        });
        return Menu::create(
            "Options",
            {Menu::create(
                 {}, nullptr, {}, MenuOptions::DisplayInline, {action("Copy", "doc.on.doc"), share, favorite}
             ),
             Menu::create(
                 "Sort By",
                 Image::systemNamed("arrow.up.arrow.down"),
                 {},
                 MenuOptions::SingleSelection,
                 {action("Name"), date, action("Size")}
             ),
             edit,
             Menu::create({}, nullptr, {}, MenuOptions::DisplayInline, {archive, remove, pin}),
             recent}
        );
    }

    void viewWillLayoutSubviews() override {
        const auto size = view()->bounds().size;
        scroll_->setFrame({0, 0, size.width, size.height});
        // The content stays 20 points inside the safe area: beside a split view's sidebar the page
        // spans the window under it, its safe area starting at the sidebar's edge.
        const auto safe = view()->safeAreaInsets();
        const double left = safe.left + 20;
        const double width = std::max(0.0, size.width - safe.left - safe.right - 40);
        // The scroll view insets its content below the bar.
        const double top = 24;
        label_->setFrame({left, top, width, 60});
        label_->setText(
            "Navigation stack: " + std::to_string(depth_) +
            (lastAction_.empty() ? "\nScroll the cards under the glass, or open the ••• menu."
                                 : "\nLast menu action: " + lastAction_)
        );
        push_->setFrame({left, top + 76, width, 44});
        root_->setFrame({left, top + 132, width, 44});
        for (size_t index = 0; index < cards_.size(); ++index) {
            cards_[index]->setFrame({left, top + 200 + index * 108, width, 92});
        }
        scroll_->setContentSize({size.width, top + 220 + cards_.size() * 108});
    }

    private:
    unsigned depth_;
    std::shared_ptr<ScrollView> scroll_;
    std::vector<std::shared_ptr<View>> cards_;
    std::shared_ptr<Label> label_;
    std::shared_ptr<Button> push_;
    std::shared_ptr<Button> root_;
    std::string lastAction_;
};
} // namespace

std::shared_ptr<uiui::ViewController> makeNavigationDemoPage(std::string title) {
    return std::make_shared<NavigationPage>(1, std::move(title));
}

std::shared_ptr<NavigationDemo> NavigationDemo::create() {
    auto demo = std::make_shared<NavigationDemo>();
    demo->configure();
    return demo;
}

std::shared_ptr<uiui::NavigationController> NavigationDemo::navigationController() const {
    return navigation_;
}

void NavigationDemo::configure() {
    setBackgroundColor(uiui::Color::secondarySystemBackground());
    navigation_ = std::make_shared<uiui::NavigationController>();
    navigation_->setViewControllers({makeNavigationDemoPage("Library")});
    addSubview(navigation_->view());
    const auto weak = std::weak_ptr(std::static_pointer_cast<NavigationDemo>(shared_from_this()));
    const std::array titles{"Preview Back", "50%", "Finish", "Cancel"};
    for (size_t index = 0; index < titles.size(); ++index) {
        auto button = std::make_shared<uiui::Button>(uiui::ButtonType::System);
        button->setTitle(titles[index]);
        button->setTitleFontSize(13);
        button->setAction([weak, index](auto) {
            auto demo = weak.lock();
            if (!demo) {
                return;
            }
            auto navigation = demo->navigation_;
            if (index == 0 && !navigation->isTransitioning() && navigation->viewControllers().size() > 1) {
                navigation->popViewController(true);
                if (auto coordinator = navigation->transitionCoordinator()) {
                    auto context = coordinator->context();
                    context->pauseInteractiveTransition();
                    context->updateInteractiveTransition(0.25);
                }
            } else if (auto coordinator = navigation->transitionCoordinator()) {
                auto context = coordinator->context();
                if (!context || !context->isInteractive()) {
                    return;
                }
                if (index == 1) {
                    context->updateInteractiveTransition(0.5);
                }
                if (index == 2) {
                    context->finishInteractiveTransition();
                }
                if (index == 3) {
                    context->cancelInteractiveTransition();
                }
            }
        });
        controls_.push_back(button);
        addSubview(button);
    }
}

void NavigationDemo::layoutSubviews() {
    const auto size = bounds().size;
    navigation_->view()->setFrame({0, 0, size.width, std::max(0.0, size.height - 60)});
    if (auto owner = window();
        owner && !owner->isHidden() && navigation_->appearanceState() == uiui::AppearanceState::Disappeared) {
        navigation_->beginAppearanceTransition(true, false);
        navigation_->endAppearanceTransition();
    }
    const double width = std::max(0.0, (size.width - 16) / controls_.size());
    for (size_t index = 0; index < controls_.size(); ++index) {
        controls_[index]->setFrame({8 + index * width, std::max(0.0, size.height - 52), width, 44});
    }
}

void NavigationDemo::didMoveToWindow() {
    if (!window()) {
        if (auto coordinator = navigation_->transitionCoordinator()) {
            coordinator->context()->completeTransition(false);
        }
        if (navigation_->appearanceState() == uiui::AppearanceState::Appeared) {
            navigation_->beginAppearanceTransition(false, false);
            navigation_->endAppearanceTransition();
        }
    }
    setNeedsLayout();
}
