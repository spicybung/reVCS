// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "imgui.h"
#include "src/peds/ExtendedSAMode.h"
#include "src/frontend/FirstPersonSettings.h"
#include "src/text/UIUtf8.h"
#include <algorithm>
#include <optional>

class CPlayOptionsSection {
public:
    CPlayOptionsSection(const char* label, bool menu, bool defaultOpen = false)
        : menu(menu) {
        const auto translated=UiUtf8Id(label);
        opened=menu ? ImGui::BeginMenu(translated.c_str()) :
            ImGui::CollapsingHeader(translated.c_str(), defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0);
        if(!opened)return;
        ImGui::PushID(label);
        const float scale=ImGui::GetFontSize()/13.0f;
        const float width=menu?360.0f*scale:std::max(1.0f,ImGui::GetContentRegionAvail().x);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+width);
        ImGui::PushItemWidth(std::min(220.0f*scale,width*.6f));
        if(!menu)ImGui::Indent();
    }

    ~CPlayOptionsSection() {
        if(!opened)return;
        if(!menu)ImGui::Unindent();
        ImGui::PopItemWidth();
        ImGui::PopTextWrapPos();
        ImGui::PopID();
        if(menu)ImGui::EndMenu();
    }

    explicit operator bool() const {return opened;}
    CPlayOptionsSection(const CPlayOptionsSection&)=delete;
    CPlayOptionsSection& operator=(const CPlayOptionsSection&)=delete;

private:
    bool menu=false;
    bool opened=false;
};

inline bool PlayOptionToggle(const char* label, bool* value, bool menu, bool enabled = true) {
    const auto translated=UiUtf8Id(label);
    if(menu)return ImGui::MenuItem(translated.c_str(),nullptr,value,enabled);
    ImGui::BeginDisabled(!enabled);
    const bool changed=ImGui::Checkbox(translated.c_str(),value);
    ImGui::EndDisabled();
    return changed;
}

inline bool VcsDrawNeonTreesOption(std::optional<bool>& preference,bool menu,bool available) {
    const char* labels[]={"Xmas only","On","Off"};
    const std::optional<bool> choices[]={std::nullopt,true,false};
    const auto label=UiUtf8Id("Neon Trees");
    const auto current=UiUtf8(labels[preference ? (*preference ? 1 : 2) : 0]);
    ImGui::BeginDisabled(!available);
    const bool open=menu?ImGui::BeginMenu(label.c_str(),available):ImGui::BeginCombo(label.c_str(),current.c_str());
    bool changed=false;
    if(open) {
        for(size_t i=0;i<3;++i) {
            const auto name=UiUtf8Id(labels[i]);
            const bool selected=choices[i]==preference;
            const bool clicked=menu?ImGui::MenuItem(name.c_str(),nullptr,selected):ImGui::Selectable(name.c_str(),selected);
            if(clicked&&!selected) {preference=choices[i];changed=true;}
        }
        if(menu)ImGui::EndMenu();else ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    return changed;
}

inline bool VcsDrawFirstPersonOptions(bool& enabled,float& fieldOfView,bool menu,bool available) {
    bool save=PlayOptionToggle("First Person Mode",&enabled,menu,available);
    if(enabled&&available) {
        const auto label=UiUtf8Id("First Person FOV");
        ImGui::SliderFloat(label.c_str(),&fieldOfView,FirstPersonMinimumFov,
            FirstPersonMaximumFov,"%.0f°",ImGuiSliderFlags_AlwaysClamp);
        if(ImGui::IsItemDeactivatedAfterEdit())save=true;
    }
    return save;
}

inline void PlayOptionTooltip(const char* text) {
    const float width=std::max(1.0f,std::min(420.0f*ImGui::GetFontSize()/13.0f,
        ImGui::GetIO().DisplaySize.x-32.0f));
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+width);
    const auto translated=UiUtf8(text);
    ImGui::TextUnformatted(translated.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

inline bool VcsDrawExtendedSaMode(bool& master,bool& advanced,bool& weighted,bool menu,bool available=true) {
    const auto current=ExtendedSaMode(master,advanced,weighted);
    const auto label=UiUtf8("Extended + SA");
    const auto menuLabel=label+"###Extended + SA";
    const auto preview=UiUtf8(ExtendedSaModeLabel(current));
    ImGui::BeginDisabled(!available);
    const ImU32 pink=IM_COL32(238,48,145,255);
    const auto textSize=ImGui::CalcTextSize(label.c_str());
    ImVec2 textPos=ImGui::GetCursorScreenPos();
    if(menu)ImGui::PushStyleColor(ImGuiCol_Text,pink);
    const bool open=menu?ImGui::BeginMenu(menuLabel.c_str(),available):
        ImGui::BeginCombo("###Extended + SA",preview.c_str());
    if(menu)ImGui::PopStyleColor();
    bool changed=false;
    if(open) {
        for(auto mode:{eExtendedSaMode::Off,eExtendedSaMode::Normal,eExtendedSaMode::Advanced,eExtendedSaMode::RageIV}) {
            const auto name=UiUtf8Id(ExtendedSaModeLabel(mode));
            const bool clicked=menu?ImGui::MenuItem(name.c_str(),nullptr,mode==current):
                ImGui::Selectable(name.c_str(),mode==current);
            if(clicked&&mode!=current) {
                master=mode!=eExtendedSaMode::Off;
                weighted=mode==eExtendedSaMode::RageIV;
                advanced=mode==eExtendedSaMode::Advanced||weighted;
                changed=true;
            }
        }
        if(menu)ImGui::EndMenu();else ImGui::EndCombo();
    }
    if(!menu) {
        ImGui::SameLine(0.f,ImGui::GetStyle().ItemInnerSpacing.x);
        textPos=ImGui::GetCursorScreenPos();
        textPos.y+=ImGui::GetStyle().FramePadding.y;
        ImGui::PushStyleColor(ImGuiCol_Text,pink);
        ImGui::TextUnformatted(label.c_str());
        ImGui::PopStyleColor();
    }
    const float baseline=textPos.y+textSize.y;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(textPos.x,baseline),ImVec2(textPos.x+textSize.x,baseline),
        ImGui::GetColorU32(pink),std::max(1.f,textSize.y/13.f));
    ImGui::EndDisabled();
    return changed;
}
