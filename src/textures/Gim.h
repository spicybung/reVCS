// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <string>
#include <vector>
struct RgbaImage;
struct CGimLevel {
    uint32_t offset = 0;
    uint32_t size = 0;
    uint32_t pitch = 0;
    uint32_t storedHeight = 0;
    uint32_t width = 0;
    uint32_t height = 0;
};
struct CGimImage {
    std::string name;
    uint32_t headerOffset = 0;
    uint16_t format = 0;
    bool swizzled = false;
    uint32_t paletteOffset = 0;
    uint32_t paletteCount = 0;
    uint16_t paletteFormat = 0;
    std::vector<CGimLevel> levels;
};
bool IsGim(const std::vector<uint8_t>& bytes);
bool ParseGim(const std::vector<uint8_t>& bytes, std::vector<CGimImage>& images, std::string& error);
bool DecodeGim(const std::vector<uint8_t>& bytes, const CGimImage& image, uint32_t level, RgbaImage& output, std::string& error);
bool ReplaceGim(std::vector<uint8_t>& bytes, const CGimImage& image, const RgbaImage& replacement, const std::vector<uint8_t>& palette, std::string& error);
