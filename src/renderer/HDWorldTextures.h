// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/Archive.h"
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <unordered_map>

struct SDL_RWops;

class CHdWorldTextures {
public:
    explicit CHdWorldTextures(std::filesystem::path directory={});
    const CDirectTextureResource* select(const CDirectTextureResource* native,bool vcs,bool psp,bool enabled);
    const RgbaImage* selectProp(const RgbaImage* native,bool vcs,bool psp,bool enabled);
    void clearBindings();
    void clearPropBindings(){propBindings.clear();}

private:
    using Identity=std::tuple<bool,int,int,uint64_t>;
    struct Binding {
        std::weak_ptr<const std::vector<uint8_t>> nativePixels;
        bool psp=false;
        std::unique_ptr<CDirectTextureResource> selected;
    };
    struct PropBinding {
        const uint8_t* pixels=nullptr;
        int width=0,height=0;
        bool psp=false;
        const RgbaImage* image=nullptr;
    };
    struct PackedTexture {
        unsigned width,height;
        uint32_t offset,size,crc;
        unsigned bytes() const {return ((width+3)/4)*((height+3)/4)*16;}
    };
    void loadIndex();
    void loadPack();
    bool loadArtwork(const Identity& identity,RgbaImage& image,std::string* name=nullptr) const;
    std::vector<uint8_t> readAsset(const std::string& relative,size_t limit) const;
    std::filesystem::path directory;
    bool loaded=false;
    std::set<std::tuple<bool,int,int>> shapes;
    std::map<Identity,std::string> replacements;
    std::shared_ptr<SDL_RWops> packFile;
    std::map<Identity,PackedTexture> packed;
    std::map<std::pair<Identity,uint64_t>,std::shared_ptr<const CDirectTextureResource>> uniqueImages;
    std::unordered_map<const CDirectTextureResource*,Binding> bindings;
    std::unordered_map<const RgbaImage*,PropBinding> propBindings;
    std::map<std::pair<Identity,uint64_t>,RgbaImage> propImages;
};

uint64_t HdNativeImageIdentity(const uint8_t* rgba,size_t count);
