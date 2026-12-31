// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Canopy.h"

#include "src/streaming/Archive.h"
#include "src/animation/NativeUVAnimation.h"
#include "MeshEffects.h"
#include "AeroWorldMotion.h"
#include "WorldIndexBatches.h"
#include "UltraTemporal.h"
#include <array>
#include <vector>

enum class eWorldColorSource { Constant, VertexRgb, VertexRgba, FloatRgba, Ps2Rgba };

inline CNativeTextureUvAnimation WorldUvAnimation(
    const CDirectTextureResource* texture) {
    if (!texture || texture->legacyRaw4bpp) return {};
    if (texture->pspRaster)
        return CNativeTextureUvAnimation::fromVcsPspWorldRaster(texture->pspWorldUvModes);
    return CNativeTextureUvAnimation::fromVcsRaster(
        uint32_t(texture->formatFlags) << 16u);
}

inline std::array<float, 2> WorldUvOffset(
    const CDirectTextureResource* texture, double seconds) {
    return WorldUvAnimation(texture).offset(seconds);
}

// Scratch data for one draw pass. Shared corners retain their authored indices.
struct CWorldDrawVertices {
    const CWorldMeshVertex* vertices = nullptr;
    size_t count = 0;
    bool anyPrelight = false, allPrelit = false;
    bool anyPs2Color = false, allPs2Color = false;
    bool colorFlagsAvailable = false;
    std::vector<CWorldMeshVertex> displaced;
    std::vector<std::array<float,4>> colors;
    const void* temporalGeometry=nullptr;
    bool temporalMotion=false,temporalDepth=true;
    float temporalAlphaReference=.08f;

    bool treeCutout=false;
    void useTreeCutout(int reference=32) {
        treeCutout=true;
        temporalDepth=true;
        // # DX11 color compares rounded 8-bit alpha against the cutout threshold. Motion compares floats.
        temporalAlphaReference=(reference-.5f)/255.f;
    }
    eWorldColorSource temporalColorSource=eWorldColorSource::Constant;
    std::array<float,4> temporalColor{1,1,1,1};

    void prepare(const CWorldMesh& mesh, const CMeshEffects* effects = nullptr,
        float seconds = 0, const float* placement = nullptr, bool analyzeColors = true,
        const CAeroWorldMotion* aeroMotion = nullptr,float grassWeight=1.f) {
        count = mesh.vertices.size();
        temporalGeometry=mesh.vertices.data();
        temporalAlphaReference=.08f;
        treeCutout=false;
        temporalDepth=!mesh.nativeAlphaBlend||mesh.nativeAlphaTest;
        temporalColorSource=eWorldColorSource::Constant;
        temporalColor={1,1,1,1};
        vertices = count ? mesh.vertices.data() : nullptr;
        anyPrelight = false;
        allPrelit = count != 0;
        anyPs2Color = false;
        allPs2Color = count != 0;
        colorFlagsAvailable = analyzeColors;
        if (analyzeColors) {
            for (const auto& vertex : mesh.vertices) {
                anyPrelight |= vertex.hasPrelight;
                allPrelit &= vertex.hasPrelight;
                anyPs2Color |= vertex.hasPs2Color;
                allPs2Color &= vertex.hasPs2Color;
            }
        }
        displaced.clear();
        const bool spatial = effects && effects->spatial(eMeshCategory::World);
        const auto bounds = MeshEffectBounds(mesh.bounds);
        const auto motion = aeroMotion && mesh.bounds.valid ? PlanAeroWorldMotion(*aeroMotion,bounds,
            mesh.nativeVegetation,placement,mesh.resourceIndex) : CAeroWorldMotionPlan{};
        const bool morph=grassWeight<1.f&&!mesh.grassRest.empty()&&mesh.grassRest.size()<=count;
        temporalMotion=spatial||motion.enabled||morph;
        if (temporalMotion) {
            displaced.assign(mesh.vertices.begin(),mesh.vertices.end());
            if(morph) {
                // # The extra verts are at the end. Leave the rest of the mesh where it was.
                const size_t start=count-mesh.grassRest.size();
                for(size_t i=0;i<mesh.grassRest.size();++i) {
                    auto& v=displaced[start+i];
                    const auto& r=mesh.grassRest[i];
                    auto blend=[grassWeight](float a,float b){return a+grassWeight*(b-a);};
                    v.x=blend(r.x,v.x);v.y=blend(r.y,v.y);v.z=blend(r.z,v.z);
                    v.nx=blend(r.nx,v.nx);v.ny=blend(r.ny,v.ny);v.nz=blend(r.nz,v.nz);
                    v.ps2Nx=blend(r.ps2Nx,v.ps2Nx);v.ps2Ny=blend(r.ps2Ny,v.ps2Ny);v.ps2Nz=blend(r.ps2Nz,v.ps2Nz);
                }
            }
            if (spatial) for (auto& vertex : displaced)
                vertex=MeshEffectVertex(*effects,eMeshCategory::World,
                    bounds,seconds,mesh.resourceIndex,vertex,placement);
            if (motion.enabled) for (auto& vertex : displaced)
                vertex=AeroWorldMotionVertex(motion,vertex);
            vertices = displaced.data();
        }
    }

    eWorldColorSource colorSource(const std::array<float,4>& fallback,
        bool prelight, bool nativeAlpha, bool ps2 = false) {
        if (!colorFlagsAvailable) {
            for (size_t index = 0; index < count; ++index) {
                const auto& vertex = vertices[index];
                anyPrelight |= vertex.hasPrelight;
                allPrelit &= vertex.hasPrelight;
                anyPs2Color |= vertex.hasPs2Color;
                allPs2Color &= vertex.hasPs2Color;
            }
            colorFlagsAvailable = true;
        }
        const bool anyPs2=ps2&&prelight&&anyPs2Color;
        if(treeCutout)nativeAlpha=false;
        if(anyPs2&&allPs2Color&&!treeCutout)
            return eWorldColorSource::Ps2Rgba;
        if (prelight && allPrelit && !anyPs2)
            return nativeAlpha ? eWorldColorSource::VertexRgba : eWorldColorSource::VertexRgb;
        if ((!treeCutout||fallback[3]==1.f) && !nativeAlpha && (!prelight || !anyPrelight) && !anyPs2) return eWorldColorSource::Constant;
        colors.resize(count);
        for (size_t index = 0; index < count; ++index) {
            const auto& vertex = vertices[index];
            auto& color = colors[index];
            color = prelight && vertex.hasPrelight
                ? std::array<float,4>{vertex.red / 255.0f, vertex.green / 255.0f, vertex.blue / 255.0f, 1.0f}
                : fallback;
            if (nativeAlpha) color[3] = vertex.alpha / 255.0f;
            if(ps2&&prelight&&vertex.hasPs2Color)
                for(size_t channel=0;channel<4;++channel)color[channel]=vertex.ps2Color[channel]/255.0f;
            if(treeCutout)color[3]=1.f;
        }
        return eWorldColorSource::FloatRgba;
    }
};

class CWorldTemporalDraw {
public:
    inline static CWorldTemporalDraw* current=nullptr;

    CWorldTemporalDraw(const CWorldDrawVertices& source,uint64_t identity,
        const float* modelView,bool transformed=false):stream(source) {
        if(!UltraTemporalRecording||(!source.temporalMotion&&!transformed)||
                !source.vertices||!source.count)return;
        UltraTemporalObjects.start(identity,source.temporalGeometry,modelView,
            UltraTemporalCamera.projection,source.count);
        current=this;active=true;
    }
    CWorldTemporalDraw(const CWorldTemporalDraw&)=delete;
    CWorldTemporalDraw& operator=(const CWorldTemporalDraw&)=delete;
    ~CWorldTemporalDraw() {
        if(!active)return;
        UltraTemporalObjects.finish();current=nullptr;
    }

    static void setTextureCoordinates(bool enabled,const std::array<float,2>& offset) {
        if(!current)return;
        current->textured=enabled;current->uvOffset=offset;
    }
    void record(const uint32_t* indices,size_t count,unsigned texture) const {
        // # A mixed mesh can switch from translucent glass to solid foliage per material.
        if(!active||!stream.temporalDepth||!indices||count%3)return;
        if(!textured)texture=0;
        const float alphaReference=textured?stream.temporalAlphaReference:0.0f;
        for(size_t first=0;first<count;first+=3) {
            bool valid=true;
            for(size_t corner=0;corner<3;++corner) {
                const uint32_t index=indices[first+corner];
                if(index>=stream.count){valid=false;break;}
                const auto& vertex=stream.vertices[index];
                if(!std::isfinite(vertex.x)||!std::isfinite(vertex.y)||!std::isfinite(vertex.z)||
                        !std::isfinite(vertex.u)||!std::isfinite(vertex.v)||!std::isfinite(alpha(index))) {
                    valid=false;break;
                }
            }
            if(!valid)continue;
            for(size_t corner=0;corner<3;++corner) {
                const uint32_t index=indices[first+corner];
                const auto& vertex=stream.vertices[index];
                UltraTemporalObjects.vertex(index,{vertex.x,vertex.y,vertex.z},
                    {vertex.u+uvOffset[0],vertex.v+uvOffset[1]},alpha(index),texture,0,alphaReference,true);
            }
        }
    }

private:
    const CWorldDrawVertices& stream;
    std::array<float,2> uvOffset{};
    bool active=false,textured=false;

    float alpha(size_t index) const {
        if(stream.treeCutout)return 1.f;
        const auto& vertex=stream.vertices[index];
        switch(stream.temporalColorSource) {
        case eWorldColorSource::Constant:return stream.temporalColor[3];
        case eWorldColorSource::VertexRgb:return 1.0f;
        case eWorldColorSource::VertexRgba:return vertex.alpha/255.0f;
        case eWorldColorSource::FloatRgba:
            return index<stream.colors.size()?stream.colors[index][3]:stream.temporalColor[3];
        case eWorldColorSource::Ps2Rgba:return vertex.ps2Color[3]/255.0f;
        }
        return 1.0f;
    }
};

inline bool WorldTriangleValid(const CWorldMeshTriangle& triangle, size_t vertices) {
    return triangle.a < vertices && triangle.b < vertices && triangle.c < vertices;
}

inline void AppendWorldTriangle(std::vector<uint32_t>& indices,
    const CWorldMeshTriangle& triangle) {
    indices.push_back(triangle.a);
    indices.push_back(triangle.b);
    indices.push_back(triangle.c);
}

inline float WorldShadowVertexAlpha(const CWorldMeshVertex& vertex) {
    if (vertex.hasPs2Color) return std::min(1.0f, vertex.ps2Color[3] / 128.0f);
    return vertex.hasPrelight ? vertex.alpha / 255.0f : 1.0f;
}

inline bool WorldCastsShadow(const CWorldPlacement& placement) {
    return placement.passName != "LIGHTS" && placement.passName != "NOZWRITE";
}
