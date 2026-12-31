// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "imgui.h"
#include "src/text/UIUtf8.h"

inline bool VcsRestartButton() {
    const auto label=UiUtf8("Restart");
    const auto& style=ImGui::GetStyle();
    const float height=ImGui::GetFrameHeight();
    const float radius=height*0.25f;
    const float inset=style.FramePadding.x+radius*2.0f+style.ItemInnerSpacing.x;
    const float width=inset+ImGui::CalcTextSize(label.c_str()).x+style.FramePadding.x;
    const bool pressed=ImGui::Button("###RestartSession",ImVec2(width,height));
    const ImVec2 origin=ImGui::GetItemRectMin();
    const ImVec2 center(origin.x+style.FramePadding.x+radius,origin.y+height*0.5f);
    const ImU32 amber=ImGui::GetColorU32(ImVec4(1.0f,0.73f,0.20f,1.0f));
    auto* draw=ImGui::GetWindowDrawList();
    draw->PathArcTo(center,radius,-0.61f,4.68f,22);
    draw->PathStroke(amber,0,height*0.09f);
    draw->AddTriangleFilled(ImVec2(center.x+radius*0.78f,center.y-radius),
        ImVec2(center.x-radius*0.16f,center.y-radius*1.66f),
        ImVec2(center.x-radius*0.16f,center.y-radius*0.34f),amber);
    draw->AddText(ImVec2(origin.x+inset,origin.y+style.FramePadding.y),
        ImGui::GetColorU32(ImGuiCol_Text),label.c_str());
    return pressed;
}
