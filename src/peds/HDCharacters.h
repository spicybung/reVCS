// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "PlayerPed.h"
#include <algorithm>
#include <cctype>

inline std::string HdCharacterStem(std::string stem) {
    for(char& c:stem)c=char(std::tolower(static_cast<unsigned char>(c)));
    if(stem.size()>4&&stem.compare(stem.size()-4,4,".mdl")==0)stem.resize(stem.size()-4);
    if(stem.empty()||stem.size()>9||stem.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_")!=std::string::npos)
        return {};
    return stem;
}

inline bool ReadHdCharacter(const std::filesystem::path& root,eDtzGameVariant game,
    bool psp,const std::string& name,CGameModel& result) {
    if(game!=eDtzGameVariant::Vcs||root.empty())return false;
    const auto stem=HdCharacterStem(name);
    if(stem.empty())return false;
    const auto directory=root/(psp?"PSP":"PS2");
    CGameModel candidate;
    std::string error;
    if(!candidate.model.loadGameplayPedestrian((directory/(stem+".mdl")).wstring(),error))return false;
    const auto& model=candidate.model;
    if(model.modelKind()!=eModelKind::PedModel||model.previewPoints().empty()||
        model.previewTriangles().empty()||model.previewSkinWeights().empty()||model.armatureBones().empty()||
        model.hasNativePspSkinPalette()!=psp||!model.pspBindPoseError().empty())return false;
    LeedsTextureArchive textures;
    if(!textures.loadFromFile((directory/(stem+".xtx")).wstring(),psp?LeedsPlatform::Psp:LeedsPlatform::Ps2,error)||
        textures.textures().empty())return false;
    for(size_t index=0;index<textures.textures().size();++index) {
        RgbaImage image;
        if(!textures.decodeTexture(index,image,error)||image.rgba.empty())return false;
        candidate.images.push_back(std::move(image));
        candidate.textureNames.push_back(textures.textures()[index].name);
    }
    const auto& materials=model.previewMaterialTextureNames();
    const auto detail=std::find_if(materials.begin(),materials.end(),[](const auto& texture) {
        return texture.compare(0,7,"eyehand")==0;
    });
    if(detail==materials.end()||std::find(candidate.textureNames.begin(),candidate.textureNames.end(),*detail)==
        candidate.textureNames.end())return false;
    candidate.name=name;
    candidate.materialColors=model.previewMaterialColors();
    result=std::move(candidate);
    return true;
}
