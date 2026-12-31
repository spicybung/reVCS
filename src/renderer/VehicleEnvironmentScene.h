// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/Archive.h"
#include <array>

struct CEnvironmentVertex { float u,v,r,g,b,a,x,y,z; };

inline void AppendReflectedTriangle(const std::array<CEnvironmentVertex,3>& sourceTriangle,
    const float* clipMatrix,float clipHeight,std::array<CEnvironmentVertex,1536>& vertices,
    size_t& count,size_t& triangles) {
    const auto distance=[&](const CEnvironmentVertex& point) {
        return clipMatrix[2]*point.x+clipMatrix[6]*point.y+clipMatrix[10]*point.z+clipMatrix[14]-clipHeight-.01f;
    };
    const auto interpolate=[](const CEnvironmentVertex& a,const CEnvironmentVertex& b,float weight) {
        const float other=1.0f-weight;
        return CEnvironmentVertex{a.u*other+b.u*weight,a.v*other+b.v*weight,
            a.r*other+b.r*weight,a.g*other+b.g*weight,a.b*other+b.b*weight,a.a*other+b.a*weight,
            a.x*other+b.x*weight,a.y*other+b.y*weight,a.z*other+b.z*weight};
    };
    std::array<CEnvironmentVertex,4> polygon{};unsigned polygonCount=0;
    CEnvironmentVertex previousPoint=sourceTriangle.back();float previousDistance=distance(previousPoint);
    for(const auto& point:sourceTriangle) {
        const float currentDistance=distance(point);
        if((previousDistance>=0)!=(currentDistance>=0))
            polygon[polygonCount++]=interpolate(previousPoint,point,previousDistance/(previousDistance-currentDistance));
        if(currentDistance>=0)polygon[polygonCount++]=point;
        previousPoint=point;previousDistance=currentDistance;
    }
    for(unsigned index=1;index+1<polygonCount;++index) {
        vertices[count++]=polygon[0];vertices[count++]=polygon[index];vertices[count++]=polygon[index+1];++triangles;
    }
}

template<class Texture, class UvOffset>
size_t VcsDrawVehicleEnvironmentMesh(const CWorldMesh& mesh,
    const CWorldPlacement& placement, const Texture& textureForMaterial,
    const UvOffset& uvOffsetForMaterial,const float* clipMatrix=nullptr,float clipHeight=0) {
    using Vertex=CEnvironmentVertex;
    std::array<Vertex,1536> vertices{};
    size_t count=0, triangles=0;
    const bool native=placement.nativeInstanceIndex!=UINT32_MAX;
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glVertexPointer(3,GL_FLOAT,sizeof(Vertex),&vertices.front().x);
    glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),&vertices.front().u);
    glColorPointer(4,GL_FLOAT,sizeof(Vertex),&vertices.front().r);
    const auto flush=[&]() {
        if(count)glDrawArrays(GL_TRIANGLES,0,GLsizei(count));
        count=0;
    };
    uint32_t previous=UINT32_MAX;
    bool bound=false, textured=false;
    std::array<float, 2> uvOffset{};
    const bool translucent=native?mesh.nativeAlphaBlend:placement.passName=="TRANSPARENT";
    if(translucent) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    } else glDisable(GL_BLEND);
    const bool depthWrite=placement.passName!="NOZWRITE"&&(!translucent||mesh.nativeAlphaTest);
    glDepthMask(depthWrite?GL_TRUE:GL_FALSE);
    for(const auto& triangle:mesh.triangles) {
        if(triangle.a>=mesh.vertices.size()||triangle.b>=mesh.vertices.size()||
            triangle.c>=mesh.vertices.size())continue;
        if(!bound||previous!=triangle.textureId) {
            flush();
            previous=triangle.textureId;
            bound=true;
            const GLuint texture=textureForMaterial(previous);
            textured=texture!=0;
            uvOffset = textured ? uvOffsetForMaterial(previous) : std::array<float, 2>{};
            if(textured) {glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);}
            else glDisable(GL_TEXTURE_2D);
            if(native?mesh.nativeAlphaTest:textured) {
                glEnable(GL_ALPHA_TEST);glAlphaFunc(GL_GREATER,.08f);
            } else glDisable(GL_ALPHA_TEST);
        }
        if(count+6>vertices.size())flush();
        std::array<Vertex,3> sourceTriangle{};
        unsigned triangleVertex=0;
        const float scale=native||textured?1.0f/128.0f:1.0f/255.0f;
        for(uint32_t index:{triangle.a,triangle.b,triangle.c}) {
            const auto& point=mesh.vertices[index];
            const float red=point.hasPrelight?std::min(1.0f,point.red*scale):1.0f;
            const float green=point.hasPrelight?std::min(1.0f,point.green*scale):1.0f;
            const float blue=point.hasPrelight?std::min(1.0f,point.blue*scale):1.0f;
            const float alpha=native&&point.hasPrelight?point.alpha/255.0f:1.0f;
            sourceTriangle[triangleVertex++]={point.u+uvOffset[0],point.v+uvOffset[1],red,green,blue,alpha,
                point.x,point.y,point.z};
        }
        if(!clipMatrix) {
            for(const auto& point:sourceTriangle)vertices[count++]=point;
            ++triangles;
        } else {
            AppendReflectedTriangle(sourceTriangle,clipMatrix,clipHeight,vertices,count,triangles);
        }
    }
    flush();
    return triangles;
}

template<class Texture>
size_t VcsDrawVehicleEnvironmentMesh(const CWorldMesh& mesh,
    const CWorldPlacement& placement, const Texture& textureForMaterial) {
    return VcsDrawVehicleEnvironmentMesh(mesh, placement, textureForMaterial,
        [](uint32_t) { return std::array<float, 2>{}; });
}
