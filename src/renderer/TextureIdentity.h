// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <cstdint>
#include <tuple>

using TextureStorageKey = std::tuple<bool,uint64_t,uint64_t>;

inline TextureStorageKey VcsTextureStorageKey(bool inImg,
    size_t allocationOffset,size_t headerOffset) {
    return {inImg,uint64_t(allocationOffset),uint64_t(headerOffset)};
}
