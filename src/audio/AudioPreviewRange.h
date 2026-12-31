// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

struct CAudioPreviewRange {
    uint32_t startMs=0, endMs=0; // 0 end means play through end of source.
};

struct CAudioPreviewFrames {
    uint64_t first=0, last=0; // half-open, in frames (not samples)
};

inline std::optional<CAudioPreviewFrames> AudioPreviewFrames(
        CAudioPreviewRange range, uint32_t rate, uint64_t frames) {
    if(!rate||!frames||(range.endMs&&range.endMs<=range.startMs))return {};
    const uint64_t first=uint64_t(range.startMs)*rate/1000u;
    const uint64_t last=range.endMs?std::min(frames,uint64_t(range.endMs)*rate/1000u):frames;
    if(first>=last)return {};
    return CAudioPreviewFrames{first,last};
}
