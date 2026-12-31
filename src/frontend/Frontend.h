// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "FrontendPSPSavedata.h"
#include "src/renderer/PSPFrontendDraw.h"
#include "StatsMenu.h"
#include "src/core/VCSPSPCriminalRating.h"
#include "src/renderer/UIGlow.h"
#include "PauseMapGame.h"
#include "PauseFooter.h"
#include "FrontendMainPage.h"
#include "FrontendMainActions.h"
#include "FrontendExitPage.h"
#include "FrontendSettings.h"
static bool PlayMenuSound(uint16_t id);
// # Wait for the player to let go of the key used to skip the intro.
static bool MenuInputReady() {
    if(gGameStartQueued||gLoading)return false;
    if(!gWaitForInputRelease)return true;
    if(GetTickCount64()<gMenuInputEnabledAt)return false;
    const int keys[]={VK_RETURN,VK_SPACE,VK_ESCAPE,VK_BACK,VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,VK_PRIOR,VK_NEXT};
    for(int key:keys)if(GetAsyncKeyState(key)&0x8000)return false;
    const auto& pad=gController.state;
    if(pad.down(12)||pad.down(16)||pad.down(17))return false;
    gWaitForInputRelease=false;
    return false;
}
static void OpenPauseMenu();
static void ResumeFromPauseMenu();
static CFrontend gRetailFrontend;
static bool gRetailFrontendWasOpen=false;
static bool gRetailMainOverlay=false;
static CPspSavedataState gPspSavedata;
static CGameMenuServices WindowsMenuServices();
static void ResetPspFrontendSettings();
static bool gFrontendHasAuthoredSound=false;
static float gRetailFrontendScroll=0;
static std::string gDisplaySettingsError;

static bool QueueGameStart(int slot) {
    if(slot<0||slot>8)return false;
    if(gLoading||gGameStartQueued)return true;
    const auto missingWorld=WindowsMissingWorldFiles();
    if(!missingWorld.empty()) {
        gStatus=missingWorld;
        setStatus(widen(missingWorld));
        return false;
    }
    if(!PostMessageW(gMainWindow,WM_COMMAND,ID_VIEW_PLAY_TEST,4+slot)) {
        gStatus="Could not start loading the game.";
        RecordGameStartFailure("Opening the loading screen");
        return false;
    }
    gGameStartQueued=true;
    return true;
}

static std::vector<CFrontendSettingsSection> WindowsSettingsSections() {
    return VcsSettingsSections();
}

static void RetailFrontendAction(const CFrontendAction& action,
    const CFrontendElement& element);
static bool RetailFrontendTrigger(const std::string& event,
    const CFrontend::Handler& handler);
static std::array<bool,7> gFrontendKeyHeld{};
static std::array<ULONGLONG,7> gFrontendKeyNextRepeat{};
static void ResetFrontendKeyboard() {
    gFrontendKeyHeld.fill(false);
    gFrontendKeyNextRepeat.fill(0);
}
static bool UpdateFrontendKeyboard() {
    if(!MenuInputReady())return false;
    if(!gMainWindow||!IsWindow(gMainWindow))return false;
    const HWND foreground=GetForegroundWindow();
    const bool active=foreground==gMainWindow||
        (foreground&&GetAncestor(foreground,GA_ROOT)==gMainWindow);
    if(!active){ResetFrontendKeyboard();return false;}
    const std::array<int,7> keys={VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,VK_RETURN,VK_BACK,VK_ESCAPE};
    const std::array<const char*,7> events={
        "TRIGGER_UP_PRESSED","TRIGGER_DOWN_PRESSED",
        "TRIGGER_LEFT_PRESSED","TRIGGER_RIGHT_PRESSED",
        "TRIGGER_OK_PRESSED","TRIGGER_CANCEL_PRESSED","TRIGGER_CANCEL_PRESSED"};
    const ULONGLONG now=GetTickCount64();
    bool handled=false;
    for(size_t index=0;index<keys.size();++index) {
        if(keys[index]==VK_ESCAPE&&gActive&&!gFrontend)continue;
        const bool down=(GetAsyncKeyState(keys[index])&0x8000)!=0;
        if(!down) {
            gFrontendKeyHeld[index]=false;
            gFrontendKeyNextRepeat[index]=0;
            continue;
        }
        const bool initial=!gFrontendKeyHeld[index];
        const bool repeat=index<4&&now>=gFrontendKeyNextRepeat[index];
        gFrontendKeyHeld[index]=true;
        if(!initial&&!repeat)continue;
        gFrontendKeyNextRepeat[index]=now+(initial?280ull:105ull);
        if(index<4&&!gRetailFrontend.masterFocus&&
           gRetailFrontend.activePage=="MAP_PAGE")continue;
        handled=true;
        if(index<2&&!gRetailFrontend.masterFocus&&
           (gRetailFrontend.activePage=="STATS_PAGE"||
            gRetailFrontend.activePage=="BRIEF_PAGE")) {
            // The two Stats columns use the same continuous input and scroll offset.
            if(gRetailFrontend.activePage=="STATS_PAGE")continue;
            const size_t count=gMissionEnvironment.briefMessages.size();
            const float step=24.0f;
            const float limit=std::max(0.0f,float(count)*step-150.0f);
            const float previous=gRetailFrontendScroll;
            gRetailFrontendScroll=std::clamp(previous+(index==0?-step:step),0.0f,limit);
            if(previous!=gRetailFrontendScroll)PlayMenuSound(197);
            continue;
        }
        const auto previousPage=gRetailFrontend.activePage;
        const bool previousMasterFocus=gRetailFrontend.masterFocus;
        RetailFrontendTrigger(events[index],RetailFrontendAction);
        if(index>=4||!gRuntime.pauseMenu||gRetailMainOverlay||
            gGameStartQueued||previousPage!=gRetailFrontend.activePage||
            previousMasterFocus!=gRetailFrontend.masterFocus)break;
    }
    return handled;
}

#include "PSPMenuSettingsData.h"

static void RetailFrontendPreferences(bool save) {
    const auto directory=UserFilesDirectory(gMissionVm.vcs);
    if(directory.empty())return;
    const bool psp = PspFrontendActive();
    auto path = directory / (psp ? L"frontend-psp.cfg" : L"frontend.cfg");
    if (!save && psp) ApplyPspFrontendDefaults();
    if (!save && !std::filesystem::exists(path)) {
        if (psp) path = directory / L"frontend.cfg";
        if (!std::filesystem::exists(path))
            path = OldUserFilesDirectory(gMissionVm.vcs) / L"frontend.cfg";
    }
    if(save) {
        std::ofstream file(path,std::ios::trunc);
        if(file)file<<"music "<<gMusicVolume<<"\nsfx "<<gSfxVolume
            <<"\nvibration "<<gController.vibrationEnabled<<"\ninvert "<<gInvertLook<<"\nhud "<<gRuntime.hud
            <<"\nsubtitles "<<gMissionEnvironment.missionAudioSubtitleEnabled
            <<"\nradar "<<gMissionEnvironment.radarDisplayMode<<"\n";
        if (psp && file) file << "brightness " << gPspMenuSettings.brightness
            << "\npad_setup " << gPspMenuSettings.padSetup
            << "\nswap_stick " << gPspMenuSettings.swapAnalogueAndDpad
            << "\nview_on_foot " << gPspMenuSettings.viewOnFoot
            << "\nradio_station " << gRadioStation << '\n';
    }else {
        std::ifstream file(path);std::string key;float value=0;
        while(file>>key>>value) {
            if(!std::isfinite(value))continue;
            if(key=="music")gMusicVolume=std::clamp(value,0.0f,1.0f);
            else if(key=="sfx")gSfxVolume=std::clamp(value,0.0f,1.0f);
            else if(key=="vibration")gController.setVibration(value!=0);
            else if(key=="invert")gInvertLook=value!=0;
            else if(key=="hud")gRuntime.hud=value!=0;
            else if(key=="subtitles")gMissionEnvironment.missionAudioSubtitleEnabled=value!=0;
            else if(key=="radar")gMissionEnvironment.radarDisplayMode=int(std::clamp(value,0.0f,psp?3.0f:2.0f));
            else if(psp && key=="brightness")gPspMenuSettings.brightness=int(std::clamp(value,128.0f,384.0f));
            else if(psp && key=="pad_setup")gPspMenuSettings.padSetup=int(value!=0);
            else if(psp && key=="swap_stick")gPspMenuSettings.swapAnalogueAndDpad=value!=0;
            else if(psp && key=="view_on_foot")gPspMenuSettings.viewOnFoot=value!=0;
            else if(psp && key=="radio_station" && value>=0 && value<=gRadioStations.size()) {
                gRadioStation=size_t(value);
                gRuntime.radioEnabled=gRadioStation<gRadioStations.size();
            }
        }
        if(psp)gMissionEnvironment.controllerMode=gPspMenuSettings.controllerMode();
    }
}
static int RetailFrontendValue(const CFrontendElement& element) {
    const auto& hook=element.hook;
    if (PspFrontendActive()) {
        const int value = PspFrontendValue(hook);
        if (value >= 0) return value;
    }
    if(hook=="HOOK_SHOW_SUBTITLES")return gMissionEnvironment.missionAudioSubtitleEnabled;
    if(hook=="HOOK_HUD_MODE")return gRuntime.hud;
    if(hook=="HOOK_RADAR_MODE")return gMissionEnvironment.radarDisplayMode;
    if(hook=="HOOK_MUSIC_VOLUME")return int(std::lround(gMusicVolume*element.maximum));
    if(hook=="HOOK_SFX_VOLUME")return int(std::lround(gSfxVolume*element.maximum));
    if(hook=="HOOK_VIBRATION_MODE")return gController.vibrationEnabled;
    if(hook=="HOOK_PAD_INVERT_LOOK")return gInvertLook;
    if(hook=="HOOK_RADIO_STATION")return int(gRadioStation);
    if(hook=="HOOK_TRAILS")return gDisplaySettings.trails;
    if(hook=="HOOK_REVCS_ASPECT_RATIO")return int(gDisplaySettings.aspectRatio);
    if(hook=="HOOK_REVCS_FXAA")return gDisplaySettings.graphicsQuality.fxaa;
    if(hook=="HOOK_REVCS_ANISOTROPY")return gDisplaySettings.graphicsQuality.anisotropic16x;
    if(hook=="HOOK_REVCS_FRAME_LIMITER")return gDisplaySettings.disableFrameLimiter;
    return 0;
}
static bool RetailFrontendSetting(const std::string& hook) {
    if (PspFrontendActive() && PspFrontendValue(hook) >= 0) return true;
    return hook=="HOOK_NONE"||hook.empty()||hook=="HOOK_SHOW_SUBTITLES"||hook=="HOOK_HUD_MODE"||
        hook=="HOOK_RADAR_MODE"||hook=="HOOK_MUSIC_VOLUME"||hook=="HOOK_SFX_VOLUME"||
        hook=="HOOK_PAD_INVERT_LOOK"||hook=="HOOK_RADIO_STATION"||hook=="HOOK_VIBRATION_MODE"||
        hook=="HOOK_TRAILS"||hook=="HOOK_REVCS_ASPECT_RATIO"||hook=="HOOK_REVCS_FXAA"||
        hook=="HOOK_REVCS_ANISOTROPY"||hook=="HOOK_REVCS_FRAME_LIMITER";
}
static void RetailFrontendPage(const std::string& name) {
    auto& frontend=gRetailFrontend;
    const auto page=frontend.pages.find(name);
    if(page==frontend.pages.end()){frontend.error="Menu page not found: "+name;return;}
    frontend.activePage=name;frontend.highlighted=page->second.initial;frontend.masterFocus=false;
    gRetailFrontendScroll=0;frontend.error.clear();
}
static std::string WindowsPspSlotCaption(const CFrontendElement& element) {
    const auto translate=[](const std::string& key) {
        std::u16string value;
        if(gMissionGxt.lookup(key,"",value))
            return narrow(std::wstring(value.begin(),value.end()));
        return key;
    };
    auto& frontend=gRetailFrontend;
    if(element.name=="ErrorMsg"&&!element.states.empty()&&
        (frontend.activePage=="PSP_DELETE_CONFIRM"||frontend.activePage=="PSP_OVERWRITE_CONFIRM"))
        return PspConfirmationCaption(frontend.activePage,element,gPspSavedata,
            translate(element.states.front()));
    if(element.custom.rfind("CUSTOM_ITEM_SAVESLOT",0)!=0)return {};
    CGameMenuServices slots;
    slots.slotExists=HasSaveSlot;
    slots.slotLabel = SaveSlotLabel;
    return PspSavedataSlotCaption(element,slots,translate,frontend.activePage=="PSP_SAVE_SLOTS");
}
static bool PlayMenuSound(uint16_t id) {
    if(!gRuntime.sounds||!gMissionEnvironment.frontendAudioEnabled)return false;
    const auto definition=MissionEventSound(true,id,true);
    if(definition.nativeSilent)return false;
    const auto* sample=definition.sampleName?
        gNativeAudio.namedVehicleSample(definition.sampleName):
        definition.sample>=0?gNativeAudio.vcsSharedSample(definition.bank,size_t(definition.sample),gDtzArchive.isPsp()):nullptr;
    if(!sample)return false;
    auto ticket=gGameAudio.submit(sample->bankPath,sample->slot,true,
        gSfxVolume,true,false,true,eFrontendAmbience::Menu);
    if(ticket) {
        gFrontendHasAuthoredSound=true;
        if(definition.frequency>0&&sample->frequency)
            ticket->pitch=definition.frequency/float(sample->frequency);
        return true;
    }
    return false;
}

static void RetailFrontendAction(const CFrontendAction& action,const CFrontendElement& element) {
    auto& frontend=gRetailFrontend;
    if(frontend.pspLayout) {
        if(action.name=="ACTION_PSP_RESTORE_DEFAULTS") {
            ResetPspFrontendSettings();
            PspSelectPage(frontend,"GAME_PAGE");
            return;
        }
        if (action.name == "ACTION_PSP_LOAD_DIALOG") {
            PspSelectPage(frontend, "GAME_PAGE");
            OpenSaveMenu(eSaveMenuMode::Load);
            return;
        }
        if (action.name.rfind("ACTION_PSP_", 0) == 0) {
            if(HandlePspSavedataAction(frontend,action,gPspSavedata,
                WindowsMenuServices()))return;
        }
    }
    const auto mainAction=HandleVcsMainAction(frontend,action,WindowsSettingsSections());
    if(mainAction.handled) {
        gRetailMainOverlay=false;
        gGameMenu.close();
        gRetailFrontendScroll=0;
        if(mainAction.openedExitConfirmation) {
            gWaitForInputRelease=true;
            gMenuInputEnabledAt=GetTickCount64();
        }
        if(mainAction.exitGame)PostMessageW(gMainWindow,WM_COMMAND,ID_VIEW_PLAY_TEST,3);
        return;
    }
    if(action.name=="ACTION_PLAY_SOUND") {
        try {
            size_t end=0;const unsigned id=unsigned(std::stoul(action.parameter,&end,0));
            if(end==action.parameter.size()&&id<=UINT16_MAX) {
                const auto definition=MissionEventSound(
                    true,uint16_t(id),true);
                // A retail silent event stays silent; an unresolved bank does
                // not suppress the selected/moved fallback event.
                if(definition.nativeSilent||PlayMenuSound(uint16_t(id)))
                    gFrontendHasAuthoredSound=true;
            }
        } catch(const std::exception&) {}
    }else if(action.name=="ACTION_NEW_GAME") {
        // Dispatch after the ImGui frame; the loading screen owns the viewport.
        if(!QueueGameStart(0))frontend.error=gStatus;
    } else if (action.name == "ACTION_PRE_LOAD_SLOT_CHECK" || action.name == "ACTION_LOAD_GAME" ||
               action.name == "ACTION_LOAD_GAME_CONFIRM_YES") {
        OpenSaveMenu(eSaveMenuMode::Load);
    } else if (action.name == "ACTION_PRE_SAVE_SLOT_CHECK" || action.name == "ACTION_SAVE_GAME") {
        OpenSaveMenu(eSaveMenuMode::Save);
    } else if (action.name == "ACTION_PRE_DELETE_SLOT_CHECK" || action.name == "ACTION_DELETE_GAME") {
        OpenSaveMenu(eSaveMenuMode::Delete);
    } else if (action.name == "ACTION_SET_ACTIVE_PAGE_IF_SLOT_VALID") {
        if (frontend.activePage == "SAVE_GAME_SLOT_PAGE")
            OpenSaveMenu(eSaveMenuMode::Save);
        else if (frontend.activePage == "DELETE_GAME_SLOT_PAGE")
            OpenSaveMenu(eSaveMenuMode::Delete);
        else
            OpenSaveMenu(eSaveMenuMode::Load);
    }else if(action.name=="ACTION_NEXT_MENU_STATE"||action.name=="ACTION_PREV_MENU_STATE") {
        const int direction=action.name=="ACTION_NEXT_MENU_STATE"?1:-1;
        if(!RetailFrontendSetting(element.hook))return;
        int current=RetailFrontendValue(element);
        const int count=element.hook=="HOOK_RADIO_STATION"?int(gRadioStations.size()+1):int(element.states.size());
        if(element.type=="SLIDER_MENU_ITEM")current=std::clamp(current+direction*element.step,element.minimum,element.maximum);
        else if(count>0)current=(current+direction+count)%count;
        if (PspFrontendActive() && SetPspFrontendValue(element.hook,current)) {
            RetailFrontendPreferences(true);
            return;
        }
        if(element.hook=="HOOK_SHOW_SUBTITLES")gMissionEnvironment.missionAudioSubtitleEnabled=current!=0;
        if(element.hook=="HOOK_HUD_MODE")gRuntime.hud=current!=0;
        if(element.hook=="HOOK_RADAR_MODE")gMissionEnvironment.radarDisplayMode=current;
        if(element.hook=="HOOK_MUSIC_VOLUME")gMusicVolume=float(current)/std::max(1,element.maximum);
        if(element.hook=="HOOK_SFX_VOLUME")gSfxVolume=float(current)/std::max(1,element.maximum);
        if(element.hook=="HOOK_VIBRATION_MODE")gController.setVibration(current!=0);
        if(element.hook=="HOOK_PAD_INVERT_LOOK")gInvertLook=current!=0;
        if(element.hook=="HOOK_TRAILS") {
            gDisplaySettings.trails=current!=0;
            gDisplaySettings.save(UserFilesDirectory(gMissionVm.vcs),gDisplaySettingsError);
        }
        bool displayChanged=false;
        if(element.hook=="HOOK_REVCS_ASPECT_RATIO") {
            gDisplaySettings.aspectRatio=eAspectRatio(std::clamp(current,0,4));
            displayChanged=true;
        }
        if(element.hook=="HOOK_REVCS_FXAA") {
            gDisplaySettings.graphicsQuality.fxaa=current!=0;
            displayChanged=true;
        }
        if(element.hook=="HOOK_REVCS_ANISOTROPY") {
            gDisplaySettings.graphicsQuality.anisotropic16x=current!=0;
            displayChanged=true;
        }
        if(element.hook=="HOOK_REVCS_FRAME_LIMITER") {
            gDisplaySettings.disableFrameLimiter=current!=0;
            displayChanged=true;
        }
        if(displayChanged)
            gDisplaySettings.save(UserFilesDirectory(gMissionVm.vcs),
                gDisplaySettingsError);
        if(element.hook=="HOOK_RADIO_STATION") {
            gRadioStation=size_t(current);
            gRuntime.radioEnabled=current<int(gRadioStations.size());
            startVcsPlayTestRadio();
        }
        RetailFrontendPreferences(true);
    }else if(action.name=="ACTION_RETURN_TO_GAME") {
        if(!gFrontend) {
            ResumeFromPauseMenu();
            gMissionEnvironment.saveGameFinished=true;
        }
    }else if(action.name=="ACTION_MEM_CARD_RECHECK"||action.name=="ACTION_MEM_CARD_PROCEED") {
        OpenSaveMenu(gMissionEnvironment.saveMenuRequested ? eSaveMenuMode::Save : eSaveMenuMode::Load);
    }else if(action.name=="ACTION_RESET_SCROLLING_TEXT") {
        if(frontend.activePage=="STATS_PAGE")frontend.statsScroll=0;
        else gRetailFrontendScroll=0;
    }
    else if(action.name=="ACTION_VIBRATE_PAD")gController.vibrate(.5f,200);
    else if(action.name!="ACTION_REFRESH_PAGE") {
        frontend.error="This menu action is not supported yet: "+action.name;
    }
}
static bool RetailFrontendTrigger(const std::string& event,const CFrontend::Handler& handler) {
    auto& frontend=gRetailFrontend;
    const std::string previousPage=frontend.activePage;
    const std::string previousHighlight=frontend.masterFocus?frontend.masterHighlight:frontend.highlighted;
    const bool previousMasterFocus=frontend.masterFocus;
    gFrontendHasAuthoredSound=false;
    if(frontend.pspLayout&&frontend.masterFocus&&event=="TRIGGER_CANCEL_PRESSED") {
        if(!gFrontend)ResumeFromPauseMenu();
        else handler({"ACTION_REVCS_EXIT_GAME",{}},{});
        return true;
    }
    const bool handled=frontend.trigger(event,handler,0,
        ShouldConfirmNewGame(gActive&&gGameMode&&!gFrontend,
            HasAnyGameSave(HasSaveSlot)));
    RestoreVcsMainPage(frontend,gFrontend);
    if(previousPage!=frontend.activePage&&frontend.activePage=="STATS_PAGE")frontend.statsScroll=0;
    const bool changed=previousPage!=frontend.activePage||previousMasterFocus!=frontend.masterFocus||
        previousHighlight!=(frontend.masterFocus?frontend.masterHighlight:frontend.highlighted);
    const int direction=event=="TRIGGER_UP_PRESSED"?-1:event=="TRIGGER_DOWN_PRESSED"?1:0;
    bool moved=false;
    if(direction&&!changed) {
        const auto* page=frontend.focusedPage();
        if(page) {
            std::vector<const CFrontendElement*> choices;
            for(const auto& element:page->elements) {
                if(element.name.empty()||element.triggers.empty()||
                    element.type=="IMAGE_MENU_ITEM"||
                    !RetailFrontendSetting(element.hook))continue;
                const bool actionable=element.triggers.count("TRIGGER_OK_PRESSED")||
                    element.triggers.count("TRIGGER_ON_HIGHLIGHT")||
                    element.triggers.count("TRIGGER_LEFT_PRESSED")||
                    element.triggers.count("TRIGGER_RIGHT_PRESSED");
                if(actionable)choices.push_back(&element);
            }
            std::stable_sort(choices.begin(),choices.end(),[](const auto* a,const auto* b) {
                return a->y==b->y?a->x<b->x:a->y<b->y;
            });
            if(choices.size()>1) {
                const auto selected=frontend.masterFocus?frontend.masterHighlight:frontend.highlighted;
                auto current=std::find_if(choices.begin(),choices.end(),[&](const auto* choice) {
                    return choice->name==selected;
                });
                const size_t index=current==choices.end()?0:
                    size_t(current-choices.begin());
                const size_t next=(index+choices.size()+size_t(direction>0?1:choices.size()-1))%choices.size();
                const std::string& name=choices[next]->name;
                (frontend.masterFocus?frontend.masterHighlight:frontend.highlighted)=name;
                moved=name!=selected;
                if(moved)frontend.trigger("TRIGGER_ON_HIGHLIGHT",handler,0,true);
            }
        }
    }
    if((handled||moved||changed)&&event!="TRIGGER_ON_HIGHLIGHT"&&
       !gFrontendHasAuthoredSound)
        PlayMenuSound(event=="TRIGGER_CANCEL_PRESSED"?196:
            event=="TRIGGER_OK_PRESSED"?198:197);
    return handled||moved||changed;
}

static std::string WindowsVcsMenuText(const std::string& key) {
        if(const auto* mainLabel=VcsMainMenuLabel(key))return std::string(mainLabel);
        std::u16string text;
        if(gMissionGxt.lookup(key,"MAIN",text))
            return narrow(std::wstring(text.begin(),text.end()));
        static const std::map<std::string,std::string> fallback={
            {"FES_LOA","Load Game"},{"FES_NGA","New Game"},
            {"FES_DGM","Delete Game"},{"FEM_SEL","Select"},
            {"CRIMRA","Criminal Rating"},{"FEB_STA","Stats"},{"FEM_NAV","Navigate"},{"FEM_MOV","Move"},{"FEM_BAK","Back"}
        };
        const auto found=fallback.find(key);
        return found!=fallback.end()?found->second:key;
}

static void WindowsBindVcsStats(CPspFrontendDrawServices& services) {
    services.translate=WindowsVcsMenuText;
    services.statsRows=[]() {
        const auto language=std::filesystem::path(gMissionGxt.sourcePath()).stem().string();
        const auto locale=VcsStatsLanguage(language);
        const std::string effective=language.empty()?
            (gUiLanguage==eUiLanguage::FrenchQuebec?"FR":
             gUiLanguage==eUiLanguage::Italian?"IT":""):locale;
        return VcsPspStatsRows(gMissionEnvironment,effective,WindowsVcsMenuText,
            &gMissionEnvironment.vcsPspStatsDay,!gDtzArchive.isPsp());
    };
    services.caption=[](const CFrontendElement& element) -> std::string {
        if(element.hook!="HOOK_CRIMINAL_RATING")return {};
        return VcsPspCriminalRating(gMissionEnvironment,[](const char* key,const char* fallback) {
            const auto value=WindowsVcsMenuText(key);
            return value.empty()||value==key?std::string(fallback):value;
        });
    };
    services.statsKeyboard=[]() {
        if(!MenuInputReady()||!gMainWindow)return 0;
        const auto foreground=GetForegroundWindow();
        if(foreground!=gMainWindow&&(!foreground||GetAncestor(foreground,GA_ROOT)!=gMainWindow))return 0;
        return int((GetAsyncKeyState(VK_DOWN)&0x8000)!=0)-int((GetAsyncKeyState(VK_UP)&0x8000)!=0);
    };
}

static bool DrawRetailFrontend(float gameTop) {
    auto& frontend=gRetailFrontend;
    if(gGameStart.pending())return false;
    const bool open=(gActive||gFrontendBootPending)&&
        gRuntime.pauseMenu&&!gOpeningMovies.active();
    if(!open){gRetailFrontendWasOpen=false;gRetailMainOverlay=false;ResetFrontendKeyboard();return false;}
    if(!gRetailFrontendWasOpen) {
        gPspSavedata={};
        ImGui::SetWindowFocus(nullptr);
        if(gPreview)SetFocus(gPreview);
        if (!PspFrontendActive()) RetailFrontendPreferences(false);
        const std::string menuLanguage=gUiLanguage==eUiLanguage::FrenchQuebec?"FR":
            gUiLanguage==eUiLanguage::Italian?"IT":"";
        const bool pspGame=gDtzArchive.isPsp();
        const bool sameLanguage=!pspGame||frontend.pspLanguage==menuLanguage;
        const bool loaded=(!frontend.pages.empty()&&sameLanguage&&frontend.pspLayout==pspGame)||
            frontend.loadFromGamePaths({std::filesystem::path(gDtzArchive.sourcePath()),
                std::filesystem::path(gArchiveBrowser.lvzPath()),std::filesystem::path(gScmPath)},
                false,menuLanguage,int(pspGame));
        frontend.statsScroll=0;
        if(!loaded)frontend.pages.clear();
        if(!loaded)gStatus=frontend.error;
        else if(frontend.pspLayout) {
            PreparePspSavedataPages(frontend,!gFrontend);
            frontend.resetPsp(gFrontend);
            if(gFrontend) {
                PrepareVcsMainPage(frontend);
                RestoreVcsMainPage(frontend,true);
            }
        }else {
            VcsFitPauseTabs(frontend.pages.at("MASTER"));
            frontend.reset();frontend.masterHighlight=gFrontend?"Game_t":"Map_t";
            RetailFrontendTrigger("TRIGGER_ON_HIGHLIGHT",RetailFrontendAction);
            if(gFrontend) {
                PrepareVcsMainPage(frontend);
                RetailFrontendPage("REVCS_MAIN_PAGE");
            }
        }
    }
    gRetailFrontendWasOpen=true;
    if(frontend.pages.empty())return false;
    const auto windowSize=ImGui::GetIO().DisplaySize;
    const float scale=std::min(windowSize.x/480.0f,std::max(1.0f,windowSize.y-gameTop)/272.0f);
    const int canvasWidth=std::max(1,int(std::lround(480.0f*scale)));
    const int canvasHeight=std::max(1,int(std::lround(272.0f*scale)));
    auto* draw=ImGui::GetBackgroundDrawList();
    draw->PushClipRect(ImVec2(0,gameTop),windowSize,true);
    draw->AddRectFilled(ImVec2(0,gameTop),windowSize,IM_COL32_BLACK);
    const float sx=float(canvasWidth)/480.0f,sy=float(canvasHeight)/272.0f;
    const float originX=float((windowSize.x-canvasWidth)*.5f);
    const float originY=gameTop+float((windowSize.y-gameTop-canvasHeight)*.5f);
    draw->PushClipRect(ImVec2(originX,originY),
        ImVec2(originX+canvasWidth,originY+canvasHeight),true);
    VcsDrawRetailFrontendBackground(draw,&gHudAssets,ImVec2(originX,originY),
        ImVec2(originX+canvasWidth,originY+canvasHeight));
    const auto translate=WindowsVcsMenuText;
    const bool settingsPage=IsVcsSettingsPage(frontend.activePage);
    const bool inputReady=MenuInputReady();
    const bool inputEnabled=inputReady&&!gRetailMainOverlay&&
        !ImGui::GetIO().WantTextInput&&!ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId);
    bool inputHandled=false;
    const auto text=[&](const CFrontendElement& element,const std::string& caption,float x,float y,ImU32 color,bool glow=false,bool tab=false) {
        static constexpr const char* fonts[]={"fancytext","gametext","bigtext","pagertext"};
        const char* nativeFont=fonts[std::clamp(element.font,0,3)];
        const char* font=RetailFrontendFont(&gHudAssets,nativeFont);
        CTextLayout layout;layout.horizontalScale=element.scaleX/std::max(.01f,element.scaleY)*sx/sy;
        const auto metrics=gHudAssets.fonts.find(font);
        const float lineHeight=metrics==gHudAssets.fonts.end()?32.0f:float(metrics->second.height);
        float height=lineHeight*element.scaleY*sy;
        if(tab&&element.width>0) {
            height=std::min(height,14.f*sy);
            const float width=revcsMeasureText(&gHudAssets,caption.c_str(),height,0,font,&layout).x;
            if(width>element.width*sx)layout.horizontalScale*=element.width*sx/width;
        }else if(settingsPage&&element.width>0&&element.custom!="REVCS_SETTINGS_HELP") {
            const float measured=revcsMeasureText(&gHudAssets,caption.c_str(),
                height,0,font,&layout).x;
            const float available=element.width*sx;
            if(measured>available)height*=available/measured;
        }
        const bool centered=element.horizontal==1;
        const float anchor=x+(centered?element.width*.5f:element.horizontal==2?element.width:0);
        layout.rightAligned=element.horizontal==2;
        const ImVec2 position(originX+anchor*sx,originY+y*sy);
        const float wrapWidth=tab?0.f:element.width*sx;
        if(glow)VcsDrawUiGlow(position,ImVec2(sx*1.25f,sy*1.25f),color,
            [&](ImVec2 point,ImU32 tint) {
                revcsDrawText(draw,&gHudAssets,point,tint,
                    caption.c_str(),height,wrapWidth,font,centered,&layout);
            });
        revcsDrawText(draw,&gHudAssets,position,color,
            caption.c_str(),height,wrapWidth,font,centered,&layout);
    };
    gRuntime.pauseMap=false;
    const auto drawMap=[](ImVec2 first,ImVec2 last,bool acceptsPointer) {
        VcsDrawPauseMap(ImGui::GetBackgroundDrawList(),gRuntime,gDtzArchive.nativeWorld().paths,
            {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,true,&gHudAssets,
            &gMissionEnvironment,gMissionEnvironment.invertedMap,first,last,
            gActive&&!gFrontend,acceptsPointer,true);
    };
    const auto render=[&](const std::string& name,bool master) {
        const auto page=frontend.pages.find(name);if(page==frontend.pages.end())return;
        for(const auto& element:page->second.elements) {
            if(settingsPage&&element.custom=="REVCS_SETTINGS_HELP"&&
                !gDisplaySettingsError.empty())continue;
            const bool selected=master?element.name==frontend.masterHighlight:
                !frontend.masterFocus&&element.name==frontend.highlighted;
            const bool enabled=RetailFrontendSetting(element.hook);
            const auto color=enabled?(selected?element.highlightColor:element.color):IM_COL32(110,110,110,255);
            // # The PS2 page draws its background first, then the map and title.
            if(element.custom=="CUSTOM_ITEM_MAP") {
                drawMap(ImVec2(originX+element.x*sx,originY+element.y*sy),
                    ImVec2(originX+(element.x+element.width)*sx,originY+(element.y+element.height)*sy),
                    !frontend.masterFocus&&inputEnabled);
                continue;
            }
            if(element.type=="IMAGE_MENU_ITEM") {
                std::string textureName=element.texture;
                std::transform(textureName.begin(),textureName.end(),textureName.begin(),
                    [](unsigned char character){return char(std::tolower(character));});
                auto texture=RetailSpriteTexture(&gHudAssets,"retail:"+textureName);
                if(!texture)texture=RetailSpriteTexture(&gHudAssets,textureName);
                if(!texture)texture=RetailSpriteTexture(&gHudAssets,"frontend:"+textureName);
                if(texture)draw->AddImage(texture,ImVec2(originX+element.x*sx,originY+element.y*sy),
                    ImVec2(originX+(element.x+element.width)*sx,originY+(element.y+element.height)*sy));
            }else if(!element.states.empty()) {
                int value=RetailFrontendValue(element);
                value=std::clamp(value,0,int(element.states.size())-1);
                const auto caption=element.hook=="HOOK_RADIO_STATION"?
                    (gRadioStation<gRadioStations.size()?gRadioStations[gRadioStation].label:translate("FEA_NON")):
                    translate(element.states[size_t(value)]);
                // Some authored buttons repeat the same GXT key for their
                // label and sole state. Draw the label once, not as a value too.
                if(element.label.empty()||element.states.size()!=1||
                    element.states.front()!=element.label)
                    text(element,frontend.pspLayout?PspConfirmationCaption(name,element,
                        gPspSavedata,caption):caption,element.x,element.y,color,selected&&enabled,master);
            }else if(element.type=="SLIDER_MENU_ITEM") {
                const float range=float(std::max(1,element.maximum-element.minimum));
                const float fraction=std::clamp((RetailFrontendValue(element)-element.minimum)/range,0.0f,1.0f);
                const int segments=std::max(1,(element.maximum-element.minimum+element.step-1)/element.step);
                for(int segment=0;segment<segments;++segment) {
                    const float left=element.x+float(segment)*element.width/segments;
                    const float height=4+float(segment+1)*8/segments;
                    draw->AddRectFilled(ImVec2(originX+left*sx,originY+(element.y+12-height)*sy),
                        ImVec2(originX+(left+element.width/segments-2)*sx,originY+(element.y+12)*sy),
                        float(segment)/segments<fraction?color:IM_COL32(70,70,70,255));
                }
            }else if(element.custom.rfind("CUSTOM_ITEM_SAVESLOT",0)==0) {
                const auto number=element.custom.substr(sizeof("CUSTOM_ITEM_SAVESLOT")-1);
                if(number.size()==1&&number[0]>='1'&&number[0]<='8') {
                    const bool exists=HasSaveSlot(number[0]-'0');
                    const auto caption = number + "  " +
                        (exists ? SaveSlotLabel(number[0] - '0') : "No Save Game Data");
                    text(element,caption,element.x,element.y,color,selected);
                }
            }
            if(inputEnabled&&!inputHandled&&!element.triggers.empty()&&enabled) {
                const float left=element.label.empty()?element.x:std::min(element.x,element.x+element.labelX);
                const ImVec2 minimum(originX+left*sx,originY+element.y*sy);
                const ImVec2 maximum(originX+(element.x+element.width)*sx,originY+(element.y+std::min(element.height,22.0f))*sy);
                const bool click=ImGui::IsMouseClicked(ImGuiMouseButton_Left);
                const bool previous=settingsPage&&ImGui::IsMouseClicked(ImGuiMouseButton_Right);
                if(!ImGui::GetIO().WantCaptureMouse&&(click||previous)&&ImGui::IsMouseHoveringRect(minimum,maximum)&&
                    !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId)) {
                    inputHandled=true;
                    ImGui::SetWindowFocus(nullptr);
                    frontend.masterFocus=master;
                    (master?frontend.masterHighlight:frontend.highlighted)=element.name;
                    RetailFrontendTrigger("TRIGGER_ON_HIGHLIGHT",RetailFrontendAction);
                    const float mouseX=(ImGui::GetIO().MousePos.x-originX)/sx;
                    const bool decrease=previous||(settingsPage&&!element.label.empty()&&
                        mouseX>=element.x&&mouseX<element.x+element.width*.35f);
                    RetailFrontendTrigger(decrease?"TRIGGER_LEFT_PRESSED":"TRIGGER_OK_PRESSED",
                        RetailFrontendAction);
                }
            }
            if(!element.label.empty()) {
                auto label=element;
                label.width=settingsPage?std::max(0.0f,-element.labelX-12.0f):0;
                label.horizontal=element.labelAlignment==1?2:0;
                text(label,translate(element.label),element.x+element.labelX,element.y+element.labelY,color,selected&&enabled);
            }
        }
    };
    const bool statsPage=frontend.activePage=="STATS_PAGE";
    if(frontend.pspLayout||statsPage) {
        CPspFrontendDrawServices services;
        services.artwork=&gHudAssets;
        WindowsBindVcsStats(services);
        services.value=RetailFrontendValue;
        services.enabled=[](const CFrontendElement& element) {
            return element.hook=="HOOK_CRIMINAL_RATING"||RetailFrontendSetting(element.hook);
        };
        services.map=drawMap;
        services.custom=[&](const CFrontendElement& element,ImVec2 first,ImVec2 last) {
            if(element.type!="SCROLLING_ITEM")return;
            draw->PushClipRect(first,last,true);
            float y=element.y-gRetailFrontendScroll;
            if(element.textSource=="TEXT_SOURCE_BRIEF") {
                for(auto it=gMissionEnvironment.briefMessages.rbegin();
                    it!=gMissionEnvironment.briefMessages.rend()&&y<element.y+element.height;++it) {
                    const auto units=MissionFormattedText(gMissionEnvironment,it->key,it->numbers,it->stringKey);
                    const auto caption=narrow(std::wstring(units.begin(),units.end()));
                    text(element,caption,element.x,y,element.color);
                    const float height=32*element.scaleY*sy;
                    y+=std::max(24.0f,revcsMeasureText(&gHudAssets,caption.c_str(),height,
                        element.width*sx,RetailFrontendFont(&gHudAssets)).y/sy+3);
                }
            }
            draw->PopClipRect();
        };
        const auto statsCaption=services.caption;
        services.caption=[&](const CFrontendElement& element) {
            if(element.hook=="HOOK_CRIMINAL_RATING")return statsCaption(element);
            return WindowsPspSlotCaption(element);
        };
        services.status=frontend.error.empty()?gGameStartError:frontend.error;
        const auto press=VcsDrawPspFrontend(frontend,services,ImVec2(originX,originY),
            ImVec2(originX+canvasWidth,originY+canvasHeight),inputEnabled);
        if(!press.event.empty()) {
            if(!press.element.empty()) {
                frontend.masterFocus=press.master;
                (press.master?frontend.masterHighlight:frontend.highlighted)=press.element;
                RetailFrontendTrigger("TRIGGER_ON_HIGHLIGHT",RetailFrontendAction);
            }
            if(!frontend.masterFocus&&frontend.activePage=="MAP_PAGE"&&press.event=="TRIGGER_SQUARE_PRESSED")
                GameMenuMapTarget(gRuntime.pauseMapZoom,gRuntime.pauseMapPanX,gRuntime.pauseMapPanY,
                    gMissionEnvironment.invertedMap,gRuntime.pauseMapWaypoint);
            else RetailFrontendTrigger(press.event,RetailFrontendAction);
            inputHandled=true;
        }
    }
    if(!frontend.pspLayout&&!statsPage) {
        render(frontend.activePage,false);
        if(frontend.masterFocus)render("MASTER",true);
    }
    // # Both bottom rows belong to the PS2 tabs until the player picks a page.
    if(!frontend.pspLayout&&!frontend.masterFocus) {
        const char* font=RetailFrontendFont(&gHudAssets);
        const float height=12.f*sy;
        const auto hints=[&](float y,const std::vector<std::string>& labels) {
            std::vector<float> widths;
            widths.reserve(labels.size());
            for(const auto& label:labels)
                widths.push_back(revcsMeasureText(&gHudAssets,label.c_str(),height,0,font).x);
            const auto row=VcsPauseFooterLayout(444.f*sx,widths,12.f*sx);
            for(size_t index=0;index<labels.size();++index)
                revcsDrawText(draw,&gHudAssets,
                    ImVec2(originX+18.f*sx+row.offsets[index],originY+y*sy),IM_COL32_WHITE,
                    labels[index].c_str(),height*row.scale,0,font);
        };
        const auto back="Esc: "+translate("FEM_BAK");
        if(frontend.activePage=="MAP_PAGE") {
            hints(228.f,{"Arrows: Pan","+/-: Zoom","Home: You Are Here"});
            hints(246.f,{"P: Target","L: Legend","C: Collectibles",back});
        }else if(statsPage) {
            hints(246.f,{"Arrows: Scroll",back});
        }else {
            hints(246.f,{"Arrows: "+translate("FEM_MOV"),"Enter: "+translate("FEM_SEL"),back});
        }
    }
    if(!frontend.pspLayout&&frontend.activePage=="BRIEF_PAGE") {
        CFrontendElement e;e.width=430;e.scaleX=.4f;e.scaleY=.5f;
        float y=50-gRetailFrontendScroll;
        draw->PushClipRect(ImVec2(originX+20*sx,originY+45*sy),ImVec2(originX+460*sx,originY+205*sy),true);
        for(auto it=gMissionEnvironment.briefMessages.rbegin();it!=gMissionEnvironment.briefMessages.rend()&&y<200;++it) {
            const auto units=MissionFormattedText(gMissionEnvironment,it->key,it->numbers,it->stringKey);
            const auto caption=narrow(std::wstring(units.begin(),units.end()));
            text(e,caption,25,y,IM_COL32_WHITE);
            y+=std::max(24.0f,revcsMeasureText(&gHudAssets,caption.c_str(),16*sy,430*sx,
                RetailFrontendFont(&gHudAssets)).y/sy+5);
        }
        draw->PopClipRect();
    }
    const auto& menuError=frontend.error.empty()?gGameStartError:frontend.error;
    if(!frontend.pspLayout&&!menuError.empty()) {
        CFrontendElement e;e.width=440;e.scaleX=.3f;e.scaleY=.4f;
        text(e,menuError,20,180,IM_COL32(255,190,160,255));
    }
    if(settingsPage&&!gDisplaySettingsError.empty()) {
        CFrontendElement e;e.width=440;e.scaleX=.3f;e.scaleY=.4f;
        e.custom="REVCS_SETTINGS_HELP";
        text(e,gDisplaySettingsError,20,224,IM_COL32(255,190,160,255));
    }
    draw->PopClipRect();
    draw->PopClipRect();
    // Poll at the frame boundary, even when ImGui considers the preview or
    // a docked panel to be the keyboard owner.
    if(!gRuntime.pauseMenu)return true;
    if(inputEnabled&&!inputHandled)
        inputHandled=UpdateFrontendKeyboard();
    // Use ImGui only for the input event stream, not widgets, focus, or layout.
    if(inputEnabled&&!inputHandled&&!gGameStartQueued) {
        if(frontend.activePage=="BRIEF_PAGE") {
            const size_t lines=gMissionEnvironment.briefMessages.size();
            gRetailFrontendScroll=std::clamp(gRetailFrontendScroll-ImGui::GetIO().MouseWheel*24.0f,
                0.0f,std::max(0.0f,float(lines)*24.0f-150.0f));
        }
        const auto pressed=[](ImGuiKey key,ImGuiKey pad) {
            const bool repeat=key==ImGuiKey_LeftArrow||key==ImGuiKey_RightArrow||
                key==ImGuiKey_UpArrow||key==ImGuiKey_DownArrow;
            return ImGui::IsKeyPressed(pad,repeat);
        };
        const bool mapFocused=!frontend.masterFocus&&frontend.activePage=="MAP_PAGE";
        if(mapFocused) {
            GameMenuUpdateMap(gRuntime.pauseMapZoom,gRuntime.pauseMapPanX,
                gRuntime.pauseMapPanY,gRuntime.mapCollectibleLayer,gRuntime.pauseMapWaypoint,
                gMissionEnvironment.invertedMap);
        }else {
            if(pressed(ImGuiKey_LeftArrow,ImGuiKey_GamepadDpadLeft)) {
                RetailFrontendTrigger("TRIGGER_LEFT_PRESSED",RetailFrontendAction);
                return true;
            }
            if(pressed(ImGuiKey_RightArrow,ImGuiKey_GamepadDpadRight)) {
                RetailFrontendTrigger("TRIGGER_RIGHT_PRESSED",RetailFrontendAction);
                return true;
            }
        }
        const bool statsFocused=!frontend.masterFocus&&frontend.activePage=="STATS_PAGE";
        const bool scrolling=!frontend.masterFocus&&frontend.activePage=="BRIEF_PAGE";
        if(!mapFocused&&!statsFocused&&pressed(ImGuiKey_UpArrow,ImGuiKey_GamepadDpadUp)) {
            if(scrolling)gRetailFrontendScroll=std::max(0.0f,gRetailFrontendScroll-24.0f);
            else RetailFrontendTrigger("TRIGGER_UP_PRESSED",RetailFrontendAction);
            return true;
        }
        if(!mapFocused&&!statsFocused&&pressed(ImGuiKey_DownArrow,ImGuiKey_GamepadDpadDown)) {
            if(scrolling) {
                const size_t lines=gMissionEnvironment.briefMessages.size();
                const float step=24.0f;
                gRetailFrontendScroll=std::min(gRetailFrontendScroll+step,
                    std::max(0.0f,float(lines)*step-150.0f));
            }
            else RetailFrontendTrigger("TRIGGER_DOWN_PRESSED",RetailFrontendAction);
            return true;
        }
        if(!mapFocused&&pressed(ImGuiKey_Enter,ImGuiKey_GamepadFaceDown))
            RetailFrontendTrigger("TRIGGER_OK_PRESSED",RetailFrontendAction);
        else if(pressed(ImGuiKey_Backspace,ImGuiKey_GamepadFaceRight))
            RetailFrontendTrigger("TRIGGER_CANCEL_PRESSED",RetailFrontendAction);
    }
    return true;
}

static CGameMenuServices WindowsMenuServices() {
    CGameMenuServices services;
    services.artwork=&gHudAssets;
    services.loaded=gActive||gFrontendBootPending;
    services.vcsVisualGlow=services.loaded;
    services.active=gActive&&gGameMode&&!gFrontend;
    if(gFrontend)services.startError=gGameStartError;
    services.title=GameTitle;
    services.frontendSound=[](uint16_t event) {PlayMenuSound(event);};
    if(services.vcsVisualGlow) {
        services.vcsStatsPsp=gDtzArchive.isPsp();
        WindowsBindVcsStats(services.pspDisplay);
        services.retailSettings.sourcePaths={std::filesystem::path(gDtzArchive.sourcePath()),
            std::filesystem::path(gArchiveBrowser.lvzPath()),std::filesystem::path(gScmPath)};
        services.retailSettings.inputEnabled=MenuInputReady();
        services.retailSettings.sections=WindowsSettingsSections();
        services.retailSettings.authoredFrontend=&gRetailFrontend;
        services.retailSettings.value=RetailFrontendValue;
        services.retailSettings.action=RetailFrontendAction;
        services.retailSettings.status=[]() {return gDisplaySettingsError;};
    }
    services.canSave=CanSaveGame();
    services.saveRestriction="Save in free roam, on foot, outside missions and without a wanted level.";
    services.newGame=[](std::string& error) {
        if(!gActive&&!gFrontendBootPending) {
            error="The game files are not loaded.";
            return false;
        }
        if(!QueueGameStart(0)) {
            error=gStatus;
            return false;
        }
        error.clear();
        return true;
    };
    services.resume=[]() {
        ResumeFromPauseMenu();
    };
    if(gActive) {
        services.setMapActive=[](bool active) {gRuntime.pauseMap=active;};
        services.toggleMapWaypoint=[]() {
            GameMenuMapTarget(gRuntime.pauseMapZoom,gRuntime.pauseMapPanX,gRuntime.pauseMapPanY,
                gMissionEnvironment.invertedMap,gRuntime.pauseMapWaypoint);
        };
        services.updateMap=[]() {
            GameMenuUpdateMap(gRuntime.pauseMapZoom,gRuntime.pauseMapPanX,
                gRuntime.pauseMapPanY,gRuntime.mapCollectibleLayer,gRuntime.pauseMapWaypoint,
                gMissionEnvironment.invertedMap);
        };
    }
    services.returnToMain=[]() {
        PostMessageW(gMainWindow,WM_COMMAND,ID_VIEW_PLAY_TEST,2);
    };
    services.exitGame=[]() {PostMessageW(gMainWindow,WM_COMMAND,ID_VIEW_PLAY_TEST,3);};
    services.gallery=[]() {OpenGallery();};
    services.slotExists=[](int slot) {return HasSaveSlot(slot);};
    services.slotLabel = SaveSlotLabel;
    services.openSaveMenu = [] { OpenSaveMenu(eSaveMenuMode::Save); };
    services.openLoadMenu = [] { OpenSaveMenu(eSaveMenuMode::Load); };
    services.openDeleteMenu = [] { OpenSaveMenu(eSaveMenuMode::Delete); };
    services.loadGame=[](int slot,std::string& error) {
        if(gFrontendBootPending||gFrontend) {
            if(slot<1||slot>8||!QueueGameStart(slot)) {
                error=slot<1||slot>8?"Select a saved game.":gStatus;
                return false;
            }
            error.clear();
            return true;
        }
        const bool loaded=GameSaveSlot(slot,true);
        error=loaded?std::string{}:gSaveStatus;
        return loaded;
    };
    services.saveGame=[](int slot,std::string& error) {
        const bool saved=GameSaveSlot(slot,false);
        error=saved?std::string{}:gSaveStatus;return saved;
    };
    services.deleteGame = DeleteSaveSlot;
    services.finishSaveMenu=[]() {
        gMissionEnvironment.saveMenuRequested=false;
        gMissionEnvironment.saveGameFinished=true;
    };
    if(!services.vcsVisualGlow)services.drawSettings=[]() {
        bool changed=false,graphicsChanged=false;
        if(ImGui::CollapsingHeader("Controller settings",ImGuiTreeNodeFlags_DefaultOpen)) {
            changed|=ImGui::Checkbox("Invert look",&gInvertLook);
            bool vibration=gController.vibrationEnabled;
            if(ImGui::Checkbox("Vibration",&vibration)) {
                gController.setVibration(vibration);changed=true;
            }
        }
        if(ImGui::CollapsingHeader("Audio settings",ImGuiTreeNodeFlags_DefaultOpen)) {
            changed|=ImGui::SliderFloat("Music volume",&gMusicVolume,0,1,"%.2f");
            changed|=ImGui::SliderFloat("Sound volume",&gSfxVolume,0,1,"%.2f");
        }
        if(ImGui::CollapsingHeader("Display settings",ImGuiTreeNodeFlags_DefaultOpen)) {
            int aspect=int(gDisplaySettings.aspectRatio);
            if(ImGui::Combo("Aspect ratio",&aspect,AspectRatioNames,5)) {
                gDisplaySettings.aspectRatio=eAspectRatio(aspect);
                graphicsChanged=true;
            }
            changed|=ImGui::Checkbox("HUD",&gRuntime.hud);
            changed|=ImGui::Checkbox("Subtitles",&gMissionEnvironment.missionAudioSubtitleEnabled);
            int radar=gMissionEnvironment.radarDisplayMode;
            if(ImGui::Combo("Minimap",&radar,"Map and markers\0Markers only\0Off\0")) {
                gMissionEnvironment.radarDisplayMode=radar;changed=true;
            }
            graphicsChanged|=ImGui::Checkbox("Trails",&gDisplaySettings.trails);
        }
        if(ImGui::CollapsingHeader("Advanced")) {
            graphicsChanged|=drawVcsAdvancedGraphicsOptions();
            graphicsChanged|=ImGui::Checkbox("Disable frame limiter",&gDisplaySettings.disableFrameLimiter);
        }
        if(graphicsChanged)gDisplaySettings.save(UserFilesDirectory(gMissionVm.vcs),
            gDisplaySettingsError);
        if(changed)RetailFrontendPreferences(true);
        if(!gDisplaySettingsError.empty())ImGui::TextWrapped("%s",gDisplaySettingsError.c_str());
    };
    return services;
}

static void DrawHostGameMenu() {
    if(gGameStart.pending()) {
        gGameMenu.close();
        return;
    }
    const bool mainContext=gFrontend||(gFrontendBootPending&&!gActive);
    if(gGameMenu.open()&&gGameMenu.mainContext()!=mainContext)
        gGameMenu.close();
    if((!gActive&&!gFrontendBootPending)||
        !gRuntime.pauseMenu||gOpeningMovies.active()) {
        gGameMenu.close();
        return;
    }
    if (!gGameMenu.open()) {
        if (!PspFrontendActive()) RetailFrontendPreferences(false);
        if(mainContext)gGameMenu.showMain();
        else gGameMenu.showPause();
    }
    ImGui::BeginDisabled(!MenuInputReady());
    gGameMenu.draw(WindowsMenuServices());
    ImGui::EndDisabled();
}
