// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void SetWindowMode(HWND hwnd, bool fullScreen) {
    static RECT bordered{};
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) return;

    CCameraInput unused{};
    ReadPcAimMouse(gPreview, false, unused);
    if (IsZoomed(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    RECT bounds = monitor.rcMonitor;
    if (fullScreen) {
        if (!gFullScreenWindow) GetWindowRect(hwnd, &bordered);
    } else {
        // # Keep the title bar on screen if the desktop size changed.
        const RECT& work = monitor.rcWork;
        const LONG width = work.right - work.left;
        const LONG height = work.bottom - work.top;
        if (IsRectEmpty(&bordered)) {
            const LONG w = std::min(1180L, width * 9 / 10);
            const LONG h = std::min(760L, height * 9 / 10);
            const LONG x = work.left + (width - w) / 2;
            const LONG y = work.top + (height - h) / 2;
            bordered = {x, y, x + w, y + h};
        }
        const LONG w = std::min(width, bordered.right - bordered.left);
        const LONG h = std::min(height, bordered.bottom - bordered.top);
        const LONG x = std::clamp(bordered.left, work.left, work.right - w);
        const LONG y = std::clamp(bordered.top, work.top, work.bottom - h);
        bounds = {x, y, x + w, y + h};
    }

    const LONG_PTR previous = GetWindowLongPtrW(hwnd, GWL_STYLE);
    const DWORD style = fullScreen ? FullScreenStyle : (WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN);
    SetLastError(0);
    if (!SetWindowLongPtrW(hwnd, GWL_STYLE, style | (previous & WS_VISIBLE)) && GetLastError()) return;
    if (!SetWindowPos(hwnd, nullptr, bounds.left, bounds.top, bounds.right - bounds.left,
                      bounds.bottom - bounds.top, SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE)) {
        SetWindowLongPtrW(hwnd, GWL_STYLE, previous);
        return;
    }
    gFullScreenWindow = fullScreen;
    if (!fullScreen) ApplyWindowColour();
    gViewportSwapConfigurationDirty = true;
    refreshModeUi();
}

static LRESULT CALLBACK mainProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (gActive && !gDebugMenuOpen &&
        ((msg == WM_SYSCOMMAND && (wParam & 0xFFF0) == SC_KEYMENU) ||
         ((msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP) && wParam == VK_MENU))) return 0;

    try {
    switch (msg) {
    case WM_CREATE: {
        WNDCLASSW previewClass = {};
        previewClass.lpfnWndProc = previewProc;
        previewClass.hInstance = gInstance;
        previewClass.lpszClassName = L"reVCSGameView";
        previewClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        previewClass.style = CS_OWNDC | CS_DBLCLKS;
        RegisterClassW(&previewClass);
        gPreview = CreateWindowExW(
            0,
            previewClass.lpszClassName,
            nullptr,
            WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
            0, 0, 100, 100,
            hwnd,
            reinterpret_cast<HMENU>(ID_PREVIEW),
            gInstance,
            nullptr);
        if(!gPreview)return -1;
        layoutChildren(hwnd);
        gStoriesSkyLastTick=FrameTimeSeconds();
        SetTimer(hwnd,2,33,nullptr);
        return 0;
    }
    case kToggleWindowMode:
        if (!IsIconic(hwnd)) SetWindowMode(hwnd, !gFullScreenWindow);
        return 0;
    case WM_DISPLAYCHANGE:
        if (gFullScreenWindow && !IsIconic(hwnd)) SetWindowMode(hwnd, true);
        gViewportSwapConfigurationDirty=true;
        if(gPreview)InvalidateRect(gPreview,nullptr,FALSE);
        return 0;
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED && gRenderPieWindow && IsWindow(gRenderPieWindow))
            ShowWindow(gRenderPieWindow, SW_HIDE);
        if (wParam != SIZE_MINIMIZED) {
            layoutChildren(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_ERASEBKGND: {
        RECT client{};
        GetClientRect(hwnd, &client);
        HBRUSH brush = CreateSolidBrush(FrameBackgroundColor());
        FillRect(reinterpret_cast<HDC>(wParam), &client, brush);
        DeleteObject(brush);
        return 1;
    }

    case WM_TIMER:
        if (gSaveSlotsOpen) return 0;
        if (wParam == 2) {
            if (IsIconic(hwnd)) { gStoriesSkyLastTick = 0; return 0; }
            const double now = FrameTimeSeconds();
            if (gViewportFrameClockActive && now - gViewportPumpLastTime < 0.03) return 0;
            updateVcsSkyFrame(now);
            if (gStoriesSky.isEnabled()) InvalidateRect(gPreview, nullptr, FALSE);
            return 0;
        }
        break;

    case WM_DWMCOLORIZATIONCOLORCHANGED:
    case WM_THEMECHANGED:
    case WM_SETTINGCHANGE:
        ApplyWindowColour();
        return 0;

    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) {
            gVehicleKeyPressed=false;
            gVehicleButton.suspend();
            SuspendWeaponKeys();
            gRuntime.vehicleEntryInput={};
            if(gActive) {
                ClearGameTarget(gRuntime);
                gTargetHeld=false;gCamera.aimLocked=false;
            }
            if (gRenderPieWindow && IsWindow(gRenderPieWindow)) ShowWindow(gRenderPieWindow, SW_HIDE);
        } else {
            ApplyWindowColour();
        }
        break;

    case WM_COMMAND: {
        const UINT commandId = LOWORD(wParam);
        switch (commandId) {
        case ID_VIEW_PLAY_TEST: {
            // # Only load the world when starting or loading a game.
            if(lParam>=4&&lParam<=12) {
                gGameStartQueued=false;
                if(gLoading)break;
                if(!gFrontendBootPending&&!gFrontend&&
                    !(gActive&&gGameMode&&gRuntime.pauseMenu))break;
                if(gActive)cancelVcsGameSounds();
                const int requestedSlot=int(lParam)-4;
                const auto requestedFile = std::exchange(gPendingSaveFile, std::filesystem::path{});
                if(requestedSlot)gGameStart.loadGame();
                else gGameStart.newGame();
                gFrontendBootPending=false;
                gFrontend=false;
                gRuntime.pauseMenu=false;
                gGameMode=true;
                gGameMenu.close();
                gRetailMainOverlay=false;
                gRetailFrontendWasOpen=false;
                prepareStoriesWorld();
                if(startVcsPlayTest()) {
                    const bool restored=requestedSlot==0||GameSaveSlot(requestedSlot, true, requestedFile);
                    if(restored) {
                        gGameStartError.clear();
                        gGameStartStage=nullptr;
                        gRuntime.paused=false;
                        gRuntime.pauseMenu=false;
                        gFrontend=false;
                        gSaveSlotsOpen=false;
                        setStatus(widen(gStatus));
                    } else {
                        gGameStart.cancel();
                        gStatus="Could not load saved game: "+gSaveStatus;
                        RecordGameStartFailure("Loading the saved game");
                        gFrontend=true;
                        gRuntime.paused=true;
                        gRuntime.pauseMenu=true;
                        gRetailFrontendWasOpen=false;
                        setStatus(widen(gStatus));
                    }
                } else {
                    // # Keep the menu interactive when game-data loading fails.
                    if(gGameStartError.empty())RecordGameStartFailure();
                    gGameStart.cancel();
                    gFrontendBootPending=true;
                    gFrontend=true;
                    gRuntime.paused=true;
                    gRuntime.pauseMenu=true;
                    setStatus(widen(gStatus));
                }
                InvalidateRect(gPreview,nullptr,FALSE);
                break;
            }
            if (lParam == 3) {
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
                return 0;
            }
            if (lParam != 2) return 0;
            cancelVcsGameSounds();
            cancelVcsRadioLoad();
            gRadioPlayer->close();
            gCutsceneAudio.close();
            gCutsceneVideo.close();
            if (!StartupFiles.valid()) gOpeningMovies.stop();
            gCutscenePending.clear();
            gCutsceneActive=false;
            gNativeCutscene.clear();
            gScmCutsceneAnimationActive=false;
            gMissionEnvironment.cutscene.playing=false;
            gMissionProgram.stop();
            gMissionVm.stop();
            gActive=false;gWorldLevel=0;
            gPlayerCameraEnabled=false;
            gRestartIntro=false;
            gGameMode=false;
            gGameStart.cancel();
            gGameStartQueued=false;
            gGameStartError.clear();
            gGameStartStage=nullptr;
            gFrontend=false;
            gFrontendBootPending=false;
            gGameMode = true;
            gFrontendBootPending=true;
            gFrontendAssetsReady=false;
            gWaitForInputRelease=true;
            gMenuInputEnabledAt=GetTickCount64()+300ull;
            gMissionVm.vcs = true;
            gRuntime.paused=true;
            gRuntime.pauseMenu=false;
            if (!StartupFiles.valid()) {
                gRetailAssets=DiscoverRetailAssets(gDtzArchive.sourcePath(),{},{});
                if (!gDisableStartupIntro) startVcsOpeningMovies();
                BeginMenuLoading();
                if (!gOpeningMovies.active()) finishVcsOpeningMovies();
            }
            gGameMenu.close();
            gRetailFrontendWasOpen=false;
            setStatus(widen(gStatus));
            InvalidateRect(gPreview, nullptr, FALSE);
            break;
        }
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        stopVcsFrameClock();
        gWaitingForMenu = false;
        gOpeningMovies.stop();
        StartupFiles = {};
        if(MenuArtwork.valid())MenuArtwork.wait();
        if(WorldFiles.valid())WorldFiles.wait();
        KillTimer(hwnd, 2);
        destroyOpenGlPreview();
        if (gPaneBackgroundBrush) {
            DeleteObject(gPaneBackgroundBrush);
            gPaneBackgroundBrush = nullptr;
        }
        if (gMenuBackgroundBrush) {
            DeleteObject(gMenuBackgroundBrush);
            gMenuBackgroundBrush = nullptr;
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
    } catch (const std::bad_alloc&) {
        FatalMemoryError();
    } catch (const std::exception& exception) {
        MessageBoxW(hwnd, widen(exception.what()).c_str(), L"reVCS", MB_OK | MB_ICONERROR);
        return 0;
    } catch (...) {
        MessageBoxW(hwnd, L"Could not process the window message.", L"reVCS", MB_OK | MB_ICONERROR);
        return 0;
    }
}
