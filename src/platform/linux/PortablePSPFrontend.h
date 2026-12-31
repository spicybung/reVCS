// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/renderer/GameMenu.h"
#include "GameSession.h"
#include "AudioManager.h"
#include "src/frontend/DisplaySettings.h"
#include "src/core/VCSPSPCriminalRating.h"

#include "src/text/GameText.h"
#include <cmath>

inline void LoadPortablePspPreferences(CLinuxSession& session,
        CDisplaySettings& display,const std::filesystem::path& directory) {
    if(!session.archive.isPsp())return;
    session.pspPreferences.load(directory);
    std::error_code ec;
    if(!std::filesystem::exists(directory/"display.cfg",ec)&&!ec)display.subtitles=false;
}

inline void BindPortablePspMenu(CGameMenuServices& services,
        CLinuxSession& session,CLinuxAudio& audio,CDisplaySettings& display,
        const std::filesystem::path& directory,std::string& error) {
    services.vcsPsp=services.loaded&&session.archive.isPsp();
    services.vcsStatsPsp=services.vcsPsp;
    if(services.loaded) {
        const auto textFile=std::filesystem::path(session.missionGxt.sourcePath()).stem().string();
        services.pspLanguage=VcsStatsLanguage(textFile);
        services.pspDisplay.translate=[&session](const std::string& key) {
            const auto value=session.translateMissionText(key,"MAIN");
            if(value.empty()||value==key) {
                if(key=="CRIMRA")return std::string("Criminal Rating");
                if(key=="FEB_STA")return std::string("Stats");
            }
            return value;
        };
        services.pspDisplay.statsRows=[&session,language=services.pspLanguage,translate=services.pspDisplay.translate]() {
            return VcsPspStatsRows(session.environment,language,translate,
                &session.environment.vcsPspStatsDay,!session.archive.isPsp());
        };
        services.pspDisplay.caption=[&session](const CFrontendElement& e) -> std::string {
            if(e.hook!="HOOK_CRIMINAL_RATING")return {};
            return VcsPspCriminalRating(session.environment,[&](const char* key,const char* fallback) {
                const auto value=session.translateMissionText(key,"MAIN");
                return value.empty()||value==key?std::string(fallback):value;
            });
        };
    }
    if (!services.vcsPsp) return;
    auto& prefs=session.pspPreferences;
    prefs.load(directory);
    const auto hostValue=services.retailSettings.value;
    const auto hostAction=services.retailSettings.action;
    const auto nativeHook=[](const std::string& hook) {
        return hook=="HOOK_MUSIC_VOLUME"||hook=="HOOK_SFX_VOLUME"||hook=="HOOK_BRIGHTNESS"||
            hook=="HOOK_HUD_MODE"||hook=="HOOK_SHOW_SUBTITLES"||hook=="HOOK_RADAR_MODE"||
            hook=="HOOK_RADIO_STATION"||hook=="HOOK_USE_CUSTOM_TRACKS"||hook=="HOOK_PAD_SETUP"||
            hook=="HOOK_PAD_VIEW_ONFOOT"||hook=="HOOK_PAD_INVERT_LOOK"||
            hook=="HOOK_PAD_SWAP_ANALOGUE_AND_DPAD";
    };
    services.pspDisplay.value=[&session,&audio,&prefs,&display,hostValue](const CFrontendElement& e) {
        const auto& hook=e.hook;
        if(hook=="HOOK_MUSIC_VOLUME"||hook=="HOOK_SFX_VOLUME") {
            const int volume=hook=="HOOK_MUSIC_VOLUME"?prefs.music:prefs.effects;
            return int(std::lround(double(volume)*std::max(1,e.maximum)/127.0));
        }
        if(hook=="HOOK_BRIGHTNESS")return prefs.brightness;
        if(hook=="HOOK_HUD_MODE")return int(display.showHud);
        if(hook=="HOOK_SHOW_SUBTITLES")return int(display.subtitles);
        if(hook=="HOOK_RADAR_MODE")return prefs.radar;
        if(hook=="HOOK_RADIO_STATION")return prefs.station;
        if(hook=="HOOK_USE_CUSTOM_TRACKS")return audio.hasFrontendUserTracks(session)?int(prefs.customTracks):2;
        if(hook=="HOOK_PAD_SETUP")return prefs.padSetup;
        if(hook=="HOOK_PAD_VIEW_ONFOOT")return int(prefs.viewOnFoot);
        if(hook=="HOOK_PAD_INVERT_LOOK")return int(!prefs.invertLook);
        if(hook=="HOOK_PAD_SWAP_ANALOGUE_AND_DPAD")return int(prefs.swapAnalogueAndDpad);
        return hostValue?hostValue(e):0;
    };
    services.pspDisplay.enabled=[&audio,&session](const CFrontendElement& e) {
        return (e.hook!="HOOK_USE_CUSTOM_TRACKS"&&e.custom!="CUSTOM_ITEM_TRACKS")||
            audio.hasFrontendUserTracks(session);
    };
    const auto value=services.pspDisplay.value;
    services.retailSettings.value=value;
    services.retailSettings.action=[&session,&prefs,&audio,&display,&error,value,hostAction,nativeHook,directory](
            const CFrontendAction& action,const CFrontendElement& e) {
        if(!nativeHook(e.hook)) {
            if(hostAction)hostAction(action,e);
            return;
        }
        int next=0;
        if(!RetailSettingsNextValue(action,e,value(e),next))return;
        const auto& hook=e.hook;
        if(hook=="HOOK_MUSIC_VOLUME"||hook=="HOOK_SFX_VOLUME") {
            const int volume=std::clamp(int(std::lround(double(next)*127/std::max(1,e.maximum))),0,127);
            if(hook=="HOOK_MUSIC_VOLUME")prefs.music=volume;
            else prefs.effects=volume;
        }
        else if(hook=="HOOK_BRIGHTNESS")prefs.brightness=next;
        else if(hook=="HOOK_HUD_MODE"||hook=="HOOK_SHOW_SUBTITLES") {
            if(hook=="HOOK_HUD_MODE")session.runtime.hud=display.showHud=next!=0;
            else session.environment.missionAudioSubtitleEnabled=display.subtitles=next!=0;
            display.save(directory,error);
            return;
        } else if(hook=="HOOK_RADAR_MODE")prefs.radar=next;
        else if(hook=="HOOK_RADIO_STATION"||hook=="HOOK_USE_CUSTOM_TRACKS") {
            if(hook=="HOOK_RADIO_STATION")prefs.station=next;
            else prefs.customTracks=!prefs.customTracks;
            audio.selectFrontendStation(session,prefs.station,prefs.customTracks);
        } else if(hook=="HOOK_PAD_SETUP")prefs.padSetup=next;
        else if(hook=="HOOK_PAD_VIEW_ONFOOT")prefs.viewOnFoot=next!=0;
        else if(hook=="HOOK_PAD_INVERT_LOOK")prefs.invertLook=next==0;
        else if(hook=="HOOK_PAD_SWAP_ANALOGUE_AND_DPAD")prefs.swapAnalogueAndDpad=next!=0;
        else return;
        audio.setFrontendVolumes(prefs.music,prefs.effects);
        if(!prefs.save())error="Could not write PSP menu preferences.";
    };
    services.restorePspDefaults=[&session,&prefs,&audio,&display,&error,directory]() {
        const auto path=prefs.file;
        prefs={};
        prefs.file=path;
        audio.setFrontendVolumes(prefs.music,prefs.effects);
        audio.selectFrontendStation(session,prefs.station,false);
        session.environment.missionAudioSubtitleEnabled=display.subtitles=false;
        session.runtime.hud=display.showHud=true;
        if(!display.save(directory,error))return;
        if(!prefs.save())error="Could not write PSP menu preferences.";
    };
    const auto artwork=services.artwork;
    services.toggleMapWaypoint=[&session]() {
        auto& rt=session.runtime;
        GameMenuMapTarget(rt.pauseMapZoom,rt.pauseMapPanX,rt.pauseMapPanY,
            session.environment.invertedMap,rt.pauseMapWaypoint);
    };
    services.pspDisplay.map=[&session,artwork](ImVec2 first,ImVec2 last,bool acceptsPointer) {
        VcsDrawPauseMap(ImGui::GetBackgroundDrawList(),session.runtime,session.archive.nativeWorld().paths,
            session.playerPosition,session.playerHeading,true,artwork,&session.environment,
            session.environment.invertedMap,first,last,session.active(),acceptsPointer,true);
    };
    services.pspScrollingRows=[&session](const CFrontendElement& e) {
        std::vector<std::string> rows;
        if(e.textSource=="TEXT_SOURCE_BRIEF") {
            for(auto it=session.environment.briefMessages.rbegin();it!=session.environment.briefMessages.rend();++it)
                rows.push_back(session.briefMessageText(*it));
        }
        return rows;
    };
    if(!services.active&&services.loadGame) {
        const auto load=services.loadGame;
        const auto resume=services.resume;
        services.loadGame=[load,resume](int slot,std::string& error) {
            if(!load(slot,error))return false;
            if(resume)resume();
            return true;
        };
    }
}
