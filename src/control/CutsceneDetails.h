// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/renderer/ActorNormalMap.h"
#include "src/textures/Texture.h"
#include <filesystem>
#include <cmath>
#include <algorithm>

struct CSceneDetails {
    std::vector<RgbaImage> images;
    std::vector<std::string> names;
    bool attempted=false;
    int partner=-1;
    float previousTime=-1;
    float yaw=0,pitch=0;

    bool load(const std::filesystem::path& root,bool psp,const std::string& file) {
        if(attempted)return !images.empty();
        attempted=true;
        auto stem=ActorTextureName(file);
        if(stem.size()>4&&stem.substr(stem.size()-4)==".mdl")stem.resize(stem.size()-4);
        if(stem.compare(0,2,"cs")||stem.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_")!=std::string::npos)return false;
        LeedsTextureArchive archive;
        std::string error;
        if(!archive.loadFromFile((root/(psp?"PSP":"PS2")/(stem+".xtx")).wstring(),
            psp?LeedsPlatform::Psp:LeedsPlatform::Ps2,error))return false;
        std::vector<RgbaImage> decoded(archive.textures().size());
        for(size_t i=0;i<decoded.size();++i) {
            if(!archive.decodeTexture(i,decoded[i],error)||decoded[i].rgba.empty())return false;
        }
        for(const auto& texture:archive.textures())names.push_back(texture.name);
        images.swap(decoded);
        return !images.empty();
    }
};
