// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <string_view>

namespace UiLabels {
// # Each row is a fixed number of nul-terminated fields in one literal buffer. Keep text inline rather than relying on a table of relocated pointers.
template <std::size_t Fields, std::size_t Size>
inline const wchar_t* lookup(const wchar_t* english, const wchar_t (&table)[Size],
    std::size_t languageField) {
    if (!english || languageField == 0 || languageField >= Fields) return english;
    const std::wstring_view wanted(english);
    std::wstring_view remaining(table, Size - 1);
    while (!remaining.empty()) {
        bool match = false;
        std::wstring_view value;
        for (std::size_t field = 0; field < Fields; ++field) {
            const auto end = remaining.find(L'\0');
            if (end == std::wstring_view::npos) return english;
            const auto current = remaining.substr(0, end);
            if (field == 0) match = current == wanted;
            if (field == languageField && match) value = current;
            remaining.remove_prefix(end + 1);
        }
        if (match) return value.empty() ? english : value.data();
    }
    return english;
}
}
