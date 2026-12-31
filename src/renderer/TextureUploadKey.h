// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <tuple>
#include <vector>

struct CTextureUploadLevelKey {
    uintptr_t pixels=0;
    uintptr_t ps2Alpha=0;
    size_t pixelBytes=0;
    size_t alphaBytes=0;
    int width=0;
    int height=0;
    bool ps2FiveBitColor=false;

    bool operator<(const CTextureUploadLevelKey& other) const {
        return std::tie(pixels,ps2Alpha,pixelBytes,alphaBytes,width,height,ps2FiveBitColor)<
            std::tie(other.pixels,other.ps2Alpha,other.pixelBytes,other.alphaBytes,
                other.width,other.height,other.ps2FiveBitColor);
    }
};

struct CTextureUploadKey {
    CTextureUploadLevelKey base;
    bool pspRaster=false;
    bool clampU=false;
    bool clampV=false;
    std::vector<CTextureUploadLevelKey> mipLevels;

    bool operator<(const CTextureUploadKey& other) const {
        return std::tie(base,pspRaster,clampU,clampV,mipLevels)<
            std::tie(other.base,other.pspRaster,other.clampU,other.clampV,other.mipLevels);
    }
};

template<class Image>
CTextureUploadLevelKey TextureUploadLevelKey(const Image& image) {
    return {reinterpret_cast<uintptr_t>(image.rgba.data()),
        reinterpret_cast<uintptr_t>(image.ps2Alpha.data()),image.rgba.size(),image.ps2Alpha.size(),
        image.width,image.height,image.ps2FiveBitColor};
}

template<class Image>
CTextureUploadKey VcsTextureUploadKey(const Image& image) {
    CTextureUploadKey key;
    key.base=TextureUploadLevelKey(image);
    key.pspRaster=image.pspRaster;
    key.clampU=image.pspRaster&&image.pspClampU;
    key.clampV=image.pspRaster&&image.pspClampV;
    key.mipLevels.reserve(image.mipLevels.size());
    for(const auto& level:image.mipLevels)
        key.mipLevels.push_back(TextureUploadLevelKey(level));
    return key;
}
