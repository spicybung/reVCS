// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Texture.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <set>

struct CTexture {
    std::string name;
    RgbaImage image;
};

std::vector<CTexture> DecodeNativeTextureDictionary(
    const std::vector<uint8_t>& unpackedDtz, uint32_t dictionaryOffset,
    bool viceCityStories,const std::set<std::string>* wantedNames=nullptr,
    size_t maximumDecodedBytes=64u*1024u*1024u);

bool VcsFindNativeTexture(const std::vector<uint8_t>& unpackedDtz,bool viceCityStories,
    const std::string& name,RgbaImage& image,size_t maximumDecodedBytes=4u*1024u*1024u);

std::vector<CTexture> VcsFindNativeTextures(const std::vector<uint8_t>& unpackedDtz,
    bool viceCityStories, const std::set<std::string>& names, size_t maximumDecodedBytes=32u*1024u*1024u);

std::vector<CTexture> VcsFindNativeDictionaryTextures(
    const std::vector<uint8_t>& unpackedDtz,bool viceCityStories,const std::string& dictionaryName,
    const std::set<std::string>& names,size_t maximumDecodedBytes=32u*1024u*1024u);
