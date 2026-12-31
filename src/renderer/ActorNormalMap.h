// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/modelinfo/ModelInfo.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

// # CUT is also used for rigid cutscene props. Only a CUT with skin weights and a skeleton should use the character shading and tessellation path.
inline bool ActorIsSkinnedCutscene(const CModelFile& model) {
    if (model.modelKind() != eModelKind::CutsceneModel || model.armatureBones().empty())
        return false;
    const auto& weights = model.previewSkinWeights();
    return std::any_of(weights.begin(), weights.end(), [](const CModelSkinWeights& value) {
        return value.valid && value.influenceCount != 0;
    });
}

inline std::string ActorTextureName(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char value) {
        return value >= 'A' && value <= 'Z' ? char(value + ('a' - 'A')) : char(value);
    });
    const auto separator = name.find_last_of("/\\");
    if (separator != std::string::npos) name.erase(0, separator + 1);
    const auto dot = name.find_last_of('.');
    if (dot != std::string::npos) {
        const auto extension = name.substr(dot);
        if (extension == ".png" || extension == ".bmp" || extension == ".tga" || extension == ".dds" ||
            extension == ".jpg" || extension == ".jpeg" || extension == ".xtx" ||
            extension == ".chk" || extension == ".txd")
            name.resize(dot);
    }
    return name;
}

inline bool IsActorNormalTexture(const std::string& name) {
    const auto normalized = ActorTextureName(name);
    return normalized.size() > 2 && normalized.compare(normalized.size() - 2, 2, "_n") == 0;
}

inline bool ActorDiffuseTextureAllowed(const std::string& name, bool character) {
    if(!character)return true;
    const auto base=ActorTextureName(name);
    const auto suffix=[&](const char* text,size_t size){return base.size()>size&&base.compare(base.size()-size,size,text)==0;};
    return !suffix("_n",2)&&!suffix("_bump",5)&&!suffix("_height",7);
}

inline size_t ActorDetailTextureIndex(const std::vector<std::string>& names, size_t diffuse,const char* suffix) {
    if (diffuse >= names.size()) return names.size();
    const auto base = ActorTextureName(names[diffuse]);
    if (base.empty() || base.front() == '<' || IsActorNormalTexture(base)) return names.size();
    const auto wanted = base + suffix;
    for (size_t index = 0; index < names.size(); ++index) {
        if (ActorTextureName(names[index]) == wanted) return index;
    }
    return names.size();
}
inline size_t ActorNormalTextureIndex(const std::vector<std::string>& names,size_t diffuse) {
    return ActorDetailTextureIndex(names,diffuse,"_n");
}
inline size_t ActorBumpTextureIndex(const std::vector<std::string>& names,size_t diffuse) {
    const size_t height=ActorDetailTextureIndex(names,diffuse,"_height");
    return height<names.size()?height:ActorDetailTextureIndex(names,diffuse,"_bump");
}



enum class eAeroCharacterMaterial : int {
    Unknown = 0,
    Skin = 1,
    Ear = 2,
    Hair = 3,
    Eye = 4,
    Clothing = 5,
    EyeHand = 6
};

inline eAeroCharacterMaterial AeroCharacterMaterial(const std::string& textureName) {
    const auto name = ActorTextureName(textureName);
    std::vector<std::string> words;
    std::string word;
    for (unsigned char character : name) {
        if (character >= 'a' && character <= 'z') word.push_back(char(character));
        else if (!word.empty()) { words.push_back(word); word.clear(); }
    }
    if (!word.empty()) words.push_back(word);
    const auto has = [&](const char* token) {
        return std::find(words.begin(), words.end(), token) != words.end();
    };
    if (has("eyehand")) return eAeroCharacterMaterial::EyeHand;
    if (has("cornea") || has("corneal") || has("eye") || has("eyes") || has("iris") || has("pupil"))
        return eAeroCharacterMaterial::Eye;
    if (has("ear") || has("ears")) return eAeroCharacterMaterial::Ear;
    if (has("hair") || has("beard") || has("moustache") || has("mustache"))
        return eAeroCharacterMaterial::Hair;
    if (has("skin") || has("flesh") || has("arm") || has("arms") || has("hand") || has("hands") ||
        has("limb") || has("limbs") || has("leg") || has("legs") || has("foot") || has("feet") ||
        has("cleavage")) return eAeroCharacterMaterial::Skin;
    if (has("clothing") || has("cloth") || has("shirt") || has("jacket") || has("pants") ||
        has("trousers") || has("jeans") || has("dress") || has("uniform") || has("shoe") || has("shoes") ||
        has("boot") || has("boots") || has("blouse") || has("skirt") || has("shorts"))
        return eAeroCharacterMaterial::Clothing;
    return eAeroCharacterMaterial::Unknown;
}

inline size_t ActorMicroNormalTextureIndex(const std::vector<std::string>& names, size_t diffuse) {
    if (diffuse >= names.size()) return names.size();
    const auto base = ActorTextureName(names[diffuse]);
    if (base.empty() || base.front() == '<' || IsActorNormalTexture(base)) return names.size();
    const auto wanted = base + "_micro_n";
    for (size_t index = 0; index < names.size(); ++index)
        if (ActorTextureName(names[index]) == wanted) return index;
    return names.size();
}
