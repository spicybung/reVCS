// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/peds/PlayerPed.h"
#include "src/renderer/effects/PickupVisual.h"
#include "src/textures/Texture.h"
#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <memory>
#include <set>

class CHdWeapons {
public:
    void setEnabled(bool value, LeedsPlatform platform) {
        const auto requested = value ? platform : LeedsPlatform::Auto;
        if (nativePlatform == requested) return;
        models.clear();
        nativePlatform = requested;
    }

    bool isEnabled() const { return nativePlatform != LeedsPlatform::Auto; }
    LeedsPlatform platform() const { return nativePlatform; }

    bool owns(const CModelFile& model) const {
        return std::any_of(models.begin(),models.end(),[&](const auto& entry) {
            return entry.second && &entry.second->model==&model;
        });
    }

    const CGameModel& select(const CGameModel& original) {
        if(!isEnabled())return original;
        const auto name=PickupVisualModelName(original.name);
        if(name.empty()||name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_")!=std::string::npos)
            return original;
        const auto slash=original.name.find_last_of("/\\");
        const auto filename=lower(original.name.substr(slash==std::string::npos?0:slash+1));
        if(filename!=name&&filename!=name+".mdl"&&filename!=name+".dff")return original;
        auto result=models.try_emplace(name);
        if(result.second)result.first->second=load(name,original);
        const auto& replacement=result.first->second;
        return replacement?*replacement:original;
    }

private:
    LeedsPlatform nativePlatform = LeedsPlatform::Auto;
    std::map<std::string,std::unique_ptr<CGameModel>> models;

    static std::string lower(std::string name) {
        for(char& c:name)c=char(std::tolower(static_cast<unsigned char>(c)));
        return name;
    }

    bool readFile(const std::string& filename,std::vector<uint8_t>& bytes) const {
        const char* platformFolder = nativePlatform == LeedsPlatform::Psp ? "psp" : "ps2";
        const auto read=[&](const std::filesystem::path& directory) {
            const auto path=(directory/"hd_weapons"/platformFolder/filename).u8string();
            std::unique_ptr<SDL_RWops,decltype(&SDL_RWclose)> file(SDL_RWFromFile(path.c_str(),"rb"),SDL_RWclose);
            if(!file)return false;
            const Sint64 size=SDL_RWsize(file.get());
            if(size<=0||size>32*1024*1024)return false;
            bytes.resize(size_t(size));
            return SDL_RWread(file.get(),bytes.data(),1,bytes.size())==bytes.size();
        };
#if defined(__ANDROID__)
        return read({});
#else
        std::unique_ptr<char,decltype(&SDL_free)> base(SDL_GetBasePath(),SDL_free);
        if(base&&read(std::filesystem::u8path(base.get())/"assets"))return true;
        return read("assets");
#endif
    }

    std::unique_ptr<CGameModel> load(const std::string& name, const CGameModel& original) const {
        std::vector<uint8_t> bytes;
        const auto modelName=std::filesystem::u8path(name+".mdl").wstring();
        auto asset=std::make_unique<CGameModel>();
        std::string error;
        if(!readFile(name+".mdl",bytes)||!asset->model.loadFromMemory(bytes,modelName,error)||
            asset->model.previewTriangles().empty())return {};
        const auto dictionaryName=std::filesystem::u8path(name+".xtx").wstring();
        LeedsTextureArchive textures;
        if(!readFile(name+".xtx",bytes)||
            !textures.loadFromMemory(bytes,nativePlatform,error,dictionaryName))return {};
        std::set<std::string> required;
        for(const auto& texture:asset->model.previewMaterialTextureNames())
            if(!texture.empty())required.insert(lower(texture));
        for (const auto& texture : asset->model.previewMaterialEnvironmentNames())
            if (!texture.empty()) required.insert(lower(texture));
        for (size_t index = 0; index < textures.textures().size(); ++index) {
            const auto raster = lower(textures.textures()[index].name);
            if (!required.count(raster)) continue;
            RgbaImage image;
            if (!textures.decodeTexture(index, image, error) || image.rgba.empty()) return {};
            asset->textureNames.push_back(raster);
            asset->images.push_back(std::move(image));
            required.erase(raster);
        }
        if (!required.empty() || asset->images.empty()) return {};
        asset->name=original.name;
        asset->materialColors=asset->model.previewMaterialColors();
        return asset;
    }
};
