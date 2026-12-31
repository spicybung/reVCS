// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>

inline std::array<float,16> WaterReflectionView(const std::array<float,16>& view,float height) {
    auto reflected=view;
    for(unsigned row=0;row<4;++row) {
        reflected[12+row]=view[12+row]+2.0f*height*view[8+row];
        reflected[8+row]=-view[8+row];
    }
    return reflected;
}

inline std::array<float,16> WaterReflectionMatrix(const float* projection,
    const std::array<float,16>& view,float height) {
    const auto reflected=WaterReflectionView(view,height);
    std::array<float,16> result{};
    for(unsigned column=0;column<4;++column)for(unsigned row=0;row<4;++row)
        for(unsigned index=0;index<4;++index)
            result[column*4+row]+=projection[index*4+row]*reflected[column*4+index];
    return result;
}

template<class Regions>
bool WaterReflectionPlane(const Regions& regions,float x,float y,float z,float& plane) {
    float nearest=96.0f*96.0f;
    bool found=false;
    for(const auto& region:regions) {
        if(!std::isfinite(region.height)||z<=region.height+.08f)continue;
        const float dx=x-std::clamp(x,region.west,region.east);
        const float dy=y-std::clamp(y,region.south,region.north);
        const float distance=dx*dx+dy*dy;
        if(distance<=nearest) {nearest=distance;plane=region.height;found=true;}
    }
    return found;
}
