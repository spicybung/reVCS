// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "imgui.h"
#include "CyrillicFontData.h"

inline const ImWchar* UnicodeGlyphRanges() {
    static const ImWchar ranges[] = {
        0x0020, 0x017F,
        0x0400, 0x052F,
        0x2010, 0x2027,
        0x20AC, 0x20AC,
        0x2DE0, 0x2DFF,
        0xA640, 0xA69F,
        0,
    };
    return ranges;
}

inline ImFont* AddUnicodeFont(float pixels = 13.0f) {
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    config.OversampleH = 2;
    config.OversampleV = 2;
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(VcsCyrillicFontData),
        int(sizeof(VcsCyrillicFontData)), pixels, &config,
        UnicodeGlyphRanges());
}

inline void InitializeUnicodeFont() {
    auto& io = ImGui::GetIO();
    io.FontDefault = AddUnicodeFont();
    if (!io.FontDefault) io.FontDefault = io.Fonts->AddFontDefault();
}
