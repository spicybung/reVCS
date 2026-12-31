// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/modelinfo/Frontend.h"

#include <utility>

struct CFrontendSettingsRow {
    std::string name,label,hook;
    std::vector<std::string> states;
    int minimum=0,maximum=0,step=1;
    bool slider=false;
    std::string action{};
};

struct CFrontendSettingsSection {
    std::string name,label;
    std::vector<CFrontendSettingsRow> rows;
    std::string help;
};

inline std::string SettingsUppercase(std::string text) {
    for(char& character:text)
        if(character>='a'&&character<='z')character=char(character-'a'+'A');
    return text;
}

inline const char* VcsMainMenuLabel(const std::string& key) {
    if(key=="REVCS_SETTINGS")return "SETTINGS";
    if(key=="REVCS_EXIT")return "EXIT GAME";
    return nullptr;
}

inline bool IsVcsSettingsRoot(const std::string& page) {
    return page=="REVCS_SETTINGS_PAGE";
}

inline bool IsVcsSettingsPage(const std::string& page) {
    const std::string prefix="REVCS_SETTINGS_";
    const std::string suffix="_PAGE";
    return IsVcsSettingsRoot(page)||
        (page.size()>prefix.size()+suffix.size()&&page.compare(0,prefix.size(),prefix)==0&&
         page.compare(page.size()-suffix.size(),suffix.size(),suffix)==0);
}

inline std::string VcsSettingsPageName(const std::string& section) {
    return "REVCS_SETTINGS_"+section+"_PAGE";
}

inline std::string VcsSettingsSectionItem(const std::string& section) {
    return "VcsSettingsSection_"+section+"_MI";
}

inline std::vector<CFrontendSettingsSection> VcsSettingsSections() {
    const std::vector<std::string> toggle={"OFF","ON"};
    std::vector<CFrontendSettingsSection> sections={
        {"CONTROLLER","CONTROLLER",{
            {"InvertLook_MI","INVERT LOOK","HOOK_PAD_INVERT_LOOK",toggle},
            {"Vibration_MI","VIBRATION","HOOK_VIBRATION_MODE",toggle}
        },"LEFT / RIGHT: CHANGE     ENTER: SELECT"},
        {"AUDIO","AUDIO",{
            {"MusicVolume_MI","MUSIC VOLUME","HOOK_MUSIC_VOLUME",{},0,100,5,true},
            {"SoundVolume_MI","SOUND VOLUME","HOOK_SFX_VOLUME",{},0,100,5,true}
        },"LEFT / RIGHT: CHANGE     ENTER: SELECT"},
        {"DISPLAY","DISPLAY",{
            {"AspectRatio_MI","ASPECT RATIO","HOOK_REVCS_ASPECT_RATIO",{"AUTO","4:3","16:9","16:10","21:9"}},
            {"Hud_MI","HUD","HOOK_HUD_MODE",toggle},
            {"Subtitles_MI","SUBTITLES","HOOK_SHOW_SUBTITLES",toggle},
            {"Minimap_MI","MINIMAP","HOOK_RADAR_MODE",{"MAP AND MARKERS","MARKERS ONLY","OFF"}},
            {"Trails_MI","TRAILS","HOOK_TRAILS",toggle}
        },{}},
        {"ADVANCED","ADVANCED",{
            {"SmoothEdges_MI","SMOOTH EDGES","HOOK_REVCS_FXAA",toggle},
            {"TextureFilter_MI","SHARPER ANGLED TEXTURES","HOOK_REVCS_ANISOTROPY",{"OFF","16X"}},
            {"FrameLimiter_MI","DISABLE FRAME LIMITER","HOOK_REVCS_FRAME_LIMITER",toggle}
        },"LEFT / RIGHT: CHANGE     ENTER: SELECT"}
    };
    return sections;
}

inline bool PrepareVcsSettingsPages(CFrontend& frontend,
        const std::vector<CFrontendSettingsSection>& sections) {
    if(sections.empty()||sections.size()>7) {
        frontend.error="Settings needs one to seven categories.";
        return false;
    }
    std::set<std::string> sectionNames;
    for(const auto& section:sections) {
        const bool validName=!section.name.empty()&&
            std::all_of(section.name.begin(),section.name.end(),[](unsigned char character) {
                return (character>='A'&&character<='Z')||
                    (character>='0'&&character<='9')||character=='_';
            });
        if(!validName||!sectionNames.insert(section.name).second||section.rows.size()>7) {
            frontend.error="Settings categories need unique names and at most seven options.";
            return false;
        }
        std::set<std::string> rowNames;
        for(const auto& row:section.rows) {
            if(row.name.empty()||row.name=="VcsSettingsBack_MI"||
               row.name=="VcsSettingsTitle_MI"||row.name=="VcsSettingsHelp_MI"||
               !rowNames.insert(row.name).second||
               (row.slider&&(row.minimum>row.maximum||row.step<=0))) {
                frontend.error="A settings option has an invalid name or value range.";
                return false;
            }
        }
    }

    CFrontendElement style;
    style.type="TEXT_MENU_ITEM";
    style.font=1;
    style.scaleX=.42f;style.scaleY=.55f;
    style.color=0xffffffffu;style.highlightColor=0xffd7b4ffu;
    CFrontendPage source;
    const auto original=frontend.pages.find(frontend.pspLayout?"GAME_PAGE":"LOAD_PAGE");
    if(original!=frontend.pages.end()) {
        source=original->second;
        const CFrontendElement* button=nullptr;
        for(const auto& element:source.elements) {
            if(element.name=="DeleteGame_MI") {button=&element;break;}
            if(!button&&element.type!="IMAGE_MENU_ITEM"&&!element.states.empty()&&
               !element.triggers.empty())button=&element;
        }
        if(button)style=*button;
    }
    style.type="TEXT_MENU_ITEM";
    style.name.clear();style.hook="HOOK_NONE";style.label.clear();
    style.textureDictionary.clear();style.texture.clear();style.custom.clear();
    style.states.clear();style.triggers.clear();
    style.minimum=0;style.maximum=0;style.step=1;
    style.labelX=0;style.labelY=0;style.labelAlignment=0;
    style.horizontal=0;style.vertical=1;
    style.width=408;style.height=22;

    const auto pageWithTitle=[&](const std::string& name,const std::string& title) {
        CFrontendPage page;
        page.name=name;page.width=480;page.height=272;
        for(auto image:source.elements) {
            if(image.type!="IMAGE_MENU_ITEM")continue;
            image.triggers.clear();
            page.elements.push_back(std::move(image));
        }
        auto heading=style;
        heading.name="VcsSettingsTitle_MI";
        heading.x=36;heading.y=25;
        heading.states={SettingsUppercase(title)};
        page.elements.push_back(std::move(heading));
        return page;
    };
    const auto connect=[&](CFrontendPage& page,
            const std::vector<std::string>& choices,const CFrontendAction& back) {
        page.initial=choices.front();
        for(size_t index=0;index<choices.size();++index) {
            for(auto& element:page.elements) {
                if(element.name!=choices[index])continue;
                element.triggers["TRIGGER_UP_PRESSED"]={{"ACTION_HIGHLIGHT_ELEMENT_BY_NAME",
                    choices[(index+choices.size()-1)%choices.size()]}};
                element.triggers["TRIGGER_DOWN_PRESSED"]={{"ACTION_HIGHLIGHT_ELEMENT_BY_NAME",
                    choices[(index+1)%choices.size()]}};
                element.triggers["TRIGGER_CANCEL_PRESSED"]={back};
                break;
            }
        }
    };
    const auto addBack=[&](CFrontendPage& page,size_t row,
            const CFrontendAction& action,std::vector<std::string>& choices,float top=60) {
        auto element=style;
        element.name="VcsSettingsBack_MI";
        element.x=36;element.y=top+float(row)*22;
        element.states={"BACK"};
        element.triggers["TRIGGER_OK_PRESSED"]={action};
        choices.push_back(element.name);
        page.elements.push_back(std::move(element));
    };
    std::map<std::string,CFrontendPage> built;
    auto root=pageWithTitle("REVCS_SETTINGS_PAGE","SETTINGS");
    std::vector<std::string> rootChoices;
    for(size_t sectionIndex=0;sectionIndex<sections.size();++sectionIndex) {
        const auto& section=sections[sectionIndex];
        auto category=style;
        category.name=VcsSettingsSectionItem(section.name);
        category.x=36;category.y=60+float(sectionIndex)*22;
        category.states={SettingsUppercase(section.label)};
        category.triggers["TRIGGER_OK_PRESSED"]={{"ACTION_REVCS_SETTINGS_PAGE",section.name}};
        rootChoices.push_back(category.name);
        root.elements.push_back(std::move(category));

        auto page=pageWithTitle(VcsSettingsPageName(section.name),section.label);
        std::vector<std::string> choices;
        const float rowTop=section.rows.size()>6?54.0f:60.0f;
        for(size_t rowIndex=0;rowIndex<section.rows.size();++rowIndex) {
            const auto& row=section.rows[rowIndex];
            auto element=style;
            element.name=row.name;
            element.y=rowTop+float(rowIndex)*22;
            element.hook=row.hook.empty()?"HOOK_NONE":row.hook;
            if(row.slider||!row.states.empty()) {
                element.type=row.slider?"SLIDER_MENU_ITEM":"TEXT_MENU_ITEM";
                element.x=270;element.width=174;element.horizontal=2;
                element.label=SettingsUppercase(row.label);
                element.labelX=-234;
                element.states=row.states;
                for(auto& state:element.states)state=SettingsUppercase(std::move(state));
                element.minimum=row.minimum;element.maximum=row.maximum;element.step=row.step;
                element.triggers["TRIGGER_LEFT_PRESSED"]={{"ACTION_PREV_MENU_STATE",element.name}};
                element.triggers["TRIGGER_RIGHT_PRESSED"]={{"ACTION_NEXT_MENU_STATE",element.name}};
                element.triggers["TRIGGER_OK_PRESSED"]={{"ACTION_NEXT_MENU_STATE",element.name}};
            } else {
                element.x=36;
                element.states={SettingsUppercase(row.label)};
                if(!row.action.empty())element.triggers["TRIGGER_OK_PRESSED"]={{row.action,{}}};
            }
            choices.push_back(element.name);
            page.elements.push_back(std::move(element));
        }
        const CFrontendAction back{"ACTION_REVCS_SETTINGS_BACK",section.name};
        addBack(page,section.rows.size(),back,choices,rowTop);
        connect(page,choices,back);
        if(!section.help.empty()) {
            auto help=style;
            help.name="VcsSettingsHelp_MI";
            help.custom="REVCS_SETTINGS_HELP";
            help.x=36;help.y=section.rows.size()>6?234.0f:229.0f;help.height=14;
            help.scaleX=.25f;help.scaleY=.30f;
            help.states={SettingsUppercase(section.help)};
            page.elements.push_back(std::move(help));
        }
        built.emplace(page.name,std::move(page));
    }
    const CFrontendAction close{"ACTION_REVCS_SETTINGS_CLOSE",{}};
    addBack(root,sections.size(),close,rootChoices);
    connect(root,rootChoices,close);
    built.emplace(root.name,std::move(root));
    for(auto& entry:built)frontend.pages[entry.first]=std::move(entry.second);
    frontend.error.clear();
    return true;
}

inline bool VcsSettingsAction(CFrontend& frontend,
        const CFrontendAction& action) {
    const bool enter=action.name=="ACTION_REVCS_SETTINGS_PAGE";
    const bool back=action.name=="ACTION_REVCS_SETTINGS_BACK";
    if(!enter&&!back)return false;
    const std::string target=enter?VcsSettingsPageName(action.parameter):
        "REVCS_SETTINGS_PAGE";
    const auto page=frontend.pages.find(target);
    if(page==frontend.pages.end()) {
        frontend.error="Settings page not found: "+target;
        return true;
    }
    std::string selection=enter?page->second.initial:VcsSettingsSectionItem(action.parameter);
    if(std::none_of(page->second.elements.begin(),page->second.elements.end(),
        [&](const CFrontendElement& element){return element.name==selection;}))
        selection=page->second.initial;
    frontend.activePage=target;
    frontend.highlighted=std::move(selection);
    frontend.masterFocus=false;
    frontend.error.clear();
    return true;
}
