// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <type_traits>
#include <vector>

using GarageCameraPoint=std::array<float,3>;
struct CGarageCameraGeometry {
    std::array<float,2> corner{},first{},second{};
    float firstLength=0,secondLength=0;
    float minimumX=0,maximumX=0,minimumY=0,maximumY=0,minimumZ=0,maximumZ=0;
};

inline bool GarageCameraFinite(const GarageCameraPoint& point) {
    return std::all_of(point.begin(),point.end(),[](float value){return std::isfinite(value);});
}

template<class Garage>
bool GarageCameraGeometryFor(const Garage& garage,CGarageCameraGeometry& geometry) {
    const auto& b=garage.bounds;
    if(!std::all_of(b.begin(),b.end(),[](float value){return std::isfinite(value);})||b[2]>b[7])return false;
    CGarageCameraGeometry result;
    result.corner={b[0],b[1]};result.first={b[3]-b[0],b[4]-b[1]};
    result.second={b[5]-b[0],b[6]-b[1]};
    result.firstLength=std::hypot(result.first[0],result.first[1]);
    result.secondLength=std::hypot(result.second[0],result.second[1]);
    const float fourthX=b[3]+b[5]-b[0],fourthY=b[4]+b[6]-b[1];
    if(!std::isfinite(result.firstLength)||!std::isfinite(result.secondLength)||
        result.firstLength<=0||result.secondLength<=0||!std::isfinite(fourthX)||!std::isfinite(fourthY))return false;
    for(size_t axis=0;axis<2;++axis) {
        result.first[axis]/=result.firstLength;result.second[axis]/=result.secondLength;
    }
    // CGarages::AddOne includes the fourth corner in its minima, but its
    // native maxima use the three authored corners. Keep the same broad test.
    result.minimumX=std::min({b[0],b[3],b[5],fourthX});result.maximumX=std::max({b[0],b[3],b[5]});
    result.minimumY=std::min({b[1],b[4],b[6],fourthY});result.maximumY=std::max({b[1],b[4],b[6]});
    result.minimumZ=b[2];result.maximumZ=b[7];
    geometry=result;return true;
}

inline bool GarageCameraPointInside(const CGarageCameraGeometry& garage,
    const GarageCameraPoint& point,float margin) {
    if(!GarageCameraFinite(point)||!std::isfinite(margin)||
        point[2]<garage.minimumZ-margin||point[2]>garage.maximumZ+margin)return false;
    const float x=point[0]-garage.corner[0],y=point[1]-garage.corner[1];
    const float first=x*garage.first[0]+y*garage.first[1];
    const float second=x*garage.second[0]+y*garage.second[1];
    return first>=-margin&&first<=garage.firstLength+margin&&
        second>=-margin&&second<=garage.secondLength+margin;
}

template<class Garage>
bool GarageCameraPointInside(const Garage& garage,
    const GarageCameraPoint& point,float margin) {
    CGarageCameraGeometry geometry;
    return GarageCameraGeometryFor(garage,geometry)&&
        GarageCameraPointInside(geometry,point,margin);
}

