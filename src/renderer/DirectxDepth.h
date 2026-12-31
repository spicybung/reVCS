// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>

enum class DirectXDepthFormat { Depth24Stencil8, Depth24, Depth16 };

inline constexpr std::array<DirectXDepthFormat,3> DirectXDepthFormats = {
    DirectXDepthFormat::Depth24Stencil8,
    DirectXDepthFormat::Depth24,
    DirectXDepthFormat::Depth16
};

inline constexpr bool DirectXDepthHasStencil(DirectXDepthFormat format) {
    return format == DirectXDepthFormat::Depth24Stencil8;
}

inline float DirectXDepthBias(float units,bool sixteenBit) {
    return units * (sixteenBit ? (1.0f / 65536.0f) : (1.0f / 16777216.0f));
}
