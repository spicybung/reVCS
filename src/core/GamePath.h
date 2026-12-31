// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include "FileMgr.h"

inline constexpr char GameTitle[] = "Grand Theft Auto: Vice City Stories";

#ifdef _WIN32
namespace BuildInfo {
extern const char version[];
extern const char sourceId[];
extern const wchar_t userAgent[];
}
#endif

std::filesystem::path GameArchiveAt(const std::filesystem::path& path);
std::filesystem::path FindGameArchive(const std::filesystem::path& requested,
                                      const std::filesystem::path& programDirectory);
