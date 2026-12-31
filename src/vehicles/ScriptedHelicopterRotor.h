// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace VcsScriptedHelicopterRotor {

inline float advance(float speed) {
    if (speed < 0.22f) speed += 0.001f;
    return speed;
}

inline bool flightReady(float speed) {
    return speed >= 0.15f;
}

}
