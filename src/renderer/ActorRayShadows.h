// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "RayShadows.h"

namespace revcs_ray_shadows {
inline constexpr std::size_t actorTriangleLimit=4096;

// # Raster shadows sample the alpha channel. A ray can only use triangles # whose entire texture footprint is opaque, including bilinear neighbours.
struct ActorTextureCoverage {
    std::array<uint32_t,32> transparent{};
    int width=0,height=0;
    bool opaque=false;

    template<class Image>
    explicit ActorTextureCoverage(const Image& image) {
        if(image.width<=0||image.height<=0||
            image.rgba.size()!=size_t(image.width)*size_t(image.height)*4u)return;
        width=image.width;height=image.height;opaque=true;
        for(int y=0;y<height;++y) {
            auto& row=transparent[unsigned(y)*32u/unsigned(height)];
            for(int x=0;x<width;++x) {
                if(image.rgba[(size_t(y)*width+x)*4u+3u]>=250u)continue;
                row|=1u<<(unsigned(x)*32u/unsigned(width));
                opaque=false;
            }
        }
    }

    static uint32_t span(float a,float b,float c,int size) {
        if(!std::isfinite(a)||!std::isfinite(b)||!std::isfinite(c))return ~0u;
        const float margin=1.5f/float(size);
        const float start=std::min({a,b,c})-margin;
        const float length=std::max({a,b,c})+margin-start;
        if(length>=1.f)return ~0u;
        const float wrapped=start-std::floor(start);
        const unsigned first=std::min(31u,unsigned(wrapped*32.f));
        const unsigned last=std::min(63u,unsigned((wrapped+length)*32.f));
        if(last-first>=31u)return ~0u;
        const uint32_t left=~0u<<first;
        const uint32_t right=~0u>>(31u-(last&31u));
        return last>=32u?left|right:left&right;
    }

    template<class Coordinates,class Face>
    bool covers(const Coordinates& uv,const Face& face) const {
        if(opaque)return true;
        if(!width||!height||face.a>=uv.size()||face.b>=uv.size()||face.c>=uv.size())return false;
        const auto& a=uv[face.a];const auto& b=uv[face.b];const auto& c=uv[face.c];
        const auto columns=span(a.u,b.u,c.u,width);
        auto rows=span(a.v,b.v,c.v,height);
        for(unsigned i=0;rows;++i,rows>>=1u)
            if((rows&1u)&&(transparent[i]&columns))return false;
        return true;
    }
};

inline bool actorRayEligible(bool ultraDx11,bool character,bool vehicle,bool cutscene,
    unsigned opacity,float eyeDistanceSquared,unsigned used,bool priority,bool heldWeapon=false) {
    return ultraDx11&&(character||vehicle||cutscene||heldWeapon)&&opacity==255u&&
        std::isfinite(eyeDistanceSquared)&&eyeDistanceSquared<=32.f*32.f&&
        used<(priority?10u:5u);
}

template<class Points,class Triangles,class Visible,class Pose>
Scene buildActor(const Points& points,const Triangles& faces,const float* modelView,
    const Visible& visible,const Pose& pose) {
    if(!modelView||faces.size()>actorTriangleLimit*4u)return {};
    std::vector<Triangle> triangles;
    triangles.reserve(std::min(faces.size(),actorTriangleLimit));
    const auto toEye=[&](const auto& p) {
        return std::array<float,3>{
            modelView[0]*p.x+modelView[4]*p.y+modelView[8]*p.z+modelView[12],
            modelView[1]*p.x+modelView[5]*p.y+modelView[9]*p.z+modelView[13],
            modelView[2]*p.x+modelView[6]*p.y+modelView[10]*p.z+modelView[14]};
    };
    for(const auto& face:faces) {
        if(face.a>=points.size()||face.b>=points.size()||face.c>=points.size()||!visible(face))continue;
        const auto a=toEye(pose(points[face.a],face));
        const auto b=toEye(pose(points[face.b],face));
        const auto c=toEye(pose(points[face.c],face));
        // # Never cast a partial silhouette if one model exceeds the budget.
        if(triangles.size()==actorTriangleLimit)return {};
        appendTriangle(triangles,a.data(),b.data(),c.data());
    }
    return build(std::move(triangles));
}
}
