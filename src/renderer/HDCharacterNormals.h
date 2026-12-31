// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ActorNormalMap.h"
#include "src/textures/Texture.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace HdNormals {

struct Slope {
    float x, y;
    Slope operator+(Slope other) const { return {x + other.x, y + other.y}; }
    Slope operator*(float weight) const { return {x * weight, y * weight}; }
};

// # Both bands use the same periodic height field. Filtering a small tile keeps the cost independent of the size of the imported texture.
constexpr int tileSize = 64;
constexpr int tileArea = tileSize * tileSize;
inline int tileIndex(int x, int y) {
    return (y & (tileSize - 1)) * tileSize + (x & (tileSize - 1));
}

inline std::vector<Slope> surfaceDetail(const std::string& name) {
    uint32_t seed = 2166136261u;
    for (unsigned char c : name) seed = (seed ^ c) * 16777619u;
    std::vector<float> noise(tileArea), horizontal(tileArea), filtered(tileArea);
    for (float& value : noise) {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        value = float((seed & 255) + ((seed >> 8) & 255) + ((seed >> 16) & 255) + (seed >> 24)) - 510.f;
    }

    std::vector<Slope> detail(tileArea), gradient(tileArea);
    const auto addBand = [&](float sigma, float strength) {
        const int radius = int(4.f * sigma + .5f);
        std::array<float, 8> weights{};
        for (int i = 0; i <= radius; ++i)
            weights[i] = std::exp(-float(i * i) / (2.f * sigma * sigma));
        for (int y = 0; y < tileSize; ++y) {
            for (int x = 0; x < tileSize; ++x) {
                float sum = noise[tileIndex(x, y)];
                for (int d = 1; d <= radius; ++d)
                    sum += weights[d] * (noise[tileIndex(x - d, y)] + noise[tileIndex(x + d, y)]);
                horizontal[tileIndex(x, y)] = sum;
            }
        }
        for (int y = 0; y < tileSize; ++y) {
            for (int x = 0; x < tileSize; ++x) {
                float sum = horizontal[tileIndex(x, y)];
                for (int d = 1; d <= radius; ++d)
                    sum += weights[d] * (horizontal[tileIndex(x, y - d)] + horizontal[tileIndex(x, y + d)]);
                filtered[tileIndex(x, y)] = sum;
            }
        }

        // # RMS normalization cancels the scale of the height field and filter.
        double sumSquares = 0;
        for (int y = 0; y < tileSize; ++y) {
            for (int x = 0; x < tileSize; ++x) {
                const float dx = filtered[tileIndex(x - 1, y)] - filtered[tileIndex(x + 1, y)];
                const float dy = filtered[tileIndex(x, y - 1)] - filtered[tileIndex(x, y + 1)];
                gradient[tileIndex(x, y)] = {dx, dy};
                sumSquares += dx * dx + dy * dy;
            }
        }
        const float scale = strength / (float(std::sqrt(sumSquares / tileArea)) + 1.e-6f);
        for (int i = 0; i < tileArea; ++i) detail[i] = detail[i] + gradient[i] * scale;
    };
    addBand(.55f, .07f);
    addBand(1.7f, .035f);
    return detail;
}

// # Separable Gaussian spread, sigma 0.9 texels, normalized over a radius of three.
inline Slope spread(Slope a, Slope b, Slope c, Slope center, Slope d, Slope e, Slope f) {
    return center * .44328936f + (c + d) * .23911361f
        + (b + e) * .03752799f + (a + f) * .00171372f;
}

inline void enhance(const std::string& textureName, RgbaImage& normal) {
    const auto name = ActorTextureName(textureName);
    const auto kind = AeroCharacterMaterial(name);
    using Material = eAeroCharacterMaterial;
    if (kind == Material::Eye || kind == Material::EyeHand) return;
    const bool skin = kind == Material::Skin || kind == Material::Ear ||
        name.find("head") != std::string::npos || name.find("face") != std::string::npos;
    const float strength = skin ? 2.15f : 5.2f;
    const auto detail = surfaceDetail(name);

    const auto process = [&](auto& level, float grain) {
        const int width = level.width, height = level.height;
        if (width < 1 || height < 1 || width > 4096 || height > 4096 ||
            level.rgba.size() != size_t(width) * height * 4) return;
        struct Normal { Slope slope; float z; };
        std::vector<Normal> source(size_t(width) * height);
        std::vector<Slope> horizontal(source.size()), row(width + 6);
        for (int y = 0; y < height; ++y) {
            const size_t start = size_t(y) * width;
            for (int x = 0; x < width; ++x) {
                const auto* pixel = level.rgba.data() + (start + x) * 4;
                const float nx = pixel[0] - 127.5f, ny = pixel[1] - 127.5f, nz = pixel[2] - 127.5f;
                const float inverse = 1.f / std::sqrt(nx * nx + ny * ny + nz * nz);
                row[x + 3] = {nx * inverse, ny * inverse};
                source[start + x] = {row[x + 3], std::max(.08f, nz * inverse)};
            }
            std::fill_n(row.begin(), 3, row[3]);
            std::fill_n(row.end() - 3, 3, row[width + 2]);
            for (int x = 0; x < width; ++x)
                horizontal[start + x] = spread(row[x], row[x + 1], row[x + 2], row[x + 3],
                    row[x + 4], row[x + 5], row[x + 6]);
        }

        for (int y = 0; y < height; ++y) {
            const Slope* lines[7];
            for (int i = 0; i < 7; ++i)
                lines[i] = horizontal.data() + size_t(std::clamp(y + i - 3, 0, height - 1)) * width;
            for (int x = 0; x < width; ++x) {
                const size_t index = size_t(y) * width + x;
                auto* pixel = level.rgba.data() + index * 4;
                if (!pixel[3]) continue;
                const auto original = source[index];
                const Slope smooth = spread(lines[0][x], lines[1][x], lines[2][x], lines[3][x],
                    lines[4][x], lines[5][x], lines[6][x]);
                const Slope structure = (original.slope * .22f + smooth * .78f) * strength;
                const float slope = std::sqrt(structure.x * structure.x + structure.y * structure.y);
                const Slope result = structure + detail[tileIndex(x, y)] * (grain / (1.f + .30f * slope));
                const float scale = 127.5f / std::sqrt(result.x * result.x + result.y * result.y + original.z * original.z);
                pixel[0] = uint8_t(128.f + result.x * scale);
                pixel[1] = uint8_t(128.f + result.y * scale);
                pixel[2] = uint8_t(128.f + original.z * scale);
            }
        }
    };
    float grain = skin ? .28f : 1.f;
    process(normal, grain);
    for (auto& level : normal.mipLevels) {
        grain *= .5f;
        process(level, grain);
    }
}
} // namespace HdNormals
