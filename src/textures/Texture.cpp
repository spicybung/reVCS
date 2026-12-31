// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/renderer/Renderware.h"
#include "Texture.h"
#include "PSPTexture.h"

#include <cctype>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <filesystem>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <limits>
#include <map>
#include <set>
#include <sstream>

bool leedsBuildNativePs2Rgba(
    const uint8_t* rgba, size_t rgbaBytes,
    const uint8_t* ps2Alpha, size_t alphaBytes,
    bool ps2FiveBitColor, std::vector<uint8_t>& nativeRgba,
    std::string& errorMessage) {
    if (!rgba || !rgbaBytes || rgbaBytes % 4u ||
        (alphaBytes && (!ps2Alpha || alphaBytes != rgbaBytes / 4u)) ||
        (ps2FiveBitColor && !alphaBytes)) {
        errorMessage = "The PS2 texture settings do not match its pixel data.";
        return false;
    }
    std::vector<uint8_t> pixels(rgba, rgba + rgbaBytes);
    if (alphaBytes) {
        for (size_t pixel = 0; pixel < alphaBytes; ++pixel) {
            if (ps2FiveBitColor) {
                // # Editor RGB is floor(channel5 * 255 / 31); its high five bits recover the original channel before the GS's three-bit shift.
                for (size_t channel = 0; channel < 3u; ++channel)
                    pixels[pixel * 4u + channel] &= 0xF8u;
            }
            pixels[pixel * 4u + 3u] = ps2Alpha[pixel];
        }
    }
    nativeRgba = std::move(pixels);
    errorMessage.clear();
    return true;
}

static uint32_t readU32(const std::vector<uint8_t>& data, size_t offset) {
    if (offset > data.size() || data.size() - offset < 4u) return 0;
    return uint32_t(data[offset]) | (uint32_t(data[offset + 1]) << 8) | (uint32_t(data[offset + 2]) << 16) | (uint32_t(data[offset + 3]) << 24);
}

static uint16_t readU16(const std::vector<uint8_t>& data, size_t offset) {
    if (offset > data.size() || data.size() - offset < 2u) return 0;
    return uint16_t(data[offset]) | (uint16_t(data[offset + 1]) << 8);
}


static bool isVcsPlayerTexturePath(const std::wstring& sourcePath) {
    if (sourcePath.empty()) return false;
    std::wstring name = std::filesystem::path(sourcePath).filename().wstring();
    std::transform(name.begin(), name.end(), name.begin(), [](wchar_t ch) {
        return wchar_t(std::towlower(ch));
    });
    return name == L"plr.xtx" || name == L"plr.chk" || name == L"plr.tex";
}

static std::string lowerAsciiTextureName(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) {
        return char(std::tolower(ch));
    });
    return name;
}

static bool looksLikeVcsPlayerTextureEntries(const std::vector<LeedsTextureEntry>& textureEntries) {
    if (textureEntries.empty()) return false;
    std::set<std::string> names;
    for (const LeedsTextureEntry& entry : textureEntries) names.insert(lowerAsciiTextureName(entry.name));
    const bool hasHead = names.count("head") != 0u;
    const bool hasShoes = names.count("shoes") != 0u || names.count("shoe") != 0u || names.count("ig_vance_boots") != 0u;
    const bool hasUpper = names.count("torso") != 0u || names.count("upper body") != 0u || names.count("ig_vance_t_shirt") != 0u;
    const bool hasLegs = names.count("jeans") != 0u || names.count("legs") != 0u || names.count("ig_vance_trousers_camo") != 0u;
    return hasHead && hasShoes && hasUpper && hasLegs;
}

static void writeU32(std::vector<uint8_t>& data, size_t offset, uint32_t value) {
    if (offset > data.size() || data.size() - offset < 4u) return;
    data[offset + 0] = uint8_t(value & 0xFF);
    data[offset + 1] = uint8_t((value >> 8) & 0xFF);
    data[offset + 2] = uint8_t((value >> 16) & 0xFF);
    data[offset + 3] = uint8_t((value >> 24) & 0xFF);
}

static bool isPrintableName(const std::string& value) {
    if (value.empty()) return false;
    for (char c : value) {
        unsigned char uc = static_cast<unsigned char>(c);
        if (uc < 32 || uc >= 127) return false;
    }
    return true;
}

static uint32_t slotBaseFromSlotPtr(uint32_t slotPtr) {
    if (slotPtr <= 8) return 0;
    return slotPtr - 8;
}

static int safePow2(uint32_t exponent) {
    if (exponent >= 31) return 0;
    return 1 << exponent;
}

static bool isPowerOfTwoInt(int value) {
    return value >= 4 && value <= 4096 && (value & (value - 1)) == 0;
}

static int nearestSupportedPowerOfTwo(int value) {
    if (value <= 4) return 4;
    if (value >= 4096) return 4096;
    int lo = 4;
    while ((lo << 1) <= value && lo < 4096) lo <<= 1;
    int hi = std::min(4096, lo << 1);
    return (value - lo <= hi - value) ? lo : hi;
}

static bool normalizePs2TextureImage(const RgbaImage& source, RgbaImage& output, std::string& noteOrError) {
    noteOrError.clear();
    if (source.width <= 0 || source.height <= 0) {
        noteOrError = "Image buffer/dimensions are invalid.";
        return false;
    }
    const uint64_t sourcePixels = uint64_t(source.width) * uint64_t(source.height);
    if (sourcePixels > uint64_t((std::numeric_limits<size_t>::max)()) / 4ull ||
        source.rgba.size() != size_t(sourcePixels * 4ull)) {
        noteOrError = "Image buffer size does not match its dimensions safely.";
        return false;
    }

    if (source.width > 4096 || source.height > 4096) {
        noteOrError = "Texture is larger than the Leeds PS2 4096x4096 limit.";
        return false;
    }

    if (isPowerOfTwoInt(source.width) && isPowerOfTwoInt(source.height)) {
        output = source;
        return true;
    }

    const int targetWidth = nearestSupportedPowerOfTwo(source.width);
    const int targetHeight = nearestSupportedPowerOfTwo(source.height);
    output = {};
    output.width = targetWidth;
    output.height = targetHeight;
    output.rgba.assign(size_t(targetWidth) * size_t(targetHeight) * 4u, 0u);

    // # Bilinear resize keeps arbitrary source PNGs usable while the archive still receives the power-of-two dimensions required by the Leeds PS2 header.
    for (int y = 0; y < targetHeight; ++y) {
        const float sy = ((float(y) + 0.5f) * float(source.height) / float(targetHeight)) - 0.5f;
        const int y0 = std::clamp(int(std::floor(sy)), 0, source.height - 1);
        const int y1 = std::min(y0 + 1, source.height - 1);
        const float fy = std::clamp(sy - float(y0), 0.0f, 1.0f);
        for (int x = 0; x < targetWidth; ++x) {
            const float sx = ((float(x) + 0.5f) * float(source.width) / float(targetWidth)) - 0.5f;
            const int x0 = std::clamp(int(std::floor(sx)), 0, source.width - 1);
            const int x1 = std::min(x0 + 1, source.width - 1);
            const float fx = std::clamp(sx - float(x0), 0.0f, 1.0f);
            for (int c = 0; c < 4; ++c) {
                const float p00 = source.rgba[(size_t(y0) * size_t(source.width) + size_t(x0)) * 4u + size_t(c)];
                const float p10 = source.rgba[(size_t(y0) * size_t(source.width) + size_t(x1)) * 4u + size_t(c)];
                const float p01 = source.rgba[(size_t(y1) * size_t(source.width) + size_t(x0)) * 4u + size_t(c)];
                const float p11 = source.rgba[(size_t(y1) * size_t(source.width) + size_t(x1)) * 4u + size_t(c)];
                const float top = p00 + (p10 - p00) * fx;
                const float bottom = p01 + (p11 - p01) * fx;
                const float v = top + (bottom - top) * fy;
                output.rgba[(size_t(y) * size_t(targetWidth) + size_t(x)) * 4u + size_t(c)] =
                    uint8_t(std::clamp(int(std::lround(v)), 0, 255));
            }
        }
    }

    noteOrError = "Resized " + std::to_string(source.width) + "x" + std::to_string(source.height) +
                  " to " + std::to_string(targetWidth) + "x" + std::to_string(targetHeight) +
                  " for the Leeds PS2 texture header.";
    return true;
}

static uint8_t log2ExactInt(int value) {
    uint8_t exponent = 0;
    while (value > 1) {
        value >>= 1;
        ++exponent;
    }
    return exponent;
}

static bool dimensionsReasonable(int width, int height) {
    return width >= 4 && height >= 4 && width <= 4096 && height <= 4096;
}

static bool bppReasonablePsp(uint32_t bpp) {
    return bpp == 4 || bpp == 8 || bpp == 16 || bpp == 32;
}

static bool bppReasonablePs2(uint32_t bpp) {
    return bpp == 4 || bpp == 8 || bpp == 16 || bpp == 32;
}

static bool isPspTextureKind(TextureKind kind) {
    return kind == TextureKind::Psp || kind == TextureKind::RwPsp;
}

static bool parsePspHeader(const std::vector<uint8_t>& data, uint32_t offset, LeedsTextureEntry& entry) {
    if (offset == 0 || size_t(offset) + 16 > data.size()) return false;
    uint32_t rasterOffset = readU32(data, offset + 4);
    uint16_t swizzleWidth = readU16(data, offset + 8);
    uint8_t widthPow2 = data[offset + 10];
    uint8_t heightPow2 = data[offset + 11];
    uint8_t bpp = data[offset + 12];
    uint8_t mipCount = data[offset + 13];
    int width = safePow2(widthPow2);
    int height = safePow2(heightPow2);
    if (!dimensionsReasonable(width, height) || !bppReasonablePsp(bpp)) return false;
    if (rasterOffset == 0 || rasterOffset >= data.size()) return false;
    const uint16_t nativeFormat = readU16(data, offset + 14u);
    unsigned colorFormat = 0;
    if (!swizzleWidth || !PspNativeTextureFormat(bpp, nativeFormat, colorFormat)) return false;
    entry.flags = nativeFormat;
    entry.kind = TextureKind::Psp;
    entry.textureHeaderOffset = offset;
    entry.rasterOffset = rasterOffset;
    entry.swizzleWidth = swizzleWidth;
    entry.widthPow2 = widthPow2;
    entry.heightPow2 = heightPow2;
    entry.bpp = bpp;
    entry.mipCount = mipCount;
    entry.width = width;
    entry.height = height;
    return true;
}

static bool parsePs2Header(const std::vector<uint8_t>& data, uint32_t offset, LeedsTextureEntry& entry) {
    if (offset == 0 || size_t(offset) + 16 > data.size()) return false;
    uint32_t reserved0 = readU32(data, offset + 0);
    uint32_t reserved1 = readU32(data, offset + 4);
    uint32_t rasterOffset = readU32(data, offset + 8);
    uint32_t flags = readU32(data, offset + 12);

    if ((readU32(data, offset + 8) == offset &&
        readU32(data, offset + 12) == 0x20u)) {
        rasterOffset = readU32(data, offset + 0);
        flags = readU32(data, offset + 4);
        reserved0 = 0u;
        reserved1 = 0u;
    }

    uint32_t swizzle = flags & 0xFF;
    uint32_t mipCount = (flags >> 8) & 0xF;
    uint32_t bpp = (flags >> 14) & 0x3F;
    // # PS2 Stories raster flags follow the Leeds/Rsl ordering used by BLeeds: width exponent at bits 26..31, height exponent at bits 20..25.
    uint32_t widthPow2 = (flags >> 26) & 0x3F;
    uint32_t heightPow2 = (flags >> 20) & 0x3F;
    int width = safePow2(widthPow2);
    int height = safePow2(heightPow2);

    // # Older/alternate serialized Leeds header packs width first, then height.
    uint32_t widthPow2Alt = flags & 0x3F;
    uint32_t heightPow2Alt = (flags >> 6) & 0x3F;
    uint32_t bppAlt = (flags >> 12) & 0x3F;
    uint32_t unknownAlt = (flags >> 18) & 0x3;
    uint32_t mipAlt = (flags >> 20) & 0xF;
    uint32_t swizzleAlt = (flags >> 24) & 0xFF;
    int widthAlt = safePow2(widthPow2Alt);
    int heightAlt = safePow2(heightPow2Alt);

    bool standardBad = !dimensionsReasonable(width, height) || !bppReasonablePs2(bpp);
    bool alternateGood = dimensionsReasonable(widthAlt, heightAlt) && bppReasonablePs2(bppAlt);
    if (standardBad && alternateGood) {
        swizzle = swizzleAlt;
        mipCount = mipAlt;
        bpp = bppAlt;
        widthPow2 = widthPow2Alt;
        heightPow2 = heightPow2Alt;
        width = widthAlt;
        height = heightAlt;
        flags = (swizzle & 0xFF) | ((mipCount & 0xF) << 8) | ((unknownAlt & 0x3) << 12) | ((bpp & 0x3F) << 14) | ((heightPow2 & 0x3F) << 20) | ((widthPow2 & 0x3F) << 26);
    }

    if (!dimensionsReasonable(width, height) || !bppReasonablePs2(bpp)) return false;
    if (rasterOffset == 0 || rasterOffset >= data.size()) return false;

    entry.kind = TextureKind::Ps2;
    entry.textureHeaderOffset = offset;
    entry.rasterOffset = rasterOffset;
    entry.reserved0 = reserved0;
    entry.reserved1 = reserved1;
    entry.flags = flags;
    entry.swizzleMask = uint8_t(swizzle);
    entry.mipCount = uint8_t(mipCount);
    entry.bpp = uint8_t(bpp);
    entry.widthPow2 = uint8_t(widthPow2);
    entry.heightPow2 = uint8_t(heightPow2);
    entry.width = width;
    entry.height = height;
    return true;
}

static bool finishDecodedTexture(RgbaImage& image);

static constexpr uint32_t LeedsDdsMagic = 0x20534444u;
static constexpr uint32_t LeedsDxt1 = 0x31545844u;
static constexpr uint32_t LeedsDxt2 = 0x32545844u;
static constexpr uint32_t LeedsDxt3 = 0x33545844u;
static constexpr uint32_t LeedsDxt5 = 0x35545844u;
static constexpr uint64_t LeedsMaxTextureFileBytes = 1024ull * 1024ull * 1024ull;
static constexpr uint64_t LeedsMaxDecodedTextureBytes = 512ull * 1024ull * 1024ull;

static bool checkedTextureRange(size_t offset, size_t size, size_t total) {
    return offset <= total && size <= total - offset;
}

static bool parseDdsHeader(const std::vector<uint8_t>& data, uint32_t offset, LeedsTextureEntry& entry) {
    if (!checkedTextureRange(size_t(offset), 128u, data.size())) return false;
    if (readU32(data, offset + 0u) != LeedsDdsMagic || readU32(data, offset + 4u) != 124u) return false;

    uint32_t height = readU32(data, offset + 12u);
    uint32_t width = readU32(data, offset + 16u);
    uint32_t mipCount = readU32(data, offset + 28u);
    uint32_t pixelFormatSize = readU32(data, offset + 76u);
    uint32_t pixelFormatFlags = readU32(data, offset + 80u);
    uint32_t fourCc = readU32(data, offset + 84u);
    uint32_t rgbBits = readU32(data, offset + 88u);

    if (pixelFormatSize != 32u || width == 0u || height == 0u || width > 8192u || height > 8192u) return false;
    if (uint64_t(width) > UINT64_MAX / uint64_t(height) ||
        uint64_t(width) * uint64_t(height) > LeedsMaxDecodedTextureBytes / 4ull) return false;

    uint64_t payloadBytes = 0u;
    uint8_t displayBpp = 0u;
    if ((pixelFormatFlags & 0x4u) != 0u) {
        uint64_t blockBytes = fourCc == LeedsDxt1 ? 8u : (fourCc == LeedsDxt2 || fourCc == LeedsDxt3 || fourCc == LeedsDxt5 ? 16u : 0u);
        if (blockBytes == 0u) return false;
        uint64_t blocksWide = (uint64_t(width) + 3u) / 4u;
        uint64_t blocksHigh = (uint64_t(height) + 3u) / 4u;
        if (blocksWide > UINT64_MAX / blocksHigh || blocksWide * blocksHigh > UINT64_MAX / blockBytes) return false;
        payloadBytes = blocksWide * blocksHigh * blockBytes;
        displayBpp = fourCc == LeedsDxt1 ? 4u : 8u;
    } else if ((pixelFormatFlags & 0x40u) != 0u && (rgbBits == 24u || rgbBits == 32u)) {
        uint64_t bytesPerPixel = rgbBits / 8u;
        if (uint64_t(width) > UINT64_MAX / uint64_t(height) || uint64_t(width) * uint64_t(height) > UINT64_MAX / bytesPerPixel) return false;
        payloadBytes = uint64_t(width) * uint64_t(height) * bytesPerPixel;
        displayBpp = uint8_t(rgbBits);
    } else {
        return false;
    }

    uint64_t rasterOffset = uint64_t(offset) + 128u;
    if (payloadBytes > UINT32_MAX || rasterOffset > UINT32_MAX || rasterOffset > data.size() || payloadBytes > data.size() - size_t(rasterOffset)) return false;

    entry.kind = TextureKind::Dds;
    entry.textureHeaderOffset = offset;
    entry.rasterOffset = uint32_t(rasterOffset);
    entry.blockSize = uint32_t(payloadBytes);
    entry.flags = fourCc;
    entry.reserved0 = pixelFormatFlags;
    entry.reserved1 = rgbBits;
    entry.redMask = readU32(data, offset + 92u);
    entry.greenMask = readU32(data, offset + 96u);
    entry.blueMask = readU32(data, offset + 100u);
    entry.alphaMask = readU32(data, offset + 104u);
    entry.width = int(width);
    entry.height = int(height);
    entry.widthPow2 = isPowerOfTwoInt(int(width)) ? log2ExactInt(int(width)) : 0u;
    entry.heightPow2 = isPowerOfTwoInt(int(height)) ? log2ExactInt(int(height)) : 0u;
    entry.bpp = displayBpp;
    entry.mipCount = uint8_t(std::min<uint32_t>(mipCount == 0u ? 1u : mipCount, 255u));
    return true;
}

static void decodeRgb565(uint16_t value, uint8_t& red, uint8_t& green, uint8_t& blue) {
    red = uint8_t(((value >> 11u) & 0x1Fu) * 255u / 31u);
    green = uint8_t(((value >> 5u) & 0x3Fu) * 255u / 63u);
    blue = uint8_t((value & 0x1Fu) * 255u / 31u);
}

static uint8_t expandMaskedChannel(uint32_t value, uint32_t mask, uint8_t defaultValue) {
    if (mask == 0u) return defaultValue;
    uint32_t shift = 0u;
    while (shift < 32u && ((mask >> shift) & 1u) == 0u) ++shift;
    uint32_t normalizedMask = mask >> shift;
    uint32_t bits = 0u;
    uint32_t temp = normalizedMask;
    while ((temp & 1u) != 0u && bits < 32u) {
        ++bits;
        temp >>= 1u;
    }
    if (bits == 0u || bits > 16u || temp != 0u) return defaultValue;
    const uint32_t maximum = (1u << bits) - 1u;
    const uint32_t channel = (value & mask) >> shift;
    return uint8_t((uint64_t(channel) * 255ull + maximum / 2u) / maximum);
}

static void writeDdsPixel(RgbaImage& image, int x, int y, const uint8_t color[4]) {
    if (x < 0 || y < 0 || x >= image.width || y >= image.height) return;
    const size_t pixel = (size_t(y) * size_t(image.width) + size_t(x)) * 4u;
    image.rgba[pixel + 0u] = color[0];
    image.rgba[pixel + 1u] = color[1];
    image.rgba[pixel + 2u] = color[2];
    image.rgba[pixel + 3u] = color[3];
}

static void buildDxtColorTable(uint16_t color0, uint16_t color1, bool allowTransparent, uint8_t table[4][4]) {
    decodeRgb565(color0, table[0][0], table[0][1], table[0][2]);
    table[0][3] = 255u;
    decodeRgb565(color1, table[1][0], table[1][1], table[1][2]);
    table[1][3] = 255u;

    if (!allowTransparent || color0 > color1) {
        for (int channel = 0; channel < 3; ++channel) {
            table[2][channel] = uint8_t((2u * uint32_t(table[0][channel]) + uint32_t(table[1][channel])) / 3u);
            table[3][channel] = uint8_t((uint32_t(table[0][channel]) + 2u * uint32_t(table[1][channel])) / 3u);
        }
        table[2][3] = 255u;
        table[3][3] = 255u;
    } else {
        for (int channel = 0; channel < 3; ++channel) {
            table[2][channel] = uint8_t((uint32_t(table[0][channel]) + uint32_t(table[1][channel])) / 2u);
            table[3][channel] = 0u;
        }
        table[2][3] = 255u;
        table[3][3] = 0u;
    }
}

static bool decodeDdsDxt(const std::vector<uint8_t>& data, const LeedsTextureEntry& entry, RgbaImage& image, std::string& errorMessage) {
    const bool dxt1 = entry.flags == LeedsDxt1;
    const bool dxt2 = entry.flags == LeedsDxt2;
    const bool dxt3 = entry.flags == LeedsDxt3 || dxt2;
    const bool dxt5 = entry.flags == LeedsDxt5;
    if (!dxt1 && !dxt3 && !dxt5) {
        errorMessage = "reVCS cannot read this DDS compression format.";
        return false;
    }

    const size_t blockBytes = dxt1 ? 8u : 16u;
    const size_t blocksWide = (size_t(entry.width) + 3u) / 4u;
    const size_t blocksHigh = (size_t(entry.height) + 3u) / 4u;
    if (blocksWide != 0u && blocksHigh > (std::numeric_limits<size_t>::max)() / blocksWide) {
        errorMessage = "The DDS file contains too many compressed blocks to load.";
        return false;
    }
    const size_t blockCount = blocksWide * blocksHigh;
    if (blockCount > (std::numeric_limits<size_t>::max)() / blockBytes) {
        errorMessage = "The DDS image data is too large to load.";
        return false;
    }
    const size_t payloadBytes = blockCount * blockBytes;
    if (!checkedTextureRange(entry.rasterOffset, payloadBytes, data.size())) {
        errorMessage = "The DDS compressed image data points outside the file.";
        return false;
    }

    const uint8_t* source = data.data() + entry.rasterOffset;
    for (size_t blockY = 0u; blockY < blocksHigh; ++blockY) {
        for (size_t blockX = 0u; blockX < blocksWide; ++blockX) {
            const uint8_t* block = source + (blockY * blocksWide + blockX) * blockBytes;
            uint8_t alphaValues[16];
            std::fill(std::begin(alphaValues), std::end(alphaValues), uint8_t(255));
            const uint8_t* colorBlock = block;

            if (dxt3) {
                uint64_t alphaBits = 0u;
                for (int byteIndex = 0; byteIndex < 8; ++byteIndex) alphaBits |= uint64_t(block[byteIndex]) << (byteIndex * 8u);
                for (int pixel = 0; pixel < 16; ++pixel) {
                    const uint8_t alpha4 = uint8_t((alphaBits >> (pixel * 4u)) & 0xFu);
                    alphaValues[pixel] = uint8_t(alpha4 * 17u);
                }
                colorBlock = block + 8u;
            } else if (dxt5) {
                const uint8_t alpha0 = block[0];
                const uint8_t alpha1 = block[1];
                uint8_t alphaTable[8] = {alpha0, alpha1, 0, 0, 0, 0, 0, 0};
                if (alpha0 > alpha1) {
                    for (uint32_t index = 1u; index <= 6u; ++index) {
                        alphaTable[index + 1u] = uint8_t(((7u - index) * uint32_t(alpha0) + index * uint32_t(alpha1)) / 7u);
                    }
                } else {
                    for (uint32_t index = 1u; index <= 4u; ++index) {
                        alphaTable[index + 1u] = uint8_t(((5u - index) * uint32_t(alpha0) + index * uint32_t(alpha1)) / 5u);
                    }
                    alphaTable[6] = 0u;
                    alphaTable[7] = 255u;
                }
                uint64_t alphaIndexBits = 0u;
                for (int byteIndex = 0; byteIndex < 6; ++byteIndex) alphaIndexBits |= uint64_t(block[2 + byteIndex]) << (byteIndex * 8u);
                for (int pixel = 0; pixel < 16; ++pixel) alphaValues[pixel] = alphaTable[(alphaIndexBits >> (pixel * 3u)) & 0x7u];
                colorBlock = block + 8u;
            }

            const uint16_t color0 = uint16_t(colorBlock[0]) | (uint16_t(colorBlock[1]) << 8u);
            const uint16_t color1 = uint16_t(colorBlock[2]) | (uint16_t(colorBlock[3]) << 8u);
            uint8_t colorTable[4][4] = {};
            buildDxtColorTable(color0, color1, dxt1, colorTable);
            const uint32_t colorBits = uint32_t(colorBlock[4]) |
                                       (uint32_t(colorBlock[5]) << 8u) |
                                       (uint32_t(colorBlock[6]) << 16u) |
                                       (uint32_t(colorBlock[7]) << 24u);

            for (int localY = 0; localY < 4; ++localY) {
                for (int localX = 0; localX < 4; ++localX) {
                    const int pixelIndex = localY * 4 + localX;
                    const uint32_t colorIndex = (colorBits >> (pixelIndex * 2u)) & 0x3u;
                    uint8_t color[4] = {
                        colorTable[colorIndex][0],
                        colorTable[colorIndex][1],
                        colorTable[colorIndex][2],
                        colorTable[colorIndex][3]
                    };
                    if (!dxt1 || color[3] != 0u) color[3] = alphaValues[pixelIndex];
                    if (dxt2) for (unsigned channel=0;channel<3;++channel)
                        color[channel] = color[3] ? uint8_t(std::min(255u,
                            (unsigned(color[channel])*255u+color[3]/2u)/color[3])) : 0u;
                    writeDdsPixel(image, int(blockX * 4u) + localX, int(blockY * 4u) + localY, color);
                }
            }
        }
    }
    return true;
}

static bool decodeDdsRgb(const std::vector<uint8_t>& data, const LeedsTextureEntry& entry, RgbaImage& image, std::string& errorMessage) {
    const uint32_t rgbBits = entry.reserved1;
    if (rgbBits != 24u && rgbBits != 32u) {
        errorMessage = "reVCS cannot read this DDS color depth.";
        return false;
    }
    const size_t bytesPerPixel = rgbBits / 8u;
    const size_t rowBytes = size_t(entry.width) * bytesPerPixel;
    if (rowBytes > (std::numeric_limits<size_t>::max)() / size_t(entry.height)) {
        errorMessage = "The DDS color data is too large to load.";
        return false;
    }
    const size_t payloadBytes = rowBytes * size_t(entry.height);
    if (!checkedTextureRange(entry.rasterOffset, payloadBytes, data.size())) {
        errorMessage = "The DDS color data points outside the file.";
        return false;
    }

    const uint8_t* source = data.data() + entry.rasterOffset;
    for (int y = 0; y < entry.height; ++y) {
        for (int x = 0; x < entry.width; ++x) {
            const uint8_t* pixelBytes = source + size_t(y) * rowBytes + size_t(x) * bytesPerPixel;
            uint32_t packed = uint32_t(pixelBytes[0]) | (uint32_t(pixelBytes[1]) << 8u) | (uint32_t(pixelBytes[2]) << 16u);
            if (bytesPerPixel == 4u) packed |= uint32_t(pixelBytes[3]) << 24u;
            uint8_t color[4] = {
                expandMaskedChannel(packed, entry.redMask, pixelBytes[2]),
                expandMaskedChannel(packed, entry.greenMask, pixelBytes[1]),
                expandMaskedChannel(packed, entry.blueMask, pixelBytes[0]),
                expandMaskedChannel(packed, entry.alphaMask, 255u)
            };
            writeDdsPixel(image, x, y, color);
        }
    }
    return true;
}

static bool decodeDdsTexture(const std::vector<uint8_t>& data, const LeedsTextureEntry& entry, RgbaImage& image, std::string& errorMessage) {
    if (entry.width <= 0 || entry.height <= 0) {
        errorMessage = "DDS texture has invalid dimensions.";
        return false;
    }
    const uint64_t pixelCount = uint64_t(entry.width) * uint64_t(entry.height);
    if (pixelCount > LeedsMaxDecodedTextureBytes / 4ull) {
        errorMessage = "DDS texture is too large to decode safely.";
        return false;
    }
    image.width = entry.width;
    image.height = entry.height;
    image.rgba.assign(size_t(pixelCount) * 4u, uint8_t(0));

    if ((entry.reserved0 & 0x4u) != 0u) {
        if (!decodeDdsDxt(data, entry, image, errorMessage)) return false;
    } else if ((entry.reserved0 & 0x40u) != 0u) {
        if (!decodeDdsRgb(data, entry, image, errorMessage)) return false;
    } else {
        errorMessage = "Unsupported DDS pixel format.";
        return false;
    }
    return finishDecodedTexture(image);
}

static uint32_t mipLimit(int width, int height, bool psp) {
    int dimension = psp ? std::min(width, height) : std::max(width, height);
    uint32_t levels = 1;
    while (dimension > 1) { dimension /= 2; ++levels; }
    return psp ? std::min(8u, levels) : levels;
}

static void editTextureAlpha(std::vector<uint8_t>& rgba, LeedsTextureAlpha mode, uint8_t cutoff) {
    if (mode == LeedsTextureAlpha::Keep) return;
    for (size_t i = 3; i < rgba.size(); i += 4) {
        rgba[i] = mode == LeedsTextureAlpha::Opaque || rgba[i] >= cutoff ? 255u : 0u;
    }
}

bool leedsEditImageLevels(RgbaImage& image, uint32_t count, LeedsTextureAlpha alpha,
    uint8_t cutoff, std::string& error) {
    if (image.width <= 0 || image.height <= 0 || image.width > 8192 || image.height > 8192 ||
        uint64_t(image.width) * image.height * 4u != image.rgba.size() ||
        count < 1 || count > mipLimit(image.width, image.height, false)) {
        error = "The requested number of mipmaps does not fit this image.";
        return false;
    }
    size_t total = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const auto size = size_t(std::max(1, image.width >> i)) * std::max(1, image.height >> i) * 4u;
        if (size > LeedsMaxDecodedTextureBytes - total) {
            error = "The mipmaps are too large to edit.";
            return false;
        }
        total += size;
        if (i && i <= image.mipLevels.size()) {
            const auto& mip = image.mipLevels[i - 1];
            if (mip.width != std::max(1, image.width >> i) ||
                mip.height != std::max(1, image.height >> i) || mip.rgba.size() != size) {
                error = "An existing mipmap has the wrong size.";
                return false;
            }
        }
    }
    if (image.mipLevels.size() >= count) image.mipLevels.resize(count - 1);
    editTextureAlpha(image.rgba, alpha, cutoff);
    if (alpha != LeedsTextureAlpha::Keep) image.ps2Alpha.clear();
    for (auto& mip : image.mipLevels) {
        editTextureAlpha(mip.rgba, alpha, cutoff);
        if (alpha != LeedsTextureAlpha::Keep) mip.ps2Alpha.clear();
    }
    while (image.mipLevels.size() + 1u < count) {
        const auto* previous = image.mipLevels.empty() ? nullptr : &image.mipLevels.back();
        const int w = previous ? previous->width : image.width;
        const int h = previous ? previous->height : image.height;
        const auto& rgba = previous ? previous->rgba : image.rgba;
        RgbaMipLevel next;
        next.width = std::max(1, w / 2); next.height = std::max(1, h / 2);
        next.rgba.resize(size_t(next.width) * next.height * 4u);
        for (int y = 0; y < next.height; ++y) {
            for (int x = 0; x < next.width; ++x) {
                unsigned sums[3] = {0, 0, 0}, a = 0, samples = 0;
                for (int yy = y * h / next.height; yy < (y + 1) * h / next.height; ++yy) {
                    for (int xx = x * w / next.width; xx < (x + 1) * w / next.width; ++xx) {
                        const auto* pixel = &rgba[(size_t(yy) * w + xx) * 4u];
                        for (int c = 0; c < 3; ++c) sums[c] += unsigned(pixel[c]) * pixel[3];
                        a += pixel[3]; ++samples;
                    }
                }
                auto* dest = &next.rgba[(size_t(y) * next.width + x) * 4u];
                for (int c = 0; c < 3; ++c) dest[c] = a ? uint8_t((sums[c] + a / 2) / a) : 0u;
                dest[3] = uint8_t((a + samples / 2) / samples);
            }
        }
        editTextureAlpha(next.rgba, alpha, cutoff);
        image.mipLevels.push_back(std::move(next));
    }
    error.clear();
    return true;
}

static uint16_t encodeRgb565(const uint8_t* rgb) {
    return uint16_t(((rgb[0] * 31u + 127u) / 255u << 11u) |
        ((rgb[1] * 63u + 127u) / 255u << 5u) | ((rgb[2] * 31u + 127u) / 255u));
}

static void appendDxtPixels(std::vector<uint8_t>& out, const std::vector<uint8_t>& rgba, int width, int height,
    LeedsDdsCompression compression, uint8_t cutoff) {
    const bool dxt1 = compression == LeedsDdsCompression::Dxt1;
    const bool dxt5 = compression == LeedsDdsCompression::Dxt5;
    const bool premultiplied = compression == LeedsDdsCompression::Dxt2;
    for (int y = 0; y < height; y += 4) for (int x = 0; x < width; x += 4) {
        uint8_t pixels[16][4];
        uint8_t low[3] = {255,255,255}, high[3] = {0,0,0};
        unsigned minAlpha = 255, maxAlpha = 0, used = 0;
        for (int i = 0; i < 16; ++i) {
            const auto* pixel = &rgba[(size_t(std::min(y + i / 4, height - 1)) * width +
                std::min(x + i % 4, width - 1)) * 4u];
            std::copy_n(pixel, 4, pixels[i]);
            minAlpha = std::min(minAlpha, unsigned(pixel[3])); maxAlpha = std::max(maxAlpha, unsigned(pixel[3]));
            if (dxt1 && pixel[3] < cutoff) continue;
            ++used;
            for (int c = 0; c < 3; ++c) {
                if (premultiplied) pixels[i][c] = uint8_t((unsigned(pixel[c]) * (((pixel[3] + 8u) / 17u) * 17u) + 127u) / 255u);
                low[c] = std::min(low[c], pixels[i][c]); high[c] = std::max(high[c], pixels[i][c]);
            }
        }
        uint64_t alphaBits = 0;
        if (dxt5) {
            unsigned table[8] = {maxAlpha, minAlpha,0,0,0,0,0,0};
            for (unsigned i = 1; i <= 6; ++i) table[i+1] = ((7-i)*maxAlpha+i*minAlpha)/7;
            out.push_back(uint8_t(maxAlpha)); out.push_back(uint8_t(minAlpha));
            for (int i = 0; i < 16; ++i) {
                unsigned best = 0; int distance = 256;
                for (unsigned k = 0; k < 8; ++k) {
                    const int d = std::abs(int(table[k]) - pixels[i][3]);
                    if (d < distance) { best = k; distance = d; }
                }
                alphaBits |= uint64_t(best) << (3*i);
            }
            for (int i = 0; i < 6; ++i) out.push_back(uint8_t(alphaBits >> (8*i)));
        } else if (!dxt1) {
            for (int i = 0; i < 16; ++i)
                alphaBits |= uint64_t((pixels[i][3] + 8u) / 17u) << (4*i);
            for (int i = 0; i < 8; ++i) out.push_back(uint8_t(alphaBits >> (8*i)));
        }
        const bool cutout = dxt1 && used < 16;
        uint16_t first = used ? encodeRgb565(high) : 0, second = used ? encodeRgb565(low) : 0;
        if (cutout) std::swap(first,second);
        else if (dxt1 && first == second) { if (first < 65535) ++first; else --second; }
        uint8_t table[4][4];
        buildDxtColorTable(first, second, dxt1, table);
        uint32_t bits = 0;
        for (int i = 0; i < 16; ++i) {
            unsigned best = 0;
            if (cutout && pixels[i][3] < cutoff) best = 3;
            else {
                int minimum = std::numeric_limits<int>::max();
                for (unsigned k = 0; k < (cutout ? 3u : 4u); ++k) {
                    int distance = 0;
                    for (int c = 0; c < 3; ++c) { int d = pixels[i][c] - table[k][c]; distance += d*d; }
                    if (distance < minimum) { minimum = distance; best = k; }
                }
            }
            bits |= best << (2*i);
        }
        for (uint16_t word : {first, second}) { out.push_back(uint8_t(word)); out.push_back(uint8_t(word >> 8)); }
        for (int i = 0; i < 4; ++i) out.push_back(uint8_t(bits >> (8*i)));
    }
}

bool leedsEncodeDds(RgbaImage image, LeedsDdsCompression compression, uint32_t count,
    LeedsTextureAlpha alpha, uint8_t cutoff, std::vector<uint8_t>& output, std::string& error) {
    const auto fourCC = uint32_t(compression);
    if (fourCC != 0 && fourCC != LeedsDxt1 && fourCC != LeedsDxt2 && fourCC != LeedsDxt3 && fourCC != LeedsDxt5) {
        error = "Choose a supported DDS compression."; return false;
    }
    if (!leedsEditImageLevels(image, count, alpha, cutoff, error)) return false;
    const uint32_t pitch = fourCC ? ((image.width+3)/4)*((image.height+3)/4)*(fourCC == LeedsDxt1 ? 8 : 16) : image.width*4;
    std::vector<uint8_t> out(128,0);
    writeU32(out,0,LeedsDdsMagic); writeU32(out,4,124);
    writeU32(out,8,0x1007u | (fourCC ? 0x80000u : 8u) | (count>1 ? 0x20000u : 0u));
    writeU32(out,12,image.height); writeU32(out,16,image.width); writeU32(out,20,pitch);
    writeU32(out,28,count); writeU32(out,76,32); writeU32(out,80,fourCC ? 4u : 0x41u);
    writeU32(out,84,fourCC);
    if (!fourCC) {
        writeU32(out,88,32); writeU32(out,92,0x00FF0000); writeU32(out,96,0x0000FF00);
        writeU32(out,100,0x000000FF); writeU32(out,104,0xFF000000);
    }
    writeU32(out,108,count>1 ? 0x401008 : 0x1000);
    for (uint32_t i=0; i<count; ++i) {
        const auto& bytes = i ? image.mipLevels[i-1].rgba : image.rgba;
        if (fourCC) appendDxtPixels(out,bytes,std::max(1,image.width >> i),std::max(1,image.height >> i),compression,cutoff);
        else for (size_t pixel=0; pixel<bytes.size(); pixel+=4)
            out.insert(out.end(),{bytes[pixel+2],bytes[pixel+1],bytes[pixel],bytes[pixel+3]});
    }
    output = std::move(out); error.clear(); return true;
}

static bool parseCtwStandaloneTex(const std::vector<uint8_t>& data, LeedsTextureEntry& entry) {
    if (data.size() < 12) return false;

    uint16_t width = readU16(data, 0x00);
    uint16_t height = readU16(data, 0x02);
    uint16_t marker = readU16(data, 0x04);
    uint16_t format = readU16(data, 0x06);
    uint32_t storedBytes = readU32(data, 0x08);

    if (!dimensionsReasonable(width, height)) return false;
    if ((marker & 0xFF00u) != 0x8C00u) return false;
    if (storedBytes == 0 || uint64_t(12u) + uint64_t(storedBytes) > uint64_t(data.size())) return false;

    entry = LeedsTextureEntry{};
    entry.name = "texture";
    entry.kind = TextureKind::CtwTex;
    entry.textureHeaderOffset = 0;
    entry.rasterOffset = 12;
    entry.blockSize = storedBytes;
    entry.flags = uint32_t(format) | (uint32_t(marker) << 16);
    entry.reserved0 = marker;
    entry.reserved1 = format;
    entry.width = width;
    entry.height = height;
    entry.widthPow2 = isPowerOfTwoInt(width) ? log2ExactInt(width) : 0;
    entry.heightPow2 = isPowerOfTwoInt(height) ? log2ExactInt(height) : 0;

    if (format == 0x0004u || format == 0x0104u) {
        uint32_t need = uint32_t(((uint32_t(width) + 3u) / 4u) * ((uint32_t(height) + 3u) / 4u) * 8u);
        if (storedBytes < need) return false;
        entry.bpp = 4;
        return true;
    }

    if (format == 0x0002u || format == 0x0102u) {
        uint32_t need = uint32_t(((uint32_t(width) + 7u) / 8u) * ((uint32_t(height) + 3u) / 4u) * 8u);
        if (storedBytes < need) return false;
        entry.bpp = 2;
        return true;
    }

    return false;
}

static bool rwBuildStampSupported(uint32_t stamp) {
    return RwGame(stamp) != eRwGame::Unknown;
}

static bool rwChunkHeaderValid(const std::vector<uint8_t>& data, size_t offset, size_t limit, uint32_t expectedType) {
    if (limit > data.size() || offset > limit || limit - offset < 12u) return false;
    uint32_t type = readU32(data, offset + 0u);
    uint32_t size = readU32(data, offset + 4u);
    uint32_t version = readU32(data, offset + 8u);
    if (type != expectedType || !rwBuildStampSupported(version)) return false;
    return size <= limit - offset - 12u;
}

static bool parseRwStringChunk(
    const std::vector<uint8_t>& data,
    size_t offset,
    size_t limit,
    std::string& textOut,
    size_t& nextOffsetOut
) {
    textOut.clear();
    nextOffsetOut = offset;
    if (!rwChunkHeaderValid(data, offset, limit, 0x02u)) return false;
    uint32_t size = readU32(data, offset + 4u);
    if (size > 1024u) return false;

    size_t payload = offset + 12u;
    for (uint32_t index = 0u; index < size; ++index) {
        unsigned char ch = data[payload + index];
        if (ch == 0u) break;
        if (ch < 32u || ch >= 127u) {
            textOut.clear();
            return false;
        }
        textOut.push_back(char(ch));
    }
    nextOffsetOut = payload + size_t(size);
    return true;
}

static std::string rwFixedAscii(const std::vector<uint8_t>& data, size_t offset, size_t length) {
    if (offset > data.size() || length > data.size() - offset) return {};
    std::string out;
    out.reserve(length);
    for (size_t i = 0; i < length; ++i) {
        unsigned char ch = data[offset + i];
        if (ch == 0u) break;
        if (ch < 32u || ch >= 127u) return {};
        out.push_back(char(ch));
    }
    return out;
}

static bool parseDesktopRwTxd(
    const std::vector<uint8_t>& data,
    std::vector<LeedsTextureEntry>& entriesOut,
    std::string& errorMessage
) {
    entriesOut.clear();
    if (data.size() < 32u ||
        readU32(data, 0u) != 0x16u ||
        RwGame(readU32(data, 8u)) == eRwGame::Unknown) {
        return false;
    }

    const uint64_t rootEnd64 = 12ull + readU32(data, 4u);
    if (rootEnd64 > data.size()) {
        errorMessage = "The PC RenderWare TXD file is incomplete.";
        return false;
    }
    const size_t rootEnd = size_t(rootEnd64);
    size_t cursor = 12u;

    if (!rwChunkHeaderValid(data, cursor, rootEnd, 0x01u)) {
        errorMessage = "The PC RenderWare TXD archive header is invalid.";
        return false;
    }

    const uint32_t dictionaryStructSize = readU32(data, cursor + 4u);
    if (dictionaryStructSize < 4u ||
        cursor + 12u + dictionaryStructSize > rootEnd) {
        errorMessage = "The PC RenderWare TXD archive header is incomplete.";
        return false;
    }

    const uint32_t textureCount = readU16(data, cursor + 12u);
    if (textureCount > 4096u) {
        errorMessage = "The PC RenderWare TXD archive contains too many textures to load.";
        return false;
    }

    cursor += 12u + size_t(dictionaryStructSize);
    entriesOut.reserve(textureCount);

    for (uint32_t textureIndex = 0u;
         textureIndex < textureCount;
         ++textureIndex) {
        if (!rwChunkHeaderValid(data, cursor, rootEnd, 0x15u)) {
            errorMessage = "PC RenderWare TXD ended before all textures were read.";
            entriesOut.clear();
            return false;
        }

        const size_t nativeEnd =
            cursor + 12u + size_t(readU32(data, cursor + 4u));
        const size_t nativeBase = cursor;
        size_t child = cursor + 12u;

        if (!rwChunkHeaderValid(data, child, nativeEnd, 0x01u)) {
            errorMessage = "PC RenderWare texture has an invalid data block.";
            entriesOut.clear();
            return false;
        }

        const uint32_t structSize = readU32(data, child + 4u);
        const size_t payload = child + 12u;
        if (structSize < 88u ||
            payload + size_t(structSize) > nativeEnd) {
            errorMessage = "The PC RenderWare texture header is incomplete.";
            entriesOut.clear();
            return false;
        }

        const uint32_t platformId = readU32(data, payload + 0u);
        if (platformId != 8u && platformId != 9u) {
            errorMessage = "PC RenderWare TXD contains a non-PC texture.";
            entriesOut.clear();
            return false;
        }

        const uint32_t rasterFormat = readU32(data, payload + 72u);
        uint32_t d3dFormat = readU32(data, payload + 76u);
        const uint16_t width = readU16(data, payload + 80u);
        const uint16_t height = readU16(data, payload + 82u);
        const uint8_t depth = data[payload + 84u];
        const uint8_t mipCount = data[payload + 85u];
        const uint8_t rasterType = data[payload + 86u];
        const uint8_t flags = data[payload + 87u];
        if (platformId == 8u) {
            // # D3D8 stores hasAlpha at +76 and compression 0..5 at +87. D3D9 stores D3DFORMAT at +76 and raster flags at +87.
            if (flags > 5u) {
                errorMessage = "The Direct3D 8 texture uses an invalid compression format.";
                entriesOut.clear();
                return false;
            }
            if (flags == 1u) d3dFormat = LeedsDxt1;
            else if (flags == 2u) d3dFormat = LeedsDxt2;
            else if (flags == 3u) d3dFormat = LeedsDxt3;
            else if (flags == 4u || flags == 5u) d3dFormat = LeedsDxt5;
            else d3dFormat = 0u;
        }

        if (!dimensionsReasonable(int(width), int(height)) ||
            mipCount == 0u || mipCount > 16u) {
            errorMessage = "The PC RenderWare texture has an invalid size or number of smaller image levels.";
            entriesOut.clear();
            return false;
        }

        size_t rasterCursor = payload + 88u;

        // # PC palettes, when present, precede the mip payloads.
        const bool pal8 = (rasterFormat & 0x2000u) != 0u;
        const bool pal4 = (rasterFormat & 0x4000u) != 0u;
        if (pal8) {
            if (rasterCursor + 256u * 4u > payload + structSize) {
                errorMessage = "The PC RenderWare texture color palette is incomplete.";
                entriesOut.clear();
                return false;
            }
            rasterCursor += 256u * 4u;
        } else if (pal4) {
            // # GTA SA PC PAL4 data is uncommon. Reserve the conventional 32-entry PC palette so unsupported PAL4 files fail safely later.
            if (rasterCursor + 32u * 4u > payload + structSize) {
                errorMessage = "The PC RenderWare texture color palette is incomplete.";
                entriesOut.clear();
                return false;
            }
            rasterCursor += 32u * 4u;
        }

        if (rasterCursor + 4u > payload + structSize) {
            errorMessage = "The PC RenderWare texture has no pixel data.";
            entriesOut.clear();
            return false;
        }

        const uint32_t rasterBytes = readU32(data, rasterCursor);
        rasterCursor += 4u;
        if (uint64_t(rasterCursor) + uint64_t(rasterBytes) >
            uint64_t(payload) + uint64_t(structSize)) {
            errorMessage = "The PC RenderWare texture pixel data is incomplete.";
            entriesOut.clear();
            return false;
        }

        // # Validate every declared mip, including levels not displayed.
        size_t mipCursor = rasterCursor + rasterBytes;
        for (uint32_t mip = 1u; mip < mipCount; ++mip) {
            if (mipCursor + 4u > payload + structSize) {
                errorMessage = "A smaller image level in the PC RenderWare texture has an incomplete header.";
                entriesOut.clear(); return false;
            }
            const uint32_t size = readU32(data, mipCursor);
            mipCursor += 4u;
            if (uint64_t(mipCursor) + size > uint64_t(payload) + structSize) {
                errorMessage = "A smaller image level in the PC RenderWare texture has incomplete pixel data.";
                entriesOut.clear(); return false;
            }
            mipCursor += size;
        }

        LeedsTextureEntry entry;
        entry.name = rwFixedAscii(data, payload + 8u, 32u);
        if (entry.name.empty()) {
            entry.name = "texture_" + std::to_string(textureIndex);
        }
        entry.kind = TextureKind::RwPc;
        entry.containerBase = uint32_t(nativeBase);
        entry.textureHeaderOffset = uint32_t(payload);
        entry.rasterOffset = uint32_t(rasterCursor);
        entry.blockSize = rasterBytes;
        entry.flags = d3dFormat;
        entry.reserved0 = rasterFormat;
        entry.reserved1 =
            uint32_t(depth) |
            (uint32_t(rasterType) << 8u) |
            (uint32_t(flags) << 16u);
        entry.width = int(width);
        entry.height = int(height);
        entry.bpp = depth;
        entry.mipCount = mipCount;
        entriesOut.push_back(entry);

        cursor = nativeEnd;
        if (rwChunkHeaderValid(data, cursor, rootEnd, 0x03u)) {
            cursor += 12u + size_t(readU32(data, cursor + 4u));
        }
    }

    errorMessage.clear();
    return true;
}

static uint32_t ctwPart1By1(uint32_t value) {
    value &= 0x0000FFFFu;
    value = (value | (value << 8)) & 0x00FF00FFu;
    value = (value | (value << 4)) & 0x0F0F0F0Fu;
    value = (value | (value << 2)) & 0x33333333u;
    value = (value | (value << 1)) & 0x55555555u;
    return value;
}

static uint32_t ctwMortonIndex(uint32_t x, uint32_t y) {
    return ctwPart1By1(x) | (ctwPart1By1(y) << 1);
}

static uint8_t ctwExpand3(uint32_t value) {
    value &= 0x7u;
    return uint8_t((value << 5) | (value << 2) | (value >> 1));
}

static uint8_t ctwExpand4(uint32_t value) {
    value &= 0xFu;
    return uint8_t((value << 4) | value);
}

static uint8_t ctwExpand5(uint32_t value) {
    value &= 0x1Fu;
    return uint8_t((value << 3) | (value >> 2));
}

static void ctwPvrtcColorA(uint32_t colorData, uint8_t out[4]) {
    if (colorData & 0x8000u) {
        out[0] = ctwExpand5((colorData >> 10) & 0x1Fu);
        out[1] = ctwExpand5((colorData >> 5) & 0x1Fu);
        out[2] = ctwExpand4((colorData >> 1) & 0x0Fu);
        out[3] = 255;
    } else {
        out[0] = ctwExpand4((colorData >> 8) & 0x0Fu);
        out[1] = ctwExpand4((colorData >> 4) & 0x0Fu);
        out[2] = ctwExpand3((colorData >> 1) & 0x07u);
        out[3] = ctwExpand3((colorData >> 12) & 0x07u);
    }
}

static void ctwPvrtcColorB(uint32_t colorData, uint8_t out[4]) {
    if (colorData & 0x80000000u) {
        out[0] = ctwExpand5((colorData >> 26) & 0x1Fu);
        out[1] = ctwExpand5((colorData >> 21) & 0x1Fu);
        out[2] = ctwExpand5((colorData >> 16) & 0x1Fu);
        out[3] = 255;
    } else {
        out[0] = ctwExpand4((colorData >> 24) & 0x0Fu);
        out[1] = ctwExpand4((colorData >> 20) & 0x0Fu);
        out[2] = ctwExpand4((colorData >> 16) & 0x0Fu);
        out[3] = ctwExpand3((colorData >> 28) & 0x07u);
    }
}

static bool decodeCtwPvrtcTexture(const std::vector<uint8_t>& data, const LeedsTextureEntry& entry, RgbaImage& image, std::string& errorMessage) {
    int width = entry.width;
    int height = entry.height;
    if (width <= 0 || height <= 0) {
        errorMessage = "Invalid CTW TEX dimensions.";
        return false;
    }

    bool twoBpp = (uint16_t(entry.flags & 0xFFFFu) == 0x0002u || uint16_t(entry.flags & 0xFFFFu) == 0x0102u);
    uint32_t blockWidth = twoBpp ? 8u : 4u;
    uint32_t blockHeight = 4u;
    uint32_t blocksX = uint32_t((uint32_t(width) + blockWidth - 1u) / blockWidth);
    uint32_t blocksY = uint32_t((uint32_t(height) + blockHeight - 1u) / blockHeight);
    uint64_t need = uint64_t(blocksX) * uint64_t(blocksY) * 8ull;
    if (uint64_t(entry.rasterOffset) + need > uint64_t(data.size())) {
        errorMessage = "The CTW TEX compressed pixel data is incomplete.";
        return false;
    }

    image.width = width;
    image.height = height;
    image.rgba.assign(size_t(width) * size_t(height) * 4u, 255);

    const uint8_t* src = data.data() + entry.rasterOffset;
    bool mortonBlocks = isPowerOfTwoInt(int(blocksX)) && isPowerOfTwoInt(int(blocksY));
    uint32_t blockCount = blocksX * blocksY;
    if (mortonBlocks && ctwMortonIndex(blocksX - 1u, blocksY - 1u) >= blockCount) mortonBlocks = false;

    for (uint32_t by = 0; by < blocksY; ++by) {
        for (uint32_t bx = 0; bx < blocksX; ++bx) {
            uint32_t blockIndex = mortonBlocks ? ctwMortonIndex(bx, by) : (by * blocksX + bx);
            size_t pos = size_t(blockIndex) * 8u;
            if (pos + 8u > size_t(need)) continue;

            uint32_t modulation = uint32_t(src[pos + 0]) | (uint32_t(src[pos + 1]) << 8) | (uint32_t(src[pos + 2]) << 16) | (uint32_t(src[pos + 3]) << 24);
            uint32_t colorData = uint32_t(src[pos + 4]) | (uint32_t(src[pos + 5]) << 8) | (uint32_t(src[pos + 6]) << 16) | (uint32_t(src[pos + 7]) << 24);

            uint8_t colorA[4] = {};
            uint8_t colorB[4] = {};
            ctwPvrtcColorA(colorData, colorA);
            ctwPvrtcColorB(colorData, colorB);

            for (uint32_t py = 0; py < blockHeight; ++py) {
                for (uint32_t px = 0; px < blockWidth; ++px) {
                    uint32_t x = bx * blockWidth + px;
                    uint32_t y = by * blockHeight + py;
                    if (x >= uint32_t(width) || y >= uint32_t(height)) continue;

                    uint32_t weight = 0;
                    if (twoBpp) {
                        uint32_t bit = (modulation >> (py * blockWidth + px)) & 0x1u;
                        weight = bit ? 8u : 0u;
                    } else {
                        uint32_t code = (modulation >> (2u * (py * blockWidth + px))) & 0x3u;
                        static const uint32_t weights[4] = {0u, 3u, 5u, 8u};
                        weight = weights[code];
                    }

                    size_t dst = (size_t(y) * size_t(width) + size_t(x)) * 4u;
                    for (int ch = 0; ch < 4; ++ch) {
                        image.rgba[dst + size_t(ch)] = uint8_t((uint32_t(colorA[ch]) * (8u - weight) + uint32_t(colorB[ch]) * weight) / 8u);
                    }
                }
            }
        }
    }

    return finishDecodedTexture(image);
}

static bool decodeCtwUnknownTexture(const std::vector<uint8_t>& data, const LeedsTextureEntry& entry, RgbaImage& image, std::string& errorMessage) {
    int width = entry.width;
    int height = entry.height;
    if (width <= 0 || height <= 0) {
        errorMessage = "Invalid CTW TEX dimensions.";
        return false;
    }

    image.width = width;
    image.height = height;
    image.rgba.assign(size_t(width) * size_t(height) * 4u, 255);
    const uint8_t* src = data.data() + entry.rasterOffset;
    uint32_t available = entry.blockSize;
    for (size_t i = 0; i < size_t(width) * size_t(height); ++i) {
        uint8_t v = available ? src[i % available] : 0;
        image.rgba[i * 4 + 0] = v;
        image.rgba[i * 4 + 1] = v;
        image.rgba[i * 4 + 2] = v;
        image.rgba[i * 4 + 3] = 255;
    }
    return finishDecodedTexture(image);
}

// # PS2 - Swizzled indices
static uint32_t swizzlePs2Index(int x, int y, int logw) {
    uint32_t nx = uint32_t(x & 7) ^ (uint32_t(((y >> 1) ^ (y >> 2)) << 2));
    nx = (nx & 7) | (uint32_t((x >> 1) & ~7));
    uint32_t ny = uint32_t(y & 1) | uint32_t((y >> 1) & ~1);
    uint32_t n = uint32_t((y >> 1) & 1) | (uint32_t((x >> 3) & 1) << 1);
    return n | (nx << 2) | (ny << uint32_t(logw - 1 + 2));
}

static int log2Width(int width) {
    int logw = 0;
    int value = 1;
    while (value < width) {
        value <<= 1;
        ++logw;
    }
    return logw;
}

static std::vector<uint8_t> unswizzlePs2Indices(const std::vector<uint8_t>& indices, int width, int height) {
    if (width <= 0 || height <= 0 || indices.size() < size_t(width) * size_t(height)) return {};
    std::vector<uint8_t> out(size_t(width) * size_t(height), 0u);
    const int logw = log2Width(width);
    const uint32_t mask = (logw + 2 >= 31) ? 0xFFFFFFFFu : ((1u << uint32_t(logw + 2)) - 1u);
    for (int y0 = 0; y0 < height; y0 += 4) {
        const int rows = std::min(4, height - y0);
        const size_t base = size_t(y0) * size_t(width);
        const size_t sliceCount = size_t(rows) * size_t(width);
        std::vector<uint8_t> slice(indices.begin() + base, indices.begin() + base + sliceCount);
        for (int i = 0; i < rows; ++i) {
            for (int x = 0; x < width; ++x) {
                const uint32_t source = swizzlePs2Index(x, y0 + i, logw) & mask;
                if (source < slice.size())
                    out[base + size_t(i) * size_t(width) + size_t(x)] = slice[source];
            }
        }
    }
    return out;
}

static std::vector<uint8_t> swizzlePs2Indices(const std::vector<uint8_t>& linear, int width, int height) {
    if (width <= 0 || height <= 0 || linear.size() < size_t(width) * size_t(height)) return {};
    std::vector<uint8_t> out(size_t(width) * size_t(height), 0u);
    const int logw = log2Width(width);
    const uint32_t mask = (logw + 2 >= 31) ? 0xFFFFFFFFu : ((1u << uint32_t(logw + 2)) - 1u);
    for (int y0 = 0; y0 < height; y0 += 4) {
        const int rows = std::min(4, height - y0);
        const size_t base = size_t(y0) * size_t(width);
        const size_t sliceCount = size_t(rows) * size_t(width);
        std::vector<uint8_t> slice(sliceCount, 0u);
        for (int i = 0; i < rows; ++i) {
            for (int x = 0; x < width; ++x) {
                const uint32_t target = swizzlePs2Index(x, y0 + i, logw) & mask;
                if (target < slice.size())
                    slice[target] = linear[base + size_t(i) * size_t(width) + size_t(x)];
            }
        }
        std::copy(slice.begin(), slice.end(), out.begin() + base);
    }
    return out;
}

static void convertClutPs2(std::vector<uint8_t>& indices) {
    static const uint8_t mapping[4] = {0x00, 0x10, 0x08, 0x18};
    for (uint8_t& value : indices) {
        value = uint8_t((value & uint8_t(~0x18)) | mapping[(value & 0x18) >> 3]);
    }
}

static std::vector<uint8_t> inverseConvertClutPs2(std::vector<uint8_t> indices) {
    for (uint8_t& value : indices) {
        uint8_t group = value & 0x18;
        uint8_t original = 0;
        if (group == 0x00) original = 0x00;
        else if (group == 0x10) original = 0x08;
        else if (group == 0x08) original = 0x10;
        else original = 0x18;
        value = uint8_t((value & uint8_t(~0x18)) | original);
    }
    return indices;
}

static std::vector<uint8_t> expandNibblesLoFirst(const uint8_t* bytes, size_t byteCount, size_t pixelCount) {
    std::vector<uint8_t> indices(pixelCount);
    for (size_t i = 0; i < pixelCount; ++i) {
        uint8_t b = bytes[i / 2];
        indices[i] = (i & 1) ? uint8_t(b >> 4) : uint8_t(b & 0x0F);
    }
    return indices;
}

static std::vector<uint8_t> packNibblesLoFirst(const std::vector<uint8_t>& indices) {
    std::vector<uint8_t> bytes((indices.size() + 1) / 2, 0);
    for (size_t i = 0; i < indices.size(); ++i) {
        if (i & 1) bytes[i / 2] |= uint8_t((indices[i] & 0x0F) << 4);
        else bytes[i / 2] |= uint8_t(indices[i] & 0x0F);
    }
    return bytes;
}

static void flipRgbaRowsInPlace(RgbaImage& image) {
    if (image.width <= 0 || image.height <= 1 || image.rgba.empty()) return;
    size_t rowBytes = size_t(image.width) * 4u;
    std::vector<uint8_t> temp(rowBytes);
    for (int y = 0; y < image.height / 2; ++y) {
        size_t top = size_t(y) * rowBytes;
        size_t bottom = size_t(image.height - 1 - y) * rowBytes;
        std::copy(image.rgba.begin() + top, image.rgba.begin() + top + rowBytes, temp.begin());
        std::copy(image.rgba.begin() + bottom, image.rgba.begin() + bottom + rowBytes, image.rgba.begin() + top);
        std::copy(temp.begin(), temp.end(), image.rgba.begin() + bottom);
        if (image.ps2Alpha.size() == size_t(image.width) * size_t(image.height)) {
            const size_t topAlpha = size_t(y) * size_t(image.width);
            const size_t bottomAlpha = size_t(image.height - 1 - y) * size_t(image.width);
            std::swap_ranges(image.ps2Alpha.begin() + topAlpha,
                image.ps2Alpha.begin() + topAlpha + size_t(image.width),
                image.ps2Alpha.begin() + bottomAlpha);
        }
    }
}

static RgbaImage flippedRgbaRowsCopy(const RgbaImage& image) {
    RgbaImage copy = image;
    flipRgbaRowsInPlace(copy);
    return copy;
}

static bool finishDecodedTexture(RgbaImage&) {
    return true;
}

// # PSP - Swizzled bytes
static std::vector<uint8_t> unswizzlePspBytes(const uint8_t* source, size_t sourceSize, int width, int height, int bytesPerPixelNumerator, int bytesPerPixelDenominator) {
    int minWidth = 16;
    if (bytesPerPixelNumerator == 4 && bytesPerPixelDenominator == 1) minWidth = 4;
    if (bytesPerPixelNumerator == 1 && bytesPerPixelDenominator == 2) minWidth = 32;
    int bufw = std::max(width, minWidth);
    int stride = (bufw * bytesPerPixelNumerator) / bytesPerPixelDenominator;
    int rowBytes = (width * bytesPerPixelNumerator) / bytesPerPixelDenominator;
    std::vector<uint8_t> temp(size_t(stride) * size_t(height), 0);
    int nbx = stride / 16;
    int nby = (height + 7) / 8;
    size_t sourcePos = 0;
    for (int yb = 0; yb < nby; ++yb) {
        int rowBase = yb * 8 * stride;
        for (int xb = 0; xb < nbx; ++xb) {
            int blockBase = rowBase + xb * 16;
            int destOffset = blockBase;
            for (int n = 0; n < 8; ++n) {
                if (sourcePos + 16 <= sourceSize && destOffset + 16 <= int(temp.size())) {
                    std::copy(source + sourcePos, source + sourcePos + 16, temp.begin() + destOffset);
                }
                sourcePos += 16;
                destOffset += stride;
            }
        }
    }
    std::vector<uint8_t> out(size_t(rowBytes) * size_t(height));
    for (int y = 0; y < height; ++y) {
        std::copy(temp.begin() + size_t(y) * size_t(stride), temp.begin() + size_t(y) * size_t(stride) + rowBytes, out.begin() + size_t(y) * size_t(rowBytes));
    }
    return out;
}

static std::vector<uint8_t> swizzlePspBytes(const uint8_t* linear, size_t linearSize, int width, int height, int bytesPerPixelNumerator, int bytesPerPixelDenominator) {
    int minWidth = 16;
    if (bytesPerPixelNumerator == 4 && bytesPerPixelDenominator == 1) minWidth = 4;
    if (bytesPerPixelNumerator == 1 && bytesPerPixelDenominator == 2) minWidth = 32;
    int bufw = std::max(width, minWidth);
    int stride = (bufw * bytesPerPixelNumerator) / bytesPerPixelDenominator;
    int rowBytes = (width * bytesPerPixelNumerator) / bytesPerPixelDenominator;
    std::vector<uint8_t> temp(size_t(stride) * size_t(height), 0);
    for (int y = 0; y < height; ++y) {
        std::copy(linear + size_t(y) * size_t(rowBytes), linear + size_t(y) * size_t(rowBytes) + rowBytes, temp.begin() + size_t(y) * size_t(stride));
    }
    std::vector<uint8_t> out(linearSize, 0);
    int nbx = stride / 16;
    int nby = (height + 7) / 8;
    size_t outPos = 0;
    for (int yb = 0; yb < nby; ++yb) {
        int rowBase = yb * 8 * stride;
        for (int xb = 0; xb < nbx; ++xb) {
            int blockBase = rowBase + xb * 16;
            int sourceOffset = blockBase;
            for (int n = 0; n < 8; ++n) {
                if (outPos + 16 <= out.size() && sourceOffset + 16 <= int(temp.size())) {
                    std::copy(temp.begin() + sourceOffset, temp.begin() + sourceOffset + 16, out.begin() + outPos);
                }
                outPos += 16;
                sourceOffset += stride;
            }
        }
    }
    return out;
}

static uint32_t bytesForTextureLevel(int width, int height, uint8_t bpp) {
    if (width <= 0 || height <= 0) return 0;

    uint64_t pixelCount = uint64_t(width) * uint64_t(height);
    uint64_t byteCount = 0;

    if (bpp == 4) byteCount = (pixelCount + 1u) / 2u;
    else if (bpp == 8) byteCount = pixelCount;
    else if (bpp == 16) byteCount = pixelCount * 2u;
    else if (bpp == 32) byteCount = pixelCount * 4u;

    if (byteCount > 0xFFFFFFFFu) return 0;
    return uint32_t(byteCount);
}

// # Skip the smaller mipmaps too. Otherwise we can end up reading the last one as colours.
static uint32_t rasterPayloadBytesBeforePalette(const LeedsTextureEntry& entry) {
    int mipCount = int(entry.mipCount);
    if (mipCount <= 0) mipCount = 1;
    if (mipCount > 16) mipCount = 16;

    uint64_t total = 0;
    int width = entry.width;
    int height = entry.height;

    for (int level = 0; level < mipCount; ++level) {
        total += bytesForTextureLevel(width, height, entry.bpp);
        if (total > 0xFFFFFFFFu) return 0;
        width = std::max(1, width >> 1);
        height = std::max(1, height >> 1);
    }

    return uint32_t(total);
}

static bool paletteLooksUseful(const std::vector<uint8_t>& data, uint32_t paletteStart, uint32_t paletteBytes) {
    if (size_t(paletteStart) + paletteBytes > data.size()) return false;

    int nonZero = 0;
    int nonPad = 0;
    int varied = 0;
    uint32_t first = readU32(data, paletteStart);

    for (uint32_t offset = 0; offset + 4 <= paletteBytes; offset += 4) {
        uint32_t value = readU32(data, paletteStart + offset);
        if (value != 0) ++nonZero;
        if (value != 0xAAAAAAAAu && value != 0xCCCCCCCCu && value != 0x00000000u) ++nonPad;
        if (value != first) ++varied;
    }

    return nonZero > 0 && nonPad > 0 && varied > 0;
}

static bool findPaletteStartForEntry(const std::vector<uint8_t>& data, const LeedsTextureEntry& entry, int paletteEntries, uint32_t& paletteStartOut) {
    uint32_t paletteBytes = uint32_t(paletteEntries * 4);
    std::vector<uint32_t> paletteStartCandidates;

    if (isPspTextureKind(entry.kind) && entry.blockSize >= paletteBytes) {
        paletteStartCandidates.push_back(entry.rasterOffset + entry.blockSize - paletteBytes);
    }

    uint32_t payloadBytes = rasterPayloadBytesBeforePalette(entry);
    if (payloadBytes != 0) {
        paletteStartCandidates.push_back(entry.rasterOffset + payloadBytes);
    }

    if (!isPspTextureKind(entry.kind) && entry.blockSize >= paletteBytes) {
        paletteStartCandidates.push_back(entry.rasterOffset + entry.blockSize - paletteBytes);
    }

    std::vector<uint32_t> uniqueCandidates;
    for (uint32_t candidate : paletteStartCandidates) {
        if (std::find(uniqueCandidates.begin(), uniqueCandidates.end(), candidate) == uniqueCandidates.end()) {
            uniqueCandidates.push_back(candidate);
        }
    }

    for (uint32_t candidate : uniqueCandidates) {
        if (size_t(candidate) + paletteBytes <= data.size() && paletteLooksUseful(data, candidate, paletteBytes)) {
            paletteStartOut = candidate;
            return true;
        }
    }

    for (uint32_t candidate : uniqueCandidates) {
        if (size_t(candidate) + paletteBytes <= data.size()) {
            paletteStartOut = candidate;
            return true;
        }
    }

    return false;
}

static std::vector<uint8_t> readPalette(const std::vector<uint8_t>& data, const LeedsTextureEntry& entry, int paletteEntries, bool ps2Alpha) {
    std::vector<uint8_t> palette(size_t(paletteEntries) * 4, 0);
    uint32_t paletteBytes = uint32_t(paletteEntries * 4);

    std::vector<uint32_t> paletteStartCandidates;

    if (isPspTextureKind(entry.kind) && entry.blockSize >= paletteBytes) {
        paletteStartCandidates.push_back(entry.rasterOffset + entry.blockSize - paletteBytes);
    }

    uint32_t payloadBytes = rasterPayloadBytesBeforePalette(entry);
    if (payloadBytes != 0) {
        paletteStartCandidates.push_back(entry.rasterOffset + payloadBytes);
    }

    if (!isPspTextureKind(entry.kind) && entry.blockSize >= paletteBytes) {
        paletteStartCandidates.push_back(entry.rasterOffset + entry.blockSize - paletteBytes);
    }

    std::vector<uint32_t> uniqueCandidates;
    for (uint32_t candidate : paletteStartCandidates) {
        if (std::find(uniqueCandidates.begin(), uniqueCandidates.end(), candidate) == uniqueCandidates.end()) {
            uniqueCandidates.push_back(candidate);
        }
    }

    uint32_t paletteStart = 0;
    bool havePalette = false;
    for (uint32_t candidate : uniqueCandidates) {
        if (size_t(candidate) + paletteBytes <= data.size() && paletteLooksUseful(data, candidate, paletteBytes)) {
            paletteStart = candidate;
            havePalette = true;
            break;
        }
    }

    if (!havePalette) {
        for (uint32_t candidate : uniqueCandidates) {
            if (size_t(candidate) + paletteBytes <= data.size()) {
                paletteStart = candidate;
                havePalette = true;
                break;
            }
        }
    }

    if (!havePalette) return palette;

    for (int i = 0; i < paletteEntries; ++i) {
        uint8_t r = data[paletteStart + i * 4 + 0];
        uint8_t g = data[paletteStart + i * 4 + 1];
        uint8_t b = data[paletteStart + i * 4 + 2];
        uint8_t a = data[paletteStart + i * 4 + 3];
        if (ps2Alpha) a = uint8_t(std::min(255, int(a) * 255 / 128));
        palette[size_t(i) * 4 + 0] = r;
        palette[size_t(i) * 4 + 1] = g;
        palette[size_t(i) * 4 + 2] = b;
        palette[size_t(i) * 4 + 3] = a;
    }
    return palette;
}

static int nearestPaletteIndex(const std::vector<uint8_t>& palette, int paletteEntries, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    int bestIndex = 0;
    int bestScore = (std::numeric_limits<int>::max)();
    for (int i = 0; i < paletteEntries; ++i) {
        int dr = int(r) - int(palette[size_t(i) * 4 + 0]);
        int dg = int(g) - int(palette[size_t(i) * 4 + 1]);
        int db = int(b) - int(palette[size_t(i) * 4 + 2]);
        int da = int(a) - int(palette[size_t(i) * 4 + 3]);
        int score = dr * dr + dg * dg + db * db + (da * da) / 2;
        if (score < bestScore) {
            bestScore = score;
            bestIndex = i;
        }
    }
    return bestIndex;
}

struct PaletteSourceColor {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 0;
    uint32_t count = 0;
};

struct PaletteBucket {
    std::vector<size_t> indices;
};

static int paletteSourceChannel(const PaletteSourceColor& color, int channel) {
    if (channel == 0) return color.r;
    if (channel == 1) return color.g;
    if (channel == 2) return color.b;
    return color.a;
}

static uint64_t paletteBucketWeight(const std::vector<PaletteSourceColor>& colors, const PaletteBucket& bucket) {
    uint64_t weight = 0;
    for (size_t index : bucket.indices) weight += colors[index].count;
    return weight;
}

static int paletteBucketRange(const std::vector<PaletteSourceColor>& colors, const PaletteBucket& bucket, int channel) {
    if (bucket.indices.empty()) return 0;
    int lo = 255;
    int hi = 0;
    for (size_t index : bucket.indices) {
        int value = paletteSourceChannel(colors[index], channel);
        lo = std::min(lo, value);
        hi = std::max(hi, value);
    }
    return hi - lo;
}

static std::vector<uint8_t> buildPaletteFromReplacementImage(const RgbaImage& image, int paletteEntries, bool ps2Alpha) {
    std::map<uint32_t, uint32_t> histogram;

    size_t pixelCount = size_t(image.width) * size_t(image.height);
    for (size_t i = 0; i < pixelCount; ++i) {
        uint8_t r = image.rgba[i * 4 + 0];
        uint8_t g = image.rgba[i * 4 + 1];
        uint8_t b = image.rgba[i * 4 + 2];
        uint8_t a = image.rgba[i * 4 + 3];

        if (a < 8) {
            r = 0;
            g = 0;
            b = 0;
            a = 0;
        }

        uint32_t key =
            uint32_t(r) |
            (uint32_t(g) << 8) |
            (uint32_t(b) << 16) |
            (uint32_t(a) << 24);
        histogram[key]++;
    }

    std::vector<PaletteSourceColor> colors;
    colors.reserve(histogram.size());
    for (const auto& item : histogram) {
        PaletteSourceColor color;
        color.r = uint8_t(item.first & 0xFF);
        color.g = uint8_t((item.first >> 8) & 0xFF);
        color.b = uint8_t((item.first >> 16) & 0xFF);
        color.a = uint8_t((item.first >> 24) & 0xFF);
        color.count = item.second;
        colors.push_back(color);
    }

    std::vector<PaletteSourceColor> paletteColors;

    if (colors.size() <= size_t(paletteEntries)) {
        paletteColors = colors;
        std::sort(paletteColors.begin(), paletteColors.end(), [](const PaletteSourceColor& lhs, const PaletteSourceColor& rhs) {
            if ((lhs.a < 8) != (rhs.a < 8)) return lhs.a < 8;
            if (lhs.count != rhs.count) return lhs.count > rhs.count;
            if (lhs.r != rhs.r) return lhs.r < rhs.r;
            if (lhs.g != rhs.g) return lhs.g < rhs.g;
            return lhs.b < rhs.b;
        });
    } else {
        std::vector<PaletteBucket> buckets;
        PaletteBucket initial;
        initial.indices.reserve(colors.size());
        for (size_t i = 0; i < colors.size(); ++i) initial.indices.push_back(i);
        buckets.push_back(std::move(initial));

        while (buckets.size() < size_t(paletteEntries)) {
            size_t bestBucket = SIZE_MAX;
            int bestChannel = 0;
            uint64_t bestScore = 0;

            for (size_t i = 0; i < buckets.size(); ++i) {
                if (buckets[i].indices.size() <= 1) continue;

                int ranges[4] = {
                    paletteBucketRange(colors, buckets[i], 0),
                    paletteBucketRange(colors, buckets[i], 1),
                    paletteBucketRange(colors, buckets[i], 2),
                    paletteBucketRange(colors, buckets[i], 3)
                };

                int channel = 0;
                if (ranges[1] > ranges[channel]) channel = 1;
                if (ranges[2] > ranges[channel]) channel = 2;
                if (ranges[3] > ranges[channel]) channel = 3;

                uint64_t score = uint64_t(ranges[channel]) * std::max<uint64_t>(1, paletteBucketWeight(colors, buckets[i]));
                if (score > bestScore) {
                    bestScore = score;
                    bestBucket = i;
                    bestChannel = channel;
                }
            }

            if (bestBucket == SIZE_MAX) break;

            PaletteBucket bucket = std::move(buckets[bestBucket]);
            std::sort(bucket.indices.begin(), bucket.indices.end(), [&](size_t lhs, size_t rhs) {
                return paletteSourceChannel(colors[lhs], bestChannel) < paletteSourceChannel(colors[rhs], bestChannel);
            });

            uint64_t totalWeight = paletteBucketWeight(colors, bucket);
            uint64_t halfWeight = totalWeight / 2;
            uint64_t running = 0;
            size_t split = 1;

            for (size_t i = 0; i < bucket.indices.size(); ++i) {
                running += colors[bucket.indices[i]].count;
                if (running >= halfWeight) {
                    split = std::max<size_t>(1, i + 1);
                    break;
                }
            }

            if (split >= bucket.indices.size()) split = bucket.indices.size() / 2;
            if (split == 0 || split >= bucket.indices.size()) break;

            PaletteBucket left;
            PaletteBucket right;
            left.indices.assign(bucket.indices.begin(), bucket.indices.begin() + split);
            right.indices.assign(bucket.indices.begin() + split, bucket.indices.end());
            buckets[bestBucket] = std::move(left);
            buckets.push_back(std::move(right));
        }

        for (const PaletteBucket& bucket : buckets) {
            if (bucket.indices.empty()) continue;

            uint64_t total = 0;
            uint64_t r = 0;
            uint64_t g = 0;
            uint64_t b = 0;
            uint64_t a = 0;

            for (size_t index : bucket.indices) {
                const PaletteSourceColor& color = colors[index];
                total += color.count;
                r += uint64_t(color.r) * color.count;
                g += uint64_t(color.g) * color.count;
                b += uint64_t(color.b) * color.count;
                a += uint64_t(color.a) * color.count;
            }

            if (total == 0) total = 1;

            PaletteSourceColor averaged;
            averaged.r = uint8_t(r / total);
            averaged.g = uint8_t(g / total);
            averaged.b = uint8_t(b / total);
            averaged.a = uint8_t(a / total);
            averaged.count = uint32_t(std::min<uint64_t>(total, 0xFFFFFFFFu));
            paletteColors.push_back(averaged);
        }

        std::sort(paletteColors.begin(), paletteColors.end(), [](const PaletteSourceColor& lhs, const PaletteSourceColor& rhs) {
            if ((lhs.a < 8) != (rhs.a < 8)) return lhs.a < 8;
            return lhs.count > rhs.count;
        });
    }

    std::vector<uint8_t> palette(size_t(paletteEntries) * 4, 0);
    for (int i = 0; i < paletteEntries && i < int(paletteColors.size()); ++i) {
        const PaletteSourceColor& color = paletteColors[size_t(i)];
        palette[size_t(i) * 4 + 0] = color.r;
        palette[size_t(i) * 4 + 1] = color.g;
        palette[size_t(i) * 4 + 2] = color.b;
        palette[size_t(i) * 4 + 3] = color.a;
    }

    if (ps2Alpha) {
        for (int i = 0; i < paletteEntries; ++i) {
            palette[size_t(i) * 4 + 3] = uint8_t(std::min(128, int(palette[size_t(i) * 4 + 3]) * 128 / 255));
        }
    }

    return palette;
}

static std::vector<uint8_t> paletteForReplacementMatching(const std::vector<uint8_t>& rawPalette, bool ps2Alpha) {
    std::vector<uint8_t> palette = rawPalette;
    if (ps2Alpha) {
        for (size_t i = 0; i + 3 < palette.size(); i += 4) {
            palette[i + 3] = uint8_t(std::min(255, int(palette[i + 3]) * 255 / 128));
        }
    }
    return palette;
}

bool leedsEncodeCanonicalPs2TextureBlock(
    const RgbaImage& image,
    uint8_t bpp,
    bool swizzled,
    std::vector<uint8_t>& rasterOut,
    std::vector<uint8_t>& paletteOut,
    std::string& errorMessage
) {
    rasterOut.clear();
    paletteOut.clear();

    if (bpp != 4u && bpp != 8u) {
        errorMessage = "Replacing PS2 Stories textures requires 16 or 256 palette colors.";
        return false;
    }
    if (!isPowerOfTwoInt(image.width) || !isPowerOfTwoInt(image.height) ||
        image.width < 4 || image.height < 4 || image.width > 4096 || image.height > 4096) {
        errorMessage = "The replacement texture width and height must each be 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048 or 4096 pixels.";
        return false;
    }
    const size_t pixelCount = size_t(image.width) * size_t(image.height);
    if (image.rgba.size() != pixelCount * 4u) {
        errorMessage = "The replacement texture has invalid pixel data.";
        return false;
    }

    const int paletteEntries = bpp == 4u ? 16 : 256;
    paletteOut = buildPaletteFromReplacementImage(image, paletteEntries, true);
    if (paletteOut.size() != size_t(paletteEntries) * 4u) {
        errorMessage = "The PS2 texture was converted with the wrong number of palette colors.";
        rasterOut.clear();
        paletteOut.clear();
        return false;
    }

    const std::vector<uint8_t> matchingPalette = paletteForReplacementMatching(paletteOut, true);
    std::vector<uint8_t> indices(pixelCount, 0u);
    for (size_t i = 0; i < pixelCount; ++i) {
        indices[i] = uint8_t(nearestPaletteIndex(
            matchingPalette,
            paletteEntries,
            image.rgba[i * 4u + 0u],
            image.rgba[i * 4u + 1u],
            image.rgba[i * 4u + 2u],
            image.rgba[i * 4u + 3u]));
    }

    if (bpp == 8u) {
        indices = inverseConvertClutPs2(std::move(indices));
        if (swizzled) indices = swizzlePs2Indices(indices, image.width, image.height);
        rasterOut = std::move(indices);
    } else {
        if (swizzled) indices = swizzlePs2Indices(indices, image.width, image.height);
        rasterOut = packNibblesLoFirst(indices);
    }

    const size_t expectedRaster = bpp == 4u ? (pixelCount + 1u) / 2u : pixelCount;
    if (rasterOut.size() != expectedRaster) {
        errorMessage = "The converted PS2 texture has the wrong amount of pixel data.";
        rasterOut.clear();
        paletteOut.clear();
        return false;
    }

    errorMessage.clear();
    return true;
}

const std::vector<LeedsTextureEntry>& LeedsTextureArchive::textures() const {
    return entries;
}

const std::vector<uint8_t>& LeedsTextureArchive::rawBytes() const {
    return dataBytes;
}

const std::wstring& LeedsTextureArchive::sourcePath() const {
    return path;
}

bool LeedsTextureArchive::loadFromFile(const std::wstring& filePath, LeedsPlatform platform, std::string& errorMessage) {
    dataBytes.clear();
    entries.clear();
    path.clear();

#ifdef _WIN32
    FILE* file = nullptr;
    if (_wfopen_s(&file, filePath.c_str(), L"rb") != 0 || file == nullptr) {
        errorMessage = "Could not open input file.";
        return false;
    }

    if (_fseeki64(file, 0, SEEK_END) != 0) {
        fclose(file);
        errorMessage = "Could not move to the required position in the input file.";
        return false;
    }

    __int64 fileSize = _ftelli64(file);
    if (fileSize < 0) {
        fclose(file);
        errorMessage = "Could not determine input file size.";
        return false;
    }

    if (uint64_t(fileSize) > LeedsMaxTextureFileBytes ||
        uint64_t(fileSize) > uint64_t((std::numeric_limits<size_t>::max)())) {
        fclose(file);
        errorMessage = "Texture file is too large to load safely.";
        return false;
    }

    if (_fseeki64(file, 0, SEEK_SET) != 0) {
        fclose(file);
        errorMessage = "Could not return to the start of the input file.";
        return false;
    }

    dataBytes.resize(size_t(fileSize));
    if (!dataBytes.empty()) {
        size_t readCount = fread(dataBytes.data(), 1, dataBytes.size(), file);
        if (readCount != dataBytes.size()) {
            fclose(file);
            errorMessage = "Could not read complete input file.";
            dataBytes.clear();
            return false;
        }
    }
    fclose(file);
#else
    std::ifstream file(std::filesystem::path(filePath), std::ios::binary);
    if (!file) {
        errorMessage = "Could not open input file.";
        return false;
    }
    file.seekg(0, std::ios::end);
    const std::streamoff fileSize = file.tellg();
    if (fileSize < 0 || uint64_t(fileSize) > LeedsMaxTextureFileBytes ||
        uint64_t(fileSize) > uint64_t((std::numeric_limits<size_t>::max)()) ||
        uint64_t(fileSize) > uint64_t((std::numeric_limits<std::streamsize>::max)())) {
        errorMessage = "Texture file is too large or its size could not be determined safely.";
        return false;
    }
    file.seekg(0, std::ios::beg);
    dataBytes.assign(size_t(fileSize), uint8_t(0));
    if (!dataBytes.empty()) {
        file.read(reinterpret_cast<char*>(dataBytes.data()), std::streamsize(fileSize));
        if (!file) {
            dataBytes.clear();
            errorMessage = "Could not read complete input file.";
            return false;
        }
    }
#endif

    path = filePath;
    return parse(platform, errorMessage);
}

bool LeedsTextureArchive::loadFromMemory(const std::vector<uint8_t>& bytes, LeedsPlatform platform, std::string& errorMessage, const std::wstring& virtualPath) {
    dataBytes.clear();
    entries.clear();
    path.clear();

    if (uint64_t(bytes.size()) > LeedsMaxTextureFileBytes) {
        errorMessage = "Texture data is too large to load safely.";
        return false;
    }

    dataBytes = bytes;
    path = virtualPath;
    return parse(platform, errorMessage);
}

// # Walk the same intrusive list for name lookup and full raster parsing.
template <class Visitor>
static bool visitXetNodes(std::string_view bytes, size_t nameLimit, Visitor&& visitor) {
    const auto word = [&](size_t offset) {
        const auto* p = reinterpret_cast<const uint8_t*>(bytes.data() + offset);
        return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    };
    uint32_t base = slotBaseFromSlotPtr(word(0x2C));
    std::set<uint32_t> visited;
    for (unsigned count = 0; count < 10000 && base >= 0x30 && uint64_t(base) + 0x50 <= bytes.size(); ++count) {
        if (!visited.insert(base).second) break;
        const auto name = bytes.substr(size_t(base) + 0x10, nameLimit);
        if (visitor(base, name.substr(0, name.find('\0')))) return true;
        base = slotBaseFromSlotPtr(word(size_t(base) + 0x0C));
    }
    return false;
}

bool LeedsTextureArchive::mayContainRaster(std::string_view bytes,
    const std::function<bool(std::string_view)>& wanted) {
    // # Other containers can compress or synthesize names. Let their decoder decide.
    if (bytes.size() < 0x30 || bytes.compare(0, 3, "xet") != 0) return true;
    return visitXetNodes(bytes, 64, [&](uint32_t, std::string_view name) { return wanted(name); });
}

bool LeedsTextureArchive::parse(LeedsPlatform platform, std::string& errorMessage) {
    if (platform == LeedsPlatform::DesktopRw)
        return parseDesktopRwTxd(dataBytes, entries, errorMessage);
    entries.clear();
    gimImages.clear();
    if (dataBytes.size() >= 128u && readU32(dataBytes, 0u) == LeedsDdsMagic) {
        LeedsTextureEntry entry;
        if (!parseDdsHeader(dataBytes, 0u, entry)) {
            errorMessage = "The DDS header or full-size image is invalid.";
            return false;
        }
        entry.name = path.empty() ? "texture" : std::filesystem::path(path).stem().string();
        entries.push_back(std::move(entry));
        errorMessage.clear();
        return true;
    }
    if (IsGim(dataBytes)) {
        if (!ParseGim(dataBytes, gimImages, errorMessage)) return false;
        for (size_t index = 0; index < gimImages.size(); ++index) {
            auto& image = gimImages[index];
            if (gimImages.size() == 1 && !path.empty()) image.name = std::filesystem::path(path).stem().string();
            LeedsTextureEntry entry;
            entry.kind = TextureKind::Gim;
            entry.name = image.name;
            entry.textureHeaderOffset = image.headerOffset;
            entry.rasterOffset = image.levels[0].offset;
            entry.blockSize = image.levels[0].size;
            entry.width = int(image.levels[0].width);
            entry.height = int(image.levels[0].height);
            const uint8_t depths[] = {16, 16, 16, 32, 4, 8, 16, 32};
            entry.bpp = depths[image.format];
            entry.flags = image.format;
            entry.mipCount = uint8_t(image.levels.size());
            entry.swizzleMask = image.swizzled ? 1 : 0;
            entries.push_back(std::move(entry));
        }
        return true;
    }

    if (dataBytes.size() >= 12u && readU32(dataBytes, 0u) == 0x16u) {
        const uint32_t rwVersion = readU32(dataBytes, 8u);
        if (dataBytes.size() >= 28u && readU32(dataBytes, 12u) == 1u) {
            const uint64_t firstNative = 24ull + readU32(dataBytes, 16u);
            if (firstNative + 28u <= dataBytes.size() &&
                readU32(dataBytes, size_t(firstNative)) == 0x15u &&
                readU32(dataBytes, size_t(firstNative) + 12u) == 1u) {
                const uint32_t platformId = readU32(dataBytes, size_t(firstNative) + 24u);
                if (platformId == 8u || platformId == 9u)
                    return parseDesktopRwTxd(dataBytes, entries, errorMessage);
            }
        }
        if (RwGame(rwVersion) != eRwGame::Unknown) {
            return parseDesktopRwTxd(dataBytes, entries, errorMessage);
        }
    }

    LeedsTextureEntry ctwTex;
    if (parseCtwStandaloneTex(dataBytes, ctwTex)) {
        entries.push_back(ctwTex);
        return true;
    }

    if (dataBytes.size() < 0x30) {
        errorMessage = "File is too small for a CHK/XTX/TEX texture file.";
        return false;
    }
    if (std::memcmp(dataBytes.data(), "xet", 3) != 0) {
        errorMessage = "Unrecognized texture file.";
        return false;
    }

    uint32_t collectionSize = readU32(dataBytes, 0x08);
    uint32_t global1 = readU32(dataBytes, 0x0C);
    uint32_t global2 = readU32(dataBytes, 0x10);
    const uint32_t headSlot = readU32(dataBytes, 0x2C);
    const uint32_t tailSlot = readU32(dataBytes, 0x28);
    if (headSlot == 0x28u && tailSlot == 0x28u) {
        errorMessage.clear();
        return true;
    }
    const std::string_view collection(reinterpret_cast<const char*>(dataBytes.data()), dataBytes.size());
    visitXetNodes(collection, platform == LeedsPlatform::Psp ? 32 : 64,
        [&](uint32_t base, std::string_view rawName) {
        const uint32_t texOff = readU32(dataBytes, base);
        const std::string name(rawName);
        if (texOff >= 0x30 && texOff + 16 <= dataBytes.size() && isPrintableName(name)) {
            LeedsTextureEntry psp;
            LeedsTextureEntry ps2;
            bool havePsp = platform != LeedsPlatform::Ps2 && parsePspHeader(dataBytes, texOff, psp);
            bool havePs2 = false;
            if(platform != LeedsPlatform::Psp) {
                havePs2 = parsePs2Header(dataBytes, texOff, ps2);
            }
            LeedsTextureEntry chosen;
            bool haveChosen = false;
            if (platform == LeedsPlatform::Psp && havePsp) { chosen = psp; haveChosen = true; }
            else if (platform == LeedsPlatform::Ps2 && havePs2) { chosen = ps2; haveChosen = true; }
            else if (havePsp && !havePs2) { chosen = psp; haveChosen = true; }
            else if (havePs2 && !havePsp) { chosen = ps2; haveChosen = true; }
            else if (havePsp && havePs2) {
                int areaPsp = psp.width * psp.height;
                int areaPs2 = ps2.width * ps2.height;
                chosen = areaPs2 > areaPsp ? ps2 : psp;
                haveChosen = true;
            }
            if (haveChosen) {
                chosen.name = name;
                chosen.containerBase = base;
                entries.push_back(chosen);
            }
        }

        return false;
    });

    if (entries.empty()) {
        errorMessage = "No readable textures were found.";
        return false;
    }

    std::vector<uint32_t> rasterBoundaries;
    rasterBoundaries.reserve(entries.size() * 3 + 8);
    auto addBoundary = [&](uint32_t value) {
        if (value > 0 && value <= dataBytes.size()) rasterBoundaries.push_back(value);
    };

    addBoundary(collectionSize);
    addBoundary(global1);
    addBoundary(global2);
    addBoundary(headSlot);
    addBoundary(tailSlot);
    addBoundary(uint32_t(dataBytes.size()));

    for (const LeedsTextureEntry& entry : entries) {
        addBoundary(entry.rasterOffset);
        addBoundary(entry.textureHeaderOffset);
        addBoundary(entry.containerBase);
    }

    std::sort(rasterBoundaries.begin(), rasterBoundaries.end());
    rasterBoundaries.erase(std::unique(rasterBoundaries.begin(), rasterBoundaries.end()), rasterBoundaries.end());

    for (LeedsTextureEntry& entry : entries) {
        uint32_t start = entry.rasterOffset;
        auto it = std::upper_bound(rasterBoundaries.begin(), rasterBoundaries.end(), start);
        uint32_t end = it == rasterBoundaries.end() ? uint32_t(dataBytes.size()) : *it;
        entry.blockSize = end > start ? end - start : 0;
    }

    return true;
}

static bool decodeDesktopPcTexture(
    const std::vector<uint8_t>& data,
    const LeedsTextureEntry& entry,
    RgbaImage& image,
    std::string& errorMessage
) {
    const uint32_t d3dFormat = entry.flags;
    const uint32_t rasterFormat = entry.reserved0;
    const uint8_t depth = uint8_t(entry.reserved1 & 0xFFu);
    if (!checkedTextureRange(entry.rasterOffset, entry.blockSize, data.size())) {
        errorMessage = "The PC RenderWare pixel data is incomplete."; return false;
    }

    if (entry.width <= 0 || entry.height <= 0) {
        errorMessage = "PC RenderWare texture has invalid dimensions.";
        return false;
    }

    // # D3DFORMAT stores FOURCC directly for DXT textures.
    if (d3dFormat == LeedsDxt1 ||
        d3dFormat == LeedsDxt2 ||
        d3dFormat == LeedsDxt3 ||
        d3dFormat == LeedsDxt5) {
        LeedsTextureEntry dds = entry;
        dds.kind = TextureKind::Dds;
        dds.flags = d3dFormat;
        dds.reserved0 = 0x4u; // DDS-style FOURCC marker for shared decoder.
        dds.reserved1 = 0u;
        const size_t required = ((size_t(entry.width) + 3u) / 4u) *
            ((size_t(entry.height) + 3u) / 4u) * (d3dFormat == LeedsDxt1 ? 8u : 16u);
        if (entry.blockSize < required) {
            errorMessage = "A smaller image level in the PC RenderWare texture has incomplete compressed data."; return false;
        }
        return decodeDdsTexture(data, dds, image, errorMessage);
    }

    const size_t pixelCount =
        size_t(entry.width) * size_t(entry.height);
    image.width = entry.width;
    image.height = entry.height;
    image.rgba.assign(pixelCount * 4u, 255u);

    const uint32_t baseFormat = rasterFormat & 0x0F00u;
    const bool pal8 = (rasterFormat & 0x2000u) != 0u;
    const bool pal4 = (rasterFormat & 0x4000u) != 0u;

    if (pal8 || pal4) {
        const size_t paletteStart =
            size_t(entry.textureHeaderOffset) + 88u;
        if (!checkedTextureRange(
                paletteStart,
                (pal8 ? 256u : 32u) * 4u,
                data.size()) ||
            !checkedTextureRange(
                entry.rasterOffset,
                (pal8 ? pixelCount : (pixelCount + 1u) / 2u),
                data.size()) ||
            entry.blockSize < (pal8 ? pixelCount : (pixelCount + 1u) / 2u)) {
            errorMessage = "The PC RenderWare palette-based texture has incomplete pixel data.";
            return false;
        }

        for (size_t i = 0u; i < pixelCount; ++i) {
            const uint8_t packed = data[entry.rasterOffset + (pal8 ? i : i / 2u)];
            const uint8_t index = pal8 ? packed : ((packed >> ((i % 2u) * 4u)) & 15u);
            const size_t p = paletteStart + size_t(index) * 4u;
            const size_t d = i * 4u;
            image.rgba[d + 0u] = data[p + 0u];
            image.rgba[d + 1u] = data[p + 1u];
            image.rgba[d + 2u] = data[p + 2u];
            image.rgba[d + 3u] = data[p + 3u];
        }
        return finishDecodedTexture(image);
    }

    if (depth == 16u && d3dFormat == 51u) { // D3DFMT_A8L8
        const size_t required = pixelCount * 2u;
        if (entry.blockSize < required ||
            !checkedTextureRange(entry.rasterOffset, required, data.size())) {
            errorMessage = "The PC RenderWare texture has incomplete brightness and transparency data.";
            return false;
        }
        for (size_t index = 0; index < pixelCount; ++index) {
            const size_t source = size_t(entry.rasterOffset) + index * 2u;
            uint8_t* pixel = image.rgba.data() + index * 4u;
            pixel[0] = pixel[1] = pixel[2] = data[source];
            pixel[3] = data[source + 1u];
        }
        return finishDecodedTexture(image);
    }

    if (depth == 32u &&
        (baseFormat == 0x0500u ||
         baseFormat == 0x0600u ||
         d3dFormat == 21u || // D3DFMT_A8R8G8B8
         d3dFormat == 22u)) { // D3DFMT_X8R8G8B8
        const size_t need = pixelCount * 4u;
        if (entry.blockSize < need || !checkedTextureRange(
                entry.rasterOffset,
                need,
                data.size())) {
            errorMessage = "The PC RenderWare 32-bit texture has incomplete pixel data.";
            return false;
        }

        const uint8_t* src = data.data() + entry.rasterOffset;
        for (size_t i = 0u; i < pixelCount; ++i) {
            const size_t s = i * 4u;
            const size_t d = i * 4u;
            image.rgba[d + 0u] = src[s + 2u];
            image.rgba[d + 1u] = src[s + 1u];
            image.rgba[d + 2u] = src[s + 0u];
            image.rgba[d + 3u] =
                (d3dFormat == 22u || baseFormat == 0x0600u)
                    ? 255u
                    : src[s + 3u];
        }
        return finishDecodedTexture(image);
    }

    if ((depth == 16u && (baseFormat == 0x0100u || baseFormat == 0x0200u ||
                         baseFormat == 0x0300u || baseFormat == 0x0A00u)) ||
        (depth == 24u && baseFormat == 0x0600u) ||
        (depth == 8u && baseFormat == 0x0400u)) {
        const size_t stride = depth / 8u;
        if (entry.blockSize < pixelCount * stride) {
            errorMessage = "A smaller image level in the PC RenderWare texture has incomplete pixel data."; return false;
        }
        auto expand = [](uint32_t value, uint32_t maximum) {
            return uint8_t((value * 255u + maximum / 2u) / maximum);
        };
        for (size_t i = 0; i < pixelCount; ++i) {
            const size_t offset = entry.rasterOffset + i * stride;
            uint8_t* pixel = image.rgba.data() + i * 4u;
            if (depth == 24u) {
                pixel[0] = data[offset + 2u]; pixel[1] = data[offset + 1u]; pixel[2] = data[offset];
            } else if (depth == 8u) {
                pixel[0] = pixel[1] = pixel[2] = data[offset];
            } else {
                const uint16_t value = readU16(data, offset);
                if (baseFormat == 0x0200u) {
                    pixel[0] = expand((value >> 11u) & 31u, 31u);
                    pixel[1] = expand((value >> 5u) & 63u, 63u);
                    pixel[2] = expand(value & 31u, 31u);
                } else if (baseFormat == 0x0300u) {
                    pixel[0] = expand((value >> 8u) & 15u, 15u);
                    pixel[1] = expand((value >> 4u) & 15u, 15u);
                    pixel[2] = expand(value & 15u, 15u);
                    pixel[3] = expand((value >> 12u) & 15u, 15u);
                } else {
                    pixel[0] = expand((value >> 10u) & 31u, 31u);
                    pixel[1] = expand((value >> 5u) & 31u, 31u);
                    pixel[2] = expand(value & 31u, 31u);
                    pixel[3] = baseFormat == 0x0A00u || (value & 0x8000u) ? 255u : 0u;
                }
            }
        }
        return finishDecodedTexture(image);
    }

    errorMessage =
        "This PC RenderWare texture format is not supported yet.";
    return false;
}

bool LeedsTextureArchive::decodeTexture(size_t textureIndex, RgbaImage& image, std::string& errorMessage) const {
    image.pspRaster = false;
    image.pspClampU = false;
    image.pspClampV = false;
    image.mipLevels.clear();
    image.ps2Alpha.clear();
    image.ps2FiveBitColor = false;
    if (textureIndex >= entries.size()) {
        errorMessage = "The selected texture does not exist.";
        return false;
    }
    const LeedsTextureEntry& entry = entries[textureIndex];
    if (entry.kind == TextureKind::Gim)
        return textureIndex < gimImages.size() && DecodeGim(dataBytes, gimImages[textureIndex], 0, image, errorMessage);
    size_t pixelCount = size_t(entry.width) * size_t(entry.height);

    if (entry.kind == TextureKind::CtwTex) {
        uint16_t format = uint16_t(entry.flags & 0xFFFFu);
        if (format == 0x0004u || format == 0x0104u || format == 0x0002u || format == 0x0102u) {
            return decodeCtwPvrtcTexture(dataBytes, entry, image, errorMessage);
        }
        return decodeCtwUnknownTexture(dataBytes, entry, image, errorMessage);
    }

    if (entry.kind == TextureKind::Dds) {
        if (!decodeDdsTexture(dataBytes, entry, image, errorMessage)) return false;
        const size_t end = dataBytes.size();
        if (entry.mipCount > mipLimit(entry.width,entry.height,false)) {
            errorMessage = "This DDS file declares too many mipmaps."; return false;
        }
        auto mip = entry;
        size_t next = size_t(entry.rasterOffset)+entry.blockSize;
        size_t decodedBytes = image.rgba.size();
        for (unsigned i=1;i<entry.mipCount;++i) {
            mip.width=std::max(1,mip.width/2); mip.height=std::max(1,mip.height/2);
            const uint32_t stored = (entry.reserved0 & 4u) ?
                ((mip.width+3)/4)*((mip.height+3)/4)*(entry.flags == LeedsDxt1 ? 8 : 16) :
                mip.width*mip.height*(entry.reserved1/8);
            const auto rawBytes = size_t(mip.width)*mip.height*4u;
            if (next > UINT32_MAX || end > dataBytes.size() ||
                !checkedTextureRange(next,stored,end) || rawBytes > LeedsMaxDecodedTextureBytes-decodedBytes) {
                errorMessage = "The DDS mipmaps are incomplete or too large."; return false;
            }
            mip.rasterOffset=uint32_t(next); mip.blockSize=stored;
            RgbaImage level;
            if (!decodeDdsTexture(dataBytes,mip,level,errorMessage)) return false;
            image.mipLevels.push_back({level.width,level.height,std::move(level.rgba),{},false});
            decodedBytes += rawBytes; next += stored;
        }
        return true;
    }

    if (entry.kind == TextureKind::RwPc) {
        RgbaImage decoded;
        if (!decodeDesktopPcTexture(dataBytes, entry, decoded, errorMessage)) return false;
        LeedsTextureEntry level = entry;
        size_t decodedBytes = decoded.rgba.size();
        for (unsigned index = 1; index < entry.mipCount; ++index) {
            const size_t next = size_t(level.rasterOffset) + level.blockSize;
            if (!checkedTextureRange(next, 4, dataBytes.size()) || next + 4 > UINT32_MAX) {
                errorMessage = "The PC texture mip header is truncated.";
                return false;
            }
            level.rasterOffset = uint32_t(next + 4);
            level.blockSize = readU32(dataBytes, next);
            level.width = std::max(1, level.width / 2);
            level.height = std::max(1, level.height / 2);
            const size_t bytes = size_t(level.width) * size_t(level.height) * 4;
            if (bytes > LeedsMaxDecodedTextureBytes - decodedBytes) {
                errorMessage = "The PC texture mip chain exceeds the decoded size limit.";
                return false;
            }
            RgbaImage pixels;
            if (!decodeDesktopPcTexture(dataBytes, level, pixels, errorMessage)) return false;
            decoded.mipLevels.push_back({level.width, level.height, std::move(pixels.rgba), {}, false});
            decodedBytes += bytes;
        }
        image = std::move(decoded);
        return true;
    }

    if (entry.width <= 0 || entry.height <= 0 ||
        uint64_t(entry.width) * uint64_t(entry.height) > LeedsMaxDecodedTextureBytes / 4ull) {
        errorMessage = "Texture dimensions are too large to decode safely.";
        return false;
    }

    if (entry.kind == TextureKind::Psp) {
        size_t dataEnd = dataBytes.size();
        if (entry.blockSize) {
            if (entry.rasterOffset > dataEnd || entry.blockSize > dataEnd - entry.rasterOffset) {
                errorMessage = "The PSP texture pixel data points outside the file.";
                return false;
            }
            dataEnd = size_t(entry.rasterOffset) + entry.blockSize;
        }
        CPspTextureLayout layout;
        if (!ResolvePspNativeTextureLayout(entry.rasterOffset, entry.widthPow2,
                entry.heightPow2, entry.bpp, entry.mipCount, entry.swizzleWidth,
                entry.flags, dataEnd, layout)) {
            errorMessage = "The PSP texture smaller image levels or shared color palette point outside its pixel data.";
            return false;
        }
        image = DecodePspTexture(dataBytes, layout, size_t(LeedsMaxDecodedTextureBytes));
        if (image.rgba.empty()) {
            errorMessage = "The PSP texture smaller image levels could not be read from the saved data.";
            return false;
        }
        return finishDecodedTexture(image);
    }

    size_t baseBytes = 0;
    if (entry.bpp == 4) baseBytes = (pixelCount + 1) / 2;
    else if (entry.bpp == 8) baseBytes = pixelCount;
    else if (entry.bpp == 16) baseBytes = pixelCount * 2;
    else if (entry.bpp == 32) baseBytes = pixelCount * 4;
    else {
        errorMessage = "reVCS cannot read textures with this color depth.";
        return false;
    }
    if (size_t(entry.rasterOffset) + baseBytes > dataBytes.size()) {
        errorMessage = "The texture pixel data points outside the file.";
        return false;
    }

    image.width = entry.width;
    image.height = entry.height;
    if (entry.kind != TextureKind::Ps2) image.rgba.assign(pixelCount * 4, 255);
    const uint8_t* raw = dataBytes.data() + entry.rasterOffset;

    if (isPspTextureKind(entry.kind)) {
        if (entry.bpp == 32) {
            std::vector<uint8_t> rgba = entry.swizzleWidth ? unswizzlePspBytes(raw, baseBytes, entry.width, entry.height, 4, 1) : std::vector<uint8_t>(raw, raw + baseBytes);
            image.rgba = std::move(rgba);
            return finishDecodedTexture(image);
        }
        std::vector<uint8_t> packed = entry.swizzleWidth ? unswizzlePspBytes(raw, baseBytes, entry.width, entry.height, entry.bpp == 4 ? 1 : 1, entry.bpp == 4 ? 2 : 1) : std::vector<uint8_t>(raw, raw + baseBytes);
        std::vector<uint8_t> indices = entry.bpp == 4 ? expandNibblesLoFirst(packed.data(), packed.size(), pixelCount) : packed;
        int paletteEntries = entry.bpp == 4 ? 16 : 256;
        std::vector<uint8_t> palette = readPalette(dataBytes, entry, paletteEntries, false);
        for (size_t i = 0; i < pixelCount; ++i) {
            int p = indices[i] % paletteEntries;
            image.rgba[i * 4 + 0] = palette[size_t(p) * 4 + 0];
            image.rgba[i * 4 + 1] = palette[size_t(p) * 4 + 1];
            image.rgba[i * 4 + 2] = palette[size_t(p) * 4 + 2];
            image.rgba[i * 4 + 3] = palette[size_t(p) * 4 + 3];
        }
        return finishDecodedTexture(image);
    }

    if (entry.kind == TextureKind::Ps2) {
        const unsigned levels = std::max(1u, unsigned(entry.mipCount));
        const uint32_t payloadBytes = rasterPayloadBytesBeforePalette(entry);
        const size_t allocationEnd = entry.blockSize
            ? size_t(entry.rasterOffset) + entry.blockSize : dataBytes.size();
        if (!payloadBytes || allocationEnd > dataBytes.size() ||
            !checkedTextureRange(entry.rasterOffset, payloadBytes, allocationEnd)) {
            errorMessage = "The PS2 texture smaller image levels need more pixel data than the file contains.";
            return false;
        }
        uint64_t decodedBytes = 0;
        for (unsigned level = 0; level < levels; ++level)
            decodedBytes += uint64_t(std::max(1, entry.width >> level)) *
                uint64_t(std::max(1, entry.height >> level)) * 5u;
        if (decodedBytes > LeedsMaxDecodedTextureBytes) {
            errorMessage = "The PS2 texture smaller image levels and transparency data are too large to load.";
            return false;
        }
        std::vector<uint8_t> palette;
        if (entry.bpp <= 8) {
            const int paletteEntries = entry.bpp == 4 ? 16 : 256;
            uint32_t paletteStart = 0;
            if (!findPaletteStartForEntry(dataBytes, entry, paletteEntries, paletteStart) ||
                paletteStart < size_t(entry.rasterOffset) + payloadBytes ||
                !checkedTextureRange(paletteStart, size_t(paletteEntries) * 4u, allocationEnd)) {
                errorMessage = "The PS2 texture smaller image levels have an incomplete shared color palette.";
                return false;
            }
            palette.assign(dataBytes.begin() + paletteStart,
                dataBytes.begin() + paletteStart + size_t(paletteEntries) * 4u);
        }
        size_t mipOffset = entry.rasterOffset;
        image.mipLevels.reserve(levels - 1u);
        for (unsigned level = 0; level < levels; ++level) {
            RgbaMipLevel mip;
            mip.width = std::max(1, entry.width >> level);
            mip.height = std::max(1, entry.height >> level);
            const size_t count = size_t(mip.width) * size_t(mip.height);
            const size_t storedBytes = bytesForTextureLevel(mip.width, mip.height, entry.bpp);
            const uint8_t* mipRaw = dataBytes.data() + mipOffset;
            const bool swizzled = (unsigned(entry.swizzleMask) & (1u << level)) != 0;
            mip.ps2Alpha.resize(count);
            mip.rgba.resize(count * 4u);
            if (entry.bpp == 32) {
                mip.rgba = swizzled ? unswizzlePspBytes(mipRaw, storedBytes, mip.width, mip.height, 4, 1)
                    : std::vector<uint8_t>(mipRaw, mipRaw + storedBytes);
                for (size_t pixel = 0; pixel < count; ++pixel) {
                    mip.ps2Alpha[pixel] = mip.rgba[pixel * 4u + 3u];
                    mip.rgba[pixel * 4u + 3u] = uint8_t(std::min(255u,
                        unsigned(mip.ps2Alpha[pixel]) * 255u / 128u));
                }
            } else if (entry.bpp == 16) {
                mip.ps2FiveBitColor = true;
                for (size_t pixel = 0; pixel < count; ++pixel) {
                    const uint16_t value = uint16_t(mipRaw[pixel * 2u]) |
                        uint16_t(mipRaw[pixel * 2u + 1u]) << 8u;
                    mip.rgba[pixel * 4u] = uint8_t((value & 31u) * 255u / 31u);
                    mip.rgba[pixel * 4u + 1u] = uint8_t(((value >> 5u) & 31u) * 255u / 31u);
                    mip.rgba[pixel * 4u + 2u] = uint8_t(((value >> 10u) & 31u) * 255u / 31u);
                    mip.rgba[pixel * 4u + 3u] = value & 0x8000u ? 255u : 0u;
                    mip.ps2Alpha[pixel] = value & 0x8000u ? 128u : 0u;
                }
            } else {
                std::vector<uint8_t> indices = entry.bpp == 4
                    ? expandNibblesLoFirst(mipRaw, storedBytes, count)
                    : std::vector<uint8_t>(mipRaw, mipRaw + storedBytes);
                if (swizzled) indices = unswizzlePs2Indices(indices, mip.width, mip.height);
                if (entry.bpp == 8) convertClutPs2(indices);
                for (size_t pixel = 0; pixel < count; ++pixel) {
                    const size_t color = size_t(indices[pixel]) * 4u;
                    for (size_t channel = 0; channel < 3u; ++channel)
                        mip.rgba[pixel * 4u + channel] = palette[color + channel];
                    mip.ps2Alpha[pixel] = palette[color + 3u];
                    mip.rgba[pixel * 4u + 3u] = uint8_t(std::min(255u,
                        unsigned(mip.ps2Alpha[pixel]) * 255u / 128u));
                }
            }
            if (level == 0) {
                image.rgba = std::move(mip.rgba);
                image.ps2Alpha = std::move(mip.ps2Alpha);
                image.ps2FiveBitColor = mip.ps2FiveBitColor;
            } else image.mipLevels.push_back(std::move(mip));
            mipOffset += storedBytes;
        }
        return finishDecodedTexture(image);
    }

    errorMessage = "reVCS does not recognize this texture format.";
    return false;
}
