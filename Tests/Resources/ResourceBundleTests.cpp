//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Images/Image.h"
#include "UiUi/Resources/ResourceBundle.h"
#include "Source/Resources/Internal/ResourceLocation.h"
#include "Tests/Resources/ResourceArchiveWriter.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#if defined(_MSC_VER)
#include <process.h>
#else
#include <unistd.h>
#endif

#ifndef UIUI_TESTS_EXPECT_SYSTEM_RESOURCES
#define UIUI_TESTS_EXPECT_SYSTEM_RESOURCES 1
#endif

using namespace uiui;

namespace {
void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

testing::ArchiveEntry squareGlyph(const char *name, uint8_t weight) {
    return testing::archiveGlyph(
        name, weight, 2, {1, 1, 0.25f, 0.25f, 0.5f, 0.5f, 0}, {testing::archiveRectangle(0, 0, 0.5f, 0.5f)}
    );
}

std::vector<uint8_t> validArchive() {
    return testing::writeArchive({squareGlyph("square", 4), testing::archiveImage("image", 2, {1, 2, 3})});
}

void write(const std::filesystem::path &path, const std::vector<uint8_t> &data) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

int processId() {
#if defined(_MSC_VER)
    return _getpid();
#else
    return getpid();
#endif
}

void setResourcePathEnv(const std::filesystem::path &path) {
#if defined(_MSC_VER)
    _putenv_s("UIUI_RESOURCES_PATH", path.string().c_str());
#else
    setenv("UIUI_RESOURCES_PATH", path.c_str(), 1);
#endif
}

void unsetResourcePathEnv() {
#if defined(_MSC_VER)
    _putenv_s("UIUI_RESOURCES_PATH", "");
#else
    unsetenv("UIUI_RESOURCES_PATH");
#endif
}

void structuralValidation() {
    const auto valid = validArchive();
    require(ResourceBundle::fromData(valid) != nullptr, "A valid archive was rejected");
    require(!ResourceBundle::fromData({}), "An empty archive was accepted");
    // Every truncation into data is rejected; only the last payload's alignment padding (the
    // image bytes end in 3, the padding is zero) may go.
    size_t end = valid.size();
    while (valid[end - 1] == 0) {
        --end;
    }
    for (size_t size = 0; size < end; ++size) {
        require(
            !ResourceBundle::fromData({valid.begin(), valid.begin() + static_cast<ptrdiff_t>(size)}),
            "A truncated archive was accepted"
        );
    }
    auto damaged = valid;
    damaged[0] = 'X';
    require(!ResourceBundle::fromData(damaged), "A wrong magic number was accepted");
    damaged = valid;
    damaged[4] = 2;
    require(!ResourceBundle::fromData(damaged), "An unknown format version was accepted");
    require(
        !ResourceBundle::fromData(testing::writeArchive({squareGlyph("b", 4), squareGlyph("a", 4)}, false)),
        "Unsorted entries were accepted"
    );
    auto unknownKind = squareGlyph("kind", 4);
    unknownKind.kind = 7;
    require(
        !ResourceBundle::fromData(testing::writeArchive({unknownKind})), "An unknown entry kind was accepted"
    );
    require(
        !ResourceBundle::fromData(testing::writeArchive({squareGlyph("weight", 10)})),
        "An out-of-range glyph weight was accepted"
    );
    require(
        !ResourceBundle::fromData(testing::writeArchive({testing::archiveImage("scale", 0, {1})})),
        "A zero image scale was accepted"
    );
    const float nan = std::numeric_limits<float>::quiet_NaN();
    require(
        !ResourceBundle::fromData(
            testing::writeArchive({testing::archiveGlyph(
                "nan", 4, 2, {1, 1, nan, 0, 1, 1, 0}, {testing::archiveRectangle(0, 0, 1, 1)}
            )})
        ),
        "A non-finite glyph metric was accepted"
    );
    auto badVerb = testing::archiveRectangle(0, 0, 1, 1);
    badVerb.verbs[1] = 9;
    require(
        !ResourceBundle::fromData(
            testing::writeArchive({testing::archiveGlyph("verb", 4, 2, {1, 1, 0, 0, 1, 1, 0}, {badVerb})})
        ),
        "An unknown path verb was accepted"
    );
    auto missingPoint = testing::archiveRectangle(0, 0, 1, 1);
    missingPoint.points.resize(missingPoint.points.size() - 2);
    require(
        !ResourceBundle::fromData(
            testing::writeArchive(
                {testing::archiveGlyph("points", 4, 2, {1, 1, 0, 0, 1, 1, 0}, {missingPoint})}
            )
        ),
        "A path with fewer points than its verbs need was accepted"
    );
    auto noMove = testing::archiveRectangle(0, 0, 1, 1);
    noMove.verbs[0] = 1;
    require(
        !ResourceBundle::fromData(
            testing::writeArchive({testing::archiveGlyph("move", 4, 2, {1, 1, 0, 0, 1, 1, 0}, {noMove})})
        ),
        "A path that does not start with a move was accepted"
    );
    // Flipping any single byte either keeps the archive valid or rejects it; lookups on whatever
    // loads must stay in bounds.
    for (size_t index = 0; index < valid.size(); ++index) {
        auto flipped = valid;
        flipped[index] ^= 0xff;
        if (const auto bundle = ResourceBundle::fromData(flipped)) {
            Image::named("square", *bundle);
            Image::named("image", *bundle);
        }
    }
}

void systemResourcesLookup() {
    const auto directory =
        std::filesystem::temp_directory_path() / ("UiUiResourceBundleTests-" + std::to_string(processId()));
    std::filesystem::create_directories(directory);
    const auto archive = directory / "Custom.resources";
    write(archive, validArchive());
    const auto missing = directory / "Missing.resources";

    ResourceBundle::setSystemResourcesPath(archive);
    const auto custom = ResourceBundle::system();
    require(custom != nullptr, "An explicit system resources path was not loaded");
    require(ResourceBundle::system() == custom, "System resources were loaded more than once");

    // An explicit path is authoritative, even when it is missing and other locations exist.
    setResourcePathEnv(archive);
    ResourceBundle::setSystemResourcesPath(missing);
    require(!ResourceBundle::system(), "A missing explicit path fell back to another location");
    require(!Image::systemNamed("square"), "A symbol resolved without system resources");

    // Without an explicit path the environment variable is authoritative.
    ResourceBundle::setSystemResourcesPath(std::nullopt);
    require(ResourceBundle::system() != nullptr, "UIUI_RESOURCES_PATH was not loaded");
    setResourcePathEnv(missing);
    ResourceBundle::setSystemResourcesPath(std::nullopt);
    require(!ResourceBundle::system(), "A missing UIUI_RESOURCES_PATH fell back to another location");

    // The default lookup finds the build's UiUi.resources beside this executable.
    unsetResourcePathEnv();
    ResourceBundle::setSystemResourcesPath(std::nullopt);
    require(
        (ResourceBundle::system() != nullptr) == UIUI_TESTS_EXPECT_SYSTEM_RESOURCES,
        "The default lookup disagrees with UIUI_BUILD_SYSTEM_RESOURCES"
    );

    write(archive, {'U', 'I', 'R', 'S'});
    require(!ResourceBundle::fromFile(archive), "A corrupt archive file was loaded");
    require(!ResourceBundle::fromFile(missing), "A missing archive file was loaded");
    std::filesystem::remove_all(directory);
}

void embeddedResourcesLookup() {
    static const auto archive = validArchive();
    constexpr std::string_view name = "UiUiEmbeddedTest.resources";
    require(!ResourceBundle::fromResourceNamed(name), "An unregistered embedded archive was found");

    detail::registerEmbeddedResource(name, archive);
    const auto bundle = ResourceBundle::fromResourceNamed(name);
    require(bundle != nullptr, "A registered embedded archive was not loaded");
    require(Image::named("square", *bundle) != nullptr, "Embedded archive symbol lookup failed");

    static const uint8_t corrupt[] = {'U', 'I', 'R', 'S'};
    detail::registerEmbeddedResource(name, corrupt);
    require(!ResourceBundle::fromResourceNamed(name), "A corrupt embedded archive was accepted");

    detail::registerEmbeddedResource(name, {});
    require(
        !ResourceBundle::fromResourceNamed(name), "A cleared embedded archive registration still resolved"
    );
}
} // namespace

int main() {
    try {
        require(ResourceBundle::builtIn().shared_from_this() != nullptr, "The built-in bundle is not shared");
        structuralValidation();
        systemResourcesLookup();
        embeddedResourcesLookup();
        std::cout << "Resource bundle tests passed\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
