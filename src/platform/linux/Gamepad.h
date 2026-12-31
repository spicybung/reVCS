// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/ControllerConfig.h"
#include "src/frontend/PSPMenuSettings.h"
#include "src/peds/PlayerPed.h"
#include "src/core/RetailPCCamera.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

inline void ConfigureLinuxPspGamepad(CControllerState& controller,
    bool pspControls, bool gameplayEnabled, const CVcsPspMenuSettings& preferences) {
    controller.directionalForMovement = !pspControls;
    controller.suppressAnalogMovement = false;
    if (pspControls && gameplayEnabled)
        preferences.swapDirections(controller.pad);
}

inline CPspCameraInput ConfigureLinuxPspCamera(
    CControllerState& controller, bool pspControls, bool driving, bool aircraft,
    const CVcsPspMenuSettings& preferences, CCameraInput& camera,
    float seconds) {
    const auto result = pspControls ? PspCameraInput(controller, driving, aircraft,
        preferences.padSetup == 0) : CPspCameraInput{};
    controller.suppressAnalogMovement = pspControls && result.suppressMovement;
    if (pspControls && result.freeAim) camera.freeAim = true;
    const int horizontal = pspControls && result.lookAround ? controller.pad[0] : controller.pad[2];
    const int vertical = pspControls && result.lookAround ? controller.pad[1] : controller.pad[3];
    if (pspControls) {
        camera.yawDelta += -RetailCameraStick(horizontal) * 110.0f * seconds;
        camera.pitchDelta += RetailCameraStick(vertical) * 78.0f * seconds;
    } else {
        camera.yawDelta += -float(horizontal) / 128.0f * 100.0f * seconds;
        camera.pitchDelta += float(vertical) / 128.0f * 70.0f * seconds;
    }
    return result;
}

inline CPspCameraInput LinuxPspNativeCamera(
    const std::array<int16_t, 20>& pad, bool driving, bool aircraft,
    const CVcsPspMenuSettings& preferences) {
    CControllerState controller;
    std::copy(pad.begin(), pad.end(), controller.pad.begin());
    return PspCameraInput(controller, driving, aircraft, preferences.padSetup == 0);
}

inline int StrongerGamepadAxis(int keyboard, int gamepad) {
    return std::abs(gamepad) > std::abs(keyboard) ? gamepad : keyboard;
}

inline void MergeLinuxGamepad(const CControllerState& controller,
    bool driving, CPadState& input, std::array<int16_t, 20>& nativePad) {
    const int horizontal = StrongerGamepadAxis(nativePad[0], controller.movementAxis(false));
    const int vertical = StrongerGamepadAxis(nativePad[1], controller.movementAxis(true));
    nativePad[0] = int16_t(StrongerGamepadAxis(nativePad[0], controller.pad[0]));
    nativePad[1] = int16_t(StrongerGamepadAxis(nativePad[1], controller.pad[1]));
    nativePad[2] = int16_t(StrongerGamepadAxis(nativePad[2], controller.pad[2]));
    nativePad[3] = int16_t(StrongerGamepadAxis(nativePad[3], controller.pad[3]));
    for (size_t button = 4; button < nativePad.size(); ++button)
        nativePad[button] = std::max(nativePad[button], int16_t(controller.pad[button]));

    if (driving) {
        input.acceleratorPressure=std::max(input.forward?255:0,std::clamp(controller.pad[16],0,255));
        input.brakePressure=std::max(input.backward?255:0,std::clamp(controller.pad[14],0,255));
        input.forward = input.acceleratorPressure>0;
        input.backward = input.brakePressure>0;
        input.handbrake = input.handbrake || controller.down(6);
        const float lean=std::clamp(-float(controller.movementAxis(true))/128.0f,-1.0f,1.0f);
        if(std::fabs(lean)>std::fabs(input.bikeLean))input.bikeLean=lean;
    } else {
        input.forward = vertical < 0;
        input.backward = vertical > 0;
        input.sprinting = input.sprinting || controller.down(16);
    }
    input.left = horizontal < 0;
    input.right = horizontal > 0;
    if (controller.movementAxis(false) != 0 || (!driving && controller.movementAxis(true) != 0)) {
        input.analogMovement = true;
        input.analogHorizontal = std::clamp(float(horizontal) / 128.0f, -1.0f, 1.0f);
        input.analogForward = driving ? float(input.forward) - float(input.backward) :
            std::clamp(-float(vertical) / 128.0f, -1.0f, 1.0f);
    }
}
