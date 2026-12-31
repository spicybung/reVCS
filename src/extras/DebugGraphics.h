// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

struct CDebugGraphics {
    bool filter = true;
    float intensity = 1.0f;
    bool blur = true, motionBlur = true;
    bool rimLight = false;
    float rimStrength = 1.0f;
    bool reflectLight = false, flipReflection = false, paintReflection = false;
    bool glassCars = false, showReflection = false;
    int world = 0, vehicle = 0;

    int ReflectionFlags() const
    {
        return int(reflectLight) + 2 * int(flipReflection) + 4 * int(paintReflection)
            + 8 * int(glassCars) + 16 * int(showReflection);
    }
};

inline CDebugGraphics DebugGraphics;
