// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

struct CLightSettings {
    int nearDistance = 22;
    int glowDistance = 180;
    int coronaDistance = 0;
    int lampBrightness = 100;
    int coronaBrightness = 100;
};

inline CLightSettings DebugLights;
