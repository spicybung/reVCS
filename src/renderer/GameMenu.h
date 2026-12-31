// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "imgui.h"
#include "NewGamePolicy.h"
#include "PSPFrontendDraw.h"
#include "src/frontend/FrontendPSPSavedata.h"
#include "src/frontend/FrontendMainActions.h"
#include "FrontendWidgets.h"
#include "RetailSettingsMenu.h"
#include "RetailExitMenu.h"
#include "UIGlow.h"
#include "src/frontend/PauseMap.h"
#include <algorithm>
#include <array>
#include <functional>
#include <cstring>
#include <cstdint>
#include <string>

struct CMenuFooterLayout {
    std::array<float, 3> offsets{};
    float fontSize = 0.0f;
    float height = 0.0f;
};

inline CMenuFooterLayout MenuFooterLayout(float availableWidth, float fontSize,
        const std::array<float, 3>& textWidths) {
    constexpr float spacing = 8.0f;
    const float contentWidth = textWidths[0] + textWidths[1] + textWidths[2] + spacing * 2.0f;
    const float scale = contentWidth > 0.0f ? std::clamp(availableWidth / contentWidth, 0.0f, 1.0f) : 1.0f;
    CMenuFooterLayout layout;
    const float gap = spacing * scale + std::max(0.0f, availableWidth - contentWidth) * 0.5f;
    layout.offsets[1] = textWidths[0] * scale + gap;
    layout.offsets[2] = (textWidths[0] + textWidths[1]) * scale + gap * 2.0f;
    layout.fontSize = fontSize * scale;
    layout.height = layout.fontSize;
    return layout;
}

inline void GameMenuMapTarget(float zoom, float panX, float panY, bool invertedMap,
    CPauseMapWaypoint& waypoint) {
    const auto size = ImGui::GetIO().DisplaySize;
    const CPauseMap map(zoom, panX, panY, invertedMap, size.x > size.y * 1.5f);
    map.target(waypoint);
}

inline void GameMenuUpdateMap(float& zoom, float& panX, float& panY,
    int32_t& layer, CPauseMapWaypoint& waypoint, bool invertedMap) {
    const float horizontal=float(ImGui::IsKeyDown(ImGuiKey_RightArrow)||ImGui::IsKeyDown(ImGuiKey_GamepadDpadRight))-
        float(ImGui::IsKeyDown(ImGuiKey_LeftArrow)||ImGui::IsKeyDown(ImGuiKey_GamepadDpadLeft));
    const float vertical=float(ImGui::IsKeyDown(ImGuiKey_UpArrow)||ImGui::IsKeyDown(ImGuiKey_GamepadDpadUp))-
        float(ImGui::IsKeyDown(ImGuiKey_DownArrow)||ImGui::IsKeyDown(ImGuiKey_GamepadDpadDown));
    float zoomSteps=ImGui::GetIO().MouseWheel;
    if(ImGui::IsKeyPressed(ImGuiKey_Equal,true)||ImGui::IsKeyPressed(ImGuiKey_GamepadR1,true)) zoomSteps+=1.0f;
    if(ImGui::IsKeyPressed(ImGuiKey_Minus,true)||ImGui::IsKeyPressed(ImGuiKey_GamepadL1,true)) zoomSteps-=1.0f;
    const auto& io = ImGui::GetIO();
    const bool wide = io.DisplaySize.x > io.DisplaySize.y * 1.5f;
    const CPauseMap before(zoom, panX, panY, invertedMap, wide);
    const auto focus = before.cursor(waypoint);
    zoom = std::clamp(zoom * std::pow(1.2f, std::clamp(zoomSteps, -20.f, 20.f)),
                      CPauseMap::MinZoom, CPauseMap::MaxZoom);
    const CPauseMap after(zoom, panX, panY, invertedMap, wide);
    const auto next = after.cursor(waypoint);
    const float speed = std::min(io.DeltaTime, .1f) * 120.f;
    // # Keep the same street under the cursor while zooming.
    panX += focus[0] - next[0] + horizontal * speed * after.direction * CPauseMap::Radius / after.width;
    panY += focus[1] - next[1] + vertical * speed * CPauseMap::Radius / after.height;
    const float limitX = std::max(0.f, 1.f - 240.f / after.width) * CPauseMap::Radius;
    const float limitY = std::max(0.f, 1.f - 112.f / after.height) * CPauseMap::Radius;
    panX = std::clamp(panX, -limitX, limitX);
    panY = std::clamp(panY, -limitY, limitY);
    const CPauseMap map(zoom, panX, panY, invertedMap, wide);
    if(ImGui::IsKeyPressed(ImGuiKey_C)||ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp))
        CyclePauseMapLayer(layer);
    const float cursorX=float(ImGui::IsKeyDown(ImGuiKey_D)||ImGui::IsKeyDown(ImGuiKey_GamepadRStickRight))-
        float(ImGui::IsKeyDown(ImGuiKey_A)||ImGui::IsKeyDown(ImGuiKey_GamepadRStickLeft));
    const float cursorY=float(ImGui::IsKeyDown(ImGuiKey_S)||ImGui::IsKeyDown(ImGuiKey_GamepadRStickDown))-
        float(ImGui::IsKeyDown(ImGuiKey_W)||ImGui::IsKeyDown(ImGuiKey_GamepadRStickUp));
    VcsMovePauseMapCursor(waypoint, cursorX * (112.f / 240.f), cursorY, io.DeltaTime);
    const auto low = map.screen(CPauseMap::West - CPauseMap::Radius, CPauseMap::South + CPauseMap::Radius);
    const auto high = map.screen(CPauseMap::West + CPauseMap::Radius, CPauseMap::South - CPauseMap::Radius);
    waypoint.cursorX = std::clamp(waypoint.cursorX, std::min(low[0], high[0]) / 240.f - 1.f,
        std::max(low[0], high[0]) / 240.f - 1.f);
    waypoint.cursorY = std::clamp(waypoint.cursorY, low[1] / 112.f - 1.f, high[1] / 112.f - 1.f);
    if(ImGui::IsKeyPressed(ImGuiKey_P)||ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft))
        map.target(waypoint);
    if(ImGui::IsKeyPressed(ImGuiKey_L)||ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown))
        waypoint.legend=!waypoint.legend;
}

struct CGameMenuServices {
    bool loaded = false;
    bool active = false;
    bool canSave = false;
    bool vcsVisualGlow = false;
    const CRetailHudAssets* artwork = nullptr;
    std::string title = "Vice City Stories";
    std::string saveRestriction;
    std::string startError;
    std::function<bool(std::string&)> newGame;
    std::function<bool(int, std::string&)> loadGame, saveGame, deleteGame;
    std::function<std::string(int)> slotLabel;
    std::function<bool(int)> slotExists;
    std::function<void()> resume, returnToMain, exitGame, gallery;
    std::function<void()> finishSaveMenu;
    std::function<void()> openSaveMenu, openLoadMenu, openDeleteMenu;
    std::function<void()> drawSettings, drawGameSource, drawStats;
    std::function<void(bool)> setMapActive;
    std::function<void()> updateMap, toggleMapWaypoint;
    std::function<void(uint16_t)> frontendSound;
    CRetailSettingsServices retailSettings;
    bool vcsPsp = false, vcsStatsPsp = false;
    std::string pspLanguage;
    CPspFrontendDrawServices pspDisplay;
    std::function<void()> restorePspDefaults;
    std::function<std::vector<std::string>(const CFrontendElement&)> pspScrollingRows;
};

class CGameMenu {
public:
    enum class Page { Closed, Main, Pause, Map, Settings, Stats, Load, Save, Delete, ConfirmNew, ConfirmLoad, ConfirmSave, ConfirmDelete, ConfirmMain, ConfirmExitGame };

    Page page() const { return currentPage; }
    bool open() const { return currentPage != Page::Closed; }
    bool mainContext() const { return open() && homePage == Page::Main; }
    bool scriptedSave() const { return savingFromScript; }
    const std::string& status() const { return message; }

    void showMain() { savingFromScript = false; homePage = Page::Main; show(Page::Main); }
    void showMainSettings() { savingFromScript = false; homePage = Page::Main; show(Page::Settings); }
    void showMainExitConfirmation() { savingFromScript = false; homePage = Page::Main; show(Page::ConfirmExitGame); }
    void showPause() { homePage = Page::Pause; show(Page::Pause); }
    void showSave(bool fromScript) {
        savingFromScript = fromScript;
        homePage = Page::Pause;
        show(Page::Save);
    }
    void close() { currentPage = Page::Closed; savingFromScript=false; focusFirst = false; focusExit = false; retailSettingsMenu.reset(); retailExitMenu.reset(); }

    void back(const CGameMenuServices& services) {
        if(open()&&services.frontendSound)services.frontendSound(196);
        message.clear();
        if (pspReady && services.vcsPsp && pspMenuPage()) {
            if (!services.retailSettings.inputEnabled) return;
            if (psp.masterFocus) leavePsp(services);
            else pspTrigger("TRIGGER_CANCEL_PRESSED",services,false);
            return;
        }
        switch (currentPage) {
        case Page::Closed: break;
        case Page::Main: show(Page::ConfirmExitGame); break;
        case Page::Pause: close(); if (services.resume) services.resume(); break;
        case Page::ConfirmLoad: show(Page::Load); break;
        case Page::ConfirmSave: show(Page::Save); break;
        case Page::ConfirmDelete: show(Page::Delete); break;
        case Page::ConfirmExitGame: show(homePage); focusExit=true; break;
        case Page::Settings:
            if(services.vcsVisualGlow&&retailSettingsMenu.back())break;
            show(homePage);
            break;
        case Page::Save:
            if (savingFromScript) {
                savingFromScript = false;
                if (services.finishSaveMenu) services.finishSaveMenu();
                close(); if (services.resume) services.resume();
            } else show(homePage);
            break;
        default: show(homePage); break;
        }
    }

    void requestNewGame(const CGameMenuServices& services) {
        if (ShouldConfirmNewGame(services.active, HasAnyGameSave(services.slotExists)))
            show(Page::ConfirmNew);
        else
            startNew(services);
    }

    void draw(const CGameMenuServices& services) {
        if (!open()) {
            if(services.setMapActive)services.setMapActive(false);
            return;
        }
        if (services.vcsPsp && pspMenuPage() && drawPsp(services)) return;
        if (currentPage==Page::Stats && services.pspDisplay.statsRows) {
            if(services.setMapActive)services.setMapActive(false);
            drawPortableStats(services);
            return;
        }
        if (services.setMapActive) services.setMapActive(currentPage == Page::Map);
        if(currentPage==Page::ConfirmExitGame&&services.vcsVisualGlow) {
            const auto result=retailExitMenu.draw(services.artwork,
                services.retailSettings.authoredFrontend,services.retailSettings.sourcePaths,
                services.retailSettings.inputEnabled,services.frontendSound);
            if(result==eRetailExitResult::Cancel)back(services);
            else if(result==eRetailExitResult::Exit) {
                close();
                if(services.exitGame)services.exitGame();
            }
            return;
        }
        if(currentPage==Page::Settings&&services.vcsVisualGlow) {
            if(retailSettingsMenu.draw(services.retailSettings,services.artwork,services.frontendSound))
                back(services);
            return;
        }
        const ImVec2 screen = ImGui::GetIO().DisplaySize;
        auto* background = ImGui::GetBackgroundDrawList();
        if (currentPage == Page::Map) {
            VcsDrawFrontendBackground(background,services.artwork,ImVec2(0,0),screen,IM_COL32_WHITE);
            background->AddRectFilled(ImVec2(0,0),screen,IM_COL32(9,0,20,120));
            if (services.updateMap) services.updateMap();
            ImGui::SetNextWindowPos(ImVec2(0,screen.y),ImGuiCond_Always,ImVec2(0,1));
            ImGui::SetNextWindowSize(ImVec2(screen.x,std::min(48.0f,screen.y*.15f)),ImGuiCond_Always);
            ImGui::SetNextWindowBgAlpha(0);
            const auto mapFlags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|
                ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoNav;
            if (ImGui::Begin("##PauseMapControls",nullptr,mapFlags)) {
                if (ImGui::Button("Back")) back(services);
                ImGui::SameLine();
                const char* fullHelp="Arrows Pan  WASD Cursor  P Target  Home Locate  L Legend  +/- Zoom  C Layers";
                const char* shortHelp="WASD Cursor  P Target  Home Locate  L Legend  +/- Zoom";
                const float available=std::max(0.0f,ImGui::GetContentRegionAvail().x);
                const float fontSize=ImGui::GetFontSize();
                const char* help=ImGui::CalcTextSize(fullHelp).x<=available?fullHelp:shortHelp;
                const float naturalWidth=ImGui::CalcTextSize(help).x;
                const float fittedSize=naturalWidth>available&&naturalWidth>0.0f?
                    fontSize*available/naturalWidth:fontSize;
                if(fittedSize>0.0f)
                    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(),fittedSize,
                        ImGui::GetCursorScreenPos(),ImGui::GetColorU32(ImGuiCol_Text),help);
            }
            ImGui::End();
            return;
        }
        const bool artwork=VcsDrawFrontendBackground(background,services.artwork,ImVec2(0,0),screen,
            IM_COL32(255,255,255,currentPage==Page::Main?255:150));
        background->AddRectFilled(ImVec2(0, 0), screen, IM_COL32(7, 10, 18, artwork?75:currentPage == Page::Main ? 245 : 170));
        const float margin = std::min(20.0f, std::min(screen.x, screen.y) * .04f);
        const std::array<std::string,3> help=
            std::array<std::string,3>{"Arrows/D-pad: Move","Enter/A: Select","Esc/B: Back"};
        const char* helpFont = FrontendFont(services.artwork);
        const float helpFontSize = FrontendFontHeight(services.artwork);
        std::array<float, 3> helpWidths{};
        for (size_t index = 0; index < help.size(); ++index)
            helpWidths[index] = revcsMeasureText(services.artwork,help[index].c_str(),helpFontSize,0,helpFont).x;
        const float requiredFooterWidth = helpWidths[0] + helpWidths[1] + helpWidths[2] + 56.0f;
        const float width = std::max(1.0f, std::min(std::max(460.0f, requiredFooterWidth), screen.x - margin * 2));
        const float height = std::max(1.0f, std::min(650.0f, screen.y - margin * 2));
        ImGui::SetNextWindowPos(ImVec2(screen.x * .5f, screen.y * .5f), ImGuiCond_Always, ImVec2(.5f, .5f));
        ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(artwork?.82f:.97f);
        const auto flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20, 18));
        if (ImGui::Begin("##CGameMenu", nullptr, flags)) {
            const float titleHeight=FrontendFontHeight(services.artwork)*1.5f;
            ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(.96f, .44f, .72f, 1));
            if(services.vcsVisualGlow) {
                auto* draw=ImGui::GetWindowDrawList();
                const auto position=ImGui::GetCursorScreenPos();
                const float radius=std::clamp(ImGui::GetFontSize()*.10f,1.0f,2.0f);
                const float wrap=ImGui::GetContentRegionAvail().x;
                VcsDrawUiGlow(position,ImVec2(radius,radius),IM_COL32(245,112,184,255),
                    [&](ImVec2 point,ImU32 tint) {
                        revcsDrawText(draw,services.artwork,point,tint,services.title.c_str(),
                            titleHeight,wrap,FrontendFont(services.artwork,"fancytext"));
                    });
            }
            FrontendText(services.artwork,services.title.c_str(),titleHeight,"fancytext");
            ImGui::PopStyleColor();
            FrontendText(services.artwork,title());
            ImGui::Separator();
            const auto footer = MenuFooterLayout(ImGui::GetContentRegionAvail().x, helpFontSize, helpWidths);
            const float footerHeight = footer.height + ImGui::GetStyle().ItemSpacing.y * 3;
            ImGui::BeginChild("##MenuBody", ImVec2(0, -footerHeight), false);
            if (!services.startError.empty()) {
                const char* font=services.vcsVisualGlow?RetailFrontendFont(services.artwork):
                    FrontendFont(services.artwork);
                const float errorHeight=ImGui::GetFontSize();
                const float errorWidth=std::max(1.0f,ImGui::GetContentRegionAvail().x);
                const auto errorSize=revcsMeasureText(services.artwork,
                    services.startError.c_str(),errorHeight,errorWidth,font);
                revcsDrawText(ImGui::GetWindowDrawList(),services.artwork,
                    ImGui::GetCursorScreenPos(),IM_COL32(255,190,160,255),
                    services.startError.c_str(),errorHeight,errorWidth,font);
                ImGui::Dummy(errorSize);
                ImGui::Spacing();
            }
            bool firstButton = true;
            const auto button = [&](const char* text, bool enabled = true) {
                ImGui::BeginDisabled(!enabled);
                const bool clicked = FrontendButton(services.artwork,text,ImVec2(-1,36));
                if(enabled&&ImGui::IsItemFocused()) {
                    const ImGuiID focused=ImGui::GetItemID();
                    if(lastFocused&&focused!=lastFocused&&!focusFirst&&services.frontendSound)
                        services.frontendSound(197);
                    lastFocused=focused;
                }
                if(clicked&&std::strcmp(text,"Back")!=0&&std::strcmp(text,"Cancel")!=0&&services.frontendSound)
                    services.frontendSound(198);
                if(services.vcsVisualGlow&&enabled&&(ImGui::IsItemFocused()||ImGui::IsItemHovered())) {
                    const auto first=ImGui::GetItemRectMin(),last=ImGui::GetItemRectMax();
                    auto* draw=ImGui::GetWindowDrawList();
                    draw->AddRect(ImVec2(first.x-1,first.y-1),ImVec2(last.x+1,last.y+1),
                        IM_COL32(245,112,184,34),0,0,1.0f);
                    draw->AddRect(ImVec2(first.x-2,first.y-2),ImVec2(last.x+2,last.y+2),
                        IM_COL32(245,112,184,16),0,0,1.0f);
                }
                const bool exitButton=std::strcmp(text,"EXIT GAME")==0||std::strcmp(text,"Exit Game")==0;
                if(enabled&&focusFirst&&((focusExit&&exitButton)||(!focusExit&&firstButton))) {
                    ImGui::SetKeyboardFocusHere(-1);
                    ImGui::SetNavCursorVisible(true);
                }
                if(firstButton&&enabled)firstButton=false;
                ImGui::EndDisabled();
                return enabled && clicked;
            };
            const auto chooseSlot = [&](Page page) {
                const auto& openMenu = page == Page::Save ? services.openSaveMenu :
                                       page == Page::Load ? services.openLoadMenu : services.openDeleteMenu;
                if (openMenu)
                    openMenu();
                else
                    show(page);
            };
            const Page drawnPage = currentPage;
            if (currentPage == Page::Main) {
                if (services.drawGameSource) services.drawGameSource();
                if (button("New Game", services.loaded)) {
                    requestNewGame(services);
                }
                if (button("Load Game", services.loaded)) chooseSlot(Page::Load);
                if (button("Delete Game", services.loaded && bool(services.deleteGame))) chooseSlot(Page::Delete);
                if (services.gallery && button("Gallery", services.loaded)) services.gallery();
                if (button(services.vcsVisualGlow?"SETTINGS":"Settings")) show(Page::Settings);
                if (button(services.vcsVisualGlow?"EXIT GAME":"Exit Game")) show(Page::ConfirmExitGame);
            } else if (currentPage == Page::Pause) {
                if (button("Resume")) { close(); if (services.resume) services.resume(); }
                if (services.setMapActive && button("Map")) show(Page::Map);
                if (button("Save Game", services.canSave)) chooseSlot(Page::Save);
                if (!services.canSave && !services.saveRestriction.empty())
                    FrontendText(services.artwork,services.saveRestriction.c_str());
                if (button("Load Game")) chooseSlot(Page::Load);
                if ((services.drawStats||services.pspDisplay.statsRows) && button("Stats")) show(Page::Stats);
                if (button(services.vcsVisualGlow?"SETTINGS":"Settings")) show(Page::Settings);
                if (services.gallery && button("Gallery")) services.gallery();
                if (button("Return to main menu")) show(Page::ConfirmMain);
                if (button(services.vcsVisualGlow?"EXIT GAME":"Exit Game")) show(Page::ConfirmExitGame);
            } else if (currentPage == Page::Stats) {
                const float backHeight=36.0f+ImGui::GetStyle().ItemSpacing.y;
                const float rowsHeight=std::max(1.0f,ImGui::GetContentRegionAvail().y-backHeight);
                if(ImGui::BeginChild("##StatsRows",ImVec2(0,rowsHeight),false,ImGuiWindowFlags_NoNav)) {
                    if(focusFirst)ImGui::SetScrollY(0);
                    if(services.drawStats)services.drawStats();
                    const bool up=ImGui::IsKeyPressed(ImGuiKey_UpArrow,true)||
                        ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp,true);
                    const bool down=ImGui::IsKeyPressed(ImGuiKey_DownArrow,true)||
                        ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown,true);
                    if(up!=down)ImGui::SetScrollY(std::clamp(ImGui::GetScrollY()+(down?40.0f:-40.0f),
                        0.0f,ImGui::GetScrollMaxY()));
                }
                ImGui::EndChild();
                if (button("Back")) back(services);
            } else if (currentPage == Page::Settings) {
                if (services.drawSettings) {
                    if(focusFirst)ImGui::SetKeyboardFocusHere();
                    services.drawSettings();
                    firstButton=false;
                }
                ImGui::Spacing();
                if (button("Back")) back(services);
            } else if (currentPage == Page::Load || currentPage == Page::Save || currentPage == Page::Delete) {
                const bool saving = currentPage == Page::Save;
                const bool deleting = currentPage == Page::Delete;
                for (int slot = 1; slot <= 8; ++slot) {
                    const bool exists = services.slotExists && services.slotExists(slot);
                    std::string caption = "Slot " + std::to_string(slot) + " - ";
                    caption += exists ? (services.slotLabel ? services.slotLabel(slot) : "Saved game") : "No Save Game Data";
                    ImGui::PushID(slot);
                    if (button(caption.c_str(), saving ? services.canSave : exists)) {
                        selectedSlot = slot;
                        if (saving && !exists) save(services);
                        else show(saving ? Page::ConfirmSave : deleting ? Page::ConfirmDelete : Page::ConfirmLoad);
                    }
                    ImGui::PopID();
                }
                if (saving && !services.canSave) FrontendText(services.artwork,services.saveRestriction.c_str());
                if (button("Back")) back(services);
            } else {
                const char* question = currentPage == Page::ConfirmNew ? "Start a new game? Unsaved progress will be lost." :
                    currentPage == Page::ConfirmLoad ? "Load this save? Unsaved progress will be lost." :
                    currentPage == Page::ConfirmSave ? "Replace the saved game in this slot?" :
                    currentPage == Page::ConfirmDelete ? "Delete the saved game in this slot? This cannot be undone." :
                    currentPage == Page::ConfirmMain ? "Return to the main menu? Unsaved progress will be lost." :
                    "Exit game? Unsaved progress will be lost.";
                FrontendText(services.artwork,question);
                ImGui::Spacing();
                if (button("Cancel")) back(services);
                if (button("Confirm")) {
                    if (currentPage == Page::ConfirmNew) startNew(services);
                    else if (currentPage == Page::ConfirmLoad) load(services);
                    else if (currentPage == Page::ConfirmSave) save(services);
                    else if (currentPage == Page::ConfirmDelete) removeSave(services);
                    else if (currentPage == Page::ConfirmMain) {
                        if (services.returnToMain) services.returnToMain();
                        showMain();
                    } else if (currentPage == Page::ConfirmExitGame) {
                        close();
                        if(services.exitGame)services.exitGame();
                    }
                }
            }
            if (!message.empty()) {
                ImGui::Spacing();
                FrontendText(services.artwork,message.c_str());
            }
            ImGui::EndChild();
            ImGui::Separator();
            const ImVec2 helpPosition = ImGui::GetCursorScreenPos();
            const ImU32 helpColor = ImGui::GetColorU32(ImGuiCol_Text);
            if (footer.fontSize > 0.0f) {
                for (size_t index = 0; index < help.size(); ++index)
                    revcsDrawText(ImGui::GetWindowDrawList(),services.artwork,
                        ImVec2(helpPosition.x + footer.offsets[index],helpPosition.y),helpColor,
                        help[index].c_str(),footer.fontSize,0,helpFont);
            }
            ImGui::Dummy(ImVec2(0.0f, footer.height));
            if (drawnPage == currentPage) { focusFirst = false; focusExit = false; }
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }

private:
    Page currentPage = Page::Closed, homePage = Page::Main;
    int selectedSlot = 1;
    bool focusFirst = true, focusExit = false, savingFromScript = false;
    ImGuiID lastFocused=0;
    std::string message;
    CRetailSettingsMenu retailSettingsMenu;
    CRetailExitMenu retailExitMenu;

    CFrontend psp;
    CPspSavedataState pspSavedata;
    bool pspOpened=false, pspReady=false;
    std::vector<std::filesystem::path> pspPaths;
    std::string pspLanguage;
    int pspScroll=0;
    CFrontend vcsStats;

    void drawPortableStats(const CGameMenuServices& services) {
        if(focusFirst||vcsStats.pages.empty()) {
            vcsStats={};
            const auto* authored=services.retailSettings.authoredFrontend;
            if(authored&&authored->pspLayout==services.vcsStatsPsp&&authored->pages.count("STATS_PAGE"))
                vcsStats=*authored;
            else vcsStats.loadFromGamePaths(services.retailSettings.sourcePaths,false,services.pspLanguage,
                int(services.vcsStatsPsp));
            if(!vcsStats.pages.count("MASTER")||!vcsStats.pages.count("STATS_PAGE")) {
                vcsStats={};
                auto& master=vcsStats.pages["MASTER"];master.name="MASTER";
                auto& page=vcsStats.pages["STATS_PAGE"];page.name="STATS_PAGE";page.initial="titles";
                const auto add=[&](const char* name,const char* caption,float x,float y,float w,float h,
                    float scaleX,float scaleY,int font,int align,ImU32 color) -> CFrontendElement& {
                    auto& e=page.elements.emplace_back();e.name=name;e.x=x;e.y=y;e.width=w;e.height=h;
                    e.scaleX=scaleX;e.scaleY=scaleY;e.font=font;e.horizontal=align;e.color=color;
                    if(caption)e.states.push_back(caption);
                    return e;
                };
                auto& background=add("Background",nullptr,0,0,480,272,.5f,.5f,1,0,IM_COL32_WHITE);
                background.type="IMAGE_MENU_ITEM";background.texture="Frontend_background";
                add("title","FEB_STA",16,10,150,40,.75f,1.2f,0,0,IM_COL32(237,130,180,255));
                const auto cyan=IM_COL32(30,255,255,255);
                add("rank_label","CRIMRA",20,40,185,40,.45f,.60f,1,0,cyan);
                add("rank",nullptr,209,40,250,40,.45f,.60f,1,2,cyan).hook="HOOK_CRIMINAL_RATING";
                auto& titles=add("titles",nullptr,20,80,400,120,.5f,.5f,1,0,IM_COL32_WHITE);
                titles.textSource="TEXT_SOURCE_STATS_TITLES";titles.lineGap=15;titles.scrollDirection=2;
                auto& values=add("values",nullptr,259,80,200,120,.5f,.5f,1,2,IM_COL32_WHITE);
                values.textSource="TEXT_SOURCE_STATS_VALUES";values.lineGap=15;values.scrollDirection=2;
            }
            vcsStats.activePage="STATS_PAGE";
            vcsStats.masterFocus=false;
            vcsStats.highlighted=vcsStats.pages.at("STATS_PAGE").initial;
            vcsStats.buttonConfig=-1; // Desktop back control rather than a stale tab's footer.
            vcsStats.statsScroll=0;
            for(const auto& e:vcsStats.pages.at("STATS_PAGE").elements)
                if(e.textSource=="TEXT_SOURCE_STATS_TITLES") {vcsStats.statsScroll=e.height;break;}
            focusFirst=false;
        }
        auto display=services.pspDisplay;
        display.artwork=services.artwork;
        const auto translate=display.translate;
        display.translate=[translate](const std::string& key) {
            auto value=translate?translate(key):key;
            if(value.empty()||value==key) {
                if(key=="CRIMRA")return std::string("Criminal Rating");
                if(key=="FEB_STA"||key=="FEH_STA")return std::string("Stats");
            }
            return value;
        };
        const bool input=services.retailSettings.inputEnabled&&!ImGui::GetIO().WantTextInput&&
            !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId);
        const auto screen=ImGui::GetIO().DisplaySize;
        VcsDrawPspFrontend(vcsStats,display,ImVec2(0,0),screen,input);
        if(input&&(ImGui::IsKeyPressed(ImGuiKey_Escape)||ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight))) {
            back(services);
            return;
        }
        ImGui::SetNextWindowPos(ImVec2(10,screen.y-10),ImGuiCond_Always,ImVec2(0,1));
        if(ImGui::Begin("##VcsStatsBack",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|
                ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoNav)) {
            ImGui::BeginDisabled(!input);
            if(ImGui::Button("Back"))back(services);
            ImGui::EndDisabled();
        }
        ImGui::End();
    }

    bool pspMenuPage() const {
        return currentPage==Page::Main || currentPage==Page::Pause || currentPage==Page::Save;
    }

    void leavePsp(const CGameMenuServices& services) {
        if (services.setMapActive) services.setMapActive(false);
        if (currentPage==Page::Main) {
            HandleVcsMainAction(psp,{"ACTION_REVCS_EXIT_GAME",{}},services.retailSettings.sections);
        } else {
            close();
            if (services.resume) services.resume();
        }
    }

    void pspTrigger(const std::string& event,const CGameMenuServices& services,bool sound=true) {
        const auto previousPage=psp.activePage;
        const auto action=[&](const CFrontendAction& a,const CFrontendElement& e) {
            if (a.name == "ACTION_PSP_LOAD_DIALOG" && services.openLoadMenu) {
                PspSelectPage(psp, "GAME_PAGE");
                services.openLoadMenu();
                return;
            }
            if (a.name == "ACTION_SAVE_GAME" && services.openSaveMenu) {
                services.openSaveMenu();
                return;
            }
            if (a.name == "ACTION_DELETE_GAME" && services.openDeleteMenu) {
                services.openDeleteMenu();
                return;
            }
            if (HandlePspSavedataAction(psp,a,pspSavedata,services)) return;
            const auto mainAction=HandleVcsMainAction(psp,a,services.retailSettings.sections);
            if(mainAction.handled) {
                if(mainAction.exitGame) {
                    close();
                    if(services.exitGame)services.exitGame();
                }
                return;
            }
            if (a.name=="ACTION_NEW_GAME") { startNew(services); return; }
            if (a.name=="ACTION_RETURN_TO_GAME") { leavePsp(services); return; }
            if (a.name=="ACTION_PSP_RESTORE_DEFAULTS") {
                if (services.restorePspDefaults) services.restorePspDefaults();
                PspSelectPage(psp,"GAME_PAGE");
                return;
            }
            if (a.name=="ACTION_RESET_SCROLLING_TEXT") {
                if(psp.activePage=="STATS_PAGE")psp.statsScroll=0;
                else pspScroll=0;
                return;
            }
            if (services.retailSettings.action && (!services.pspDisplay.enabled || services.pspDisplay.enabled(e)))
                services.retailSettings.action(a,e);
        };
        const bool confirmNewGame = ShouldConfirmNewGame(services.active,
            HasAnyGameSave(services.slotExists));
        const bool handled=psp.trigger(event,action,0,confirmNewGame);
        RestoreVcsMainPage(psp,currentPage==Page::Main);
        if(previousPage!=psp.activePage) {
            pspScroll=0;
            if(psp.activePage=="STATS_PAGE")psp.statsScroll=0;
        }
        if(!handled&&event=="TRIGGER_CANCEL_PRESSED"&&psp.masterFocus) {leavePsp(services);return;}
        if(sound&&handled&&services.frontendSound&&event!="TRIGGER_ON_HIGHLIGHT")
            services.frontendSound(event=="TRIGGER_OK_PRESSED"?198:event=="TRIGGER_CANCEL_PRESSED"?196:197);
    }

    bool drawPsp(const CGameMenuServices& services) {
        const auto& sources=services.retailSettings.sourcePaths;
        if(!pspOpened || pspPaths!=sources || pspLanguage!=services.pspLanguage) {
            pspOpened=true;
            pspReady=false;
            pspPaths=sources;
            pspLanguage=services.pspLanguage;
            psp={};
            pspSavedata={};
            pspScroll=0;
            if(psp.loadFromGamePaths(sources,false,pspLanguage,1)&&psp.pspLayout&&
                    PreparePspSavedataPages(psp,currentPage!=Page::Main)&&
                    (currentPage!=Page::Main||PrepareVcsMainPage(psp))) {
                psp.resetPsp(currentPage==Page::Main);
                RestoreVcsMainPage(psp,currentPage==Page::Main);
                if(currentPage==Page::Save)VcsOpenPspSaveDialog(psp,pspSavedata,savingFromScript);
                pspReady=true;
            } else message=psp.error;
        }
        if(!pspReady)return false;
        const bool input=services.retailSettings.inputEnabled&&!ImGui::GetIO().WantTextInput&&
            !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId);
        const bool map=psp.activePage=="MAP_PAGE";
        if(services.setMapActive)services.setMapActive(map&&!services.pspDisplay.map);
        if(input&&map&&!psp.masterFocus&&services.updateMap)services.updateMap();
        auto display=services.pspDisplay;
        display.artwork=services.artwork;
        display.status=message.empty()?services.startError:message;
        const auto translate=[&](const std::string& key) {return display.translate?display.translate(key):key;};
        const auto extraCaption=display.caption;
        display.caption=[&](const CFrontendElement& e) {
            if(e.custom.rfind("CUSTOM_ITEM_SAVESLOT",0)==0)
                return PspSavedataSlotCaption(e,services,translate,psp.activePage=="PSP_SAVE_SLOTS");
            if(e.name=="ErrorMsg"&&!e.states.empty())
                return PspConfirmationCaption(psp.activePage,e,pspSavedata,translate(e.states.front()));
            return extraCaption?extraCaption(e):std::string{};
        };
        const auto custom=display.custom;
        int scrollLimit=0;
        display.custom=[&](const CFrontendElement& e,ImVec2 first,ImVec2 last) {
            if(custom)custom(e,first,last);
            if(e.type!="SCROLLING_ITEM"||!services.pspScrollingRows||last.y<=first.y)return;
            const auto rows=services.pspScrollingRows(e);
            const float scale=(last.y-first.y)/std::max(1.0f,e.height);
            const float line=std::max(1.0f,32.0f*e.scaleY*scale);
            const int visible=std::max(1,int((last.y-first.y)/line));
            scrollLimit=std::max(scrollLimit,int(rows.size())-visible);
            auto* draw=ImGui::GetBackgroundDrawList();
            draw->PushClipRect(first,last,true);
            CTextLayout layout;
            layout.rightAligned=e.horizontal==2;
            layout.horizontalScale=e.scaleX/std::max(.01f,e.scaleY);
            for(int i=pspScroll;i<int(rows.size())&&i<pspScroll+visible;++i)
                revcsDrawText(draw,services.artwork,
                    ImVec2(layout.rightAligned?last.x:first.x,first.y+(i-pspScroll)*line),e.color,
                    rows[size_t(i)].c_str(),line,last.x-first.x,RetailFrontendFont(services.artwork),
                    false,&layout);
            draw->PopClipRect();
        };
        const auto tap=VcsDrawPspFrontend(psp,display,ImVec2(0,0),ImGui::GetIO().DisplaySize,input);
        if(!input)return true;
        const bool scrolling=!psp.masterFocus&&psp.activePage=="BRIEF_PAGE";
        const auto apply=[&](const std::string& event) {
            if (!psp.masterFocus && map && event == "TRIGGER_SQUARE_PRESSED" && services.toggleMapWaypoint) {
                if (!ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft) && !ImGui::IsKeyPressed(ImGuiKey_P))
                    services.toggleMapWaypoint();
            }
            else if(scrolling&&(event=="TRIGGER_UP_PRESSED"||event=="TRIGGER_DOWN_PRESSED"))
                pspScroll=std::clamp(pspScroll+(event=="TRIGGER_DOWN_PRESSED"?1:-1),0,scrollLimit);
            else if(event=="TRIGGER_CANCEL_PRESSED"&&psp.masterFocus)leavePsp(services);
            else pspTrigger(event,services);
        };
        if(!tap.event.empty()) {
            if(!tap.element.empty()) {
                psp.masterFocus=tap.master;
                (tap.master?psp.masterHighlight:psp.highlighted)=tap.element;
                pspTrigger("TRIGGER_ON_HIGHLIGHT",services);
            }
            apply(tap.event);
        } else {
            struct Key {ImGuiKey keyboard,pad; const char* event; bool repeat;};
            static constexpr Key keys[]={
                {ImGuiKey_UpArrow,ImGuiKey_GamepadDpadUp,"TRIGGER_UP_PRESSED",true},
                {ImGuiKey_DownArrow,ImGuiKey_GamepadDpadDown,"TRIGGER_DOWN_PRESSED",true},
                {ImGuiKey_LeftArrow,ImGuiKey_GamepadDpadLeft,"TRIGGER_LEFT_PRESSED",true},
                {ImGuiKey_RightArrow,ImGuiKey_GamepadDpadRight,"TRIGGER_RIGHT_PRESSED",true},
                {ImGuiKey_Enter,ImGuiKey_GamepadFaceDown,"TRIGGER_OK_PRESSED",false},
                {ImGuiKey_Backspace,ImGuiKey_None,"TRIGGER_CANCEL_PRESSED",false}
            };
            for(const auto& key:keys) {
                if(map&&!psp.masterFocus&&key.repeat)continue;
                if(ImGui::IsKeyPressed(key.keyboard,key.repeat)||
                    (key.pad!=ImGuiKey_None&&!(map&&!psp.masterFocus&&key.pad==ImGuiKey_GamepadFaceDown)&&
                     ImGui::IsKeyPressed(key.pad,key.repeat))) {
                    apply(key.event);
                    break;
                }
            }
            if(scrolling&&ImGui::GetIO().MouseWheel!=0)
                pspScroll=std::clamp(pspScroll-int(std::round(ImGui::GetIO().MouseWheel*3)),0,scrollLimit);
        }
        return true;
    }

    void show(Page page) {
        pspOpened=false;pspReady=false;
        currentPage=page;focusFirst=true;focusExit=false;lastFocused=0;message.clear();
        retailSettingsMenu.reset();
        retailExitMenu.reset();
    }
    const char* title() const {
        switch (currentPage) {
        case Page::Main: return "MAIN MENU";
        case Page::Pause: return "PAUSED";
        case Page::Map: return "MAP";
        case Page::Settings: return "SETTINGS";
        case Page::Stats: return "STATS";
        case Page::Load: return "LOAD GAME";
        case Page::Save: return "SAVE GAME";
        case Page::Delete: return "DELETE GAME";
        default: return "CONFIRM";
        }
    }
    void startNew(const CGameMenuServices& services) {
        message.clear();
        if (services.newGame && services.newGame(message)) close();
    }
    void load(const CGameMenuServices& services) {
        message.clear();
        if (services.loadGame && services.loadGame(selectedSlot, message)) {
            savingFromScript = false;
            close(); if (services.resume) services.resume();
        }
    }
    void save(const CGameMenuServices& services) {
        message.clear();
        if (services.saveGame && services.saveGame(selectedSlot, message)) {
            if (savingFromScript && services.finishSaveMenu) services.finishSaveMenu();
            savingFromScript = false;
            show(Page::Pause);
            message = "Game saved in slot " + std::to_string(selectedSlot) + ".";
        }
    }
    void removeSave(const CGameMenuServices& services) {
        message.clear();
        if (services.deleteGame && services.deleteGame(selectedSlot, message)) {
            show(Page::Delete);
            message = "Deleted saved game in slot " + std::to_string(selectedSlot) + ".";
        }
    }
};
