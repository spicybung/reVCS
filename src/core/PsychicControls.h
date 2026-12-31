// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

enum class ePsychicMode : uint8_t {
    None,
    Pyrokinesis,
    Telekinesis,
    Akira
};

enum class ePsychicAction : uint8_t {
    BloodBurst,
    Ignite,
    Lift
};

struct CPsychicInput {
    bool aim = false, activate = false;
    int actionCycle = 0;
    float depthDelta = 0, yawDelta = 0, pitchDelta = 0;
    bool activity = false;
    std::array<float,3> rayOrigin{};
    std::array<float,3> rayDirection{1,0,0};
};

struct CPsychicControlFrame {
    ePsychicMode mode = ePsychicMode::None;
    bool enabled = false, aim = false, fire = false, cancel = false;
    bool previousAction = false, nextAction = false;
    float depthAxis = 0, depthSteps = 0;
    float yawDelta = 0, pitchDelta = 0;
};

class CPsychicControls {
public:
    bool update(const CPsychicControlFrame& frame, float seconds) {
        const bool active = frame.enabled && frame.mode != ePsychicMode::None &&
            frame.aim && !frame.cancel;
        if (!frame.fire) fireConsumed = false;
        else if (active) fireConsumed = true;
        const bool sameMode = frame.mode == previousMode;
        const bool continuedInput = frame.enabled && previousEnabled;
        const bool firePressed = frame.fire && !fireHeld && sameMode && continuedInput;
        const bool previousPressed = frame.previousAction && !previousHeld && sameMode && continuedInput;
        const bool nextPressed = frame.nextAction && !nextHeld && sameMode && continuedInput;
        fireHeld = frame.fire;
        previousHeld = frame.previousAction;
        nextHeld = frame.nextAction;
        previousMode = frame.mode;
        previousEnabled = frame.enabled;
        if (!active) {
            pending = {};
            return false;
        }
        pending.aim = true;
        pending.activate = pending.activate || firePressed;
        if (frame.mode == ePsychicMode::Akira)
            pending.actionCycle += int(nextPressed) - int(previousPressed);
        const float delta = std::isfinite(seconds) ? std::clamp(seconds,0.0f,.1f) : 0;
        const float axis = std::isfinite(frame.depthAxis) ? std::clamp(frame.depthAxis,-1.0f,1.0f) : 0;
        const float steps = std::isfinite(frame.depthSteps) ? std::clamp(frame.depthSteps,-12.0f,12.0f) : 0;
        pending.depthDelta += axis * 8.0f * delta + steps * 1.25f;
        if (std::isfinite(frame.yawDelta)) pending.yawDelta += frame.yawDelta;
        if (std::isfinite(frame.pitchDelta)) pending.pitchDelta += frame.pitchDelta;
        pending.activity = true;
        return true;
    }

    CPsychicInput consume() {
        const auto result = pending;
        pending.activate = false;
        pending.actionCycle = 0;
        pending.depthDelta = pending.yawDelta = pending.pitchDelta = 0;
        return result;
    }

    void clear() { pending = {}; previousEnabled = false; }
    bool consumesFire() const { return fireConsumed; }

private:
    CPsychicInput pending;
    ePsychicMode previousMode = ePsychicMode::None;
    bool fireHeld = false, previousHeld = false, nextHeld = false, fireConsumed = false;
    bool previousEnabled = false;
};

inline void PsychicCameraRay(CPsychicInput& input,
    const std::array<float,3>& eye, const std::array<float,3>& target) {
    const std::array<float,3> direction{
        target[0]-eye[0],target[1]-eye[1],target[2]-eye[2]};
    const float length = std::sqrt(direction[0]*direction[0] +
        direction[1]*direction[1] + direction[2]*direction[2]);
    if (!std::isfinite(length) || length < .0001f) return;
    for (size_t axis=0; axis<3; ++axis) {
        if (!std::isfinite(eye[axis])) return;
    }
    input.rayOrigin = eye;
    input.rayDirection = {direction[0]/length,direction[1]/length,direction[2]/length};
}

inline const char* PsychicActionName(ePsychicAction action) {
    switch (action) {
    case ePsychicAction::BloodBurst: return "Blood explosion";
    case ePsychicAction::Ignite: return "Ignite";
    default: return "Lift";
    }
}
