// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <functional>
#include <vector>
#include "Gim.h"

enum class LeedsTextureAlpha { Keep, Opaque, Cutout };
enum class LeedsDdsCompression : uint32_t { None=0, Dxt1=0x31545844u, Dxt2=0x32545844u,
    Dxt3=0x33545844u, Dxt5=0x35545844u };

struct RgbaMipLevel {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
    std::vector<uint8_t> ps2Alpha;
    bool ps2FiveBitColor = false;
};

struct RgbaImage {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
    // Authored levels 1 and above. Level 0 remains in the fields above.
    std::vector<RgbaMipLevel> mipLevels;
    // # The editor keeps normalized alpha; native PS2 uploads retain all eight bits.
    std::vector<uint8_t> ps2Alpha;
    bool ps2FiveBitColor = false;
    bool pspRaster = false;
    bool pspClampU = false;
    bool pspClampV = false;
};

bool leedsEditImageLevels(RgbaImage& image, uint32_t count, LeedsTextureAlpha alpha,
    uint8_t cutoff, std::string& error);
bool leedsEncodeDds(RgbaImage image, LeedsDdsCompression compression, uint32_t count,
    LeedsTextureAlpha alpha, uint8_t cutoff, std::vector<uint8_t>& output, std::string& error);

inline size_t rgbaDecodedByteTotal(size_t first, size_t second) {
    return second > std::numeric_limits<size_t>::max() - first
        ? std::numeric_limits<size_t>::max() : first + second;
}

inline size_t rgbaMipLevelDecodedBytes(const RgbaMipLevel& level) {
    return rgbaDecodedByteTotal(level.rgba.size(), level.ps2Alpha.size());
}

inline size_t rgbaImageDecodedBytes(const RgbaImage& image) {
    size_t bytes = rgbaDecodedByteTotal(image.rgba.size(), image.ps2Alpha.size());
    for (const auto& level : image.mipLevels)
        bytes = rgbaDecodedByteTotal(bytes, rgbaMipLevelDecodedBytes(level));
    return bytes;
}

bool leedsBuildNativePs2Rgba(
    const uint8_t* rgba, size_t rgbaBytes,
    const uint8_t* ps2Alpha, size_t alphaBytes,
    bool ps2FiveBitColor, std::vector<uint8_t>& nativeRgba,
    std::string& errorMessage);

inline bool leedsBuildNativePs2Rgba(const RgbaImage& image,
    std::vector<uint8_t>& nativeRgba, std::string& errorMessage) {
    return leedsBuildNativePs2Rgba(image.rgba.data(), image.rgba.size(),
        image.ps2Alpha.data(), image.ps2Alpha.size(), image.ps2FiveBitColor,
        nativeRgba, errorMessage);
}

inline bool leedsBuildNativePs2Rgba(const RgbaMipLevel& level,
    std::vector<uint8_t>& nativeRgba, std::string& errorMessage) {
    return leedsBuildNativePs2Rgba(level.rgba.data(), level.rgba.size(),
        level.ps2Alpha.data(), level.ps2Alpha.size(), level.ps2FiveBitColor,
        nativeRgba, errorMessage);
}

// # Encode one PS2 Stories indexed texture block using the same palette, CLUT, nibble packing and swizzle rules as the normal CHK/XTX writer.
bool leedsEncodeCanonicalPs2TextureBlock(
    const RgbaImage& image,
    uint8_t bpp,
    bool swizzled,
    std::vector<uint8_t>& rasterOut,
    std::vector<uint8_t>& paletteOut,
    std::string& errorMessage);

enum class LeedsPlatform {
    Auto,
    Psp,
    Ps2,
    DesktopRw
};

enum class TextureKind {
    Unknown,
    Psp,
    RwPsp,
    RwPc,
    Ps2,
    CtwTex,
    Dds,
    Gim
};

struct LeedsTextureEntry {
    std::string name;
    TextureKind kind = TextureKind::Unknown;
    uint32_t containerBase = 0;
    uint32_t textureHeaderOffset = 0;
    uint32_t rasterOffset = 0;
    uint32_t blockSize = 0;
    uint32_t flags = 0;
    uint32_t reserved0 = 0;
    uint32_t reserved1 = 0;
    uint16_t swizzleWidth = 0;
    uint8_t widthPow2 = 0;
    uint8_t heightPow2 = 0;
    uint8_t bpp = 0;
    uint8_t mipCount = 0;
    uint8_t swizzleMask = 0;
    uint32_t redMask = 0;
    uint32_t greenMask = 0;
    uint32_t blueMask = 0;
    uint32_t alphaMask = 0;
    int width = 0;
    int height = 0;
};

class LeedsTextureArchive {
public:
    bool loadFromFile(const std::wstring& path, LeedsPlatform platform, std::string& errorMessage);
    static bool mayContainRaster(std::string_view bytes, const std::function<bool(std::string_view)>& wanted);
    bool loadFromMemory(const std::vector<uint8_t>& bytes, LeedsPlatform platform, std::string& errorMessage, const std::wstring& virtualPath = L"");
    const std::vector<LeedsTextureEntry>& textures() const;
    bool decodeTexture(size_t textureIndex, RgbaImage& image, std::string& errorMessage) const;
    const std::vector<uint8_t>& rawBytes() const;
    const std::wstring& sourcePath() const;

private:
    std::vector<uint8_t> dataBytes;
    std::vector<LeedsTextureEntry> entries;
    std::wstring path;
    std::vector<CGimImage> gimImages;

    bool parse(LeedsPlatform platform, std::string& errorMessage);
};
