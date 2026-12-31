// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

bool CGameFrame::updatePlayer(HWND hwnd, double frameTime, bool pspControls, CSimulationTimer& simulationTimer) {
    simulationTimer.switchTo(gSimulationStages.player);
    POINT cursor{};
    RECT viewportBounds{};
    GetCursorPos(&cursor);
    GetWindowRect(hwnd, &viewportBounds);
    const bool pointerInsideViewport = PtInRect(&viewportBounds, cursor) != FALSE;
    const bool nativeTextInputFocused=[] {
        const HWND focus=GetFocus();
        if(!focus)return false;
        wchar_t className[32]{};
        GetClassNameW(focus,className,int(std::size(className)));
        return _wcsicmp(className,L"Edit")==0||_wcsicmp(className,L"RichEdit20W")==0||
            _wcsicmp(className,L"RichEdit50W")==0;
    }();
    const bool playerInputEnabled=!DebugFreeCamera()&&!nativeTextInputFocused&&!gManual.isOpen()&&
        !gRemapOpen&&
        !gDebugMenuOpen&&!gCutsceneActive&&
        !gScmCutsceneAnimationActive&&gPlayerCameraEnabled&&
        (gMode==eMode::ArchiveFile||gMode==eMode::DtzArchive)&&
        GetForegroundWindow()==gMainWindow&&(!gDearImGuiReady||!ImGui::GetIO().WantTextInput)&&
        (!gActive||(!gRuntime.paused&&!gRuntime.pauseMenu));
    const bool gameplayInputEnabled=playerInputEnabled&&gActive&&!gFrontend&&
        !gGameMenu.open()&&!gMissionEnvironment.cutscene.playing&&
        (!gDearImGuiReady||!GameplayUiKeyboardBlocked());
    // # Read the same queue as WM_KEYDOWN. An async sample can start entry one frame early and the queued press then cancels the approach.
    const bool vehiclePad=gController.mode==eControllerMode::Gamepad;
    const bool vehicleButtonDown=vehiclePad?gController.state.down(15):
        (GetKeyState(gController.vehicleInteractionKey())&0x8000)!=0;
    const bool vehicleEvent=vehiclePad?gController.vehiclePressedThisFrame:gVehicleKeyPressed;
    if(!gameplayInputEnabled)gRuntime.vehicleEntryInput={};
    const float inputStep=gMissionEnvironment.nativeScriptTimeStep;
    const bool advanceInput=std::isfinite(inputStep)&&inputStep>0;
    const bool vehiclePressed=gVehicleButton.update(vehicleButtonDown,
        vehicleEvent,gameplayInputEnabled,advanceInput);
    gVehicleKeyPressed=false;

    const bool pcControls=gController.mode==eControllerMode::Current;
    const bool remoteDriving=gActive&&((gMissionEnvironment.remoteVehicle>=0));
    const bool driving=gActive&&(gRuntime.occupiedVehicle>=0||remoteDriving);
    const bool weaponKeysEnabled=pcControls&&gameplayInputEnabled&&!remoteDriving&&
        !gRuntime.playerWater.active;
    const bool qDown=(GetKeyState(gController.pcKey('Q'))&0x8000)!=0;
    const bool eDown=(GetKeyState(gController.pcKey('E'))&0x8000)!=0;
    const bool reloadDown=(GetKeyState(gController.pcKey('R'))&0x8000)!=0;
    const bool onFootKeys=weaponKeysEnabled&&!driving;
    const bool seatedKeys=weaponKeysEnabled&&driving;
    const bool switchWeaponPressed=gWeaponSwitch.update(qDown,onFootKeys,advanceInput);
    const bool reloadKeyPressed=gReload.update(reloadDown,onFootKeys,advanceInput);
    const bool nextStation=gNextRadioStation.update(reloadDown,seatedKeys,advanceInput);
    const bool leftPressed=gDriveByLeft.update(qDown,seatedKeys,advanceInput);
    const bool rightPressed=gDriveByRight.update(eDown,seatedKeys,advanceInput);
    const bool keyboardHorn=(GetAsyncKeyState(gController.pcKey('H'))&0x8000)!=0;
    const bool hydraulicDriver=VcsStreetMods::hydraulicDriver(gRuntime);
    const bool controllerHorn=gController.mode!=eControllerMode::Current&&
        (pspControls?gController.state.down(9):gController.state.down(18));
    const bool hornInput=keyboardHorn||controllerHorn;
    const float hornInputSeconds=gPlayerCameraLastTick>0?
        float(std::max(frameTime-gPlayerCameraLastTick,0.0)):0.0f;
    gHornHeld=gSirenControls.update(gRuntime,hornInput,
        !hydraulicDriver&&playerInputEnabled&&gActive&&!gFrontend&&!gGameMenu.open()&&
        (!gDearImGuiReady||!ImGui::GetIO().WantCaptureKeyboard),
        hornInputSeconds);
    if(!playerInputEnabled||!gActive) {
        CCameraInput unused;
        ReadPcAimMouse(hwnd,false,unused);
        gRageOrbit.reset();
        gCameraCentreHeld = false;
    }
    if(gActive&&!playerInputEnabled) {
        CancelIdleCamera(gCamera,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ});
        gRuntime.pcGrabHeld=false;
        gRuntime.pcGrabCharge=false;
        gRuntime.pcGrabQuickStrike=false;
        gRuntime.pcGrabBodyStrike=false;
        gRuntime.pcCancelAim=true;
        gRuntime.equalizerScope=false;
        gRuntime.equalizerScopeHeld=false;
        gRuntime.playerReaction.clearAction();
        ClearGameTarget(gRuntime);
        gTargetHeld=false;gCamera.aimLocked=false;
        gRuntime.manualAimActive=false;gRuntime.manualAimMode=0;
        gCamera.manualAimActive=false;gCamera.manualAimMode=0;
        gRuntime.freeAimActive=gCamera.freeAimActive=false;
    }
    const bool backgroundPlayerBlocked=gDebugMenuOpen||gOpeningMovies.active()||
        gCutsceneActive||gScmCutsceneAnimationActive||
        gMissionEnvironment.cutscene.playing||gFrontend||gRemapOpen;
    CVector backgroundPlayer{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
    if(AdvanceVcsBackgroundPlayer(gActive,playerInputEnabled,backgroundPlayerBlocked,
        gRuntime,gDtzArchive.nativeWorld(),gNativeVehicles,backgroundPlayer,
        gPlayerHeading,gPlayerCameraYaw,gMissionEnvironment.nativeScriptTimeStep*0.02f)) {
        const bool walking=PlayerLocomotionSoundAllowed(gRuntime);
        AdvancePlayerTravel(gPlayerAnimation,gRuntime,backgroundPlayer,
            gPlayerHeading,backgroundPlayer.x-gPlayerWorldX,backgroundPlayer.y-gPlayerWorldY,
            gMissionEnvironment.nativeScriptTimeStep*.02f,walking,gPlayerBlend,gPlayerTurnBank.rage);
        if(walking)gPlayerMotion=gPlayerBlend.measuredSpeed<=.001f?ePedMotion::Idle:
            gRuntime.playerSprintActive?ePedMotion::Sprint:
            gPlayerBlend.nativeMoveRatio>1?ePedMotion::Run:ePedMotion::Walk;
        gPlayerWorldX=backgroundPlayer.x;gPlayerWorldY=backgroundPlayer.y;gPlayerWorldZ=backgroundPlayer.z;
        gJumpHeld=false;
        if(!gRuntime.vehiclePhysicsError.empty()) {
            gMissionVm.state=eMissionState::Unsupported;
            gMissionVm.diagnostic=gRuntime.vehiclePhysicsError;
            gStatus=gRuntime.vehiclePhysicsError;
            gActive=false;gPlayerCameraEnabled=false;
            setStatus(widen(gStatus));return false;
        }
    }
    if (!pointerInsideViewport && !gPlayerCameraEnabled) return false;
    if (playerInputEnabled) {
        const float unscaledPlayerSeconds = gPlayerCameraLastTick == 0 ? 0.0f :
            float(std::clamp(frameTime - gPlayerCameraLastTick, 0.0, 0.05));
        const float dt=gActive?
            gMissionEnvironment.nativeScriptTimeStep*0.02f:unscaledPlayerSeconds;
        gPlayerCameraLastTick = frameTime;
        const auto keyDown = [pcControls,driving](int key) {
            if(gActive&&!pcControls)return gController.actionKey(key,driving);
            return (GetAsyncKeyState(gController.pcKey(key))&0x8000)!=0;
        };
        const bool cameraControl=!gActive||(gMissionEnvironment.cameraControlEnabled&&
            !gRuntime.paused&&!gRuntime.pauseMenu);
        const bool nativeCameraInput = gActive &&
            gController.mode != eControllerMode::Current;
        const bool streetControls=gameplayInputEnabled&&gRuntime.extendedAndSaFeatures&&
            !remoteDriving&&gRuntime.occupiedVehicle>=0&&gRuntime.playerVehicleSeat<0&&
            gRuntime.playerControl&&gMissionEnvironment.control&&
            !gMissionEnvironment.playerPositionFrozen&&gRuntime.health>0&&!gRuntime.busted;
        const bool hydraulicStick=streetControls&&hydraulicDriver&&nativeCameraInput&&
            gController.state.down(19);
        const bool psp=gActive&&pspControls;
        const int vehicleSlot=gRuntime.occupiedVehicle;
        const bool pspAircraft=vehicleSlot>=0&&size_t(vehicleSlot)<gRuntime.vehicles.size()&&
            gRuntime.vehicles[size_t(vehicleSlot)].nativeDefinition.domain==eVehicleDomain::Air;
        const auto pspCamera=psp?PspCameraInput(gController.state,driving,pspAircraft,
            PspFrontendActive() && gPspMenuSettings.padSetup == 0):
            CPspCameraInput{};
        gController.state.suppressAnalogMovement=psp&&pspCamera.suppressMovement;
        const bool centreCamera = cameraControl && gActive &&
            gRuntime.occupiedVehicle < 0 &&
            (nativeCameraInput?gController.state.down(4):keyDown('B'))&&
            (!psp||(!pspCamera.lookBehind&&!pspCamera.freeAim&&
                gController.state.pad[0]==0&&gController.state.pad[1]==0));
        const bool centreCameraPressed = RetailCameraCentrePressed(
            centreCamera, gCameraCentreHeld);
        CCameraInput cameraInput{
            cameraControl && !nativeCameraInput &&
                keyDown(gActive ? (gInvertLook ? 'K' : 'I') : VK_UP),
            cameraControl && !nativeCameraInput &&
                keyDown(gActive ? (gInvertLook ? 'I' : 'K') : VK_DOWN),
            cameraControl && !nativeCameraInput && keyDown(gActive ? 'J' : VK_LEFT),
            cameraControl && !nativeCameraInput && keyDown(gActive ? 'L' : VK_RIGHT),
            gActive ? centreCameraPressed : (cameraControl && keyDown('R'))};
        if (nativeCameraInput && cameraControl && !hydraulicStick) {
            const auto& controller = gController.state;
            const int cameraX=psp&&pspCamera.lookAround?controller.pad[0]:controller.pad[2];
            const int cameraY=psp&&pspCamera.lookAround?controller.pad[1]:controller.pad[3];
            cameraInput.yawDelta = -RetailCameraStick(cameraX) * 110.0f * dt;
            cameraInput.pitchDelta = RetailCameraStick(cameraY) * 78.0f * dt;
        }
        if (!gActive) {
            const auto camera = MoveGameCamera(gPlayerCameraYaw, gPlayerCameraPitch,
                gPlayerHeading, cameraInput, dt);
            gPlayerCameraYaw = camera.yaw;
            gPlayerCameraPitch = camera.pitch;
        }
        if(switchWeaponPressed)CyclePlayerWeapon(gRuntime);
        int pspTargetCycle=0;
        if(psp) {
            const auto& pad=gMissionEnvironment.padState;
            const auto& previous=gMissionEnvironment.previousPadState;
            const bool left=pad[10]&&!previous[10],right=pad[11]&&!previous[11];
            if(driving) {
                if(left!=right)cycleVcsPlayTestRadio(right?1:-1);
            } else if(!pad[6]&&left!=right) {
                CyclePlayerWeapon(gRuntime,right?1:-1);
            } else if(pad[6]&&left!=right) {
                pspTargetCycle=right?1:-1;
            }
        }
        const bool arrowMovement=gameplayInputEnabled&&pcControls;
        const auto movementKeys=PcMovementKeys(driving,
            ControlledVehicleIsMotorcycle(gRuntime),
            keyDown('W'),keyDown('S'),arrowMovement&&keyDown(VK_UP),arrowMovement&&keyDown(VK_DOWN),
            keyDown(VK_NUMPAD9),keyDown(VK_NUMPAD6));
        bool rageOrbit=false;
        CPadState input{movementKeys.forward,
            movementKeys.backward,keyDown('A')||(arrowMovement&&keyDown(VK_LEFT)),
            keyDown('D')||(arrowMovement&&keyDown(VK_RIGHT)),!keyDown(VK_LMENU),keyDown(VK_SHIFT)&&!keyDown(VK_LMENU),driving&&keyDown(VK_SPACE),
            (!driving||remoteDriving)&&keyDown(VK_SPACE),(!driving||remoteDriving)&&keyDown(VK_CONTROL)};
        input.bikeLean=movementKeys.bikeLean;
        const bool vehicleAim=weaponKeysEnabled&&driving&&cameraControl&&gMissionEnvironment.control&&
            !gMissionEnvironment.camera.active&&!gRuntime.pauseMenu;
        const bool leftAim=vehicleAim&&(leftPressed||qDown);
        const bool rightAim=vehicleAim&&(rightPressed||eDown);
        input.driveBySide=int(rightAim)-int(leftAim);
        if(driving&&gRuntime.cheats.flyingCars)
            input.flyingCarPitchKeyboard=float(keyDown(VK_NUMPAD9))-float(!hydraulicDriver&&keyDown(VK_NUMPAD6));
        if(streetControls) {
            if(gController.mode!=eControllerMode::Gamepad) {
                const auto streetKey=[](int key) {
                    return (GetAsyncKeyState(gController.pcKey(key))&0x8000)!=0;
                };
                if(hydraulicDriver) {
                    // # PCSX2 maps H to the right stick. Its L3 binding handles the toggle.
                    input.hydraulicsToggle=streetKey(VK_NUMPAD0)||
                        (gController.mode!=eControllerMode::Pcsx2&&keyboardHorn);
                    input.hydraulicsAll=streetKey(VK_NUMPAD5);
                    input.hydraulicsX=float(streetKey(VK_NUMPAD6))-float(streetKey(VK_NUMPAD4));
                    input.hydraulicsY=float(streetKey(VK_NUMPAD2))-float(streetKey(VK_NUMPAD8));
                } else input.nitro=streetKey('N');
            }
            if(nativeCameraInput)
                VcsStreetMods::controller(input,gController.state,hydraulicDriver);
            if(gMissionEnvironment.invertedMap)input.hydraulicsX=-input.hydraulicsX;
        }
        if(gActive&&gController.mode!=eControllerMode::Current) {
            const auto& pad=gController.state;
            input.analogMovement=true;
            input.analogHorizontal=float(pad.movementAxis(false))/128.0f;
            input.analogForward=driving?float(input.forward)-float(input.backward):
                -float(pad.movementAxis(true))/128.0f;
            if(driving) {
                if (psp && PspFrontendActive())
                    input.handbrake = gPspMenuSettings.vehicleHandbrake(pad.down(6),pad.down(16),pad.down(14));
                input.acceleratorPressure=std::clamp(pad.pad[16],0,255);
                input.brakePressure=std::clamp(pad.pad[14],0,255);
                const float lean=-float(pad.movementAxis(true))/128.0f;
                if(std::fabs(lean)>std::fabs(input.bikeLean))input.bikeLean=std::clamp(lean,-1.0f,1.0f);
            }
        }
        if(gActive) {
            CVector player{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
            if(!(GetAsyncKeyState(VK_LBUTTON)&0x8000))gRecaptureClick=false;
            const bool gameMouse=!gToolbarMouse&&!gRecaptureClick&&
                (gPcAimMouseActive||MouseInGameView(hwnd))&&
                (gPcAimMouseActive||!gDearImGuiReady||!ImGui::GetIO().WantCaptureMouse);
            const bool crouchStick = gController.mode == eControllerMode::Gamepad &&
                gController.state.down(18) &&
                VcsCrouchControlAvailable(gMissionVm.vcs, gRuntime, gMissionEnvironment);
            gRuntime.extendedMovement.crouchPressed=(!driving&&keyDown('C'))||crouchStick;
            const bool swimPad = !driving && gController.mode == eControllerMode::Gamepad && gRuntime.extendedAndSaFeatures && gRuntime.playerWater.active;
            gRuntime.playerDiveDown=(!driving&&keyDown(VK_CONTROL))||(swimPad&&gController.state.down(9));
            gRuntime.playerDiveUp=(!driving&&keyDown(VK_SPACE))||(swimPad&&gController.state.down(8));
            const bool jump=!driving&&keyDown(VK_SPACE);
            const bool interact=gameplayInputEnabled&&(vehicleButtonDown||vehiclePressed);
            const bool seatedAim=vehicleAim&&PlayerAimingDriveBy(gRuntime);
            bool attack=(!driving||input.driveBySide||seatedAim)&&(keyDown('G')||(gameMouse&&keyDown(VK_LBUTTON)));
            const bool mouseAim=!driving&&!keyDown('X')&&pcControls&&gameMouse&&keyDown(VK_RBUTTON);
            const bool bareHands=PlayerUsesBareHands(gRuntime);
            bool target=!driving&&!pspCamera.freeAim&&!pspCamera.lookBehind&&
                !keyDown('X')&&(keyDown('E')||(mouseAim&&bareHands));
            const bool mouseFreeAim=mouseAim&&!bareHands;
            bool aimingInput=target||mouseFreeAim||pspCamera.freeAim;
            input.pcControls=pcControls;
            input.grab=pcControls&&!driving&&keyDown(VK_CONTROL);
            input.grabCharge=pcControls&&!driving&&keyDown('G');
            input.grabQuickStrike=pcControls&&!driving&&(keyDown('F')||(gameMouse&&keyDown(VK_LBUTTON)));
            input.grabBodyStrike=weaponKeysEnabled&&!driving&&bareHands&&(reloadKeyPressed||reloadDown);
            input.scopeToggle=pcControls&&!driving&&keyDown('N');
            input.cancelAim=pcControls&&keyDown('X');
            cameraInput.freeAim=mouseFreeAim||pspCamera.freeAim||
                (aimingInput&&EqualizerUsesNormalAim(gRuntime));
            if(aimingInput)cameraInput.refocus=false;
            rageOrbit=gRuntime.weightedMovement&&!driving&&!cameraInput.freeAim&&
                !aimingInput&&!gDebugMenuOpen&&!gGameMenu.open()&&
                cameraControl&&gMissionEnvironment.control&&!gMissionEnvironment.camera.active&&
                !gMissionEnvironment.cutscene.playing&&gRuntime.health>0;
            if(!rageOrbit)gRageOrbit.reset();
            if(rageOrbit&&nativeCameraInput) {
                cameraInput.yawDelta=-VcsMovement::orbitStick(
                    RetailCameraStick(gController.state.pad[2]))*175.f*dt;
                cameraInput.pitchDelta=VcsMovement::orbitStick(
                    RetailCameraStick(gController.state.pad[3]))*110.f*dt;
            }
            const bool orbitPointer=rageOrbit&&gameMouse&&
                GetForegroundWindow()==GetAncestor(hwnd,GA_ROOT)&&!gRemapOpen;
            const bool pointerAim=cameraInput.freeAim&&pcControls&&gameMouse&&mouseAim;
            ReadPcAimMouse(hwnd,(pointerAim||orbitPointer)&&cameraControl&&
                gMissionEnvironment.control&&!gMissionEnvironment.camera.active&&
                !gMissionEnvironment.cutscene.playing&&gRuntime.health>0,cameraInput,orbitPointer);
            if(gInvertLook)cameraInput.pitchDelta=-cameraInput.pitchDelta;
            if(gMissionEnvironment.invertedMap)InvertPlayControls(input,cameraInput);
            UpdatePlayerCombatControls(gRuntime,input,aimingInput);
            const bool padReload=!pcControls&&!driving&&keyDown('T');
            const bool reload=!bareHands&&!driving&&
                (pcControls?reloadKeyPressed:padReload&&!gReloadHeld);
            gReloadHeld=padReload;
            const bool padRadio=!pcControls&&keyDown('R');
            if(driving&&!remoteDriving&&!psp&&(pcControls?nextStation:padRadio&&!gRadioHeld))
                cycleVcsPlayTestRadio(1);
            gRadioHeld=padRadio;
            const bool nativePad=gController.mode!=eControllerMode::Current;
            const bool nativeDpadZoom=nativePad&&!psp&&gMissionEnvironment.controllerMode==1;
            const bool view=
                (nativeDpadZoom?gController.state.down(8):keyDown('V'));
            if(view&&!gViewHeld) {
                if(gRuntime.occupiedVehicle>=0&&!gMissionEnvironment.cameraZoom.vehicle&&
                    cameraControl&&!gMissionEnvironment.camera.active&&!gMissionEnvironment.widescreen) {
                    const auto slot=size_t(gRuntime.occupiedVehicle);
                    const int32_t model=slot<gRuntime.vehicles.size()?
                        int32_t(gRuntime.vehicles[slot].nativeDefinition.modelId):-1;
                    gMissionEnvironment.cameraVehicleZoom=CycleVehicleCameraMode(
                        gMissionEnvironment.cameraVehicleZoom,-1,model);
                } else {}
            }
            if(nativeDpadZoom&&gRuntime.occupiedVehicle>=0&&cameraControl&&
                !gMissionEnvironment.camera.active&&!gMissionEnvironment.widescreen&&
                !gMissionEnvironment.cameraZoom.vehicle&&gMissionEnvironment.padState[9]&&
                !gMissionEnvironment.previousPadState[9]) {
                const auto slot=size_t(gRuntime.occupiedVehicle);
                const int32_t model=slot<gRuntime.vehicles.size()?
                    int32_t(gRuntime.vehicles[slot].nativeDefinition.modelId):-1;
                gMissionEnvironment.cameraVehicleZoom=CycleVehicleCameraMode(
                    gMissionEnvironment.cameraVehicleZoom,1,model);
            }
            gCamera.vehicleMode=CycleVehicleCameraMode(
                gMissionEnvironment.cameraVehicleZoom,0);
            gCamera.vehicleView=unsigned(std::clamp(gCamera.vehicleMode,1,3)-1);
            gViewHeld=view;
            if(gRuntime.occupiedVehicle>=0) {
                const auto& vehicle=gRuntime.vehicles[size_t(gRuntime.occupiedVehicle)];
                const float base=std::max(4.0f,vehicle.halfLength*2.0f);
                const float distances[]={base,base+2.0f,base+5.0f};
                gCamera.requestedDistance=gMissionEnvironment.cameraZoom.vehicle?
                    ScriptCameraDistance(gMissionEnvironment,base,true):distances[gCamera.vehicleView%3];
            } else gCamera.requestedDistance=ScriptCameraDistance(gMissionEnvironment,3.5f,false);
            gAttackHeld=attack;
            const bool remoteFire=gMissionEnvironment.remoteControl.vehicle>=0&&
                (keyDown('G')||(gameMouse&&keyDown(VK_LBUTTON)));
            if(remoteFire&&!gRuntime.remoteDetonationHeld)DetonateRemoteVehicle(gRuntime);
            gRuntime.remoteDetonationHeld=remoteFire;
            const float oldX=player.x,oldY=player.y;
            if(!target&&!gRuntime.playerReaction.holding())ClearGameTarget(gRuntime);
            gRuntime.playerAiming=(aimingInput||gRuntime.playerReaction.holding())&&
                CanAimGameWeapon(gRuntime);
            gRuntime.playerLocomotionPhase=gPlayerBlend.locomotionPhase;
            gRuntime.jumpRunBlend=gPlayerBlend.gaitWeights[2];
            gRuntime.jumpSprintBlend=gPlayerBlend.gaitWeights[3];
            if(!gMissionEnvironment.cutscene.playing)
                PrepareGameTarget(gRuntime,gDtzArchive.nativeWorld(),
                    gNativePedestrians,player,gPlayerHeading,target,
                    pspTargetCycle,&gCamera.eye);
            PrepareGameFreeAim(gRuntime,gDtzArchive.nativeWorld(),gNativePedestrians,
                player,gPlayerHeading,gCamera,cameraInput,dt,
                FirstPersonAllowed(gRuntime,gMissionEnvironment));
            if(gRuntime.freeAimActive)gPlayerCameraYaw=gCamera.yaw;
            if(gMissionEnvironment.cutscene.playing) {
                gRuntime.playerReaction.reset();gRuntime.vehicleExitPose={};
                gMissionEnvironment.playerWalkTask.clear();
            }
            const bool extendedPoseLocked=gRuntime.extendedMovement.busy();
            bool reactionJump=jump,reactionInteract=interact,
                reactionFire=attack&&!extendedPoseLocked,
                reactionReload=reload&&!extendedPoseLocked;
            const bool cancelVehicleEntry=vehiclePressed&&PlayerCanCancelHijack(gRuntime);
            const bool reactionMovement=(!cancelVehicleEntry&&!gMissionEnvironment.cutscene.playing&&
                !gRuntime.vehicleExitPose.active&&UpdatePlayerCombatReactions(gRuntime,
                    gRuntime.playerReaction,gRuntime.reactionBindings,gDtzArchive.nativeWorld(),
                    gNativePedestrians,gNativeVehicles,player,gPlayerHeading,reactionJump,
                    reactionInteract,aimingInput,reactionFire,reactionReload,input.forward,dt));
            CPadState movementInput=reactionMovement?CPadState{}:input;
            movementInput.weaponFireHeld=!reactionMovement&&reactionFire;
            movementInput.weaponAimHeld=!reactionMovement&&aimingInput;
            if(!gMissionEnvironment.cutscene.playing) {
                UpdateGamePlayer(gRuntime,gDtzArchive.nativeWorld(),player,gPlayerHeading,
                    gPlayerCameraYaw,movementInput,reactionMovement?false:reactionJump,
                    !reactionMovement&&reactionInteract&&vehiclePressed,gNativeVehicles,dt);
                UpdateVcsJetSkiOccupants(gRuntime,gNativeVehicles,
                    player,gPlayerHeading,dt);
                if(!gRuntime.vehiclePhysicsError.empty()) {
                    gMissionVm.state=eMissionState::Unsupported;
                    gMissionVm.diagnostic=gRuntime.vehiclePhysicsError;
                    gStatus=gRuntime.vehiclePhysicsError;
                    gActive=false;gPlayerCameraEnabled=false;
                    setStatus(widen(gStatus));return false;
                }
                if(reactionMovement)gRuntime.jumpButtonHeld=jump;
            }
            gJumpHeld=jump;
            gRuntime.aimPitch=gCamera.pitch;
            gRuntime.vehiclePositions.clear();
            gRuntime.vehicleWorldMatrices.clear();
            for(size_t index=0;index<gNativeVehicles.size();++index) {
                const auto& car=gNativeVehicles[index];
                gRuntime.vehiclePositions.push_back(car.position);
                if(index>=gRuntime.vehicles.size())break;
                auto& vehicle=gRuntime.vehicles[index];const auto& definition=vehicle.nativeDefinition;
                UpdateVehicleWheelTravel(vehicle,car,dt);
                gRuntime.vehicleWorldMatrices.push_back(VehicleMatrixProduct(
                    VehicleMeshFrame(definition,{car.position.x,car.position.y,car.position.z},car.yaw,
                        definition.previewMinimumZ,vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,
                        vehicle.bodyPitch+vehicle.roadPitch,car.water),definition.previewRoot));
            }
            if(keyDown('X')) {
                ClearGameTarget(gRuntime);
            }
            gRuntime.crime.vcs=gDtzArchive.gameVariant()==eDtzGameVariant::Vcs;
            if(!gGameMode&&!gMissionEnvironment.cutscene.playing) {
                const auto& mission=gMissionEnvironment;
                bool hasPopulationSchedule=false,basePopulationEnabled=false;
                for(int time=0;time<2;++time) {
                    const auto schedule=mission.zonePedInformation.find({"ARMYBAS",time});
                    if(schedule==mission.zonePedInformation.end())continue;
                    hasPopulationSchedule=true;
                    basePopulationEnabled|=schedule->second.values[0]>0&&schedule->second.values[4]>0;
                }
                // Game INTRO soldiers are all SCM-owned. Do not
                // generate an additional Army population over Martinez's
                // authored mission cast or outside Fort Baxter.
                gRuntime.militaryPopulationEnabled=!mission.introMissionProtected &&
                    mission.pedDensityMultiplier>0 &&
                    (!hasPopulationSchedule||basePopulationEnabled);
                if(gRuntime.militaryPopulationEnabled)
                for(size_t model=0;model<gPedestrianAssets.size();++model) {
                    const auto& military=gMissionEnvironment.gangs[3];
                    const auto& stats=gPedestrianAssets[model].pedStats;
                    if(stats.pedType!=10)continue;
                    const bool scripted=military.pedModels[0]>0||military.pedModels[1]>0;
                    if(scripted&&int(stats.modelId)!=military.pedModels[0]&&int(stats.modelId)!=military.pedModels[1])continue;
                    // # Alternate the two retail base models without populating them off-base.
                    const size_t choice=size_t(gRuntime.elapsed)%2;
                    if(scripted&&military.pedModels[choice]>0&&int(stats.modelId)!=military.pedModels[choice])continue;
                    CPed soldier;soldier.model=model;soldier.stats=stats;
                    soldier.health=scripted?float(military.health):190.0f;
                    soldier.armour=scripted?float(military.armour):3.0f;
                    const int weaponId=scripted?military.weapons[choice]:28;
                    for(size_t weapon=0;weapon<gRuntime.weapons.size();++weapon) {
                        const auto& definition=gRuntime.weapons[weapon];
                        if(definition.nativeId==weaponId) {
                            soldier.weapon=weapon;soldier.ammunition=120;soldier.magazine=definition.clipSize;break;
                        }
                    }
                    const int spawned=PopulateFortBaxter(gRuntime,gDtzArchive.nativeWorld(),
                        gNativePedestrians,soldier,player,gPlayerCameraYaw);
                    if(spawned>=0) {
                        gPedestrianBlends.resize(gNativePedestrians.size());
                        gPedShotSeen.resize(gNativePedestrians.size());
                        auto& blend=gPedestrianBlends[size_t(spawned)];
                        blend={};blend.walkSpeed=gRuntime.pedestrianWalkSpeed;
                        blend.runSpeed=gRuntime.pedestrianRunSpeed;blend.distanceDrivenPhase=true;
                        gPedShotSeen[size_t(spawned)]=gRuntime.pedestrians[size_t(spawned)].shotSerial;
                    }
                    break;
                }
            }
            if(!gMissionEnvironment.cutscene.playing) {
                const size_t previousCount=gNativePedestrians.size();
                DispatchPolice(gRuntime,gDtzArchive.nativeWorld(),
                    gNativePedestrians,player,gPlayerCameraYaw,dt);
                gPedestrianBlends.resize(gNativePedestrians.size());
                gPedShotSeen.resize(gNativePedestrians.size());
                for(size_t index=previousCount;index<gNativePedestrians.size();++index) {
                    auto& blend=gPedestrianBlends[index];
                    blend={};blend.walkSpeed=gRuntime.pedestrianWalkSpeed;
                    blend.runSpeed=gRuntime.pedestrianRunSpeed;blend.distanceDrivenPhase=true;
                    gPedShotSeen[index]=gRuntime.pedestrians[index].shotSerial;
                }
            }
            TrackNewPedestrians(trafficStarts,gNativePedestrians,gRuntime.pedestrians);
            gPlayerWorldX=player.x;gPlayerWorldY=player.y;gPlayerWorldZ=player.z;
            updateVcsMissionPoseAnchors();
            UpdatePlayerVehicleStunts(gRuntime,gNativeVehicles);
            const int weaponMode=gRuntime.equippedWeapon<gRuntime.weapons.size()?
                PlayerWeaponManualAimMode(gRuntime,
                    gRuntime.weapons[gRuntime.equippedWeapon].nativeId):0;
            {
                CManualAimInput manualAimInput;
                manualAimInput.look=cameraInput;
                if(gRuntime.equippedWeapon<gRuntime.weapons.size()&&
                    gRuntime.equippedWeapon<gRuntime.inventory.size()) {
                    const auto& heldWeapon=gRuntime.weapons[gRuntime.equippedWeapon];
                    const auto& heldInventory=gRuntime.heldWeaponInventory();
                    if(heldInventory.owned) {
                        manualAimInput.nativeWeapon=heldWeapon.nativeId;
                        manualAimInput.weaponRange=heldWeapon.range;
                    }
                    manualAimInput.weaponMode=aimingInput&&heldInventory.owned&&heldInventory.ammunition>0?weaponMode:0;
                    manualAimInput.cameraAiming=aimingInput&&heldWeapon.fireType==4&&
                        heldWeapon.nativeId==(38)&&
                        heldInventory.owned&&heldInventory.ammunition>0;
                }
                manualAimInput.zoomIn=keyDown(VK_PRIOR);
                manualAimInput.zoomOut=keyDown(VK_NEXT);
                {
                    manualAimInput.zoomIn=manualAimInput.zoomIn||VcsPadState(gMissionEnvironment,32)!=0;
                    manualAimInput.zoomOut=manualAimInput.zoomOut||VcsPadState(gMissionEnvironment,33)!=0;
                }
                manualAimInput.firstPerson=FirstPersonAllowed(gRuntime,gMissionEnvironment)&&
                    gRuntime.occupiedVehicle<0;
                manualAimInput.head=manualAimInput.firstPerson?FirstPersonEye(gRuntime,player,gPlayerHeading):gRuntime.playerHead;
                manualAimInput.headValid=manualAimInput.firstPerson||gRuntime.playerHeadValid;
                manualAimInput.torso=gRuntime.playerTorso;
                manualAimInput.torsoValid=gRuntime.playerTorsoValid;
                manualAimInput.shoulder=gRuntime.playerShoulder;
                manualAimInput.shoulderValid=gRuntime.playerShoulderValid;
                manualAimInput.controlEnabled=gMissionEnvironment.cameraControlEnabled&&
                    !gRuntime.paused&&!gRuntime.pauseMenu;
                manualAimInput.suspended=gMissionEnvironment.playerWalkTask.active||gRuntime.playerWater.active||
                    gRuntime.vehicleAction!=CGame::VehicleAction::None||
                    gRuntime.debugMovement!=eDebugMovement::Walking;
                gRuntime.manualAimActive=UpdateManualAimCamera(gCamera,
                    gMissionEnvironment,player,gPlayerHeading,manualAimInput,gDtzArchive.nativeWorld());
                gRuntime.manualAimMode=gRuntime.manualAimActive?gCamera.manualAimMode:0;
                if(gRuntime.manualAimActive) {
                    gRuntime.freeAimActive=gCamera.freeAimActive=false;
                    gRuntime.manualAimOrigin=gCamera.eye;
                    gRuntime.manualAimTarget=gCamera.target;
                    gRuntime.aimPitch=gCamera.pitch;
                    if(!gMissionEnvironment.inVehicle&&(gRuntime.manualAimMode!=11||
                        manualAimInput.firstPerson))gPlayerHeading=gCamera.yaw;
                    gPlayerCameraYaw=gCamera.yaw;
                    ClearGameTarget(gRuntime);
                }
            }
            RefreshGameFreeAim(gRuntime,gDtzArchive.nativeWorld(),gNativePedestrians,
                player,gPlayerHeading,gCamera);
            UpdateGameWeapons(gRuntime,gDtzArchive.nativeWorld(),gNativePedestrians,
                player,gPlayerHeading,gPlayerCameraYaw,target&&!gRuntime.playerWater.active,
                reactionFire&&!gRuntime.playerWater.active,
                reactionReload&&!gRuntime.playerWater.active,dt,&gNativeVehicles,
                reactionMovement?0:input.driveBySide);
            updateMissionCharacterMovement(dt);
            gTargetHeld=target;
            if(gPlayerShotSeen!=gRuntime.playerShotSerial &&
                gRuntime.equippedWeapon<gRuntime.weapons.size()) {
                gPlayerShotSeen=gRuntime.playerShotSerial;
                const auto& weapon=gRuntime.weapons[gRuntime.equippedWeapon];
                if(!driving&&gPlayerAnimation.selectWeaponAction(weapon,"fire",
                    gRuntime.playerMelee.active?gRuntime.playerMelee.moving:
                        gRuntime.movementSpeed>0.15f,gRuntime.playerMelee.sequence)) {
                    gPlayerBlend.upperStartedAt=gAnimationTime;
                    gPlayerBlend.upperActive=true;
                }
            }

            for(size_t index=0;index<trafficStarts.size()&&index<gRuntime.pedestrians.size()&&
                index<gNativePedestrians.size()&&index<gPedestrianBlends.size();++index) {
                if(!trafficStarts[index].matches(gRuntime.pedestrians[index]))continue;
                auto& blend=gPedestrianBlends[index];
                blend.allowAimedLocomotion=gRuntime.extendedAndSaFeatures;
                std::string error;
                if(!AdvanceAmbientTravel(gPedestrianAnimation,
                    gRuntime,gNativePedestrians[index],index,gMissionVm.vcs,dt,
                    trafficStarts[index],blend,error))gAnimationStatus=error;
            }

            gPlayerWorldX=player.x;gPlayerWorldY=player.y;gPlayerWorldZ=player.z;
            const float facing=gPlayerHeading*.0174532925199433f;
            const float previousPhase=gPlayerBlend.locomotionPhase;
            const float footstepPhaseAdvance=AdvancePlayerTravel(gPlayerAnimation,
                gRuntime,player,gPlayerHeading,player.x-oldX,player.y-oldY,dt,
                PlayerLocomotionSoundAllowed(gRuntime),gPlayerBlend,gPlayerTurnBank.rage);
            if(int(previousPhase*2.0f)!=int((previousPhase+footstepPhaseAdvance)*2.0f)) {
                const int32_t footfallType=RetailFootfallParticle(
                    gMissionVm.vcs,gRuntime.groundSurface,
                    gRuntime.grounded,gPlayerBlend.measuredSpeed);
                if(footfallType>=0&&gMissionEnvironment.createScriptParticles) {
                    CScriptWorld::ScriptParticle dust;
                    dust.type=footfallType;
                    dust.position={player.x,player.y,player.z+.03f};
                    const float side=(gPlayerBlend.locomotionPhase<.5f?-1.0f:1.0f);
                    dust.velocity={-.012f*std::sin(facing)+.006f*side*std::cos(facing),
                        .012f*std::cos(facing)+.006f*side*std::sin(facing),.018f};
                    std::string particleError;
                    gMissionEnvironment.createScriptParticles({dust},particleError);
                }
            }
            gRuntime.waterSplashCooldown=std::max(0.0f,gRuntime.waterSplashCooldown-dt);
            if (gRuntime.debugMovement==eDebugMovement::Walking &&
                gRuntime.waterSplashCooldown<=0.0f &&
                gPlayerBlend.measuredSpeed>0.35f &&
                GameWaterContact(player.x,player.y,player.z)) {
                gRuntime.soundEvents.push_back(eSound::WaterSplash);
                if(gExtendedAndSaFeatures) {
                    gRuntime.recordCameraSurfaceSplash(0.55f);
                }
                gRuntime.waterSplashCooldown=0.38f;
            }
            if (gRuntime.health<=0)gPlayerMotion=ePedMotion::Dead;
            else if(gRuntime.debugMovement!=eDebugMovement::Walking &&
                gRuntime.occupiedVehicle<0)gPlayerMotion=ePedMotion::Idle;
            else if(gRuntime.playerWater.active)gPlayerMotion=VcsPedWaterMotion(
                gMissionVm.vcs,gRuntime.playerWater,gRuntime.movementSpeed);
            else if (gRuntime.playerCoughTime>0)gPlayerMotion=ePedMotion::Cough;
            else if(gRuntime.jumpLaunching||(!gRuntime.grounded&&gRuntime.jumpFromLaunch))
                gPlayerMotion=ePedMotion::Jump;
            else if(!gRuntime.grounded)gPlayerMotion=ePedMotion::Fall;
            else if (gRuntime.landingTime > 0.0f) gPlayerMotion = ePedMotion::Land;
            else gPlayerMotion=gPlayerBlend.measuredSpeed>.001f?
                (gRuntime.playerSprintActive?ePedMotion::Sprint:
                    gMissionEnvironment.playerWalkTask.active?
                        (gMissionEnvironment.playerWalkTask.moveMode!=eScriptPlayerMoveMode::Walk?
                            ePedMotion::Run:ePedMotion::Walk):
                        input.running?ePedMotion::Run:ePedMotion::Walk):ePedMotion::Idle;
            if(gPlayerMotion>=ePedMotion::Walk&&
                gPlayerMotion<=ePedMotion::Sprint) {
                const float duration=gPlayerAnimation.locomotionDuration(gPlayerMotion);
                QueuePlayerLocomotionSound(gRuntime,player,
                    gPlayerBlend.locomotionPhase,footstepPhaseAdvance,duration);
                ObserveVcsFootstepMarks(gMissionEnvironment.playerVcsFootstepMarks,
                    gRuntime.playerStats.statIndex,gPlayerBlend.locomotionPhase*duration,
                    footstepPhaseAdvance*duration,duration);
            }
        } else {
            const auto movement=MoveGamePlayer(gPlayerWorldX,gPlayerWorldY,
                gPlayerHeading,gPlayerCameraYaw,input,dt);
            gPlayerWorldX=movement.x;gPlayerWorldY=movement.y;
            gPlayerHeading=movement.heading;gPlayerMotion=movement.motion;
        }
        const float speed=(keyDown(VK_SHIFT)?3.8f:1.25f)*dt;
        if (!gActive) {
            if (keyDown('Q')) gPlayerWorldZ -= speed;
            if (keyDown('E')) gPlayerWorldZ += speed;
        }
        if (gActive) {
            auto look = cameraInput;
            look.refocus = look.refocus || gCameraRefocusRequested;
            if(gRuntime.entryCameraResetPending) {
                const bool aiming=(gRuntime.manualAimActive&&gCamera.manualAimActive)||
                    (gRuntime.freeAimActive&&gCamera.freeAimActive);
                ResetStoriesCameraForTransition(gCamera,
                    {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,aiming);
                gRuntime.entryCameraResetPending=false;
            }
            gCamera.aimLocked = revcsHasTarget(gRuntime) &&
                gRuntime.occupiedVehicle < 0 && gRuntime.health > 0;
            gCamera.aimTarget = gRuntime.targetPosition;
            const bool previousCameraValid=gCamera.initialized;
            const auto previousScriptEye=gCamera.eye,previousScriptTarget=gCamera.target;
            int remoteSlot=-1;
            bool remoteCamera=remoteSlot>=0&&size_t(remoteSlot)<gNativeVehicles.size();
            CVector cameraFocus{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
            float cameraHeading=gPlayerHeading;
            if(remoteCamera) {
                cameraFocus=gNativeVehicles[size_t(remoteSlot)].position;
                cameraHeading=gNativeVehicles[size_t(remoteSlot)].yaw;
                gCamera.aimLocked=false;
                gCamera.requestedDistance=std::max(4.0f,gRuntime.vehicles[size_t(remoteSlot)].halfLength*2.0f);
            }
            {
                const auto remote=gMissionEnvironment.missionVehicles.find(gMissionEnvironment.remoteVehicle);
                remoteCamera=remote!=gMissionEnvironment.missionVehicles.end()&&!remote->second.deleted;
                if(remoteCamera) {
                    remoteSlot=remote->second.spawnedSlot;
                    cameraFocus={remote->second.x,remote->second.y,remote->second.z};cameraHeading=remote->second.heading+90;
                    if(remoteSlot>=0&&size_t(remoteSlot)<gNativeVehicles.size()) {
                        cameraFocus=gNativeVehicles[size_t(remoteSlot)].position;cameraHeading=gNativeVehicles[size_t(remoteSlot)].yaw;
                    }
                    gCamera.aimLocked=false;
                }
            }
            UpdateScriptCameraFocus(gMissionEnvironment);
            // # Restore before preparing the current frame's target, aim and lens. The requested zoom and vehicle view were already selected above.
            if(gMissionEnvironment.camera.restoreRequested) {
                const bool aiming=(gRuntime.manualAimActive&&gCamera.manualAimActive)||
                    (gRuntime.freeAimActive&&gCamera.freeAimActive);
                if(ResetStoriesCameraForTransition(gCamera,cameraFocus,cameraHeading,aiming)) {
                    gCamera.aimLocked=!remoteCamera&&revcsHasTarget(gRuntime)&&
                        gRuntime.occupiedVehicle<0&&gRuntime.health>0;
                    gCamera.aimTarget=gRuntime.targetPosition;
                }
                gMissionEnvironment.camera.restoreRequested=false;
            }
            gCamera.aimNativeWeapon=-1;gCamera.aimFireType=-1;
            if(gRuntime.equippedWeapon<gRuntime.weapons.size()) {
                const auto& definition=gRuntime.weapons[gRuntime.equippedWeapon];
                gCamera.aimNativeWeapon=definition.nativeId;
                gCamera.aimFireType=definition.fireType;
            }
            gCamera.aimPlayerRootValid=!remoteCamera&&gPlayerLoaded&&
                gRuntime.occupiedVehicle<0&&PedNativeRootWorldPoint(gPlayerModel,
                    {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,1.8f,
                    gCamera.aimPlayerRoot);
            gCamera.aimTargetRootValid=GameTargetNativeRoot(gRuntime,
                gCamera.aimTargetRoot);
            RECT cameraViewport{};
            gCamera.aspectRatio=GetClientRect(hwnd,&cameraViewport)&&
                cameraViewport.right>cameraViewport.left&&cameraViewport.bottom>cameraViewport.top?
                float(GameView(int(cameraViewport.right-cameraViewport.left),int(cameraViewport.bottom-cameraViewport.top)).aspect()):0.0f;
            const auto& nativeFocus=gMissionEnvironment.cameraFocus;
            const bool remoteFirstPerson=remoteCamera&&
                gMissionEnvironment.camera.active&&nativeFocus.kind==3&&nativeFocus.mode==16;
            static bool pspPedLookBehindActive=false;
            const bool pspPedLookBehind=psp&&!driving&&pspCamera.lookBehind&&cameraControl&&
                !gMissionEnvironment.camera.active;
            if(pspPedLookBehind)
                ResetStoriesCamera(gCamera,cameraFocus,cameraHeading+180.0f);
            else if(pspPedLookBehindActive)
                ResetStoriesCamera(gCamera,cameraFocus,cameraHeading);
            pspPedLookBehindActive=pspPedLookBehind;
            gRuntime.vehicleEffectsLookingForward=true;
            gRuntime.nativeParticleLookDirection=pspPedLookBehind?3:0;
            const bool idleCamera = UpdateIdleCamera(gCamera,gRuntime,
                gMissionEnvironment,cameraFocus,cameraHeading,input,look,
                switchWeaponPressed||reloadKeyPressed||nextStation||gAttackHeld||gTargetHeld||
                    keyDown('Q')||keyDown('E')||keyDown('F')||keyDown('R')||keyDown('C')||
                    keyDown('V')||keyDown('T')||keyDown('H'),
                cameraControl&&!remoteCamera&&!pspPedLookBehind&&!gFrontend&&
                    !gGameMenu.open()&&!gOpeningMovies.active(),
                dt,gDtzArchive.nativeWorld());
            const CVector playerPosition{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
            const bool firstPerson=!remoteCamera&&FirstPersonAllowed(gRuntime,gMissionEnvironment);
            const auto firstPersonEye=FirstPersonEye(gRuntime,playerPosition,gPlayerHeading);
            if(!remoteFirstPerson&&
                ((!gRuntime.manualAimActive&&!gRuntime.freeAimActive)||remoteCamera)) {
                bool vehicleCamera=false;
                const int slot=gRuntime.occupiedVehicle;
                if(!remoteCamera&&slot>=0&&size_t(slot)<gRuntime.vehicles.size()&&
                    size_t(slot)<gNativeVehicles.size()) {
                    CVehicleCameraInput vehicleInput;
                    vehicleInput.vehicleSlot=slot;
                    if(firstPerson&&!gMissionEnvironment.cameraZoom.vehicle&&gMissionEnvironment.cameraVehicleZoom!=5)
                        vehicleInput.firstPersonSeat=int8_t(std::clamp(gRuntime.playerVehicleSeat+1,0,8));
                    vehicleInput.look=look;
                    if(gController.mode!=eControllerMode::Current) {
                        vehicleInput.lookLeft=psp?pspCamera.vehicleLeft:VcsPadState(gMissionEnvironment,8)!=0;
                        vehicleInput.lookRight=psp?pspCamera.vehicleRight:VcsPadState(gMissionEnvironment,9)!=0;
                        vehicleInput.lookBehind=psp?pspCamera.vehicleBehind:VcsPadState(gMissionEnvironment,10)!=0;
                        vehicleInput.look.left=vehicleInput.look.right=false;
                        vehicleInput.look.up=vehicleInput.look.down=false;
                        if(hydraulicStick)vehicleInput.look.yawDelta=vehicleInput.look.pitchDelta=0;
                        else {
                            vehicleInput.look.yawDelta=-float(gController.state.pad[2])/128*100*dt*
                                (gMissionEnvironment.invertedMap?-1.0f:1.0f);
                            vehicleInput.look.pitchDelta=float(gController.state.pad[3])/128*70*dt*
                                (gInvertLook?-1.0f:1.0f);
                        }
                    } else {
                        vehicleInput.lookLeft=leftAim;vehicleInput.lookRight=rightAim;
                    }
                    vehicleInput.lookBehind=vehicleInput.lookBehind||keyDown('B')||
                        (vehicleInput.lookLeft&&vehicleInput.lookRight)||
                        (MouseInGameView(hwnd)&&(!gDearImGuiReady||
                            !ImGui::GetIO().WantCaptureMouse)&&keyDown(VK_MBUTTON));
                    if(!cameraControl) {
                        vehicleInput.look={};
                        vehicleInput.lookLeft=vehicleInput.lookRight=vehicleInput.lookBehind=false;
                    }
                    vehicleInput.scriptedZoom=gMissionEnvironment.cameraZoom.vehicle;
                    vehicleInput.viceCityChase=gRuntime.viceCityChaseCamera;
                    vehicleInput.zoom=gMissionEnvironment.cameraZoom.vehicleCurrent;
                    gRuntime.vehicleEffectsLookingForward=!(vehicleInput.lookBehind||
                        vehicleInput.lookLeft||vehicleInput.lookRight);
                    gRuntime.nativeParticleLookDirection=vehicleInput.lookBehind?3:
                        vehicleInput.lookLeft?1:vehicleInput.lookRight?2:0;
                    vehicleCamera=UpdateVehicleCamera(gCamera,
                        gRuntime.vehicles[size_t(slot)],gNativeVehicles[size_t(slot)],
                        vehicleInput,dt,gDtzArchive.nativeWorld());
                }
                if(!vehicleCamera&&firstPerson&&slot<0) {
                    UpdateFirstPersonCamera(gCamera,gRuntime,cameraFocus,
                        cameraHeading+(pspPedLookBehind?180.0f:0.0f),look,dt);
                } else if(!vehicleCamera&&!idleCamera) {
                    if(rageOrbit&&!remoteCamera&&!pspPedLookBehind) {
                        const bool followRoot=!gDtzArchive.isPsp()&&
                            gCamera.aimPlayerRootValid&&gRuntime.occupiedVehicle<0&&
                            !gMissionEnvironment.activeVcsCharacterAttachment(0);
                        const auto& pivot=followRoot?gCamera.aimPlayerRoot:cameraFocus;
                        gRageOrbit.update(gCamera,pivot,look,cameraHeading,
                            gRuntime.movementSpeed,dt,input.forward&&!input.left&&!input.right);
                    } else gRageOrbit.reset();
                    UpdateStoriesCamera(gCamera,cameraFocus,
                        cameraHeading,look,dt,gDtzArchive.nativeWorld(),
                        !(gRuntime.debugMovement==eDebugMovement::Noclip &&
                          gRuntime.occupiedVehicle<0),
                        !gDtzArchive.isPsp()&&!remoteCamera&&
                          gRuntime.occupiedVehicle<0&&
                          !gMissionEnvironment.activeVcsCharacterAttachment(0));
                }
            } else gCamera.vehicleCameraActive=false;
            if(!firstPerson||gRuntime.occupiedVehicle>=0)gCamera.firstPersonOnFoot=false;
            if(gCamera.firstPersonBodyVisible()&&!gCamera.manualAimActive)
                gCamera.fieldOfView=gRuntime.firstPersonFieldOfView;
            if(!remoteCamera)for(const auto& garage:gMissionEnvironment.garages) {
                if(garage.cameraFollowsPlayer||!GarageContainsPoint(garage,
                    {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ}))continue;
                const auto& b=garage.bounds;
                const float ax=b[3]-b[0],ay=b[4]-b[1],bx=b[5]-b[0],by=b[6]-b[1];
                const CVector center{b[0]+(ax+bx)*.5f,b[1]+(ay+by)*.5f,(b[2]+b[7])*.5f};
                gCamera.eye={center.x-bx*1.5f,center.y-by*1.5f,std::max(b[2],b[7])+1};
                gCamera.target=cameraFocus;gCamera.aimLocked=false;
                gCamera.vehicleCameraActive=false;
                gCamera.nativeFollowPedActive=false;gCamera.firstPersonOnFoot=false;break;
            }
            auto& scriptCamera=gMissionEnvironment.camera;
            if(scriptCamera.active||gRuntime.manualAimActive||gRuntime.freeAimActive)
                gCamera.nativeFollowPedActive=false;
            if((!remoteCamera||remoteFirstPerson)&&scriptCamera.active&&scriptCamera.positionSet&&scriptCamera.targetSet) {
                gCamera.vehicleCameraActive=false;
                if(scriptCamera.transitioning&&gMissionEnvironment.introMissionProtected&&
                   (!previousCameraValid||std::hypot(previousScriptEye.x-scriptCamera.x,
                       previousScriptEye.y-scriptCamera.y)>120.f)) {
                    scriptCamera.transitioning=false;
                    scriptCamera.transitionPending=false;
                }
                gCamera.initialized=true;
                ApplyScriptCamera(scriptCamera,gMissionEnvironment.gameMilliseconds,
                    previousCameraValid?previousScriptEye:gCamera.eye,
                    previousCameraValid?previousScriptTarget:gCamera.target,
                    gCamera.eye,gCamera.target);
                gCamera.aimLocked=false;
                const float dx=gCamera.target.x-gCamera.eye.x,dy=gCamera.target.y-gCamera.eye.y;
                const float horizontal=std::hypot(dx,dy);
                if(horizontal>.0001f)gCamera.yaw=std::atan2(dy,dx)*57.295779513f;
                gCamera.pitch=std::atan2(gCamera.target.z-gCamera.eye.z,horizontal)*57.295779513f;
            }
            gRuntime.vehicleEffectsFirstPerson=gCamera.vehicleCameraActive&&gCamera.vehicleMode==0;
            VcsIntoxication::advance(gMissionEnvironment);
            ApplyScriptViewEffects(gCamera,gMissionEnvironment);
            gPlayerCameraYaw = gCamera.yaw;
            gPlayerCameraPitch = gCamera.pitch;
            gCameraRefocusRequested = false;
            ApplyCameraShake(gCamera,gMissionEnvironment);
            const int cameraVehicle=gRuntime.occupiedVehicle;
            if(cameraVehicle>=0&&size_t(cameraVehicle)<gRuntime.vehicles.size()&&
                size_t(cameraVehicle)<gNativeVehicles.size()) {
                const auto& vehicle=gRuntime.vehicles[size_t(cameraVehicle)];
                UpdateStoriesSpeedCamera(gCamera,gMissionEnvironment,vehicle,
                    gNativeVehicles[size_t(cameraVehicle)],dt,
                    !scriptCamera.active&&!remoteCamera&&!gMissionEnvironment.cutscene.playing&&
                    !gMissionEnvironment.widescreen&&gCamera.vehicleCameraActive&&
                    gCamera.vehicleMode>=0&&gCamera.vehicleMode<=3,gDtzArchive.isPsp());
                ApplySpeedCamera(gCamera);
            } else ResetVehicleSpeedCamera(gCamera);
        }
    } else {
        gPlayerCameraLastTick = 0;
        gPlayerMotion = ePedMotion::Idle;
    }
    return true;
}
