// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "WorldSubmission.h"
#include "C2dLights.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string_view>
#include <vector>

namespace VcsAeroNeon {

inline bool namedNeon(std::string_view name) {
    constexpr std::string_view markers[]{"neon","lightstrip","lighttube","ledstrip","lit_sign","light_sign"};
    const auto folded=[](char c,char lower) {
        return c==lower||(c>='A'&&c<='Z'&&c-'A'+'a'==lower);
    };
    for(const auto marker:markers)
        if(std::search(name.begin(),name.end(),marker.begin(),marker.end(),folded)!=name.end())return true;
    return false;
}

inline bool candidate(const CDirectTextureResource& texture) {
    if(texture.width<=0||texture.height<=0||
        uint64_t(texture.width)*texture.height*4!=texture.rgba.size())return false;
    const size_t count=texture.rgba.size()/4;
    const size_t samples=std::min<size_t>(count,384);
    size_t translucent=0,bright=0;
    for(size_t i=0;i<samples;++i) {
        const auto* pixel=texture.rgba.data()+4*((i*count+count/2)/samples);
        if(pixel[3]<245)++translucent;
        if(pixel[3]>=16&&std::max({pixel[0],pixel[1],pixel[2]})>=180)++bright;
    }
    return bright&&translucent*20>=samples;
}

class Frame {
    using Vector=std::array<float,3>;
    struct Patch {
        Vector position{},color{},normal{};
        float energy=0;
    };
    struct Cell {
        std::array<Patch,2> patches{};

        Patch& match(const Vector& rgb) {
            // # Keep contrasting tubes in one cell from washing each other out.
            if(patches[0].energy==0)return patches[0];
            const auto similarity=[&](const Vector& color) {
                const auto dot=[](const Vector& a,const Vector& b) {
                    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
                };
                const float projection=dot(color,rgb);
                return projection*projection/(dot(color,color)*dot(rgb,rgb));
            };
            const float threshold=patches[1].energy>0?similarity(patches[1].color):.36f;
            return similarity(patches[0].color)<threshold?patches[1]:patches[0];
        }
    };
    const CVector eye;
    double seconds;
    float gain;
    std::map<std::array<int,3>,Cell> cells;

    static Vector transform(const float* m,const CWorldMeshVertex& vertex) {
        Vector point{};
        for(size_t axis=0;axis<3;++axis)
            point[axis]=m[axis]*vertex.x+m[axis+4]*vertex.y+m[axis+8]*vertex.z+m[axis+12];
        return point;
    }

    static int texel(float uv,int size,bool clamp) {
        const float unit=clamp?std::clamp(uv,0.f,1.f):uv-std::floor(uv);
        return std::min(int(unit*size),size-1);
    }

    void sampleTriangle(const CWorldPlacement& placement,const CWorldMesh& mesh,
        const CWorldMeshTriangle& face,const CDirectTextureResource& texture,
        const std::array<float,2>& offset) {
        const auto& a=mesh.vertices[face.a];
        const auto& b=mesh.vertices[face.b];
        const auto& c=mesh.vertices[face.c];
        const auto pa=transform(placement.matrix,a),pb=transform(placement.matrix,b),pc=transform(placement.matrix,c);
        Vector ab{},ac{};
        for(size_t axis=0;axis<3;++axis) {
            ab[axis]=pb[axis]-pa[axis];
            ac[axis]=pc[axis]-pa[axis];
        }
        Vector normal{ab[1]*ac[2]-ab[2]*ac[1],ab[2]*ac[0]-ab[0]*ac[2],ab[0]*ac[1]-ab[1]*ac[0]};
        const float twiceArea=std::hypot(normal[0],normal[1],normal[2]);
        if(!std::isfinite(twiceArea)||twiceArea<.001f)return;
        for(float& component:normal)component/=twiceArea;

        // # Uniform barycentric samples follow the exact part of the atlas used by this face. World cells split long tubes into local lights.
        constexpr unsigned steps=10;
        constexpr float samples=steps*(steps+1)/2;
        for(unsigned i=0;i<steps;++i)for(unsigned j=0;j<steps-i;++j) {
            const float u=(i+1.f/3)/steps,v=(j+1.f/3)/steps,w=1-u-v;
            const float s=w*a.u+u*b.u+v*c.u+offset[0],t=w*a.v+u*b.v+v*c.v+offset[1];
            if(!std::isfinite(s)||!std::isfinite(t))continue;
            const int x=texel(s,texture.width,texture.pspClampU);
            const int y=texel(t,texture.height,texture.pspClampV);
            const auto* pixel=texture.rgba.data()+4*(size_t(y)*texture.width+x);
            if(pixel[3]<16)continue;
            const Vector rgb{pixel[0]*(w*a.red+u*b.red+v*c.red)/65025.f,
                pixel[1]*(w*a.green+u*b.green+v*c.green)/65025.f,
                pixel[2]*(w*a.blue+u*b.blue+v*c.blue)/65025.f};
            const float peak=std::max({rgb[0],rgb[1],rgb[2]});
            if(peak<.54f)continue;
            Vector p{};
            for(size_t axis=0;axis<3;++axis)p[axis]=pa[axis]+u*ab[axis]+v*ac[axis];
            const float dx=p[0]-eye.x,dy=p[1]-eye.y,dz=p[2]-eye.z;
            if(!(dx*dx+dy*dy+dz*dz<90.f*90.f))continue;
            const float opacity=pixel[3]/255.f*(placement.nativeInstanceIndex==UINT32_MAX?
                1.f:(w*a.alpha+u*b.alpha+v*c.alpha)/255.f);
            const float energy=twiceArea*(.5f/samples)*opacity*peak*peak;
            if(energy<=0)continue;
            const std::array<int,3> cell{int(std::floor(p[0]/6)),int(std::floor(p[1]/6)),int(std::floor(p[2]/6))};
            auto& patch=cells[cell].match(rgb);
            patch.energy+=energy;
            for(size_t axis=0;axis<3;++axis) {
                patch.position[axis]+=p[axis]*energy;
                patch.normal[axis]+=normal[axis]*energy;
                patch.color[axis]+=rgb[axis]*energy;
            }
        }
    }

public:
    Frame(const CVector& camera,double uvSeconds,float sunlight)
        :eye(camera),seconds(uvSeconds),gain(1.f-.75f*std::clamp(sunlight,0.f,1.f)) {}

    bool nearby(const CWorldPlacement& placement) const {
        if(placement.passName!="LIGHTS"&&placement.passName!="TRANSPARENT"&&
            placement.passName!="NOZWRITE")return false;
        const float dx=placement.boundX-eye.x,dy=placement.boundY-eye.y,dz=placement.boundZ-eye.z;
        const float range=90.f+std::max(0.f,placement.boundRadius);
        return dx*dx+dy*dy+dz*dz<=range*range;
    }

    template<class Resolve>
    void add(const CWorldPlacement& placement,const CWorldMesh& mesh,Resolve resolve) {
        if(!nearby(placement)||mesh.nativeVegetation)return;
        const bool lights=placement.passName=="LIGHTS";
        uint32_t last=UINT32_MAX;
        const CDirectTextureResource* source=nullptr;
        std::array<float,2> offset{};
        for(const auto& face:mesh.triangles) {
            if(face.textureId!=last) {
                last=face.textureId;
                source=last!=UINT32_MAX?resolve(last):nullptr;
                if(source&&!lights) {
                    const auto mode=WorldUvAnimation(source);
                    if(mode.u!=3&&mode.v!=3&&!namedNeon(source->name))source=nullptr;
                }
                if(source&&!candidate(*source))source=nullptr;
                if(source)offset=WorldUvOffset(source,seconds);
            }
            if(!source||face.a>=mesh.vertices.size()||face.b>=mesh.vertices.size()||face.c>=mesh.vertices.size())continue;
            sampleTriangle(placement,mesh,face,*source,offset);
        }
    }

    void appendTo(std::vector<CC2dPointLight>& lights) const {
        for(const auto& entry:cells)for(const auto& patch:entry.second.patches) {
            if(patch.energy<.01f)continue;
            const float inverse=1.f/patch.energy;
            const float strength=gain*2.1f*patch.energy/(.65f+patch.energy);
            Vector p{};
            CC2dPointLight light;
            for(size_t axis=0;axis<3;++axis) {
                p[axis]=(patch.position[axis]+.42f*patch.normal[axis])*inverse;
                light.color[axis]=patch.color[axis]*inverse*strength;
            }
            light.position={p[0],p[1],p[2]};
            light.radius=std::min(13.f,5.f+4.f*std::sqrt(patch.energy));
            light.wetReflection=true;
            lights.push_back(light);
        }
    }
};

}
