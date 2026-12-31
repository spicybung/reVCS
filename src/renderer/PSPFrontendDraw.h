// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "FrontendWidgets.h"
#include "src/modelinfo/Frontend.h"
#include "src/frontend/FrontendSettings.h"
#include "src/audio/radio/RadioStations.h"
#include "src/frontend/PspStats.h"
#include "imgui_internal.h"

struct CPspFrontendDrawServices {
    const CRetailHudAssets* artwork = nullptr;
    std::function<std::string(const std::string&)> translate;
    std::function<int(const CFrontendElement&)> value;
    std::function<bool(const CFrontendElement&)> enabled;
    std::function<std::string(const CFrontendElement&)> caption;
    std::function<void(const CFrontendElement&,ImVec2,ImVec2)> custom;
    std::function<void(ImVec2,ImVec2,bool)> map;
    std::function<std::vector<CVcsPspStatRow>()> statsRows;
    std::function<int()> statsKeyboard;
    float statsRowStride=0;
    std::string status;
};

struct CPspFrontendPress {
    std::string element, event;
    bool master = false;
};

inline const char* PspFooterEvent(const std::string& texture) {
    if(texture=="btn_circle_psp")return "TRIGGER_CANCEL_PRESSED";
    if(texture=="btn_cross_psp")return "TRIGGER_OK_PRESSED";
    if(texture=="btn_square_psp")return "TRIGGER_SQUARE_PRESSED";
    if(texture=="btn_up_psp")return "TRIGGER_UP_PRESSED";
    if(texture=="btn_down_psp")return "TRIGGER_DOWN_PRESSED";
    if(texture=="btn_left_psp")return "TRIGGER_LEFT_PRESSED";
    if(texture=="btn_right_psp")return "TRIGGER_RIGHT_PRESSED";
    return nullptr;
}

inline void VcsDrawPspRadioIcons(const CRetailHudAssets* artwork,int selectedStation,
        ImVec2 first,ImVec2 last) {
    const int columns=5,rows=2;
    const float size=std::min((last.x-first.x)/columns,(last.y-first.y)/rows);
    if(size<=0||!artwork)return;
    auto* draw=ImGui::GetBackgroundDrawList();
    for(int station=0;station<9;++station) {
        const char* key=RadioChannelKey(station,true);
        const auto role=artwork->radioSpriteName(key,true,true);
        if(role.empty())continue;
        const auto icon=RetailSpriteTexture(artwork,role);
        if(!icon)continue;
        const ImVec2 pos(first.x+(station%columns)*(last.x-first.x)/columns,first.y+(station/columns)*size);
        draw->AddImage(icon,pos,ImVec2(pos.x+size,pos.y+size),ImVec2(0,0),ImVec2(1,1),
            station==selectedStation?IM_COL32_WHITE:IM_COL32(128,128,128,255));
    }
}

inline float VcsStatsScrollOffset(float& offset,size_t rows,float rowStride,
        float viewportTop,float viewportHeight,float delta) {
    if(!rows||rowStride<=0||viewportHeight<=0) return offset=0;
    const float limit=viewportTop+viewportHeight+float(rows)*rowStride;
    if(!std::isfinite(offset))offset=0;
    if(!std::isfinite(delta))delta=0;
    offset+=delta;
    if(offset>limit)offset=0;
    else if(offset<0)offset=limit;
    return offset;
}

inline float PspStatsMovement(const CFrontend& frontend,const CFrontendElement& element,
        float rowStride,ImVec2 origin,ImVec2 viewportLast,float scale,bool inputEnabled,
        const std::function<int()>& keyboard) {
    const auto& io=ImGui::GetIO();
    if(!inputEnabled)return 0;
    const float pspFrames=30.0f*std::clamp(io.DeltaTime,0.0f,.1f);
    if(frontend.masterFocus)return std::max(0.0f,element.autoScrollSpeed)*pspFrames;
    const auto point=[&](float x,float y){return ImVec2(origin.x+x*scale,origin.y+y*scale);};
    const float axis=ImGui::GetKeyData(ImGuiKey_GamepadLStickDown)->AnalogValue-
        ImGui::GetKeyData(ImGuiKey_GamepadLStickUp)->AnalogValue;
    const float displacement=std::fabs(axis)*128.0f-5.0f;
    float rate=0;
    if(displacement>0)rate=element.manualScrollSpeed*std::copysign(3.5f*displacement/123.0f,axis);
    else {
        const int native=keyboard?keyboard():0;
        const bool up=native<0||ImGui::IsKeyDown(ImGuiKey_UpArrow)||ImGui::IsKeyDown(ImGuiKey_GamepadDpadUp);
        const bool down=native>0||ImGui::IsKeyDown(ImGuiKey_DownArrow)||ImGui::IsKeyDown(ImGuiKey_GamepadDpadDown);
        rate=element.manualScrollSpeed*(int(down)-int(up));
    }
    const auto top=point(element.x,element.y);
    const ImVec2 bottom(viewportLast.x,top.y+element.height*scale);
    float pointerDelta=ImGui::IsMouseHoveringRect(top,bottom,false)?-io.MouseWheel*rowStride:0.0f;
    const auto start=io.MouseClickedPos[ImGuiMouseButton_Left];
    const auto footer=frontend.pages.find("BUTTONS"+std::to_string(frontend.buttonConfig));
    if(ImGui::IsMouseDown(ImGuiMouseButton_Left)&&footer!=frontend.pages.end()) {
        for(const auto& button:footer->second.elements) {
            const auto& texture=button.texture;
            const int direction=(texture=="btn_down_PSP"||texture=="btn_down_psp")?1:
                (texture=="btn_up_PSP"||texture=="btn_up_psp")?-1:0;
            if(!direction)continue;
            const auto top=point(button.x,button.y),bottom=point(button.x+button.width,button.y+button.height);
            if(start.x<top.x||start.y<top.y||start.x>=bottom.x||start.y>=bottom.y||
                    !ImGui::IsMouseHoveringRect(top,bottom,false))continue;
            if(ImGui::IsMouseClicked(ImGuiMouseButton_Left))pointerDelta+=direction*rowStride;
            else if(io.MouseDownDuration[ImGuiMouseButton_Left]>=.25f)rate=direction*element.manualScrollSpeed;
            break;
        }
    }
    if(start.x>=top.x&&start.x<bottom.x&&start.y>=top.y&&start.y<bottom.y&&
            ImGui::IsMouseDragging(ImGuiMouseButton_Left,0))
        pointerDelta-=io.MouseDelta.y/scale;
    return rate*pspFrames+pointerDelta;
}

inline CPspFrontendPress VcsDrawPspFrontend(CFrontend& frontend,
        const CPspFrontendDrawServices& services, ImVec2 first, ImVec2 last, bool pointerEnabled) {
    CPspFrontendPress press;
    const auto master=frontend.pages.find("MASTER");
    if(master==frontend.pages.end())return press;
    const float width=master->second.width,height=master->second.height;
    const float scale=std::min((last.x-first.x)/width,(last.y-first.y)/height);
    if(scale<=0)return press;
    const ImVec2 origin((first.x+last.x-width*scale)*.5f,(first.y+last.y-height*scale)*.5f);
    const auto point=[&](float x,float y) {return ImVec2(origin.x+x*scale,origin.y+y*scale);};
    auto* draw=ImGui::GetBackgroundDrawList();
    draw->AddRectFilled(first,last,IM_COL32_BLACK);
    draw->PushClipRect(origin,point(width,height),true);
    const auto translate=[&](const std::string& key) {
        if(const char* label=VcsMainMenuLabel(key))return std::string(label);
        return services.translate?services.translate(key):key;
    };
    static constexpr const char* fonts[]={"fancytext","gametext","bigtext","pagertext"};
    const auto fontFor=[&](const CFrontendElement& e) {
        return RetailFrontendFont(services.artwork,fonts[std::clamp(e.font,0,3)]);
    };
    const auto fontHeight=[&](const char* font) {
        if(services.artwork) {
            const auto it=services.artwork->fonts.find(font);
            if(it!=services.artwork->fonts.end())return float(it->second.height);
        }
        return 32.0f;
    };
    const auto text=[&](const CFrontendElement& e,const std::string& caption,
            float x,float y,float available,int alignment,ImU32 color,bool fit=false) {
        if(caption.empty())return;
        const char* font=fontFor(e);
        const float lineHeight=fontHeight(font);
        CTextLayout layout;
        layout.horizontalScale=e.scaleX/std::max(.01f,e.scaleY);
        if(fit&&available>0) {
            const float measured=revcsMeasureText(services.artwork,caption.c_str(),
                lineHeight*e.scaleY*scale,0,font,&layout).x;
            if(measured>available*scale)layout.horizontalScale*=available*scale/measured;
        }
        layout.rightAligned=alignment==2;
        const float pixelHeight=lineHeight*e.scaleY*scale;
        const float pixelWidth=available*scale;
        if(pixelWidth>0) {
            const auto measured=revcsMeasureText(services.artwork,caption.c_str(),pixelHeight,0,font,&layout);
            if(measured.x>pixelWidth)layout.horizontalScale*=pixelWidth/measured.x;
        }
        revcsDrawText(draw,services.artwork,point(x,y),color,caption.c_str(),
            pixelHeight,0,font,alignment==1,&layout);
    };
    const auto active=frontend.pages.find(frontend.activePage);
    std::vector<CVcsPspStatRow> stats;
    float rowStride=0,firstY=0;
    int firstRow=0;
    const CFrontendElement* statsTitles=nullptr;
    const CFrontendElement* statsValues=nullptr;
    if(frontend.activePage=="STATS_PAGE"&&active!=frontend.pages.end()&&services.statsRows) {
        stats=services.statsRows();
        for(const auto& e:active->second.elements) {
            if(e.width<=0||e.height<=0)continue;
            if(e.textSource=="TEXT_SOURCE_STATS_TITLES")statsTitles=&e;
            if(e.textSource=="TEXT_SOURCE_STATS_VALUES")statsValues=&e;
        }
        if(statsTitles) {
            const auto& e=*statsTitles;
            const float rowHeight=std::max(1.0f,std::ceil(fontHeight(fontFor(e))*e.scaleY));
            rowStride=services.statsRowStride>0?services.statsRowStride:std::max(1.0f,rowHeight+e.lineGap);
            const auto movement=PspStatsMovement(frontend,e,rowStride,origin,point(width,height),
                scale,pointerEnabled,services.statsKeyboard);
            const auto scroll=VcsStatsScrollOffset(frontend.statsScroll,stats.size(),rowStride,
                e.y,e.height,movement);
            firstY=std::trunc(e.y+e.height-scroll);
            firstRow=std::max(0,int(std::floor((e.y-firstY-rowHeight)/rowStride))+1);
        }
    }
    enum class Layer { Background, Active, Tabs, Footer };
    const bool clicked=pointerEnabled&&ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const auto render=[&](const CFrontendPage& page,Layer layer) {
        for(const auto& e:page.elements) {
            const bool backdrop=e.type=="IMAGE_MENU_ITEM"&&e.name=="Background";
            if((layer==Layer::Background&&!backdrop)||(layer==Layer::Tabs&&backdrop))continue;
            const bool enabled=!services.enabled||services.enabled(e);
            const bool highlighted=enabled&&((layer==Layer::Tabs&&frontend.masterHighlight==e.name)||
                (layer==Layer::Active&&!frontend.masterFocus&&frontend.highlighted==e.name));
            const ImU32 color=enabled?(highlighted?e.highlightColor:e.color):IM_COL32(110,110,110,255);
            const ImVec2 min=point(e.x,e.y),max=point(e.x+e.width,e.y+e.height);
            if(e.textSource=="TEXT_SOURCE_STATS_TITLES"||e.textSource=="TEXT_SOURCE_STATS_VALUES") {
                const bool titles=e.textSource=="TEXT_SOURCE_STATS_TITLES";
                const float anchor=e.x+(e.horizontal==2?e.width:0.0f);
                draw->PushClipRect(min,max,true);
                for(int i=firstRow;rowStride>0&&i<int(stats.size());++i) {
                    const float y=firstY+(statsTitles?e.y-statsTitles->y:0)+i*rowStride;
                    if(y>=e.y+e.height)break;
                    const auto& row=stats[size_t(i)];
                    if(titles) {
                        auto label=row.labelKey.empty()?row.fallback:translate(row.labelKey);
                        if(label.empty()||label==row.labelKey)label=row.fallback;
                        const float inset=float(row.indent)*2.0f;
                        float available=e.width-inset;
                        if(statsValues&&!row.value.empty()&&statsValues->horizontal==2) {
                            const auto& v=*statsValues;
                            const char* font=fontFor(v);
                            CTextLayout layout;
                            layout.horizontalScale=v.scaleX/std::max(.01f,v.scaleY);
                            const float actual=revcsMeasureText(services.artwork,row.value.c_str(),
                                fontHeight(font)*v.scaleY*scale,0,font,&layout).x/scale;
                            available=std::min(available,v.x+v.width-anchor-inset-8.0f-std::min(v.width,actual));
                        }
                        if(available>0)text(e,label,anchor+inset,y,available,e.horizontal,e.color);
                    }else text(e,row.value,anchor,y,e.width,e.horizontal,e.color);
                }
                draw->PopClipRect();
                continue;
            }
            if(e.type=="IMAGE_MENU_ITEM") {
                std::string name=e.texture;
                std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});
                auto texture=RetailSpriteTexture(services.artwork,"retail:"+name);
                if(!texture)texture=RetailSpriteTexture(services.artwork,name);
                if(!texture)texture=RetailSpriteTexture(services.artwork,"frontend:"+name);
                if(texture)draw->AddImage(texture,min,max);
                if(layer==Layer::Footer&&clicked&&ImGui::IsMouseHoveringRect(min,max,false)) {
                    const bool scrollButton=rowStride>0&&!frontend.masterFocus&&
                        (name=="btn_up_psp"||name=="btn_down_psp");
                    if(!scrollButton)if(const char* event=PspFooterEvent(name))press={{},event,false};
                }
                continue;
            }
            const int value=services.value?services.value(e):0;
            std::string caption=services.caption?services.caption(e):std::string{};
            if(page.name=="MP_ERROR_PAGE"&&e.name=="ErrorMsg")
                caption="PSP ad hoc multiplayer is unavailable.";
            if(caption.empty()&&!e.states.empty())
                caption=translate(e.states[size_t(std::clamp(value,0,int(e.states.size())-1))]);
            const float anchor=e.x+(e.horizontal==1?e.width*.5f:e.horizontal==2?e.width:0);
            float captionWidth=e.width;
            if(layer==Layer::Tabs) {
                for(const auto& peer:page.elements)
                    if(peer.y==e.y&&peer.x>e.x)captionWidth=std::min(captionWidth,peer.x-e.x);
                captionWidth=std::max(1.0f,captionWidth-3);
            }
            if(e.label.empty()||e.states.size()!=1||e.label!=e.states.front())
                text(e,caption,anchor,e.y,captionWidth,e.horizontal,color);
            if(!e.label.empty()&&e.type!="SCROLLING_ITEM"&&e.type!="CONTROL_PAD_ITEM")text(e,translate(e.label),e.x+e.labelX,e.y+e.labelY,0,
                e.labelAlignment==1?2:0,color);
            if(e.type=="SLIDER_MENU_ITEM") {
                const int range=std::max(1,e.maximum-e.minimum);
                const int segments=std::clamp((range+e.step-1)/e.step,1,128);
                for(int i=0;i<segments;++i) {
                    const float x=e.x+e.width*i/segments;
                    const float h=4+8.0f*(i+1)/segments;
                    draw->AddRectFilled(point(x,e.y+12-h),point(x+e.width/segments-2,e.y+12),
                        i*range<(value-e.minimum)*segments?color:IM_COL32(70,70,70,255));
                }
            }
            if(e.type=="CONTROL_PAD_ITEM"&&!e.padLayouts.empty()) {
                const auto controlValue=[&](const char* hook) {
                    if(!services.value)return 0;
                    for(const auto& setting:page.elements)
                        if(setting.hook==hook)return services.value(setting)!=0?1:0;
                    return 0;
                };
                const int layoutIndex=(controlValue("HOOK_PAD_VIEW_ONFOOT")?0:4)+
                    2*controlValue("HOOK_PAD_SETUP")+controlValue("HOOK_PAD_SWAP_ANALOGUE_AND_DPAD");
                if(size_t(layoutIndex)<e.padLayouts.size()) {
                    const auto& layout=e.padLayouts[size_t(layoutIndex)];
                    const auto addSprite=[&](const std::string& name,float x,float y,float w,float h) {
                        auto image=RetailSpriteTexture(services.artwork,"retail:"+name);
                        if(!image)image=RetailSpriteTexture(services.artwork,name);
                        if(image)draw->AddImage(image,point(e.x+x,e.y+y),point(e.x+x+w,e.y+y+h));
                    };
                    addSprite(e.texture,0,0,e.width,e.height);
                    for(const auto* arrow:{&layout.arrows,&e.padRightArrows})
                        addSprite(arrow->texture,arrow->x,arrow->y,arrow->width,arrow->height);
                    for(const auto& label:layout.labels) {
                        const float x=e.x+label.x+(label.leftSide?0:e.width);
                        const float available=std::max(1.0f,(label.leftSide?x:width-x)-4.0f);
                        text(e,translate(label.key),x,e.y+label.y,available,label.leftSide?2:0,color,true);
                    }
                }
            }
            if(e.custom=="CUSTOM_ITEM_RADIO_ICONS") {
                int station=0;
                if(services.value)for(const auto& setting:page.elements)
                    if(setting.hook=="HOOK_RADIO_STATION"){station=services.value(setting);break;}
                VcsDrawPspRadioIcons(services.artwork,station,min,max);
            }
            if(e.custom=="CUSTOM_ITEM_MAP"&&services.map)
                services.map(min,max,!frontend.masterFocus&&pointerEnabled);
            if(services.custom&&(e.type=="CUSTOM_ITEM"||e.type=="SCROLLING_ITEM"))
                services.custom(e,min,max);
            if(!clicked||!enabled||e.triggers.empty()||(layer!=Layer::Tabs&&layer!=Layer::Active))continue;
            if(layer==Layer::Active&&frontend.masterFocus)continue;
            const float hitLeft=e.label.empty()?e.x:std::min(e.labelAlignment==1?0.0f:e.x+e.labelX,e.x);
            if(!ImGui::IsMouseHoveringRect(point(hitLeft,e.y),point(e.x+e.width,e.y+std::min(22.0f,e.height)),false))
                continue;
            const char* event="TRIGGER_OK_PRESSED";
            if(!e.triggers.count(event)&&e.triggers.count("TRIGGER_RIGHT_PRESSED"))
                event=ImGui::GetIO().MousePos.x<min.x+(max.x-min.x)*.5f?"TRIGGER_LEFT_PRESSED":"TRIGGER_RIGHT_PRESSED";
            press={e.name,event,layer==Layer::Tabs};
        }
    };
    render(master->second,Layer::Background);
    if(active!=frontend.pages.end())render(active->second,Layer::Active);
    if(frontend.masterFocus)render(master->second,Layer::Tabs);
    const auto footer=frontend.pages.find("BUTTONS"+std::to_string(frontend.buttonConfig));
    if(footer!=frontend.pages.end())render(footer->second,Layer::Footer);
    const auto& error=frontend.error.empty()?services.status:frontend.error;
    if(!error.empty()) {
        CFrontendElement note;
        note.scaleX=.35f;note.scaleY=.45f;
        text(note,error,18,205,width-36,0,IM_COL32(255,188,152,255));
    }
    draw->PopClipRect();
    return press;
}
