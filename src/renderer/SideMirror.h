// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/modelinfo/ModelInfo.h"
#include "Visibility.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace VcsSideMirror {
using Matrix=std::array<float,16>;
struct Vector {
    float x=0,y=0,z=0;
    Vector operator+(Vector p) const {return {x+p.x,y+p.y,z+p.z};}
    Vector operator-(Vector p) const {return {x-p.x,y-p.y,z-p.z};}
    Vector operator*(float scale) const {return {x*scale,y*scale,z*scale};}
};
inline Vector point(const CModelPoint& p) {return {p.x,p.y,p.z};}
inline float dot(Vector a,Vector b) {return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vector cross(Vector a,Vector b) {
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
inline Vector unit(Vector v) {return v*(1.f/std::sqrt(std::max(dot(v,v),1.e-14f)));}
inline Vector rotate(const Matrix& m,Vector v) {
    return {m[0]*v.x+m[4]*v.y+m[8]*v.z,
        m[1]*v.x+m[5]*v.y+m[9]*v.z,m[2]*v.x+m[6]*v.y+m[10]*v.z};
}
inline Vector transform(const Matrix& m,Vector v) {return rotate(m,v)+Vector{m[12],m[13],m[14]};}

struct Surface {
    std::vector<size_t> triangles;
    Vector center,normal;
    bool named=false;
};
inline bool mirrorName(const std::string& text) {
    const char* name="mirror";
    return std::search(text.begin(),text.end(),name,name+6,[](char a,char b) {
        return (a>='A'&&a<='Z'?a+32:a)==b;
    })!=text.end();
}

inline std::array<Surface,2> locate(const std::vector<CModelPoint>& points,
    const std::vector<CModelTriangle>& triangles,const std::vector<std::string>& textures,bool bike) {
    std::array<Surface,2> result{};
    const auto bounds=MeshBounds(points);
    if(!bounds.valid)return result;
    const auto& lo=bounds.minimum;
    const auto& hi=bounds.maximum;
    const float halfWidth=float(hi[0]-lo[0])*.5f;
    const float midX=float(hi[0]+lo[0])*.5f;
    if(halfWidth<.15f||hi[1]-lo[1]<.4||hi[2]-lo[2]<.3)return result;
    struct Candidate {size_t index;Vector center,normal;float score;bool named;};
    std::array<std::vector<Candidate>,2> sides;
    for(size_t i=0;i<triangles.size();++i) {
        const auto& t=triangles[i];
        if(t.vehicleWheel||t.damagedPart||t.a>=points.size()||t.b>=points.size()||t.c>=points.size())continue;
        const auto a=point(points[t.a]),b=point(points[t.b]),c=point(points[t.c]);
        const auto center=(a+b+c)*(1.f/3);
        const float side=std::abs(center.x-midX)/halfWidth;
        if(side<.54f)continue;
        const bool named=mirrorName(t.vehiclePart)||(t.materialIndex<textures.size()&&mirrorName(textures[t.materialIndex]));
        const float y=float((center.y-lo[1])/(hi[1]-lo[1])),z=float((center.z-lo[2])/(hi[2]-lo[2]));
        if(!named&&(side<(bike?.66f:.84f)||y<.50f||y>.82f||z<(bike?.68f:.47f)||(!bike&&z>.86f)))continue;
        if(std::max({dot(a-b,a-b),dot(a-c,a-c),dot(b-c,b-c)})>.16f)continue;
        auto normal=cross(b-a,c-a);
        const float area=std::sqrt(dot(normal,normal));
        if(area<.00015f||area>.083f)continue;
        normal=normal*((normal.y>0?-1.f:1.f)/area);
        if(normal.y>-.68f||std::abs(normal.z)>.36f)continue;
        const float score=(named?10.f:0.f)+area*25.f+side-normal.y;
        sides[center.x>midX].push_back({i,center,normal,score,named});
    }
    for(unsigned side=0;side<2;++side) {
        const auto& candidates=sides[side];
        if(candidates.empty())continue;
        const auto& seed=*std::max_element(candidates.begin(),candidates.end(),
            [](const auto& a,const auto& b){return a.score<b.score;});
        auto& surface=result[side];
        surface.normal=seed.normal;
        surface.named=seed.named;
        for(const auto& candidate:candidates) {
            const auto offset=candidate.center-seed.center;
            if(dot(offset,offset)>.045f||std::abs(dot(offset,seed.normal))>.009f||
                dot(candidate.normal,seed.normal)<.985f||candidate.named!=seed.named)continue;
            surface.triangles.push_back(candidate.index);
            surface.center=surface.center+candidate.center;
        }
        if(surface.triangles.empty()||surface.triangles.size()>96)surface={};
        else surface.center=surface.center*(1.f/float(surface.triangles.size()));
    }
    const auto& a=result[0].center;
    const auto& b=result[1].center;
    const bool pair=result[0].triangles.size()>=2&&result[1].triangles.size()>=2&&
        std::abs(a.x+b.x-2*midX)<.12f&&std::abs(a.y-b.y)<.12f&&std::abs(a.z-b.z)<.10f;
    if(!pair)for(auto& surface:result)if(!surface.named)surface={};
    return result;
}

struct Camera {
    Matrix view{},projection{};
    Vector eye;
    std::array<float,2> uv(Vector world) const {
        const auto v=transform(view,world);
        const float depth=std::max(-v.z,.0001f);
        return {.5f+.5f*(projection[0]*v.x/depth-projection[8]),
                .5f-.5f*(projection[5]*v.y/depth-projection[9])};
    }
};
inline bool reflectCamera(Camera& camera,Vector eye,const Matrix& frame,const Surface& surface,
    const std::vector<CModelPoint>& points,const std::vector<CModelTriangle>& triangles) {
    if(surface.triangles.empty())return false;
    const Vector center=transform(frame,surface.center),normal=unit(rotate(frame,surface.normal));
    const float nearClip=dot(eye-center,normal);
    if(!(nearClip>.07f&&nearClip<16.f))return false;
    camera.eye=eye-normal*(2*nearClip);
    const Vector right=unit(cross(normal,rotate(frame,{0,0,1}))),up=cross(right,normal);
    camera.view={right.x,up.x,-normal.x,0,right.y,up.y,-normal.y,0,right.z,up.z,-normal.z,0,
        -dot(right,camera.eye),-dot(up,camera.eye),dot(normal,camera.eye),1};
    const Vector middle=transform(camera.view,center);
    float halfWidth=.02f,halfHeight=.02f;
    for(size_t index:surface.triangles) {
        const auto& triangle=triangles[index];
        for(auto vertex:{triangle.a,triangle.b,triangle.c}) {
            const auto p=transform(camera.view,transform(frame,point(points[vertex])));
            if(-p.z<.04f)return false;
            halfWidth=std::max(halfWidth,std::abs(p.x*nearClip/(-p.z)-middle.x)*1.06f);
            halfHeight=std::max(halfHeight,std::abs(p.y*nearClip/(-p.z)-middle.y)*1.06f);
        }
    }
    const float farClip=nearClip+100.f;
    camera.projection={nearClip/halfWidth,0,0,0,0,nearClip/halfHeight,0,0,
        middle.x/halfWidth,middle.y/halfHeight,-(farClip+nearClip)/(farClip-nearClip),-1,
        0,0,-2*farClip*nearClip/(farClip-nearClip),0};
    return true;
}
}
