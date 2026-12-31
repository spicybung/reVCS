// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>

inline double VideoAudioLeadSeconds(double videoStart,double audioStart) {
    if(!std::isfinite(videoStart)||!std::isfinite(audioStart)||videoStart<0||audioStart<0)return 0;
    return std::max(0.0,videoStart-audioStart);
}

inline bool VideoPresentationDue(double audioPosition,double audioLead) {
    return std::isfinite(audioPosition)&&audioPosition>=std::max(0.0,audioLead);
}
