// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static bool updateVcsController(bool foreground) {
    gController.update(foreground, gRemapOpen);
    if(foreground&&(gController.mode==eControllerMode::Pcsx2||
        gController.mode==eControllerMode::Ppsspp)) {
        const auto key=[](int logical) {
            return (GetAsyncKeyState(gController.pcKey(logical))&0x8000)!=0;
        };
        if(gController.mode==eControllerMode::Ppsspp)
            gController.state.keyboardPpsspp(key);
        else gController.state.keyboard(key);
    }
    const bool pspGamepad = PspFrontendActive() &&
        gController.mode == eControllerMode::Gamepad;
    const bool pspControls = pspGamepad || gController.mode == eControllerMode::Ppsspp;
    if (gController.mode == eControllerMode::Gamepad)
        gController.state.directionalForMovement = !pspGamepad;
    if (gActive && !gRuntime.pauseMenu && pspControls && PspFrontendActive())
        gPspMenuSettings.swapDirections(gController.state.pad);
    const bool openingSkipPressed=gOpeningInput.controllerPressed(
        gController.mode!=eControllerMode::Current&&
        (gController.state.down(12)||gController.state.down(16)||
            gController.state.down(17)));
    if(gFrontend)gRuntime.pauseMenu=true;
    bool openingControllerSkip=gOpeningMovies.active()||gOpeningInput.blocksMenu();
    if(gOpeningMovies.active()) {
        if(openingSkipPressed&&foreground) {
            skipVcsCutscene();
            openingControllerSkip=true;
        }
        if(gOpeningMovies.active()) {
            gOpeningMovies.tick(gRuntime.sounds?gSfxVolume:0.0f);
            if(!gOpeningMovies.status().empty())gCutsceneStatus=gOpeningMovies.status();
            if(!gOpeningMovies.active())finishVcsOpeningMovies();
        }
    }
    if(gActive&&!gDebugMenuOpen&&gController.mode!=eControllerMode::Current) {
        const bool start=gController.state.down(12);
        if(start&&!gController.startHeld&&!openingControllerSkip&&
            !gFrontend&&!gRemapOpen) {
            if((gRuntime.pauseMenu||!skipVcsCutscene()))
                PostMessageW(gPreview,WM_KEYDOWN,VK_ESCAPE,0);
        }
        gController.startHeld=start;
    }
    return pspControls;
}

static void updateVcsMissionPad(HWND hwnd, bool foreground, CScriptWorld& environment) {
    const auto padKey=[foreground](int key) {
        return foreground&&
            !gRemapOpen&&(GetAsyncKeyState(gController.pcKey(key))&0x8000)!=0;
    };
    const bool driving=gRuntime.occupiedVehicle>=0||
        ((environment.remoteVehicle>=0));
    const auto movementKeys=PcMovementKeys(driving,
        ControlledVehicleIsMotorcycle(gRuntime),
        padKey('W'),padKey('S'),padKey(VK_UP),padKey(VK_DOWN),
        padKey(VK_NUMPAD9),padKey(VK_NUMPAD6));
    const auto stickAxis=[](bool negative,bool positive) {
        return int32_t((positive?128:0)-(negative?128:0));
    };
    environment.analogueSticks={
        stickAxis(padKey('A')||padKey(VK_LEFT),padKey('D')||padKey(VK_RIGHT)),
        movementKeys.nativeVertical,
        stickAxis(padKey('J'),padKey('L')),stickAxis(padKey('I'),padKey('K'))};
    const bool previousStart=environment.padState[12]!=0;
    std::array<int16_t,20> missionPad{};
    std::copy(environment.analogueSticks.begin(),environment.analogueSticks.end(),missionPad.begin());
    const auto button=[&](size_t index,bool down) {missionPad[index]=down?255:0;};
    const auto shoulders=PcShoulderButtons(driving,padKey('Q'),padKey('E'),
        padKey('R'),
        padKey('Z'),padKey('C'),padKey(VK_SPACE),padKey('E'),padKey('B'));
    button(4,shoulders.l1);button(5,shoulders.l2);
    button(6,shoulders.r1);button(7,shoulders.r2);
    // # PC arrows feed movement above. Native presets supply their own D-pad below.
    button(12,padKey(VK_ESCAPE));button(13,padKey('V'));
    button(14,driving?movementKeys.backward:padKey(VK_SPACE));button(15,padKey('F'));
    button(16,padKey(VK_RETURN)||(driving?movementKeys.forward:padKey(VK_SHIFT)));
    button(17,padKey('G')||(!gToolbarMouse&&!gRecaptureClick&&MouseInGameView(hwnd)&&padKey(VK_LBUTTON)));
    button(18,padKey('H'));button(19,padKey(VK_CONTROL));
    if(gController.mode!=eControllerMode::Current &&
        !gRemapOpen) {
        std::copy(gController.state.pad.begin(),gController.state.pad.end(),missionPad.begin());
    }
    PublishMissionPad(environment,missionPad);
    environment.creditsFastForward=padKey(VK_TAB);
}
