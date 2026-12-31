// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/control/EmpireBoard.h"
static VcsEmpire::Board gEmpireBoardRequest;
static VcsEmpire::Board currentEmpireBoard() {
    if(!gActive||gDebugMenuOpen||gRuntime.pauseMenu||gGameMenu.open()||!gMissionProgram.active()||gMissionProgram.activeMission()>=0)return {};
    const auto board=VcsEmpire::findBoard(gMissionEnvironment,gGameScm.missions());
    if(board.site>=0&&VcsEmpire::available(gMissionProgram,gMissionVm,gMissionEnvironment))
        return board;
    return {};
}

static void startVcsEmpireJob() {
    if(gEmpireBoardRequest.ready()) {
        const auto request=gEmpireBoardRequest;
        gEmpireBoardRequest={};
        if(currentEmpireBoard().accepts(request)&&
            !gMissionProgram.startCoopMission(request.mission,gMissionVm))
            gStatus=gMissionProgram.status();
    }
}
    
static void drawVcsEmpireBoard(const CViewRectangle& gameRectangle) {
    const auto empireBoard=currentEmpireBoard();
    if(empireBoard.site<0)gEmpireBoardRequest={};
    else {
        const auto& world=gMissionEnvironment;
        const auto stat=world.statistics.find("EmpireJobsCompletedType"+std::to_string(empireBoard.type));
        const int jobs=stat==world.statistics.end()?0:int(stat->second);
        const std::string title=std::string(VcsEmpire::activities[empireBoard.type].title)+"  /  "+
            std::to_string(jobs)+" completed";
        const char* action=empireBoard.blocked?empireBoard.blocked:"F6  or  L3 + R3    Start job";
        auto* draw=ImGui::GetForegroundDrawList();
        auto* font=ImGui::GetFont();
        const float size=std::clamp(gameRectangle.height*0.028f,13.0f,30.0f);
        const float width=std::max(font->CalcTextSizeA(size,FLT_MAX,0,title.c_str()).x,
            font->CalcTextSizeA(size,FLT_MAX,0,action).x)+size*2;
        const float x=gameRectangle.x+(gameRectangle.width-width)*0.5f;
        const float y=gameRectangle.y+gameRectangle.height*0.12f;
        draw->AddRectFilled({x,y},{x+width,y+size*3.4f},IM_COL32(12,16,28,220),4);
        draw->AddText(font,size,{x+size,y+size*0.5f},IM_COL32(255,148,202,255),title.c_str());
        draw->AddText(font,size,{x+size,y+size*1.85f},IM_COL32(255,255,255,255),action);
        const bool sticks=(ImGui::IsKeyDown(ImGuiKey_GamepadL3)&&ImGui::IsKeyPressed(ImGuiKey_GamepadR3,false))||
            (ImGui::IsKeyDown(ImGuiKey_GamepadR3)&&ImGui::IsKeyPressed(ImGuiKey_GamepadL3,false));
        if(empireBoard.ready()&&!ImGui::GetIO().WantTextInput&&(ImGui::IsKeyPressed(ImGuiKey_F6,false)||sticks))
            gEmpireBoardRequest=empireBoard;
    }
}

static void bindVcsEmpireBuildings(CScriptWorld& environment) {
    environment.empireBuildingHandle=[](int32_t site) {
        const auto& camera=gCamera;
        return GetEmpireBuildingHandle(gMissionEnvironment,site,
            camera.initialized?camera.eye.x:gPlayerWorldX,
            camera.initialized?camera.eye.y:gPlayerWorldY);
    };
}
