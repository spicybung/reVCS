// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <initializer_list>
#include <string>
#include <string_view>

// Assemble shader text without compiler-side concatenation of large literals.
inline std::string VcsShaderText(std::initializer_list<std::string_view> parts) {
    std::size_t length=0;
    for(const auto part:parts)
        length+=part.size();
    std::string source;
    source.reserve(length);
    for(const auto part:parts)
        source.append(part.data(),part.size());
    return source;
}
