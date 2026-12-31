// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "HUDMissionFade.h"
#include "imgui.h"

// # Preserve each primitive's own alpha (including font anti-aliasing) while scaling only the HUD vertices appended within this scope.
class CHudFadeVertices {
public:
    CHudFadeVertices(ImDrawList* draw,float opacity)
        : draw_(draw),begin_(draw?draw->VtxBuffer.Size:0),opacity_(opacity) {}
    ~CHudFadeVertices() {
        if(!draw_||opacity_>=1.0f)return;
        for(int i=begin_;i<draw_->VtxBuffer.Size;++i)
            draw_->VtxBuffer[i].col=MissionHudFadeColor(draw_->VtxBuffer[i].col,opacity_,IM_COL32_A_SHIFT);
    }
    CHudFadeVertices(const CHudFadeVertices&)=delete;
    CHudFadeVertices& operator=(const CHudFadeVertices&)=delete;
private:
    ImDrawList* draw_;
    int begin_;
    float opacity_;
};
