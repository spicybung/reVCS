// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// # 0x294E60: a nonzero CCam +0x80 overrides the camera's current FOV.
inline float VcsCameraFieldOfView(float calculated, float overrideValue) {
    return overrideValue != 0.0f ? overrideValue : calculated;
}
