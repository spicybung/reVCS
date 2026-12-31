// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "MeshEffects.h"
#include "imgui.h"

inline void MeshEffectMenu(CMeshEffects& effects,float time) {
    // # Each category gets one effect. The Everything item just fills the same slots.
    constexpr const char* names[]={"Bouncy","Jelly","Melt","Swirl","Wavy"};
    constexpr const char* categories[]={"Cars","Characters","World","Weapons"};
    for(size_t index=0;index<std::size(names);++index) {
        const auto mode=eMeshEffect(index+1);
        if(!ImGui::BeginMenu(names[index]))continue;
        bool all=std::all_of(effects.categories.begin(),effects.categories.end(),
            [&](const auto& value){return value.mode==mode;});
        if(ImGui::MenuItem("Everything",nullptr,&all)) {
            for(auto& setting:effects.categories) {
                if(all)setting={mode,time};
                else if(setting.mode==mode)setting={};
            }
        }
        for(size_t category=0;category<effects.categories.size();++category) {
            auto& setting=effects.categories[category];
            bool enabled=setting.mode==mode;
            if(ImGui::MenuItem(categories[category],nullptr,&enabled))
                setting={enabled?mode:eMeshEffect::Off,time};
        }
        ImGui::SliderFloat("Strength",&effects.strength,0,1,"%.2f");
        ImGui::EndMenu();
    }
}
