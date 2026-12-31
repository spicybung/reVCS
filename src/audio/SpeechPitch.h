// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

class CSpeechPitch {
public:
    void reset() {
        available = 0;
        position = 0;
        phase = 0.0f;
        rate = 0;
    }

    void process(float& left, float& right, unsigned sampleRate, bool high) {
        if (!high || sampleRate == 0) {
            if (rate) reset();
            return;
        }
        if (sampleRate != rate) {
            reset();
            rate = sampleRate;
            width = std::clamp(0.036f * float(rate), 8.0f, float(capacity - 3));
            // # Both read heads advance 1.5 input samples per output sample.
            step = 0.5f / width;
            startupFade = 1.0f / std::max(1.0f, 0.002f * float(rate));
        }

        const Frame input{left, right};
        history[position] = input;
        if (available < capacity) ++available;

        // # Half a cycle apart, the two grains use complementary smooth weights.
        const float secondPhase = phase < 0.5f ? phase + 0.5f : phase - 0.5f;
        const float triangle = 1.0f - std::abs(2.0f * phase - 1.0f);
        const float weight = triangle * triangle * (3.0f - 2.0f * triangle);
        const Frame a = read(1.0f + (1.0f - phase) * width, input);
        const Frame b = read(1.0f + (1.0f - secondPhase) * width, input);
        left = b.left + weight * (a.left - b.left);
        right = b.right + weight * (a.right - b.right);

        position = (position + 1) & mask;
        phase += step;
        if (phase >= 1.0f) phase -= 1.0f;
    }

private:
    struct Frame { float left, right; };
    static constexpr unsigned capacity = 4096; // 36 ms at up to 96 kHz, plus interpolation.
    static constexpr unsigned mask = capacity - 1;

    Frame read(float delay, const Frame& input) const {
        const unsigned whole = unsigned(delay);
        if (whole + 1 >= available) return input;
        const float fraction = delay - float(whole);
        const Frame& a = history[(position - whole) & mask];
        const Frame& b = history[(position - whole - 1u) & mask];
        Frame wet{a.left + fraction * (b.left - a.left), a.right + fraction * (b.right - a.right)};
        if (available < capacity) {
            const float blend = std::min(1.0f, float(available - whole - 1u) * startupFade);
            wet.left = input.left + blend * (wet.left - input.left);
            wet.right = input.right + blend * (wet.right - input.right);
        }
        return wet;
    }

    std::array<Frame, capacity> history{};
    unsigned position = 0;
    unsigned available = 0;
    unsigned rate = 0;
    float width = 0.0f;
    float step = 0.0f;
    float phase = 0.0f;
    float startupFade = 0.0f;
};
