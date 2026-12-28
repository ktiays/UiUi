//
//  KitGallery for Windows
//  The cross-platform UiUi component gallery presented in a native Win32 window through the
//  WebGPU renderer (Dawn, D3D12).
//

#include "KitGallery/Darwin/KitGalleryIOS/Gallery/GalleryListViewController.h"
#include "Platform/Windows/include/UiUiWin32Host.h"
#include "Source/Resources/Internal/ResourceLocation.h"
#include <cstdio>
#include <optional>

namespace uiui::detail {
std::span<const uint8_t> kitGalleryResourceArchive();
}

int main() {
    uiui::detail::registerEmbeddedResource("KitGallery.resources", uiui::detail::kitGalleryResourceArchive());
    uiui::Win32Host::Options options;
    options.title = L"UIKit Gallery · UiUi";
    options.width = 1180;
    options.height = 760;
    auto host = uiui::Win32Host::create(options, {}, [] {
        return makeGallerySplitViewController(std::nullopt);
    });
    if (!host) {
        std::fprintf(stderr, "No se pudo crear la ventana de KitGallery\n");
        return 1;
    }
    return host->run();
}
