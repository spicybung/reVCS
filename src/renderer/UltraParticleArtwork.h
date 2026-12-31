// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/textures/Texture.h"
#include <SDL.h>
#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

class CUltraParticleArtwork {
public:
    using Images = std::map<std::string,RgbaImage,std::less<>>;

    const Images& textures(bool vcs,bool psp) {
        const int platform=(2)+(psp?1:0);
        if(platform!=selected) {
            selected=platform;
            rasters.clear();
            load(vcs,psp,"particle");
            load(vcs,psp,"particle_sa");
        }
        return rasters;
    }

    const RgbaImage* image(const char* name,bool vcs,bool psp) {
        const auto& images=textures(vcs,psp);
        const auto it=images.find(name);
        return it==images.end()?nullptr:&it->second;
    }

private:
    void load(bool vcs,bool psp,const std::string& stem) {
        const auto relative=std::filesystem::path("ultra_particles")/("vcs")/
            (psp?"psp":"ps2")/(stem+(".xtx"));
        std::vector<std::filesystem::path> paths;
        if(char* base=SDL_GetBasePath()) {
            paths.emplace_back(std::filesystem::u8path(base)/"assets"/relative);
            SDL_free(base);
        }
        paths.emplace_back(std::filesystem::path("assets")/relative);
#ifdef __ANDROID__
        paths.emplace_back(relative);
#endif
        for(const auto& path:paths) {
            using File=std::unique_ptr<SDL_RWops,decltype(&SDL_RWclose)>;
            File file(SDL_RWFromFile(path.u8string().c_str(),"rb"),SDL_RWclose);
            if(!file)continue;
            const auto size=SDL_RWsize(file.get());
            if(size<=0||size>64*1024*1024)continue;
            std::vector<uint8_t> bytes(static_cast<size_t>(size));
            if(SDL_RWread(file.get(),bytes.data(),1,bytes.size())!=bytes.size())continue;
            LeedsTextureArchive archive;
            std::string error;
            if(!archive.loadFromMemory(bytes,psp?LeedsPlatform::Psp:LeedsPlatform::Ps2,error,relative.wstring()))continue;
            bool found=false;
            for(size_t i=0;i<archive.textures().size();++i) {
                const auto& texture=archive.textures()[i];
                if(texture.name.empty()||texture.width<=0||texture.height<=0||
                    texture.width>2048||texture.height>2048)continue;
                RgbaImage decoded;
                if(archive.decodeTexture(i,decoded,error)) {
                    rasters.insert_or_assign(texture.name,std::move(decoded));
                    found=true;
                }
            }
            if(found)return;
        }
    }
    int selected=-1;
    Images rasters;
};
