// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

inline float InvertedMapHorizontal(float horizontal, bool invertedMap) {
    return invertedMap ? -horizontal : horizontal;
}
