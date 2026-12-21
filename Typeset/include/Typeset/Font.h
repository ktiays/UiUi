//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace typeset {
// The weights of the system font, from UltraLight (-0.8) to Black (0.62) on the platform's weight
// axis.
enum class FontWeight { UltraLight, Thin, Light, Regular, Medium, Semibold, Bold, Heavy, Black };

// An immutable font of one size: the system font or a named face, as a CTFont. Copies share the
// platform font. Fonts can be used from any thread.
class Font {
    public:
    // The system font at 17 points, regular weight.
    Font();

    static Font system(double pointSize, FontWeight weight = FontWeight::Regular);

    // A face by its PostScript name, or nothing when the platform has no such face.
    static std::optional<Font> named(std::string_view postScriptName, double pointSize);

    // The same face at another size. Sizes that are not finite and positive are rejected.
    Font withSize(double pointSize) const;

    // The nearest face of the same family with this weight.
    Font withWeight(FontWeight weight) const;

    // The italic face of the family, or this font when the family has none.
    Font withItalic() const;

    // The same face with its own leading, the space between one line's descent and the next line's
    // ascent. Text style fonts carry their leading this way; it may be negative. Changing the size
    // drops it.
    Font withLeading(double leading) const;

    double pointSize() const;

    FontWeight weight() const;

    bool isItalic() const;

    std::string familyName() const;

    std::string postScriptName() const;

    // Typographic metrics in points. The descender is negative, as UIFont's.
    double ascender() const;

    double descender() const;

    double leading() const;

    double capHeight() const;

    double xHeight() const;

    // The height of one line, ascender - descender, as UIFont's. Consecutive baselines are
    // lineHeight + leading apart.
    double lineHeight() const;

    bool operator==(const Font &other) const;

    // The platform's font object, a CTFontRef on Apple platforms. Borrowed from this font.
    const void *platformFont() const;

    struct Storage;

    private:
    explicit Font(std::shared_ptr<const Storage> storage);

    std::shared_ptr<const Storage> storage_;
};
} // namespace typeset
