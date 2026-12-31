// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "FrontendMainPage.h"
#include "FrontendExitPage.h"
#include "FrontendSettings.h"

struct CVcsMainActionResult {
    bool handled=false;
    bool exitGame=false;
    bool openedExitConfirmation=false;
};

inline CVcsMainActionResult HandleVcsMainAction(CFrontend& frontend,
    const CFrontendAction& action,const std::vector<CFrontendSettingsSection>& sections) {
    if(VcsSettingsAction(frontend,action))return {true,false,false};
    const auto select=[&](const std::string& name,const std::string& highlighted={}) {
        const auto page=frontend.pages.find(name);
        if(page==frontend.pages.end()) {
            frontend.error="Menu page not found: "+name;
            return;
        }
        frontend.activePage=name;
        frontend.highlighted=highlighted.empty()?page->second.initial:highlighted;
        frontend.masterFocus=false;
        if(frontend.pspLayout)frontend.buttonConfig=2;
        frontend.error.clear();
    };
    if(action.name=="ACTION_REVCS_MAIN_SETTINGS") {
        if(PrepareVcsSettingsPages(frontend,sections))select("REVCS_SETTINGS_PAGE");
        return {true,false,false};
    }
    if(action.name=="ACTION_REVCS_SETTINGS_CLOSE") {
        select("REVCS_MAIN_PAGE","VcsSettings_MI");
        return {true,false,false};
    }
    if(action.name=="ACTION_REVCS_EXIT_GAME") {
        PrepareVcsExitPage(frontend);
        select("REVCS_EXIT_PAGE");
        return {true,false,true};
    }
    if(action.name=="ACTION_REVCS_EXIT_GAME_CANCELLED") {
        select("REVCS_MAIN_PAGE","Exit_MI");
        return {true,false,false};
    }
    if(action.name=="ACTION_REVCS_EXIT_GAME_CONFIRMED")return {true,true,false};
    return {};
}
