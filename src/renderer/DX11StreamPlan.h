// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>

namespace VcsDx {
struct GeometryStreamRegion {
    std::uint32_t offset=0;
    std::uint32_t next=0;
    bool discard=true;
};

inline GeometryStreamRegion planGeometryStream(std::uint32_t capacity,
    std::uint32_t cursor,std::uint32_t bytes) {
    const std::uint64_t aligned=(std::uint64_t(cursor)+3u)&~std::uint64_t(3u);
    if(!bytes||bytes>capacity)return {};
    if(!cursor||aligned+bytes>capacity)return {0,bytes,true};
    return {std::uint32_t(aligned),std::uint32_t(aligned+bytes),false};
}
}
