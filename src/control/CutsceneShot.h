// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

inline uint32_t PspCameraMarkerSpan(float first,float last) {
    return uint32_t((last-first)*1000.0f);
}

inline bool PspCameraSkipsMarker(uint32_t span,bool hasFollowingKey) {
    return hasFollowingKey&&span<=75u;
}

inline bool CameraSnapsAxis(float span,float outgoing,float incoming) {
    return span<=.032f||std::abs(outgoing)>100000.0f||std::abs(incoming)>100000.0f;
}

template<class Splines>
inline std::vector<float> BuildCameraShotMarkers(const Splines& splines,bool psp) {
    std::vector<float> markers;
    // # Eye and look-at changes identify cuts. FOV and roll are separate camera effects.
    for(size_t track=2;track<4;++track) {
        const auto& keys=splines[track];
        for(size_t left=0;left+1<keys.size();) {
            size_t right=left+1;
            if(psp) {
                if(PspCameraSkipsMarker(
                        PspCameraMarkerSpan(keys[left].time,keys[right].time),right+1<keys.size())) {
                    do {++right;} while(PspCameraSkipsMarker(
                        PspCameraMarkerSpan(keys[right-1].time,keys[right].time),right+1<keys.size()));
                    // # The sampler bypasses this entire consecutive run; its first possible evaluation starts at the first skipped interval's left boundary.
                    if(keys[left].value!=keys[right-1].value)
                        markers.push_back((keys[left].time-keys.front().time)*1000.0f);
                    left=right-1;
                } else ++left;
            } else {
                for(size_t axis=0;axis<3;++axis) {
                    if(keys[left].value[axis]!=keys[right].value[axis]&&CameraSnapsAxis(
                        keys[right].time-keys[left].time,keys[left].outgoing[axis],keys[right].incoming[axis])) {
                        markers.push_back(keys[left].time==keys[right].time?
                            std::nextafter(keys[left].time,-std::numeric_limits<float>::infinity()):keys[left].time);
                        break;
                    }
                }
                ++left;
            }
        }
    }
    std::sort(markers.begin(),markers.end());
    markers.erase(std::unique(markers.begin(),markers.end()),markers.end());
    return markers;
}

inline uint32_t CameraShotAt(const std::vector<float>& markers,bool psp,float seconds) {
    if(!std::isfinite(seconds)||seconds<0.f)return 0;
    // # MAC uses the same integer clock as its sampler. DAT/PS2 snap only when scene time is strictly beyond the preceding key.
    const auto cutoff=psp?std::upper_bound(markers.begin(),markers.end(),float(uint32_t(std::min(seconds,3600.f)*1000.f))):
        std::lower_bound(markers.begin(),markers.end(),seconds);
    return uint32_t(cutoff-markers.begin());
}
