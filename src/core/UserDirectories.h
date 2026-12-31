// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <string>

inline std::filesystem::path GameUserDirectory(const std::filesystem::path& documents) {
    if (documents.empty()) return {};
    return documents / "GTA Vice City Stories User Files";
}

inline std::filesystem::path PreviousGameUserDirectory(const std::filesystem::path& documents) {
    if (documents.empty()) return {};
    return documents / "Grand Theft Auto Vice City Stories User Files";
}

inline std::filesystem::path SaveFilePath(const std::filesystem::path& directory, int slot) {
    if (directory.empty() || slot < 1 || slot > 8) return {};
    return directory / (std::string("GTAVCSsf") + std::to_string(slot) + ".b");
}
