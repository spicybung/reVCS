// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void ApplyDebugBrightness() {
    if (!DebugRender.enabled || !DebugRender.brightnessChanged || DebugRender.brightness == 256) return;
    const float level = std::clamp(DebugRender.brightness, 0, 700) / 256.f;
    stopStoriesShaderProgram();
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    if(pglActiveTexture)pglActiveTexture(GL_TEXTURE0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    const int passes = level > 2.f ? 2 : 1;
    const float scale = passes == 2 ? std::sqrt(level) : level;
    const float shade = scale > 1.f ? scale - 1.f : scale;
    glBlendFunc(GL_DST_COLOR, scale > 1.f ? GL_ONE : GL_ZERO);
    glColor4f(shade, shade, shade, 1.f);
    for (int pass = 0; pass < passes; ++pass) {
        glBegin(GL_TRIANGLE_STRIP);
        glVertex2f(-1.f, -1.f);
        glVertex2f(1.f, -1.f);
        glVertex2f(-1.f, 1.f);
        glVertex2f(1.f, 1.f);
        glEnd();
    }
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
}

static void renderVcsDearImGui(HDC dc,bool editorMapDrawn=false,bool editorMapUploadsDeferred=false) {
    const bool trails=!DebugRender.enabled||!DebugRender.trailsChanged||DebugRender.trails;
    const bool tracing=gFrameTraceCommandLine;
    if(gFrameStageTraceEnabled&&(!tracing||VcsDx::active()))gWorldGpuTimer.deactivate();
    gFrameStageTraceEnabled=tracing;
    VcsDx::traceTessellation11(tracing&&VcsDx::direct3D11());
    if (!gFrameStageTraceEnabled) gFrameTracePreviousValid = false;
    const bool probeDirectScene=VcsDx::direct3D11()&&gActive&&
        gPlayerCameraEnabled&&!gFrontendBootPending&&!gOpeningMovies.active()&&
        gOpenGlRenderMode==eOpenGlRenderMode::Stories;
    if(probeDirectScene)VcsDx::captureDirectSceneProbe(true,FrameTimeSeconds());
    if(!gFrontendBootPending&&
       gOpenGlRenderMode==eOpenGlRenderMode::Stories && gStoriesSky.isEnabled() &&
       (gActive||gMode==eMode::ArchiveFile||gMode==eMode::DtzArchive||
        gMode==eMode::ModelFile||gMode==eMode::WblFile))
        gStoriesSky.drawWeatherOverlay(true,
            true);
    if(!VcsDx::directGameplayRendering()&&(!VcsDx::direct3D11()||gActive)&&!gFrontendBootPending&&
       gOpenGlRenderMode==eOpenGlRenderMode::Stories && gStoriesConsoleProfile==2 &&
        gStoriesSky.isEnabled() && gStoriesSky.hasNativeTimecycle()) {
        const auto& sky=gStoriesSky.state();
        const bool useTrails=trails&&gDisplaySettings.trails;
        const auto effects=Ps2PostEffects(useTrails?sky.radiosityIntensity:0.0f,
            useTrails?sky.radiosityLimit:0.0f,sky.frameGlowIntensity,sky.frameGlowRadius,
            {sky.frameFilter.r,sky.frameFilter.g,sky.frameFilter.b},true);
#ifdef REVCS_ENABLE_DIRECTX
        if(VcsDx::active())VcsDx::drawPs2PostEffects(effects);
        else
#endif
        {
            stopStoriesShaderProgram();
            gPs2PostEffects.draw(effects,wglGetCurrentContext(),getOpenGlProcAddress);
        }
    }
    drawVcsUnderwaterScene();
    const double ps2CaptureStarted=FrameTimeSeconds();
    captureVcsPs2Environment();
    gPs2EnvironmentCaptureMilliseconds=(FrameTimeSeconds()-ps2CaptureStarted)*1000.0;
    static HGLRC blurContext=nullptr;
    static CFrameBlur speedBlur;
    const HGLRC currentContext=wglGetCurrentContext();
    if(blurContext!=currentContext) {speedBlur={};blurContext=currentContext;}
    if(currentContext||VcsDx::active()) {
        const bool speedCamera=DebugGraphics.motionBlur&&trails&&gActive&&!gRuntime.paused&&!gRuntime.pauseMenu&&
            !gCutsceneActive&&!gMissionEnvironment.cutscene.playing&&
            !gMissionEnvironment.widescreen&&!gMissionEnvironment.camera.active&&
            gCamera.vehicleCameraActive&&gCamera.vehicleMode>=0&&
            gCamera.vehicleMode<=3&&gRuntime.occupiedVehicle>=0;
        const unsigned opacity=speedCamera?gCamera.speedEffects.historyOpacity:0;
        if(opacity&&currentContext)stopStoriesShaderProgram();
#ifdef REVCS_ENABLE_DIRECTX
        if(VcsDx::active())VcsDx::drawFrameBlur(opacity);
        else
#endif
        {
            GLint viewport[4]{};
            if(opacity) {
                if(pglActiveTexture)pglActiveTexture(GL_TEXTURE0);
                glGetIntegerv(GL_VIEWPORT,viewport);
            }
            speedBlur.draw(viewport[2],viewport[3],opacity,viewport[0],viewport[1]);
        }
    }
    if(probeDirectScene)VcsDx::captureDirectSceneProbe(false,FrameTimeSeconds());
    ApplyDebugBrightness();
    CaptureGalleryPhoto(dc);
    if (!gDearImGuiReady) {
    
        presentVcsViewport(dc);
        return;
    }
    applyVcsDearImGuiColors();
    ImGui_ImplOpenGL2_NewFrame();
    ImGui_ImplWin32_NewFrame();
    if(gController.mode!=eControllerMode::Current) {
        auto& io=ImGui::GetIO();io.BackendFlags|=ImGuiBackendFlags_HasGamepad;
        const auto& pad=gController.state;
        const bool menu=gFrontend||gFrontendBootPending||
            gRuntime.pauseMenu||gDebugMenuOpen||
            !gActive;
        const auto nav=[&](ImGuiKey key,bool pressed){io.AddKeyEvent(key,menu&&pressed);};
        nav(ImGuiKey_GamepadFaceDown,!gOpeningInput.blocksMenu()&&pad.down(16));
        nav(ImGuiKey_GamepadFaceRight,!gOpeningInput.blocksMenu()&&pad.down(17));
        nav(ImGuiKey_GamepadFaceLeft,pad.down(14));
        nav(ImGuiKey_GamepadFaceUp,pad.down(15));
        nav(ImGuiKey_GamepadRStickLeft,pad.pad[2]<-60);
        nav(ImGuiKey_GamepadRStickRight,pad.pad[2]>60);
        nav(ImGuiKey_GamepadRStickUp,pad.pad[3]<-60);
        nav(ImGuiKey_GamepadRStickDown,pad.pad[3]>60);
        nav(ImGuiKey_GamepadL1,pad.down(4));nav(ImGuiKey_GamepadR1,pad.down(6));
        nav(ImGuiKey_GamepadDpadUp,pad.down(8)||pad.pad[1]<-60);
        nav(ImGuiKey_GamepadDpadDown,pad.down(9)||pad.pad[1]>60);
        nav(ImGuiKey_GamepadDpadLeft,pad.down(10)||pad.pad[0]<-60);
        nav(ImGuiKey_GamepadDpadRight,pad.down(11)||pad.pad[0]>60);
    }
    const bool menuPopupWasOpen=ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId);
    ImGui::NewFrame();
    const bool manualOnTop = !gDebugMenuOpen&&gManual.isOpen();
    if (manualOnTop) ImGui::GetForegroundDrawList()->PushClipRect(ImVec2(0, 0), ImVec2(0, 0), true);
    if(!gDebugMenuOpen)DrawGallery();
    const float gameTop = 0.0f;
    ImGui::GetForegroundDrawList()->PushClipRect(
        ImVec2(0, gameTop), ImGui::GetIO().DisplaySize, true);
    if (gCutsceneActive||gOpeningMovies.active()) {
        const ImVec2 screen=ImGui::GetIO().DisplaySize;
        const CVideoFrame emptyFrame;
        const auto* opening=gOpeningMovies.current();
        const auto* movie=gOpeningMovies.active()?opening:&gCutsceneVideo;
        const auto& frame=movie?movie->videoFrame():emptyFrame;
        const bool frameValid=frame.width>0&&frame.height>0&&
            frame.bgra.size()>=size_t(frame.width)*size_t(frame.height)*4u;
        // # Upload only when the decoder supplies a different frame. Re-uploading the same 720x480 frame each UI tick introduced needless GPU stalls.
        static const CMediaFile* uploadedMovie=nullptr;
        static std::wstring uploadedMoviePath;
        static int64_t uploadedTimestamp=0;
        static uint32_t uploadedWidth=0,uploadedHeight=0;
        const std::wstring moviePath=movie?movie->sourcePath():std::wstring{};
        if(frameValid&&(!gCutsceneTexture||uploadedMovie!=movie||
           uploadedMoviePath!=moviePath||uploadedTimestamp!=frame.timestamp100ns||
           uploadedWidth!=frame.width||uploadedHeight!=frame.height)) {
            const bool newTexture=!gCutsceneTexture;
            if(newTexture)glGenTextures(1,&gCutsceneTexture);
            glBindTexture(GL_TEXTURE_2D,gCutsceneTexture);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glPixelStorei(GL_UNPACK_ALIGNMENT,1);
            if(newTexture||uploadedWidth!=frame.width||uploadedHeight!=frame.height||
               uploadedMovie!=movie||uploadedMoviePath!=moviePath) {
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,GLsizei(frame.width),GLsizei(frame.height),
                    0,0x80E1u,GL_UNSIGNED_BYTE,frame.bgra.data());
            } else {
                glTexSubImage2D(GL_TEXTURE_2D,0,0,0,GLsizei(frame.width),GLsizei(frame.height),
                    0x80E1u,GL_UNSIGNED_BYTE,frame.bgra.data());
            }
            glBindTexture(GL_TEXTURE_2D,0);
            uploadedMovie=movie;
            uploadedMoviePath=moviePath;
            uploadedTimestamp=frame.timestamp100ns;
            uploadedWidth=frame.width;
            uploadedHeight=frame.height;
        }
        ImDrawList* overlay=ImGui::GetBackgroundDrawList();
        overlay->PushClipRect(ImVec2(0,gameTop),screen,true);
        overlay->AddRectFilled(ImVec2(0,gameTop),screen,IM_COL32(0,0,0,255));
        if(gCutsceneTexture&&frameValid) {
            const float availableHeight=std::max(1.0f,screen.y-gameTop);
            if(gOpeningMovies.active()) {
                const auto view=FitView(int(screen.x),int(availableHeight),
                    gDisplaySettings.aspectRatio);
                const auto presentation=OpeningMoviePresentation(float(view.width),float(view.height),
                    gOpeningMovies.currentDisplayAspect(float(frame.width)/float(frame.height)));
                const auto& background=presentation.background;
                const auto& foreground=presentation.foreground;
                if(presentation.margins)overlay->AddImage(static_cast<ImTextureID>(gCutsceneTexture),
                    ImVec2(float(view.x),gameTop+float(view.y)),
                    ImVec2(float(view.x+view.width),gameTop+float(view.y+view.height)),
                    ImVec2(background.left,background.top),ImVec2(background.right,background.bottom),
                    IM_COL32(56,56,56,255));
                overlay->AddImage(static_cast<ImTextureID>(gCutsceneTexture),
                    ImVec2(float(view.x)+foreground.left*view.width,
                        gameTop+float(view.y)+foreground.top*view.height),
                    ImVec2(float(view.x)+foreground.right*view.width,
                        gameTop+float(view.y)+foreground.bottom*view.height));
            } else {
                const float scale=std::min(screen.x/float(frame.width),availableHeight/float(frame.height));
                const ImVec2 size(float(frame.width)*scale,float(frame.height)*scale);
                const ImVec2 corner((screen.x-size.x)*.5f,gameTop+(availableHeight-size.y)*.5f);
                overlay->AddImage(static_cast<ImTextureID>(gCutsceneTexture),corner,
                    ImVec2(corner.x+size.x,corner.y+size.y));
            }
        }
        overlay->AddText(ImVec2(18,gameTop+18),IM_COL32(255,255,255,255),
            gOpeningMovies.active()?"Enter / Space / Esc / Start / Cross / Circle: skip movie":
                "Enter / Space / Esc: skip cutscene");
        overlay->PopClipRect();
    } else if (gCutsceneTexture) {
        glDeleteTextures(1,&gCutsceneTexture);
        gCutsceneTexture=0;
    }
    if(!gDebugMenuOpen&&gActive&&gRuntime.weaponBuybackAvailable&&gRuntime.health>0) {
        auto& runtime=gRuntime;
        const auto& position=runtime.weaponBuybackPosition;
        const float distance=std::hypot(gPlayerWorldX-position.x,gPlayerWorldY-position.y,gPlayerWorldZ-position.z);
        if(distance>30.0f) {
            runtime.weaponBuybackAvailable=false;
            runtime.confiscatedWeapons.clear();
        } else if(distance<4.0f) {
            ImGui::SetNextWindowPos(ImVec2(20,100),ImGuiCond_Always);
            if(ImGui::Begin("Weapon bribe",nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoCollapse)) {
                ImGui::BeginDisabled(runtime.money<2000||!runtime.playerControl||runtime.paused);
                if(ImGui::Button("Buy back weapons - $2000")) {
                    runtime.playerPosition={gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
                    if(runtime.buyBackWeapons()) {
                        gMissionEnvironment.money=runtime.money;
                        CaptureMissionWeapons(runtime,gMissionEnvironment);
                    }
                }
                ImGui::EndDisabled();
            }
            ImGui::End();
        }
    }
    if (!gDebugMenuOpen) DrawSaveSlots();
    const bool authoredMenu = !gDebugMenuOpen&&DrawRetailFrontend(gameTop);
    if (!gDebugMenuOpen&&(!authoredMenu || gRetailMainOverlay)) {
        DrawHostGameMenu();
        if(gRetailMainOverlay&&(!gGameMenu.open()||
            gGameMenu.page()==CGameMenu::Page::Main)) {
            gGameMenu.close();gRetailMainOverlay=false;
            ResetFrontendKeyboard();
        }
    }
    else if(!gDebugMenuOpen&&gActive&&gRuntime.pauseMenu&&!gFrontend&&
        gRetailFrontend.activePage!="MAP_PAGE"&&!IsVcsSettingsPage(gRetailFrontend.activePage)) {
        ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x-12,gameTop+12),ImGuiCond_Always,ImVec2(1,0));
        ImGui::SetNextWindowSizeConstraints(ImVec2(0,0),ImVec2(std::max(160.0f,ImGui::GetIO().DisplaySize.x-24),ImGui::GetIO().DisplaySize.y-24));
        if(ImGui::Begin("Game options",nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoFocusOnAppearing)) {
            int aspect=int(gDisplaySettings.aspectRatio);
            ImGui::SetNextItemWidth(170);
            if(ImGui::Combo("Aspect ratio",&aspect,AspectRatioNames,5)) {
                gDisplaySettings.aspectRatio=eAspectRatio(aspect);
                std::string error;
                if(!gDisplaySettings.save(UserFilesDirectory(gMissionVm.vcs),error))gStatus=error;
            }
            if(drawVcsAdvancedGraphicsOptions()) {
                std::string error;
                if(!gDisplaySettings.save(UserFilesDirectory(gMissionVm.vcs),error))gStatus=error;
            }
            if(!gFrontend&&ImGui::Button(UiUtf8Id("Resume").c_str()))WindowsMenuServices().resume();
            if (ImGui::Button("Save Game")) OpenSaveMenu(eSaveMenuMode::Save);
            if (ImGui::Button("Load Game")) OpenSaveMenu(eSaveMenuMode::Load);
            if (ImGui::Button("Delete Game")) OpenSaveMenu(eSaveMenuMode::Delete);
            if(ImGui::Button(UiUtf8Id("Gallery").c_str()))OpenGallery();
        }
        ImGui::End();
    }
    if(!gDebugMenuOpen&&gGameMenu.open()&&!menuPopupWasOpen&&!ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId)&&ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight,false))
        gGameMenu.back(WindowsMenuServices());
    {
    const auto displaySize=ImGui::GetIO().DisplaySize;
    auto gameRectangle=GameView(int(displaySize.x),int(displaySize.y));
    if(authoredMenu&&gRuntime.pauseMenu) {
        const float scale=std::min(displaySize.x/480.0f,std::max(1.0f,displaySize.y-gameTop)/272.0f);
        gameRectangle.width=std::max(1,int(std::lround(480.0f*scale)));
        gameRectangle.height=std::max(1,int(std::lround(272.0f*scale)));
        gameRectangle.x=int((displaySize.x-gameRectangle.width)*.5f);
        gameRectangle.y=int(gameTop+(displaySize.y-gameTop-gameRectangle.height)*.5f);
    }
    drawVcsEmpireBoard(gameRectangle);
    CImGuiViewport hudViewport(gameRectangle);
    const float gameTop=0;
    if(gActive)gWorldNames.update(gDtzArchive.unpackedBytes(),gDtzArchive.nativeWorld().zones,
        gMissionGxt,gRuntime,gMissionEnvironment,
        {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gMissionVm.vcs);
    if(gActive&&gMissionEnvironment.widescreen&&!gDebugMenuOpen&&!gRuntime.pauseMenu) {
        const auto size=ImGui::GetIO().DisplaySize;const float bar=(size.y-gameTop)*0.12f;
        auto* draw=ImGui::GetBackgroundDrawList();
        draw->AddRectFilled(ImVec2(0,gameTop),ImVec2(size.x,gameTop+bar),IM_COL32(0,0,0,255));
        draw->AddRectFilled(ImVec2(0,size.y-bar),size,IM_COL32(0,0,0,255));
    }
    CPcHelpBindings helpBindings;
    helpBindings.keyboard=gController.mode==eControllerMode::Current;
    helpBindings.driving=gRuntime.occupiedVehicle>=0||gMissionEnvironment.remoteVehicle>=0||
        gMissionEnvironment.remoteControl.vehicle>=0;
    helpBindings.motorcycle=ControlledVehicleIsMotorcycle(gRuntime);
    helpBindings.keys=gController.pcKeys;
    const bool showHud=!DebugRender.enabled||DebugRender.hud;
    if(gActive&&!gGameStart.pending()&&(gRuntime.pauseMenu?gRuntime.pauseMap:showHud)) revcsDrawHud(gRuntime,gDtzArchive.nativeWorld().paths,
        gNativePedestrians,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,
        gPlayerCameraYaw,gDtzArchive.gameVariant()==eDtzGameVariant::Vcs,
        gDebugMenuOpen,gCutsceneActive||gOpeningMovies.active(),&gHudAssets,&gMissionEnvironment,&gCamera,gameTop,
        gMissionEnvironment.invertedMap,
        {},&helpBindings,gMissionProgram.activeMission(),gDtzArchive.isPsp(),
        gDisplaySettings.weaponIconColor,false);
    {
        const float opacity=gRuntime.pauseMenu?1.0f:std::min(gRuntime.missionHudCameraFade.current,
            MissionHudFadeOpacity(gRuntime.extendedAndSaFeatures,false,gActive,
                gMissionEnvironment.fadeAlpha,eHudFadeDirection::AgainstScreenOverlay));
        CHudFadeVertices fade(ImGui::GetForegroundDrawList(),opacity);
        if(showHud&&gActive&&!gRuntime.pauseMenu&&!gOpeningMovies.active())gWorldNames.draw(ImGui::GetForegroundDrawList(),&gHudAssets,
            gRuntime,gMissionEnvironment,gMissionVm.vcs);
    }
    if(gActive&&!gRuntime.entryError.empty() &&
        gRuntime.elapsed < gRuntime.entryErrorUntil) {
        const auto size=ImGui::GetIO().DisplaySize;
        const float width=std::min(size.x-32.0f,680.0f);
        const auto text=ImGui::CalcTextSize(gRuntime.entryError.c_str(),nullptr,false,width);
        const ImVec2 location((size.x-text.x)*0.5f,size.y*0.78f);
        auto* draw=ImGui::GetForegroundDrawList();
        draw->AddText(ImVec2(location.x+1,location.y+1),IM_COL32_BLACK,gRuntime.entryError.c_str());
        draw->AddText(location,IM_COL32(255,190,190,255),gRuntime.entryError.c_str());
    }
    if(gActive&&!gRuntime.pauseMenu&&gRuntime.entryFade>0) {
        const auto size=ImGui::GetIO().DisplaySize;
        ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0,gameTop),size,
            IM_COL32(0,0,0,int(std::clamp(gRuntime.entryFade,0.0f,1.0f)*255)));
    }
    if(gActive&&!gDebugMenuOpen&&!gRuntime.pauseMenu) {
        const auto size=ImGui::GetIO().DisplaySize;
        auto* draw=ImGui::GetBackgroundDrawList();const auto& world=gMissionEnvironment;
        const uint8_t screenAlpha = uint8_t(std::clamp(world.fadeAlpha,0.0f,1.0f)*255);
        const std::array<uint8_t,3> screenColor{uint8_t(world.fadingColor[0]),
            uint8_t(world.fadingColor[1]),uint8_t(world.fadingColor[2])};
        const auto screenFade = PspFrontendActive() ?
            gPspMenuSettings.screenFade(screenColor,screenAlpha) :
            std::array<uint8_t,4>{screenColor[0],screenColor[1],screenColor[2],screenAlpha};
        if(screenFade[3])draw->AddRectFilled(ImVec2(0,gameTop),size,
            IM_COL32(screenFade[0],screenFade[1],screenFade[2],screenFade[3]));
    }
    }
    ImGui::GetForegroundDrawList()->PopClipRect();
    if (gActive && !gDebugMenuOpen &&
        (gMissionVm.state == eMissionState::Unsupported ||
         gMissionVm.state == eMissionState::Fault))
        drawVcsScriptFailure(gMissionVm.diagnostic);
    if (manualOnTop) ImGui::GetForegroundDrawList()->PopClipRect();
    if(!gDebugMenuOpen)DrawManual();
    DrawDebugMenu();
    ImGui::Render();
    ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());

    if (presentVcsViewport(dc) && tracing && gOpeningMovies.current() &&
        !gOpeningMovies.current()->videoFrame().bgra.empty()) {
        const auto role = gOpeningMovies.currentMovie()->role;
        if (role == eOpeningMovieRole::Sting && gStingMs < 0) gStingMs = LaunchMilliseconds();
        if (role == eOpeningMovieRole::GameIntro && gIntroMs < 0) gIntroMs = LaunchMilliseconds();
    }
}
