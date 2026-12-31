// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>
#include <cstdint>
#include <string>
#include <vector>

inline bool LayeredRespraySound(uint16_t event) {
    return event == 63 || event == 64 || event == 65;
}

inline uint32_t BankPlaybackRate(uint32_t requested, uint32_t decodedRate, uint32_t originalRate) {
    if (!requested || !originalRate || decodedRate == originalRate) return requested;
    const uint64_t scaled = (uint64_t(requested) * decodedRate + originalRate / 2) / originalRate;
    return uint32_t(std::clamp<uint64_t>(scaled, 1, UINT32_MAX));
}

struct CRespraySourceRates {
    uint32_t left = 0, right = 0;

    void record(size_t first, size_t slot, uint32_t originalRate) {
        if (slot == first) left = originalRate;
        else if (slot > first && slot - first == 1) right = originalRate;
    }
};

template<class Clip, class LoadSlot>
bool VcsLoadResprayFrontend(uint16_t event, size_t slot, Clip& output,
    const LoadSlot& loadSlot, std::string& error, const CRespraySourceRates& rates = {}) {
    if (!loadSlot(slot, output)) return false;
    if (!LayeredRespraySound(event)) return true;
    const bool hasCenter = event != 65;
    Clip right, center;
    if (!loadSlot(slot + 1, right) || (hasCenter && (!slot || !loadSlot(slot - 1, center)))) return false;
    const auto valid = [](const Clip& clip) {
        return clip.channels == 1 && clip.sampleRate != 0 && !clip.pcm.empty();
    };
    if (!valid(output) || !valid(right) || (hasCenter && !valid(center))) {
        error = "The respray sound requires its original mono bank recordings.";
        return false;
    }
    const uint32_t pairRate = hasCenter ? 5382u : (rates.left ? rates.left : output.sampleRate);
    // # Each side may independently fall back to the native recording.
    const uint32_t leftRate = BankPlaybackRate(pairRate, output.sampleRate, rates.left);
    const uint32_t rightRate = BankPlaybackRate(pairRate, right.sampleRate, rates.right);
    const uint32_t mixRate = std::max({pairRate, hasCenter ? center.sampleRate : 0u,
        rates.left ? output.sampleRate : 0u, rates.right ? right.sampleRate : 0u});
    const auto framesAt = [mixRate](const Clip& clip, uint32_t rate) {
        return (uint64_t(clip.pcm.size()) * mixRate + rate - 1) / rate;
    };
    const uint64_t pairFrames = std::max(framesAt(output, leftRate), framesAt(right, rightRate));
    const uint64_t frames = hasCenter ? std::max(pairFrames, framesAt(center, center.sampleRate)) : pairFrames;
    std::vector<int16_t> stereo;
    if (frames > stereo.max_size() / 2) {
        error = "The respray sound exceeds the stereo frame limit.";
        return false;
    }
    stereo.resize(size_t(frames) * 2);
    const auto sampleAt = [mixRate](const Clip& clip, uint64_t position) -> int {
        const size_t frame = size_t(position / mixRate);
        if (frame >= clip.pcm.size()) return 0;
        const int left = clip.pcm[frame];
        const int right = frame + 1 < clip.pcm.size() ? clip.pcm[frame + 1] : left;
        return left + int(int64_t(right - left) * int64_t(position % mixRate) / mixRate);
    };
    for (uint64_t frame = 0; frame < frames; ++frame) {
        const int middle = hasCenter ? sampleAt(center, frame * center.sampleRate) : 0;
        stereo[size_t(frame) * 2] = int16_t(std::clamp(sampleAt(output, frame * leftRate) + middle, -32768, 32767));
        stereo[size_t(frame) * 2 + 1] = int16_t(std::clamp(sampleAt(right, frame * rightRate) + middle, -32768, 32767));
    }
    output.pcm = std::move(stereo);
    output.sampleRate = mixRate;
    output.channels = 2;
    output.durationSeconds = double(frames) / mixRate;
    output.loopStartFrame = output.loopEndFrame = -1;
    return true;
}
