// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "DebugGame.h"
#include "LightSettings.h"
#include <algorithm>

inline void ResetLightOptions()
{
    DebugLights = {};
}

inline void AddLightOptions(CDebugMenu& menu, CDebugGame& game)
{
    if (!game.active) return;
    const auto setting = [&](const char* label, int& value, int step, int maximum, const char* unit) {
        menu.AddValue("Render", label, std::to_string(value) + unit, [&value, step, maximum](int direction) {
            value = std::clamp(value + step * direction, 0, maximum);
        });
    };

    const int profile = menu.Profile();
    if (profile == 2 || profile == 3)
        setting("Near light distance", DebugLights.nearDistance, 1, 140, " m");
    if (profile == 6)
        setting("Aero glow distance", DebugLights.glowDistance, 5, 250, " m");
    if (profile != 4)
        setting("Lamp brightness", DebugLights.lampBrightness, 5, 200, "%");

    // # Zero uses each lamp's own distance.
    const int distance = DebugLights.coronaDistance;
    menu.AddValue("Render", "Corona distance", distance ? std::to_string(distance) + " m" : "Original",
        [](int direction) {
            int& value = DebugLights.coronaDistance;
            if (!value) value = direction > 0 ? 40 : 300;
            else {
                value += 5 * direction;
                if (value < 40 || value > 300) value = 0;
            }
        });
    setting("Corona brightness", DebugLights.coronaBrightness, 5, 200, "%");
    menu.AddAction("Render", "Reset lights", ResetLightOptions);
}
