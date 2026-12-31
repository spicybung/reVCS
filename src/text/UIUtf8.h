// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Language.h"
#include "Utf.h"
#include <string>

inline std::string UiUtf8(const char* english) {
    if(!english)return {};
    try {
        const std::wstring wide=VcsUtf::fromUtf8<wchar_t>(english);
        return VcsUtf::toUtf8<wchar_t>(UiText(wide.c_str()));
    } catch(const std::range_error&) {
        return english;
    }
}

inline std::string UiUtf8Id(const char* english, const char* stableId = nullptr) {
    return UiUtf8(english)+"###"+(stableId ? stableId : english);
}
