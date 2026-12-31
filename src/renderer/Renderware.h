// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <vector>
#include <string>
#include <cwctype>

inline uint32_t RwVersion(uint32_t stamp) {
    return (stamp & 0xFFFF0000u)
        ? (((stamp >> 14u) & 0x3FF00u) + 0x30000u) | ((stamp >> 16u) & 0x3Fu)
        : stamp << 8u;
}

enum class eRwGame { Unknown, GTA3, ViceCity, SanAndreas };

inline eRwGame RwPathGame(std::wstring path) {
    for (wchar_t& character : path) character = wchar_t(std::towlower(character));
    if (path.find(L"stories") != std::wstring::npos ||
        path.find(L"vcs") != std::wstring::npos) return eRwGame::Unknown;
    if (path.find(L"gta3") != std::wstring::npos || path.find(L"gta iii") != std::wstring::npos ||
        path.find(L"grand theft auto iii") != std::wstring::npos) return eRwGame::GTA3;
    if (path.find(L"vice city") != std::wstring::npos || path.find(L"gtavc") != std::wstring::npos)
        return eRwGame::ViceCity;
    if (path.find(L"san andreas") != std::wstring::npos || path.find(L"gtasa") != std::wstring::npos ||
        path.find(L"gta sa") != std::wstring::npos) return eRwGame::SanAndreas;
    return eRwGame::Unknown;
}

// Compatibility family, not proof of which game authored a converted asset.
inline eRwGame RwGame(uint32_t stamp) {
    const uint32_t version = RwVersion(stamp);
    if (version < 0x30000u || version >= 0x40000u) return eRwGame::Unknown;
    if (version < 0x34000u) return eRwGame::GTA3;
    if (version < 0x36000u) return eRwGame::ViceCity;
    return eRwGame::SanAndreas;
}

inline uint32_t RwStamp(const std::vector<uint8_t>& bytes) {
    if (bytes.size() < 12u) return 0u;
    return uint32_t(bytes[8]) | (uint32_t(bytes[9]) << 8u) |
           (uint32_t(bytes[10]) << 16u) | (uint32_t(bytes[11]) << 24u);
}
