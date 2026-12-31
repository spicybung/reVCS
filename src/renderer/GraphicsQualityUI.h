// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "GraphicsQuality.h"
#include "DLSS.h"
#include "imgui.h"
#include <string>

inline bool VcsDrawDlssOptions(DlssMode* dlssMode,bool dlssProfileAvailable,
    const std::string& dlssStatus,CNeuralRenderingSettings* neuralRendering,
    const std::string& neuralStatus,bool inlineControls=false) {
    bool changed=false;
    if(dlssMode) {
        ImGui::Separator();
        if(ImGui::BeginCombo("NVIDIA DLSS",DlssModeName(*dlssMode))) {
            constexpr DlssMode modes[]={DlssMode::Off,DlssMode::DLAA,
                DlssMode::Quality,DlssMode::Balanced,
                DlssMode::Performance,DlssMode::UltraPerformance};
            for(const auto mode:modes) {
                const bool selected=*dlssMode==mode;
                if(ImGui::Selectable(DlssModeName(mode),selected)) {
                    changed|=*dlssMode!=mode;
                    *dlssMode=mode;
                }
                if(selected)ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        if(ImGui::IsItemHovered())ImGui::SetTooltip(
            "DLAA smooths edges at native resolution. DLSS Quality, Balanced and Performance "
            "render fewer pixels and reconstruct the full-resolution image.");
        if(!dlssProfileAvailable)
            ImGui::TextWrapped("DLAA and Super Resolution require DirectX 11 and Aero Ultra [High].");
        if(!inlineControls&&!dlssStatus.empty())ImGui::TextWrapped("%s",dlssStatus.c_str());
        if(neuralRendering&&(inlineControls||ImGui::BeginMenu("DLSS 5 Neural Rendering"))) {
            if(inlineControls)ImGui::SeparatorText("DLSS 5 Neural Rendering");
            changed|=ImGui::Checkbox("Enabled (experimental)",&neuralRendering->enabled);
            int passes=int(NeuralPassCount(neuralRendering->passes));
            if(ImGui::SliderInt("Rendering passes",&passes,1,int(MaxNeuralPasses),"%dx",ImGuiSliderFlags_AlwaysClamp)) {
                neuralRendering->passes=unsigned(passes);
                changed=true;
            }
            changed|=ImGui::SliderFloat("Strength",&neuralRendering->intensity,0.f,1.f,"%.2f");
            changed|=ImGui::SliderFloat("Lighting and tone",&neuralRendering->tone,0.f,1.f,"%.2f");
            changed|=ImGui::SliderFloat("Detail",&neuralRendering->structure,0.f,1.f,"%.2f");
            int model=int(neuralRendering->style);
            if(ImGui::Combo("Appearance",&model,"Model 1\0Model 2\0Model 3\0")) {
                neuralRendering->style=unsigned(model);changed=true;
            }
            if(ImGui::Button("Realistic (4 passes)")) {
                *neuralRendering=RealisticPreset();
                changed=true;
            }
            ImGui::TextUnformatted("Full-frame neural rendering before HUD");
            ImGui::TextWrapped("Uses the supplied neural-rendering runtime through DirectX 12. "
                "Supports all shader profiles in Direct3D 11 gameplay on compatible devices.");
            if(!inlineControls&&!neuralStatus.empty())ImGui::TextWrapped("%s",neuralStatus.c_str());
            if(!inlineControls)ImGui::EndMenu();
        }
    }
    return changed;
}

inline bool VcsDrawGraphicsAdvancedOptions(CGraphicsQualitySettings& settings,
    float maximumAnisotropy,bool targetProfile,const std::string& fxaaStatus={},
    DlssMode* dlssMode=nullptr,bool dlssProfileAvailable=false,
    const std::string& dlssStatus={},CNeuralRenderingSettings* neuralRendering=nullptr,
    const std::string& neuralStatus={}) {
    bool changed=false;
    if(ImGui::BeginMenu("Advanced")) {
        changed|=ImGui::Checkbox("Smooth edges",&settings.fxaa);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Reduces jagged edges.");
        changed|=ImGui::Checkbox("Sharper angled textures (16x)",&settings.anisotropic16x);
        if(!targetProfile)
            ImGui::TextWrapped("Applies to PS2, Neo and Aero.");
        if(settings.anisotropic16x&&maximumAnisotropy<16.0f) {
            if(maximumAnisotropy<=1.0f)
                ImGui::TextWrapped("Sharper angled textures are not supported on this device.");
            else ImGui::TextWrapped("This device supports up to %.0fx.",maximumAnisotropy);
        }
        if(settings.fxaa&&!fxaaStatus.empty())ImGui::TextWrapped("%s",fxaaStatus.c_str());
        changed|=VcsDrawDlssOptions(dlssMode,dlssProfileAvailable,dlssStatus,neuralRendering,neuralStatus);
        ImGui::EndMenu();
    }
    return changed;
}

