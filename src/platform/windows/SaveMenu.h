// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <windows.h>
#include <array>
#include <filesystem>
#include <string>

enum class eSaveMenuMode { Save, Load, Delete };

namespace SaveMenu {
struct Slot {
    std::wstring name;
    std::wstring date;
    bool occupied = false;
    bool hasOlderCopy = false;
};

struct Choice {
    int slot = 0;
    std::filesystem::path file;
};

Choice Show(HWND owner, eSaveMenuMode mode, const std::array<Slot, 8>& slots,
            int selected, bool playing);
}
