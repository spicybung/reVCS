// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

struct CDotMatrixCatalogue {
    // # Offsets identify null-terminated strings relative to the original clock template.
    static constexpr uint32_t clockAddress = 0x353467;
    std::string text;
    // # lb in the PSP loop sign-extends the byte, including the punctuation in the theatre messages.
    std::array<uint8_t, 256 * 5> glyphBytes{};
    uint8_t glyph(uint8_t character, unsigned phase) const {
        const unsigned index = (unsigned(character) + 128u) & 255u;
        return glyphBytes[index * 5u + phase];
    }

    std::string_view message(uint32_t address) const {
        if (address < clockAddress || address - clockAddress >= text.size()) return {};
        const size_t start = address - clockAddress;
        const size_t end = text.find('\0', start);
        return end == std::string::npos ? std::string_view{} :
            std::string_view(text.data() + start, end - start);
    }
};
