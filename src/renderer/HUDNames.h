// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/audio/radio/RadioStations.h"
#include <string>
#include <cctype>
#include <array>

inline std::string HudKey(const std::string& value) {
    std::string result;
    for(unsigned char character:value)if(std::isalnum(character))result.push_back(char(std::tolower(character)));
    return result;
}
inline std::string RadioLogoKey(std::string value) {
    value=HudKey(value);
    for(int step=0;step<3;++step)for(const auto& prefix:{std::string("radio"),std::string("logo"),std::string("station"),std::string("icon")}) {
        if(value.size()>prefix.size()&&value.compare(0,prefix.size(),prefix)==0)value.erase(0,prefix.size());
        if(value.size()>prefix.size()&&value.compare(value.size()-prefix.size(),prefix.size(),prefix)==0)value.resize(value.size()-prefix.size());
    }
    if(value=="usertracks")return value;
    if(!IsRadioStation(value))return {};
    if(value=="espant"||value=="radioespantoso")return "espantoso";
    if(value=="emotion983")return "emotion";
    if(value=="fresh105"||value=="freshfm")return "fresh";
    if(value=="paradisefm")return "paradise";
    if(value=="wave103")return "wave";
    if(value=="flashfm")return "flash";
    return value;
}
inline std::string VcsRadioSpriteName(const std::string& station) {
    if(RadioLogoKey(station)=="usertracks")return "radio:usertracks";
    const auto info=RadioStationInfo(station,true);
    if(info.key.empty())return {};
    const int channel=RadioStationOrder(info.key,true);
    if(channel<0||channel>=9)return {};
    return "radio_"+std::to_string(channel+1);
}
// # VCS game files can expose numbered sprites or station names. The PC pack keeps its named frontend copies even when the PC graphics style is off.
template<class HasSprite>
inline std::string RadioHudSpriteName(const std::string& station, bool vcs,
        bool preferRetail, HasSprite hasSprite) {
    const auto numbered=VcsRadioSpriteName(station);
    if(numbered.empty())return {};
    const auto key=numbered=="radio:usertracks" ? std::string("usertracks") :
        RadioStationInfo(station,true).key;
    const auto named="radio:"+key;
    if(preferRetail) {
        for(const auto& role:{"retail:"+named,"retail:"+numbered,named,numbered})
            if(hasSprite(role))return role;
    } else {
        for(const auto& role:{numbered,named})
            if(hasSprite(role))return role;
    }
    const auto fallback="frontend:"+named;
    return hasSprite(fallback)?fallback:std::string{};
}
inline std::string WeaponHudKey(const std::string& name) {
    auto key=HudKey(name);
    if(key=="pistol")return "colt45";
    if(key=="rlaunch"||key=="rocketlauncher"||key=="rocketla"||key=="rpg")return "rocket";
    if(key=="unarmed"||key=="fists")return "fist";
    return key;
}
inline int RadarTileIndex(std::string name) {
    name=HudKey(name);
    if(name.size()<6||name.compare(0,5,"radar")!=0)return -1;
    int index=0;
    for(size_t cursor=5;cursor<name.size();++cursor) {
        if(!std::isdigit(static_cast<unsigned char>(name[cursor])))return -1;
        index=index*10+name[cursor]-'0';if(index>255)return -1;
    }
    return index;
}
inline bool HudDictionaryWanted(const std::string& name) {
    const auto key=HudKey(name);
    if(RadarTileIndex(key)>=0)return true;
    static const char* names[]={"hud","emphud","generic","particle","fonts","fsfonts","front","frontend","menu","radar","radio","weapons","weapon",
        "colt45","pistol","python","deagle","uzi","mp5","mp5lng","tec9","ingram","ak47","m4","m16","ruger","shotgun",
        "spas12","stubby","sniper","laser","laserscope","rlaunch","rocket","minigun","m60","molotov","grenade","teargas"};
    for(const auto* value:names)if(key==value)return true;
    return false;
}
