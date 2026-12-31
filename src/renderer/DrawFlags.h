// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// # Rendering-only editor filters; simulation and selection data are untouched.
struct CDrawFlags {
    bool worldGeometry = true;
    bool vehicles = true;
    bool effects = true;
    bool collision = false;
    bool paths = false;
    bool boundingSpheres = false;
    bool trafficPaths = false;
    bool roadDetectionPaths = false;
};

inline CDrawFlags DrawFlags;
