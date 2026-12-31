// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ActorNormalMap.h"
#include "src/textures/Texture.h"

inline void ScorchRaster(std::vector<uint8_t>& pixels) {
    for(size_t offset=0;offset+3<pixels.size();offset+=4) {
        const unsigned light=(54u*pixels[offset]+183u*pixels[offset+1]+19u*pixels[offset+2])>>8;
        const unsigned charcoal=7u+(light*light*56u)/(255u*255u);
        pixels[offset]=uint8_t(charcoal);
        pixels[offset+1]=uint8_t(charcoal*8u/9u);
        pixels[offset+2]=uint8_t(charcoal*7u/9u);
    }
}

inline std::vector<RgbaImage> CharredPlayerTextures(
    const std::vector<RgbaImage>& images,const std::vector<std::string>& names) {
    auto result=images;
    for(size_t slot=0;slot<result.size();++slot) {
        if(slot<names.size()&&!ActorDiffuseTextureAllowed(names[slot],true))continue;
        ScorchRaster(result[slot].rgba);
        for(auto& mip:result[slot].mipLevels)ScorchRaster(mip.rgba);
    }
    return result;
}
