// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string>

struct CCommandLine {
    int renderer = 0;
    bool safeMode = false;
    bool advancedDx11Gameplay = true;
    std::wstring gamePath;
    std::wstring tracePath;
    std::uint32_t durationMilliseconds = 0;
    const wchar_t* error = nullptr;
};

CCommandLine ParseCommandLine(int argc, const wchar_t* const* argv);
