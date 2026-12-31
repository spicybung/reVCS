// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/media/Media.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <utility>

namespace VcsEnhancedAudio {
namespace fs = std::filesystem;
constexpr unsigned DataOffset = 92;
constexpr uint32_t OutputRate = 48000;

struct Info {
    fs::path path;
    uint32_t sourceRate = 0, channels = 0, frames = 0;
    uint32_t loopStartFrame = 0, loopEndFrame = 0;
    uint64_t sourceBytes = 0;
};

// # Keep validation bounded even for an entire radio station or sound bank. The preparation script samples the same three regions in the same order.
inline bool sampleFile(const fs::path& path, uint32_t& hash) {
    const auto size = fs::file_size(path);
    if (!size) return false;
    std::ifstream file(path, std::ios::binary);
    std::array<unsigned char, 1024> block{};
    const auto count = std::min<uint64_t>(size, block.size());
    const uint64_t last = size - count;
    const uint64_t offsets[] = {0, last / 2, last};
    for (unsigned shift = 0; shift < 64; shift += 8)
        hash = (hash ^ uint8_t(size >> shift)) * 16777619u;
    for (const auto offset : offsets) {
        file.seekg(std::streamoff(offset));
        if (!file.read(reinterpret_cast<char*>(block.data()), std::streamsize(count))) return false;
        for (size_t i = 0; i < count; ++i) hash = (hash ^ block[i]) * 16777619u;
    }
    return true;
}

inline bool fingerprint(const fs::path& source, uint32_t& hash) {
    hash = 2166136261u;
    if (!sampleFile(source, hash)) return false;
    const auto ext = source.extension();
    if (ext == ".SDT" || ext == ".sdt") {
        auto bank = source;
        if (!fs::is_regular_file(bank.replace_extension(".RAW"))) bank.replace_extension(".raw");
        return sampleFile(bank, hash);
    }
    return true;
}

inline fs::path preparedPath(const fs::path& original, size_t slot) {
    auto path = original.parent_path() / ".vcs-audio" / original.filename();
    if (slot != SIZE_MAX) path += "." + std::to_string(slot);
    path += ".slwav";
    return path;
}

// # The sl38 chunk precedes PCM data so streaming tracks need no full-file scan.
inline bool inspect(const fs::path& original, size_t slot, Info& info) noexcept {
    try {
        if (slot != SIZE_MAX && slot >= UINT32_MAX) return false;
        Info result{};
        result.path = preparedPath(original, slot);
        std::array<uint8_t, DataOffset> header{};
        std::ifstream file(result.path, std::ios::binary);
        if (!file.read(reinterpret_cast<char*>(header.data()), header.size())) return false;
        const auto word = [&](unsigned i) {
            return uint32_t(header[i]) | (uint32_t(header[i+1]) << 8) |
                (uint32_t(header[i+2]) << 16) | (uint32_t(header[i+3]) << 24);
        };
        if (std::memcmp(&header[0], "RIFF", 4) || std::memcmp(&header[8], "WAVEfmt ", 8) ||
            word(16) != 16 || std::memcmp(&header[36], "sl38", 4) || word(40) != 40 ||
            word(44) != 1 || word(48) != uint32_t(slot) || !word(80) || word(80) > 3 ||
            std::memcmp(&header[84], "data", 4)) return false;
        const auto channels = word(20) >> 16;
        if ((word(20) & 65535u) != 1 || (channels != 1 && channels != 2) ||
            word(24) != OutputRate || word(28) != 2 * channels * OutputRate ||
            word(32) != ((16u << 16) | (2 * channels))) return false;
        result.channels = channels;
        result.sourceRate = word(52);
        if (!result.sourceRate || result.sourceRate > 384000 || !word(56)) return false;
        const auto frames = (uint64_t(word(56)) * OutputRate + result.sourceRate / 2) / result.sourceRate;
        if (!frames || frames * 2 * channels != word(88) ||
            uint64_t(word(4)) + 8 != DataOffset + uint64_t(word(88)) ||
            fs::file_size(result.path) != uint64_t(word(4)) + 8) return false;
        result.frames = uint32_t(frames);
        result.loopStartFrame = word(60);
        result.loopEndFrame = word(64);
        if ((result.loopStartFrame || result.loopEndFrame) &&
            (result.loopStartFrame >= result.loopEndFrame || result.loopEndFrame > frames)) return false;
        result.sourceBytes = uint64_t(word(68)) | (uint64_t(word(72)) << 32);
        uint32_t hash;
        if (result.sourceBytes != fs::file_size(original) ||
            !fingerprint(original, hash) || hash != word(76)) return false;
        info = std::move(result);
        return true;
    } catch (...) {
        return false;
    }
}

inline fs::path stream(const fs::path& original) {
    Info info;
    return inspect(original, SIZE_MAX, info) ? info.path : original;
}

inline bool load(const fs::path& original, size_t slot, CMediaClip& clip,
                 uint32_t* sourceRate = nullptr) noexcept {
    try {
        Info info;
        if (!inspect(original, slot, info)) return false;
        const size_t samples = size_t(info.frames) * info.channels;
        if (samples > 64u * 1024u * 1024u) return false;
        std::ifstream file(info.path, std::ios::binary);
        file.seekg(DataOffset);
        CMediaClip result;
        result.pcm.resize(samples);
        if (!file.read(reinterpret_cast<char*>(result.pcm.data()), std::streamsize(2 * samples))) return false;
        result.sourceIndex = uint32_t(slot);
        result.name = clip.name.empty() ? original.filename().u8string() : clip.name;
        result.sourceOffset = clip.sourceOffset;
        result.sourceSize = clip.sourceSize ? clip.sourceSize : info.sourceBytes;
        result.sampleRate = OutputRate;
        result.channels = uint16_t(info.channels);
        result.durationSeconds = double(info.frames) / OutputRate;
        if (info.loopEndFrame) {
            result.loopStartFrame = info.loopStartFrame;
            result.loopEndFrame = info.loopEndFrame;
        }
        clip = std::move(result);
        if (sourceRate) *sourceRate = info.sourceRate;
        return true;
    } catch (...) {
        return false;
    }
}
}
