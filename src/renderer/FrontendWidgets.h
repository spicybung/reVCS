// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "DrawHud.h"
#include <algorithm>
#include <cstring>
#include <string>

inline const char* RetailFrontendFont(const CRetailHudAssets* assets,
        const char* native = "gametext") {
    const char* original = std::strcmp(native,"fancytext")==0 ? "retail:fancytext" :
        std::strcmp(native,"bigtext")==0 ? "retail:bigtext" :
        std::strcmp(native,"pagertext")==0 ? "retail:pagertext" : "retail:gametext";
    if(assets&&assets->fonts.count(original)&&assets->sprites.count(original))return original;
    if(assets&&assets->fonts.count(native)&&assets->sprites.count(native)) {
        const auto replacement=assets->sprites.find(std::string("pc:")+native);
        if(!assets->pcMode||replacement==assets->sprites.end()||
            assets->sprites.at(native)!=replacement->second)return native;
    }
    return original;
}

inline const char* RetailFrontendBackground(const CRetailHudAssets* assets) {
    if(!assets)return nullptr;
    for(const auto* name:{"retail:frontend_background","frontend_background"}) {
        const auto found=assets->sprites.find(name);
        if(found!=assets->sprites.end()&&found->second&&found->second->width&&found->second->height)
            return name;
    }
    return nullptr;
}

inline bool VcsDrawRetailFrontendBackground(ImDrawList* draw,
        const CRetailHudAssets* assets,ImVec2 first,ImVec2 last,
        ImU32 tint=IM_COL32_WHITE) {
    const char* name=RetailFrontendBackground(assets);
    if(!draw||!name||last.x<=first.x||last.y<=first.y)return false;
    const auto texture=RetailSpriteTexture(assets,name);
    if(!texture)return false;
    draw->AddImage(texture,first,last,ImVec2(0,0),ImVec2(1,1),tint);
    return true;
}

inline const char* FrontendFont(const CRetailHudAssets* assets, const char* native = "gametext") {
    const char* frontend = std::strcmp(native,"fancytext")==0 ? "frontend:fancytext" :
        std::strcmp(native,"bigtext")==0 ? "frontend:bigtext" :
        std::strcmp(native,"pagertext")==0 ? "frontend:pagertext" : "frontend:gametext";
    return assets && assets->fonts.count(frontend) && assets->sprites.count(frontend) ? frontend : native;
}

inline float FrontendFontHeight(const CRetailHudAssets* assets) {
    const bool hdFont=std::strcmp(FrontendFont(assets),"gametext")!=0;
    return ImGui::GetFontSize()*(hdFont?1.5f:1.0f);
}

inline bool VcsDrawFrontendBackground(ImDrawList* draw, const CRetailHudAssets* assets,
        ImVec2 first, ImVec2 last, ImU32 tint = IM_COL32_WHITE) {
    if (!draw || !assets || last.x<=first.x || last.y<=first.y) return false;
    const auto image=assets->sprites.find("frontend:background");
    if(image==assets->sprites.end()||!image->second||!image->second->width||!image->second->height)return false;
    const ImTextureID texture=RetailSpriteTexture(assets,"frontend:background");
    if(!texture)return false;
    const float sourceAspect=float(image->second->width)/float(image->second->height);
    const float targetAspect=(last.x-first.x)/(last.y-first.y);
    ImVec2 uvFirst(0,0),uvLast(1,1);
    if(sourceAspect>targetAspect) {
        const float extent=targetAspect/sourceAspect;
        uvFirst.x=(1-extent)*.5f;uvLast.x=uvFirst.x+extent;
    } else {
        const float extent=sourceAspect/targetAspect;
        uvFirst.y=(1-extent)*.5f;uvLast.y=uvFirst.y+extent;
    }
    draw->AddImage(texture,first,last,uvFirst,uvLast,tint);
    return true;
}

inline void FrontendText(const CRetailHudAssets* assets, const char* text,
        float height = 0, const char* font = "gametext", ImU32 color = 0) {
    if(height<=0)height=FrontendFontHeight(assets);
    const float width=std::max(1.0f,ImGui::GetContentRegionAvail().x);
    const char* selected=FrontendFont(assets,font);
    const ImVec2 measured=revcsMeasureText(assets,text,height,width,selected);
    revcsDrawText(ImGui::GetWindowDrawList(),assets,ImGui::GetCursorScreenPos(),
        color?color:ImGui::GetColorU32(ImGuiCol_Text),text,height,width,selected);
    ImGui::Dummy(ImVec2(measured.x,measured.y));
}

inline bool FrontendButton(const CRetailHudAssets* assets, const char* label,
        ImVec2 size = ImVec2(0,0), float height = 0) {
    const char* font=FrontendFont(assets);
    if(!assets||std::strcmp(font,"gametext")==0)return ImGui::Button(label,size);
    if(height<=0)height=FrontendFontHeight(assets);
    const char* hidden=std::strstr(label,"##");
    const std::string caption=hidden?std::string(label,hidden):std::string(label);
    const auto padding=ImGui::GetStyle().FramePadding;
    if(size.x==0)size.x=revcsMeasureText(assets,caption.c_str(),height,0,font).x+padding.x*2;
    const float width=size.x<0?ImGui::GetContentRegionAvail().x:size.x;
    const float wrap=std::max(1.0f,width-padding.x*2);
    const auto measured=revcsMeasureText(assets,caption.c_str(),height,wrap,font);
    size.y=std::max(size.y,measured.y+padding.y*2);
    const ImU32 color=ImGui::GetColorU32(ImGuiCol_Text);
    ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(0,0,0,0));
    const bool clicked=ImGui::Button(label,size);
    ImGui::PopStyleColor();
    const auto first=ImGui::GetItemRectMin(),last=ImGui::GetItemRectMax();
    const auto align=ImGui::GetStyle().ButtonTextAlign;
    const ImVec2 position(first.x+padding.x+std::max(0.0f,last.x-first.x-padding.x*2-measured.x)*align.x,
        first.y+padding.y+std::max(0.0f,last.y-first.y-padding.y*2-measured.y)*align.y);
    ImGui::GetWindowDrawList()->PushClipRect(first,last,true);
    revcsDrawText(ImGui::GetWindowDrawList(),assets,position,color,caption.c_str(),height,wrap,font);
    ImGui::GetWindowDrawList()->PopClipRect();
    return clicked;
}
