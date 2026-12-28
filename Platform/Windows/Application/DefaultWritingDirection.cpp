//
//  DefaultWritingDirection.cpp
//  The user's default locale reading layout (0 left to right, 1 right to left).
//

#include "Source/Application/Internal/DefaultWritingDirection.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace uiui::detail {

bool defaultWritingDirectionIsRightToLeft() {
    DWORD layout = 0;
    const int written = GetLocaleInfoEx(
        LOCALE_NAME_USER_DEFAULT, LOCALE_IREADINGLAYOUT | LOCALE_RETURN_NUMBER,
        reinterpret_cast<LPWSTR>(&layout), sizeof(layout) / sizeof(wchar_t)
    );
    if (written == 0) {
        return false;
    }
    return layout == 1;
}

} // namespace uiui::detail
