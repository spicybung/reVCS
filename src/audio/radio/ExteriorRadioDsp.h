// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/audio/NativeHallReverb.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cmath>

struct CExteriorRadioMix {
    bool active = false;
    float gain = 1.0f;
    float pan = 0.0f;
    float openness = 1.0f;
};

// # Publish gain, stereo direction and aperture as one coherent audio-block control.
class CExteriorRadioControl {
public:
    void store(const CExteriorRadioMix& value) {
        uint32_t next = 0;
        if (value.active && std::isfinite(value.pan) && std::isfinite(value.gain) && std::isfinite(value.openness)) {
            const auto quantize = [](float x) { return uint32_t(std::lround(std::clamp(x, 0.f, 1.f) * 1023.f)); };
            next = 0x80000000u | quantize(value.gain) | (quantize(0.5f * value.pan + 0.5f) << 10u) |
                (quantize(value.openness) << 20u);
        }
        packed.store(next, std::memory_order_release);
    }
    CExteriorRadioMix load() const {
        const uint32_t value = packed.load(std::memory_order_acquire);
        if (!value) return {};
        return {true, float(value & 1023u) / 1023.f,
            2.f * float((value >> 10u) & 1023u) / 1023.f - 1.f,
            float((value >> 20u) & 1023u) / 1023.f};
    }
private:
    std::atomic<uint32_t> packed{0};
};

class CExteriorRadioDsp {
public:
    explicit CExteriorRadioDsp(unsigned sampleRate)
        : rate(float(std::max(sampleRate, 8000u))), hall(sampleRate),
          smoothing(1.0f - std::exp(-1.0f / (0.012f * rate))) {}

    void setMix(const CExteriorRadioMix& mix) {
        if (!mix.active || !std::isfinite(mix.gain) || !std::isfinite(mix.pan) ||
            !std::isfinite(mix.openness)) {
            if (active) reset();
            return;
        }
        const float gain = std::clamp(mix.gain, 0.0f, 1.0f);
        const float pan = std::clamp(mix.pan, -1.0f, 1.0f);
        const float openness = std::clamp(mix.openness, 0.0f, 1.0f);
        const float cutoff = 650.0f + 3900.0f * openness * (0.35f + 0.65f * gain);
        coefficient = 1.0f - std::exp(-6.283185307f * cutoff / rate);
        targetLeft = gain * std::sqrt(0.5f * (1.0f - pan));
        targetRight = gain * std::sqrt(0.5f * (1.0f + pan));
        if (!active) {
            leftGain = targetLeft;
            rightGain = targetRight;
            active = true;
        }
    }

    std::array<float, 2> process(float left, float right) {
        if (!active) return {left, right};
        leftGain += (targetLeft - leftGain) * smoothing;
        rightGain += (targetRight - rightGain) * smoothing;
        // # A door is a localized opening. Fold the radio to that point, roll off the highs leaking through the cabin, then send it to the hall.
        filtered += coefficient * ((left + right) * 0.5f - filtered);
        if (std::fabs(filtered) < 1.0e-20f) filtered = 0.0f;
        const float dryLeft = filtered * leftGain, dryRight = filtered * rightGain;
        const auto reflection = hall.process(dryLeft, dryRight);
        return {dryLeft + 0.18f * reflection[0] + 0.05f * reflection[1],
            dryRight + 0.18f * reflection[1] + 0.05f * reflection[0]};
    }

    void reset() {
        hall.reset();
        filtered = leftGain = rightGain = targetLeft = targetRight = 0.0f;
        active = false;
    }

private:
    float rate;
    CNativeHallReverb hall;
    float smoothing, coefficient = 1.0f;
    float filtered = 0.0f, leftGain = 0.0f, rightGain = 0.0f;
    float targetLeft = 0.0f, targetRight = 0.0f;
    bool active = false;
};
