// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/text/Language.h"

#include "src/text/Utf.h"
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

inline std::string LinuxUiText(const wchar_t* english) {
    return english?VcsUtf::toUtf8<wchar_t>(UiText(english)):std::string{};
}

inline void LoadLinuxUiLanguage(const std::filesystem::path& path) {
    std::ifstream saved(path);
    unsigned selected = 0;
    if (saved >> selected && selected <= static_cast<unsigned>(eUiLanguage::Russian))
        gUiLanguage = static_cast<eUiLanguage>(selected);
}

inline bool SaveLinuxUiLanguage(const std::filesystem::path& path) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    std::ofstream saved(path, std::ios::trunc);
    saved << static_cast<unsigned>(gUiLanguage) << '\n';
    saved.close();
    return bool(saved);
}
