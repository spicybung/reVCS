// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cwctype>
#include <string>
#include <vector>

inline int RendererValue(const std::wstring& name)
{
    std::wstring lower = name;
    for (auto& letter : lower)
        letter = static_cast<wchar_t>(std::towlower(letter));

    if (lower == L"dx9" || lower == L"d3d9" || lower == L"directx9" ||
        lower == L"direct3d9" || lower == L"directx")
        return 1;
    if (lower == L"dx11" || lower == L"d3d11" || lower == L"directx11" || lower == L"direct3d11")
        return 2;
    return -1;
}

inline int VcsSelectRenderer(int saved, const std::wstring& environment,
                                   const std::vector<std::wstring>& arguments)
{
    int selected = saved == 1 ? 1 : 2;
    const int preferred = RendererValue(environment);
    if (preferred > 0) selected = preferred;

    for (const auto& argument : arguments) {
        if (argument == L"--safe-mode") return 1;
        constexpr wchar_t prefix[] = L"--renderer=";
        constexpr std::size_t length = sizeof(prefix) / sizeof(prefix[0]) - 1;
        if (argument.size() <= length) continue;
        auto key = argument.substr(0, length);
        for (auto& c : key) c = static_cast<wchar_t>(std::towlower(c));
        if (key != prefix) continue;
        const int value = RendererValue(argument.substr(length));
        if (value > 0) selected = value;
    }
    return selected;
}
