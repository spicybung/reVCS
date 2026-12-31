// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ActorTextureNames.h"
#include "src/modelinfo/ModelInfo.h"
#include "src/textures/Texture.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct CBlimpVertex {
    float x=0,y=0,z=0,nx=0,ny=0,nz=0,u=0,v=0;
    uint32_t color=0xffffffffu;
};

struct CBlimpBatch {
    std::vector<CBlimpVertex> vertices;
    int texture=-1;
};

struct CBlimpModel {
    std::vector<CBlimpBatch> batches;
};

struct CBlimpAssets {
    CBlimpModel day,night;
    std::vector<RgbaImage> textures;
};

namespace BlimpImport {

inline bool readFile(const std::filesystem::path& path,std::vector<uint8_t>& bytes) {
    std::unique_ptr<SDL_RWops,decltype(&SDL_RWclose)> file(
        SDL_RWFromFile(path.u8string().c_str(),"rb"),SDL_RWclose);
    const auto size=file?SDL_RWsize(file.get()):0;
    if(size<12||size>8*1024*1024)return false;
    bytes.resize(size_t(size));
    return SDL_RWread(file.get(),bytes.data(),1,bytes.size())==bytes.size();
}

inline std::vector<std::string> loadTextures(const std::filesystem::path& directory,
        std::vector<RgbaImage>& textures) {
    std::vector<std::string> names;
    std::vector<uint8_t> bytes;
    LeedsTextureArchive archive;
    std::string error;
    if(!readFile(directory/"dt_blimp.txd",bytes)||
       !archive.loadFromMemory(bytes,LeedsPlatform::DesktopRw,error,L"dt_blimp.txd")||
       archive.textures().size()>256)return names;
    size_t remaining=32*1024*1024;
    for(size_t i=0;i<archive.textures().size();++i) {
        const auto& entry=archive.textures()[i];
        if(entry.name.empty()||entry.width<=0||entry.height<=0||
           uint64_t(entry.width)*entry.height*4>remaining)continue;
        RgbaImage image;
        if(!archive.decodeTexture(i,image,error)||image.rgba.size()!=size_t(entry.width)*entry.height*4||
           rgbaImageDecodedBytes(image)>remaining)continue;
        remaining-=rgbaImageDecodedBytes(image);
        names.push_back(entry.name);
        textures.push_back(std::move(image));
    }
    return names;
}

inline uint32_t tint(uint32_t material,const CModelPrelight& light) {
    const auto channel=[material](uint8_t value,unsigned shift) {
        return ((value*((material>>shift)&255u)+127u)/255u)<<shift;
    };
    return channel(light.red,0)|channel(light.green,8)|channel(light.blue,16)|channel(light.alpha,24);
}

inline bool loadModel(const std::filesystem::path& path,const std::vector<std::string>& textureNames,
        CBlimpModel& result) {
    CModelFile model;
    std::vector<uint8_t> bytes;
    std::string error;
    if(!readFile(path,bytes)||!model.loadFromMemory(bytes,path.filename().wstring(),error)||
       !model.isDesktopRwDff())return false;

    const auto& points=model.previewPoints();
    const auto& triangles=model.previewTriangles();
    const auto& materials=model.previewMaterialTextureNames();
    const auto& prelights=model.previewPrelights();
    const auto& uv=model.previewTexcoords();
    if(points.empty()||triangles.empty()||triangles.size()>262144||materials.size()>4096)return false;
    const auto colors=model.previewMaterialColors();
    VcsActorTextureNames::ImageLookup lookup(textureNames,textureNames.size(),materials.size());
    result.batches.resize(std::max<size_t>(materials.size(),1));
    for(size_t i=0;i<materials.size();++i) {
        const size_t index=lookup.find(VcsActorTextureNames::normalize(materials[i]));
        if(index<textureNames.size())result.batches[i].texture=int(index);
    }
    for(const auto& face:triangles) {
        if(face.a>=points.size()||face.b>=points.size()||face.c>=points.size())continue;
        const auto& a=points[face.a];
        const auto& b=points[face.b];
        const auto& c=points[face.c];
        // # The original prelit meshes have opposing triangle pairs and no vertex normals.
        const float nx=(b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y);
        const float ny=(b.z-a.z)*(c.x-a.x)-(b.x-a.x)*(c.z-a.z);
        const float nz=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
        const float length=std::hypot(nx,ny,nz);
        if(!std::isfinite(length)||length<=1.e-8f)continue;
        const size_t material=face.materialIndex<result.batches.size()?face.materialIndex:0;
        auto& batch=result.batches[material];
        const uint32_t color=material<colors.size()?colors[material]:0xffffffffu;
        for(uint32_t index:{face.a,face.b,face.c}) {
            const auto& point=points[index];
            // VC faces -Y. Rotate around the authored origin without changing scale.
            CBlimpVertex vertex{-point.x,-point.y,point.z,-nx/length,-ny/length,nz/length};
            if(point.hasNormal) {
                vertex.nx=-point.nx;
                vertex.ny=-point.ny;
                vertex.nz=point.nz;
            }
            if(index<uv.size()) {
                vertex.u=uv[index].u;
                vertex.v=uv[index].v;
            }
            vertex.color=index<prelights.size()&&prelights[index].valid?tint(color,prelights[index]):color;
            batch.vertices.push_back(vertex);
        }
    }
    auto& batches=result.batches;
    batches.erase(std::remove_if(batches.begin(),batches.end(),
        [](const auto& batch){return batch.vertices.empty();}),batches.end());
    return !batches.empty();
}

inline bool loadDirectory(const std::filesystem::path& directory,CBlimpAssets& assets) {
    CBlimpAssets loaded;
    const auto names=loadTextures(directory,loaded.textures);
    const bool day=loadModel(directory/"blimp_day.dff",names,loaded.day);
    const bool night=loadModel(directory/"blimp_night.dff",names,loaded.night);
    if(!day&&!night)return false;
    if(!day)loaded.day=loaded.night;
    if(!night)loaded.night=loaded.day;
    assets=std::move(loaded);
    return true;
}

}

inline bool VcsLoadBlimpAssets(CBlimpAssets& assets,
        const std::filesystem::path& directory={}) {
    assets={};
    if(!directory.empty())return BlimpImport::loadDirectory(directory,assets);
    const auto relative=std::filesystem::path("assets")/"vcs"/"blimp";
    std::unique_ptr<char,decltype(&SDL_free)> base(SDL_GetBasePath(),SDL_free);
    if(base&&BlimpImport::loadDirectory(std::filesystem::u8path(base.get())/relative,assets))return true;
    return BlimpImport::loadDirectory(relative,assets);
}
