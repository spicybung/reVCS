// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/audio/radio/UserTracks.h"
#include "src/core/UserDirectories.h"
#include <cstdint>
#include <random>

// # Only show songs the game can play.
inline std::vector<std::filesystem::path> PortableUserTracks(
    const std::filesystem::path& documents, bool compressedAudio) {
    auto tracks = FindUserTracks(GameUserDirectory(documents));
    const auto previous = FindUserTracks(PreviousGameUserDirectory(documents));
    tracks.insert(tracks.end(), previous.begin(), previous.end());
    tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [&](const auto& path) {
        auto ext = path.extension().u8string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (ext == ".wav") {
            std::error_code error;
            const auto bytes = std::filesystem::file_size(path, error);
            return error || !bytes || bytes > 16u * 1024u * 1024u;
        }
        return !compressedAudio || (ext != ".mp3" && ext != ".ogg" && ext != ".flac");
    }), tracks.end());
    std::sort(tracks.begin(), tracks.end());
    tracks.erase(std::unique(tracks.begin(), tracks.end()), tracks.end());
    return tracks;
}

inline void ShuffleUserTracks(std::vector<std::filesystem::path>& tracks,
    const std::filesystem::path& previous, uint32_t seed) {
    if (tracks.size() < 2) return;
    std::mt19937 random(seed);
    std::shuffle(tracks.begin(), tracks.end(), random);
    if (!previous.empty() && tracks.front() == previous) std::swap(tracks.front(), tracks[1]);
}
