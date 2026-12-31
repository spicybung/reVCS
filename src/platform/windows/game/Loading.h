// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void writeVcsPlayTestError(const char* message) noexcept {
    wchar_t reportPath[MAX_PATH]{};
    if(GetModuleFileNameW(nullptr,reportPath,MAX_PATH)) {
        wchar_t* name=wcsrchr(reportPath,L'\\');
        if(name&&size_t(name-reportPath)+32<MAX_PATH) {
            wcscpy_s(name+1,MAX_PATH-size_t(name+1-reportPath),L"PlayTestError.txt");
            FILE* report=nullptr;
            if(_wfopen_s(&report,reportPath,L"wb")==0&&report) {fputs(message,report);fclose(report);}
        }
    }
}

static void RecordGameStartFailure(const char* stage=nullptr) noexcept {
    try {
        if(gStatus.empty())gStatus="The game could not start.";
        gGameStartError="Could not start the game.\n"+gStatus;
        if(stage)gGameStartStage=stage;
        if(!gGameStartStage)
            gGameStartStage=gCrashStage.load(std::memory_order_relaxed);
        std::ostringstream report;
        report<<"reVCS could not start the game."
            <<"\nStage: "<<gGameStartStage<<"\nReason: "<<gStatus
            <<"\nGame file: "<<narrow(gDtzArchive.sourcePath())<<'\n';
        const std::string text=report.str();
        writeVcsPlayTestError(text.c_str());
        const auto directory=UserFilesDirectory(true);
        if(!directory.empty()) {
            std::ofstream output(directory/L"PlayTestError.txt",std::ios::binary);
            if(output)output<<text;
        }
    } catch(...) {
        writeVcsPlayTestError(gStatus.c_str());
    }
}

class CLoadingScreen {
    struct FrameBuffer {
        HDC dc=nullptr;
        HBITMAP bitmap=nullptr;
        HGDIOBJ previousBitmap=nullptr;
        int width=0,height=0;
        bool complete=false;

        FrameBuffer()=default;
        FrameBuffer(const FrameBuffer&)=delete;
        FrameBuffer& operator=(const FrameBuffer&)=delete;

        ~FrameBuffer() {
            if(dc&&previousBitmap)SelectObject(dc,previousBitmap);
            if(bitmap)DeleteObject(bitmap);
            if(dc)DeleteDC(dc);
        }

        bool create(HDC target,int newWidth,int newHeight) {
            if(newWidth<=0||newHeight<=0)return false;
            dc=CreateCompatibleDC(target);
            if(!dc)return false;
            bitmap=CreateCompatibleBitmap(target,newWidth,newHeight);
            if(!bitmap)return false;
            previousBitmap=SelectObject(dc,bitmap);
            if(!previousBitmap||previousBitmap==HGDI_ERROR) {
                previousBitmap=nullptr;
                return false;
            }
            width=newWidth;
            height=newHeight;
            return true;
        }

        void swap(FrameBuffer& other) {
            std::swap(dc,other.dc);
            std::swap(bitmap,other.bitmap);
            std::swap(previousBitmap,other.previousBitmap);
            std::swap(width,other.width);
            std::swap(height,other.height);
            std::swap(complete,other.complete);
        }

        bool present(HDC target,int targetWidth,int targetHeight) const {
            if(!complete)return false;
            if(width==targetWidth&&height==targetHeight)
                return BitBlt(target,0,0,width,height,dc,0,0,SRCCOPY)!=FALSE;
            SetStretchBltMode(target,COLORONCOLOR);
            return StretchBlt(target,0,0,targetWidth,targetHeight,dc,0,0,width,height,SRCCOPY)!=FALSE;
        }
    };

    struct RetailState {
        CLoadingSequence sequence;
        std::vector<VcsLoadingScreen> screens;
        std::vector<size_t> selection;
        std::vector<uint8_t> dib;
        FrameBuffer frame;
        size_t dibScreen=SIZE_MAX;
        std::wstring stage=L"Loading game data";
        unsigned phase=0;
        unsigned chapter=1;
        bool chapterKnown=false;
        bool complete=false;
        bool framePending=true;

        size_t screenIndex() const {
            return sequence.index()<selection.size()?selection[sequence.index()]:SIZE_MAX;
        }

        void begin() {
            selection=LoadingScreenSelection(screens,true,1);
            if(!selection.empty()&&VcsLoadingArtworkOrder(screens[selection.front()].name).second==0)
                selection.resize(1);
            else selection.clear();
            sequence.begin(selection.size());
        }

        void setChapter(unsigned value) {
            value=value>=1&&value<=3?value:1;
            if(chapterKnown&&value==chapter)return;
            const size_t previousScreen=screenIndex();
            chapter=value;
            chapterKnown=true;
            selection=LoadingScreenSelection(screens,true,chapter);
            const auto retained=std::find(selection.begin(),selection.end(),previousScreen);
            const bool preserve=retained!=selection.end();
            const size_t selected=preserve?size_t(retained-selection.begin()):0;
            sequence.reselect(selection.size(),selected,preserve);
            if(!preserve)framePending=true;
        }

        void refreshChapter() {
            if(phase>=6&&sequence.workFinished()) {
                const auto& globals=gMissionProgram.active()?
                    gMissionProgram.persistentSaveGlobals():gMissionVm.globals;
                setChapter(ReadVcsLoadingChapter(gGameScm.rawBytes(),globals).value_or(1));
            }
        }
    };
    HWND panel=nullptr,progress=nullptr,label=nullptr;
    bool retail=false;
    unsigned currentPhase=0;
    std::shared_ptr<RetailState> retailState;

    static bool fitPanel(HWND window) {
        RECT bounds{};
        if(!gPreview||!GetClientRect(gPreview,&bounds))return false;
        const int top=gDearImGuiReady?int(ImGui::GetFrameHeight()):26;
        const int width=int(std::max(1L,bounds.right));
        const int height=int(std::max(1L,bounds.bottom-top));
        RECT current{};
        if(!GetWindowRect(window,&current))return false;
        MapWindowPoints(nullptr,gPreview,reinterpret_cast<POINT*>(&current),2);
        if(current.left==0&&current.top==top&&current.right==width&&current.bottom==top+height)
            return false;
        return SetWindowPos(window,nullptr,0,top,width,height,
            SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOCOPYBITS)!=FALSE;
    }

    static void finishPanel(HWND window) {
        DestroyWindow(window);
        if(gPreview&&IsWindow(gPreview)) {
            InvalidateRect(gPreview,nullptr,FALSE);
            UpdateWindow(gPreview);
        }
    }

    static bool drawFrame(RetailState& loading,HDC target,const RECT& bounds) {
        const int width=int(bounds.right),height=int(bounds.bottom);
        if(width<=0||height<=0)return false;
        if(!loading.framePending&&loading.frame.complete&&
            loading.frame.width==width&&loading.frame.height==height)
            return loading.frame.present(target,width,height);
        const auto preservePreviousFrame=[&]() {
            loading.frame.present(target,width,height);
            return false;
        };
        const size_t screenIndex=loading.screenIndex();
        const VcsLoadingScreen* screen=screenIndex<loading.screens.size()?&loading.screens[screenIndex]:nullptr;
        if(screen&&loading.dibScreen!=screenIndex) {
            try {
                loading.dib=screen->image.rgba;
            } catch(const std::bad_alloc&) {
                return preservePreviousFrame();
            }
            for(size_t pixel=0;pixel+3<loading.dib.size();pixel+=4)
                std::swap(loading.dib[pixel],loading.dib[pixel+2]);
            loading.dibScreen=screenIndex;
        }

        FrameBuffer nextFrame;
        if(!nextFrame.create(target,width,height))return preservePreviousFrame();
        HDC dc=nextFrame.dc;
        if(!FillRect(dc,&bounds,reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH))))
            return preservePreviousFrame();
        if(screen) {
            const auto& image=screen->image;
            BITMAPINFO bitmap{};bitmap.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            bitmap.bmiHeader.biWidth=image.width;bitmap.bmiHeader.biHeight=-image.height;
            bitmap.bmiHeader.biPlanes=1;bitmap.bmiHeader.biBitCount=32;bitmap.bmiHeader.biCompression=BI_RGB;
            const auto fitted=LoadingImageSize(*screen,float(width),float(height));
            const int imageWidth=std::max(1,int(std::lround(fitted.first)));
            const int imageHeight=std::max(1,int(std::lround(fitted.second)));
            if(!SetStretchBltMode(dc,HALFTONE)||!SetBrushOrgEx(dc,0,0,nullptr))
                return preservePreviousFrame();
            const int lines=StretchDIBits(dc,(width-imageWidth)/2,(height-imageHeight)/2,imageWidth,imageHeight,
                0,0,image.width,image.height,loading.dib.data(),&bitmap,DIB_RGB_COLORS,SRCCOPY);
            if(lines==0||lines==int(GDI_ERROR))return preservePreviousFrame();
        }
        const COLORREF accent=RGB(244,112,196);
        const HBRUSH brush=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
        RECT track{bounds.right/8,bounds.bottom-48,bounds.right*7/8,bounds.bottom-34};
        if(!brush||SetDCBrushColor(dc,RGB(30,30,36))==CLR_INVALID||!FillRect(dc,&track,brush))
            return preservePreviousFrame();
        RECT filled=track;
        filled.right=filled.left+(track.right-track.left)*int(std::min(loading.phase,6u))/6;
        if(filled.right>filled.left&&
            (SetDCBrushColor(dc,accent)==CLR_INVALID||!FillRect(dc,&filled,brush)))
            return preservePreviousFrame();
        if(!SetBkMode(dc,TRANSPARENT)||SetTextColor(dc,RGB(255,255,255))==CLR_INVALID)
            return preservePreviousFrame();
        RECT textBounds{track.left,track.top-32,track.right,track.top-5};
        if(!loading.stage.empty()&&!DrawTextW(dc,loading.stage.c_str(),-1,&textBounds,DT_LEFT|DT_SINGLELINE|DT_VCENTER))
            return preservePreviousFrame();
        nextFrame.complete=true;
        loading.frame.swap(nextFrame);
        return loading.frame.present(target,width,height);
    }

    static LRESULT CALLBACK paint(HWND window,UINT message,WPARAM wParam,LPARAM lParam,UINT_PTR,DWORD_PTR data) {
        auto* owner=reinterpret_cast<std::shared_ptr<RetailState>*>(data);
        auto& loading=**owner;
        if(message==WM_NCDESTROY) {
            KillTimer(window,1);
            RemoveWindowSubclass(window,paint,1);
            const LRESULT result=DefSubclassProc(window,message,wParam,lParam);
            delete owner;
            if(gLoadingPanel==window)gLoadingPanel=nullptr;
            gPreparingScene=false;
            gLoading=false;
            gPlayNextSimulationTime=0;
            gPlayerCameraLastTick=0;
            if(gPreview)InvalidateRect(gPreview,nullptr,FALSE);
            return result;
        }
        if(message==WM_ERASEBKGND)return 1;
        if(message==WM_SIZE) {
            loading.framePending=true;
            InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
        if(message==WM_TIMER&&wParam==1) {
            if(loading.sequence.workFinished() && (!gActive || 
                gMissionVm.scriptStoppedWithError() || !gMissionProgram.threadErrors().empty()))
                gGameStart.cancel();
            if(loading.complete) {finishPanel(window);return 0;}
            if(IsIconic(gMainWindow)||!IsWindowVisible(window))return 0;
            fitPanel(window);
            const size_t previousScreen=loading.screenIndex();
            loading.refreshChapter();
            if(!loading.sequence.present(GetTickCount64(),gGameStart.pending())) {
                finishPanel(window);
                return 0;
            }
            if(loading.sequence.preparingScene() && !gPreparingScene) {
                gPreparingScene=true;
                gNativeTrafficLastTick=FrameTimeSeconds();
                gPlayNextSimulationTime=0;
            }
            if(loading.screenIndex()!=previousScreen)loading.framePending=true;
            if(loading.framePending)InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
        if(message!=WM_PAINT)return DefSubclassProc(window,message,wParam,lParam);
        PAINTSTRUCT paintState{};HDC dc=BeginPaint(window,&paintState);
        RECT bounds{};GetClientRect(window,&bounds);
        const size_t previousScreen=loading.screenIndex();
        loading.refreshChapter();
        if(!loading.sequence.present(GetTickCount64(),gGameStart.pending()))loading.complete=true;
        if(loading.screenIndex()!=previousScreen)loading.framePending=true;
        loading.framePending=!drawFrame(loading,dc,bounds);
        EndPaint(window,&paintState);
        return 0;
    }
public:
    static void resizePanel() {
        if(gLoadingPanel&&IsWindow(gLoadingPanel)&&fitPanel(gLoadingPanel))
            UpdateWindow(gLoadingPanel);
    }

    CLoadingScreen() {
        retail=gGameMode;
        if(retail) {
            retailState=std::make_shared<RetailState>();
            retailState->screens=VcsReadLoadingScreens(std::filesystem::path(gDtzArchive.sourcePath()),
                true,{},false);
            retailState->begin();
            RECT bounds{};GetClientRect(gPreview,&bounds);
            const int top=gDearImGuiReady?int(ImGui::GetFrameHeight()):26;
            panel=CreateWindowExW(0,L"STATIC",L"",WS_CHILD,0,top,bounds.right,
                std::max(1L,bounds.bottom-top),gPreview,nullptr,gInstance,nullptr);
            if(panel) {
                auto owner=std::make_unique<std::shared_ptr<RetailState>>(retailState);
                if(SetWindowSubclass(panel,paint,1,reinterpret_cast<DWORD_PTR>(owner.get()))) {
                    owner.release();
                    if(!SetTimer(panel,1,33,nullptr)) {DestroyWindow(panel);panel=nullptr;}
                } else {DestroyWindow(panel);panel=nullptr;}
            }
            gLoading=true;
            if(panel) {
                gLoadingPanel=panel;
                SetWindowPos(panel,HWND_TOP,0,0,0,0,
                    SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
            }
            step(0,L"Loading game data");return;
        }
        gLoading=true;
        RECT bounds{};GetClientRect(gMainWindow,&bounds);
        const int width=std::min(520,std::max(260,int(bounds.right)-40));
        panel=CreateWindowExW(WS_EX_CONTROLPARENT,L"STATIC",L"",WS_CHILD|WS_VISIBLE|WS_BORDER,
            std::max(0,(int(bounds.right)-width)/2),std::max(0,int(bounds.bottom)/2-60),width,120,gMainWindow,nullptr,gInstance,nullptr);
        label=CreateWindowExW(0,L"STATIC",L"Loading Test",WS_CHILD|WS_VISIBLE|SS_CENTER,12,18,width-24,40,panel,nullptr,gInstance,nullptr);
        progress=CreateWindowExW(0,PROGRESS_CLASSW,nullptr,WS_CHILD|WS_VISIBLE,16,78,width-32,20,panel,nullptr,gInstance,nullptr);
        SendMessageW(progress,PBM_SETRANGE32,0,6);
        step(0,L"Loading game data");
    }
    void step(unsigned phase,const wchar_t* text,const char* detail=nullptr) {
        static const std::array<const char*,7> stage={
            "loading game data",
            "loading MAIN.SCM and game resources",
            "loading player model and textures",
            "loading pedestrian and vehicle models and textures",
            "checking animations and timecycle",
            "spawning pedestrians, vehicles and boats",
            "ready"};
        gCrashStage.store(detail?detail:stage[std::min<size_t>(phase,stage.size()-1)],
            std::memory_order_relaxed);
        currentPhase=std::max(currentPhase,std::min(phase,6u));
        if(retail) {
            const std::wstring nextStage=currentPhase>=6?L"Starting game...":text;
            if(retailState->phase==currentPhase&&retailState->stage==nextStage&&!retailState->framePending)return;
            retailState->phase=currentPhase;
            retailState->stage=nextStage;
            retailState->framePending=true;
            if(panel&&IsWindow(panel)){InvalidateRect(panel,nullptr,FALSE);UpdateWindow(panel);}
            return;
        }
        SetWindowTextW(label,text);SendMessageW(progress,PBM_SETPOS,currentPhase,0);
        UpdateWindow(panel);UpdateWindow(label);UpdateWindow(progress);
    }
    ~CLoadingScreen() {
        const bool complete=currentPhase>=6&&std::uncaught_exceptions()==0;
        if(!complete)
            gGameStartStage=gCrashStage.load(std::memory_order_relaxed);
        if(retail&&panel&&IsWindow(panel)&&complete) {
            retailState->sequence.ready();
            InvalidateRect(panel,nullptr,FALSE);
        } else {
            if(panel&&IsWindow(panel))DestroyWindow(panel);
            gLoading=false;
        }
        if(complete)
            gCrashStage.store("Test ready",std::memory_order_relaxed);
    }
};

// # Keep the frontend, subtitles and mission list on the same text file.
static bool LoadGameLanguage(bool explicitChange=false) {
    const auto load=[&](eUiLanguage language) {
        std::vector<std::filesystem::path> paths;
        for(const auto& asset:gRetailAssets.files) {
            const std::filesystem::path path(asset.path);
            if(NativePathLower(path.extension().u8string())==".gxt")paths.push_back(path);
        }
        return VcsGameText::load(gMissionGxt,gDtzArchive.sourcePath(),language,"VCS",paths);
    };
    if(gUiLanguage!=eUiLanguage::English&&load(gUiLanguage))return true;
    if(load(eUiLanguage::English))return true;
    if(!explicitChange)gMissionGxt={};
    return false;
}

static bool startVcsPlayTest() {
    if (gDtzArchive.isPsp() && !gDtzArchive.companionMatches()) {
        gStatus = gDtzArchive.hasCompanionImg() ? gDtzArchive.companionStatus() :
            "Open the matching VCS PSP GAME.DTZ and GTA3PSP.IMG before playing.";
        return false;
    }
    if(gLoading) {
        gStatus="The game is still loading.";
        return false;
    }
    const auto missingWorld=WindowsMissingWorldFiles();
    if(!missingWorld.empty()) {
        gStatus=missingWorld;
        return false;
    }
    gGameStartError.clear();
    gGameStartStage=nullptr;
    gStatus.clear();
    gCrashStage.store("Loading game settings",std::memory_order_relaxed);
    if(!gGameMode)gGameStart.cancel();
    else if(!gGameStart.restoring())gGameStart.newGame();
    // # Game already discovered assets and decoded HUD dictionaries while preparing the frontend. Do not repeat the same work after New Game.
    const bool reuseFrontendAssets=gGameMode&&gFrontendAssetsReady&&
        !gRetailAssets.files.empty();
    struct GameLoadingResult {
        bool complete=false;
        ~GameLoadingResult() {
            if(!complete)RecordGameStartFailure();
        }
    } loadingResult;
    try {
        std::string displayError;
        if(!gDisplaySettings.load(UserFilesDirectory(
            true),displayError))gStatus=displayError;
        gPlayFrameMode=gDisplaySettings.frameMode;
        gViewportSwapConfigurationDirty=true;
        std::string controlsError;
        if(!gController.loadBindings(ControlsDirectory(),controlsError))gStatus=controlsError;
        gActive=false;gWorldLevel=0;
        gPlayerCameraEnabled=false;
        gStoriesSky.setExtraColours(-1,false);
        CLoadingScreen loading;
        gActive = false;gWorldLevel=0;
        gRestartIntro = false;
        gPlayerCameraEnabled = false;
        gStandardPlayerCharacter.reset();
        gPedestrianAssets.clear();gVehicleAssets.clear();
        gAmbientPlaneAssets.clear();gAmbientPlaneStatus.clear();
        gRuntime.reset(0,0,12);
        gWeaponAssets.clear();gTargetHeld=false;gReloadHeld=false;gViewHeld=false;
        gPlayerShotSeen=0;gPedShotSeen={};
        gPlayerLoaded = false;
        gTrafficLoaded = false;
        gScmLoaded = false;
        gPlayerName.clear();
        gPlayerImages.clear();
        gNativeMarkerModels.clear();
        gPlayerTextureNames.clear();
        gScmPath.clear();
        gMissionProgram.stop();
        gNativeCutscene.clear();
        gMissionCharacterAssets.clear();
        gEscalatorStepAsset.reset();gEscalatorAssetStatus.clear();
        gObjectAtomicAssets.clear();
        gLoadedSpecialModels.clear();
        gMissionCharacterBlends.clear();
        gMissionVm.stop();
        gEmpireBoardRequest={};
        gMissionEnvironment={};
        if(!gDtzArchive.isPsp())
            gMissionEnvironment.nativeRandomState=Ps2VcsStartupSeed(
                uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()));
        gMissionEnvironment.invertedMap=gInvertedMapOption;
        if(!resetVcsBuildingSwaps()) {
            gStatus=gMissionVm.diagnostic;
            return false;
        }
        gPlayerScriptAnimationSerial=0;
        gPlayerScriptAnimationStart=0;
        gMocap={};
        gScmMocapAnimation={};
        gScmMocapLoaded=false;
        gMissionGxt={};
        gCutsceneVideo.close();
        gCutsceneAudio.close();
        gOpeningMovies.stop();
        gCutscenePending.clear();
        gCutsceneActive = false;
        gCutsceneSkippingVideo=false;
        gCutsceneStatus.clear();
        gScmCutsceneLoadSeen = 0;
        gScmCutsceneStartSeen = 0;
        gScmCutsceneClearSeen = 0;
        gScmCutsceneMovie.clear();
        gScmCutsceneAnimation.clear();
        gScmCutsceneAnimationActive = false;
        gScmCutsceneVideoActive = false;
        if(!reuseFrontendAssets)gRetailAssets = {};
        gStatus.clear();
        gNativePedestrians.clear();
        gNativeVehicles.clear();
        gNativeTrafficLastTick = 0;
        gMissionMillisecondsRemainder = 0;
        gAnimationTime = 0;
        ++gGraphicsRevision;
        gReplacementPlayerStock.reset();
        gReplacementCutscenePlayerAsset.reset();
        gPlayerAppearance=ePlayerAppearance::Stock;
        gTommyMilitaryGroup=-1;
        gPlayerBlend = {};
        gPedestrianBlends = {};
        gVehicleDriverTransitions.clear();
        gCompiledScriptModels.clear();
        gCompiledScriptModelsRevision=UINT64_MAX;
        gPlayerMotion = ePedMotion::Idle;
        gPedestrianLoaded = false;
        gAnimationStatus.clear();

        std::string contextError;
        for(const auto& area:gAreaArchives) {
            if(area.loadError.find(L"PS2 DMA/VIF/VU/FIFO [")==std::wstring::npos)continue;
            gStatus=narrow(area.loadError);
            return false;
        }
        gMissionEnvironment.weatherState.previous=gMissionEnvironment.weatherState.current=4;
        gMissionEnvironment.particleCameraPosition = [] {
            return std::array<float,3>{gCamera.eye.x,gCamera.eye.y,gCamera.eye.z};
        };
        gMissionVm.vcs=true;
        const auto opcodePlatform=gDtzArchive.isPsp()?eVcsOpcodePlatform::Psp:
            eVcsOpcodePlatform::Ps2;
        gMissionVm.vcsOpcodePlatform=opcodePlatform;
        const std::array<uint8_t,2> markerTypes{6,7};
        for(uint8_t type:markerTypes) {
            CModelFile marker;
            if(!marker.loadNativeMarker(gDtzArchive.unpackedBytes(),true,type,contextError)) {
                gStatus="Game marker "+std::to_string(type)+": "+contextError;
                return false;
            }
            gNativeMarkerModels.emplace(type,std::move(marker));
        }
        for(uint8_t type:std::array<uint8_t,3>{1,3,8}) {
            CModelFile marker;
            std::string markerError;
            if(marker.loadNativeMarker(gDtzArchive.unpackedBytes(),true,type,markerError))
                gNativeMarkerModels.emplace(type,std::move(marker));
        }
        for (uint32_t type = 0; type < 23; ++type) {
            CPedTypeRecord record;
            if (PedTypeRecord(gDtzArchive.unpackedBytes(), true, type, record))
                gMissionEnvironment.pedTypeThreats[int32_t(type)] = record.threats;
        }
        loading.step(1,L"Loading required MAIN.SCM");
        if(!FindRequiredGameScm(gDtzArchive.sourcePath(),gArchiveBrowser.lvzPath(),true,gScmPath,contextError) ||
            !gGameScm.loadFromFile(gScmPath,contextError,false) || !gGameScm.header().valid) {
            gStatus=contextError.empty()?"MAIN.SCM has an invalid file header.":contextError;return false;
        }
        gScmLoaded=true;
        loading.step(1,L"Finding game assets","asset discovery");
        if(!reuseFrontendAssets)
            gRetailAssets = DiscoverRetailAssets(
                gDtzArchive.sourcePath(),gArchiveBrowser.lvzPath(),
                gScmPath);
        loading.step(1,L"Indexing cutscenes","MOCAP archive");
        std::vector<std::filesystem::path> cutsceneFiles;
        cutsceneFiles.reserve(gRetailAssets.files.size());
        for(const auto& asset:gRetailAssets.files)
            cutsceneFiles.emplace_back(asset.path);
        const auto cutsceneArchive=FindCutsceneArchive(cutsceneFiles,true,gDtzArchive.isPsp());
        gMocap={};
        if(cutsceneArchive.valid()) {
            std::string mocapError;
            if(!gMocap.load(cutsceneArchive.directory,cutsceneArchive.image,mocapError)) {
                gStatus="Cutscene files: "+mocapError;
                return false;
            }
        }
        std::vector<std::wstring> retailHudFiles;
        for (const auto& asset : gRetailAssets.files) {
            if (asset.group != "World") continue;
            const auto path=std::filesystem::path(asset.path);
            auto stem=path.stem().u8string();
            std::transform(stem.begin(),stem.end(),stem.begin(),[](unsigned char c){return char(std::tolower(c));});
            if(!HudDictionaryWanted(stem)&&stem.find("loadsc")!=0&&stem.find("splash")!=0&&stem!="emphud")continue;
            const auto extension = path.extension().wstring();
            if (extension == L".chk" || extension == L".xtx" || extension == L".CHK" || extension == L".XTX" || extension == L".txd" || extension == L".TXD")
                retailHudFiles.push_back(asset.path);
        }
        loading.step(1,L"Loading HUD and radar textures","HUD textures");
        if(!reuseFrontendAssets||gHudAssets.sprites.empty())
            gHudAssets.load(gDtzArchive,retailHudFiles);
        loading.step(1,L"Loading mission text","mission GXT");
        LoadGameLanguage();
        loading.step(1,L"Labeling missions","mission titles");
        gGameScm.applyRetailMissionTitles(gMissionGxt);
        loading.step(2,L"Loading player model and textures");
        std::vector<CGameModel> playerAssets;
        const std::string playerName="plr";
        if(!LoadWindowsGameplayModels(gDtzArchive,{playerName},playerAssets,contextError) ||
            playerAssets.empty()) {
            gStatus="Player "+playerName+": "+contextError;
            return false;
        }
        auto& playerAsset=playerAssets.front();
        if(playerAsset.model.modelKind()!=eModelKind::PedModel ||
            playerAsset.model.previewPoints().empty() || playerAsset.model.previewTriangles().empty() ||
            playerAsset.images.empty()) {
            gStatus="Player "+playerName+" is missing model data or textures.";
            return false;
        }
        gStandardPlayerCharacter=std::move(playerAsset.standardCharacter);
        gPlayerModel=std::move(playerAsset.model);
        gPlayerImages=std::move(playerAsset.images);
        gPlayerTextureNames=std::move(playerAsset.textureNames);
        gPlayerName=playerAsset.name;
        gPlayerLoaded=true;
        std::string animationError;
        if (!gPlayerAnimation.load(gDtzArchive, true, animationError) ||
            !gPedestrianAnimation.load(gDtzArchive, false, animationError)) {
            gStatus = animationError; return false;
        }
        loading.step(3,L"Loading pedestrian and vehicle models and textures");
        if(!LoadGamePopulation(gDtzArchive,gPlayerModel,gPlayerName,
            gPedestrianAssets,gVehicleAssets,animationError,gExtendedAndSaFeatures)) {gStatus=animationError;return false;}
        for(const auto& asset:gPedestrianAssets)if(asset.pedStats.valid) {
            std::string groupError;
            gPedestrianAnimation.loadAnimationGroup(gDtzArchive,asset.pedStats.animationGroup,groupError);
        }
        gPedestrianLoaded=true;gTrafficLoaded=true;
        gPedestrianName=gPedestrianAssets.front().name;
        loading.step(4,L"Checking animations, lighting and weather");
        gClothingPalette=NativeClothingPalette(gDtzArchive.unpackedBytes(),true);
        gCarPalette=NativeVehiclePalette(gDtzArchive.unpackedBytes(),true);
        gCharredVehicleImages.clear();
        RgbaImage charredTexture;
        // # Reuse the game's shared vehicle grunge raster; no generated noise textures or permanent modifications to a live vehicle's materials.
        if(VcsFindNativeTexture(gDtzArchive.unpackedBytes(),true,
            "xv_vehiclegrunge_sl",charredTexture))
            gCharredVehicleImages.push_back(std::move(charredTexture));
        if(!gStoriesSky.loadNativeTimecycle(gDtzArchive.unpackedBytes(),true,gDtzArchive.isPsp(),animationError)) {gStatus=animationError;return false;}
        gStoriesSkyDataStatus="GAME.DTZ lighting and weather: 24 hours, 8 weather types.";
        std::vector<CModelPoint> initialPose;
        if (!gPlayerAnimation.sample(gPlayerModel,ePedMotion::Idle,0,initialPose,animationError)) {
            gStatus = "Player animation: " + animationError; return false;
        }
        if (gPedestrianLoaded &&
            !gPedestrianAnimation.sample(gPedestrianAssets.front().model,ePedMotion::Walk,0,initialPose,animationError)) {
            gStatus = "Pedestrian animation: " + animationError; return false;
        }
        for(const auto& asset:gPedestrianAssets) {
            if(!gPedestrianAnimation.sample(asset.model,ePedMotion::Walk,0,initialPose,animationError)) {
                gStatus="Pedestrian animation ("+asset.name+"): "+animationError;return false;
            }
        }
        loading.step(5,L"Spawning pedestrians, road vehicles and boats");
        gDtzEmbeddedPreviewKind = DtzEmbeddedPreviewKind::None;
        gArchiveSoloResourceId = -1;
        gPlayerCameraLastTick = 0;
        const auto& paths = gDtzArchive.nativeWorld().paths;
        float spawnHeading = 0;
        if (gGameMode) {
            // # MAIN.SCM or the save provides the first player transform.
            gPlayerWorldX = gPlayerWorldY = gPlayerWorldZ = 0;
        } else {
            if (!gArchiveBrowser.placements().empty()) {
                const auto& spawn = gArchiveBrowser.placements().front();
                gPlayerWorldX = spawn.x;
                gPlayerWorldY = spawn.y;
                gPlayerWorldZ = spawn.z + 1.0f;
            } else {
                for (const auto& area : gAreaArchives) {
                    if (!area.browser || area.browser->placements().empty()) continue;
                    const auto& spawn = area.browser->placements().front();
                    gPlayerWorldX = spawn.x;
                    gPlayerWorldY = spawn.y;
                    gPlayerWorldZ = spawn.z + 1.0f;
                    break;
                }
            }
            const CVector origin{gPlayerWorldX, gPlayerWorldY, gPlayerWorldZ};
            const CPathNode* spawnNode = nullptr;
            float nearest = std::numeric_limits<float>::max();
            for (const auto& node : paths.nodes) {
                if (node.vehicle || node.disabled || node.links.empty()) continue;
                const float x = node.position.x-origin.x, y = node.position.y-origin.y, z = node.position.z-origin.z;
                const float distance = x*x+y*y+z*z;
                if (distance < nearest) { nearest = distance; spawnNode = &node; }
            }
            if (spawnNode) {
                gPlayerWorldX = spawnNode->position.x;
                gPlayerWorldY = spawnNode->position.y;
                gPlayerWorldZ = spawnNode->position.z;
            }
            const CVector desired{gPlayerWorldX, gPlayerWorldY, gPlayerWorldZ};
            CPlayerSpawn spawn;
            if (!gDtzArchive.ensureNativeCollision(desired, contextError) ||
                !FindGameSpawn(gDtzArchive.nativeWorld(), desired, spawn)) {
                gStatus = contextError.empty() ?
                    "Could not find a walkable starting point in the loaded map." : contextError;
                return false;
            }
            gPlayerWorldX = spawn.position.x;
            gPlayerWorldY = spawn.position.y;
            gPlayerWorldZ = spawn.position.z;
            spawnHeading = spawn.heading;
        }
        const CVector player{gPlayerWorldX, gPlayerWorldY, gPlayerWorldZ};
        if(!gGameMode)gSpawnPoint=player;
        gNativePedestrians.clear();
        gNativeVehicles.clear();
        gCrashStage.store("loading police and military pedestrians",std::memory_order_relaxed);
        const size_t ambientPedModels=gPedestrianAssets.size();
        if(!LoadServicePedestrians(gDtzArchive,gPedestrianAssets,&animationError)) {
            gStatus=animationError;
            return false;
        }
        std::set<int32_t> populationModels;
        for(const auto& asset:gPedestrianAssets)if(asset.pedStats.valid)
            populationModels.insert(int32_t(asset.pedStats.modelId));
        if(!PreparePedModelAnimations(gDtzArchive,populationModels,{},
            gPlayerAnimation,gPedestrianAnimation,animationError)) {
            gStatus=animationError;return false;
        }
        gCrashStage.store("resetting play runtime",std::memory_order_relaxed);
        gRuntime.reset(ambientPedModels,gVehicleAssets.size(),gStoriesSky.time());
        gRuntime.extendedAndSaFeatures=false;
        gRuntime.extendedSaAdvanced=false;
        gRuntime.weightedMovement=false;
        gRuntime.missionRoutesEnabled=false;
        LoadAmbientPlaneAssets(gDtzArchive,gAmbientPlaneAssets,gAmbientPlaneStatus);
        ConfigureAmbientPlanes(gRuntime.ambientPlanes,gAmbientPlaneAssets);
        gRuntime.radioCarouselEnabled=false;
        if(!DecodeEscalators(gDtzArchive.unpackedBytes(),true,gRuntime.escalators,animationError)) {
            gStatus=animationError;return false;
        }
        if(!gRuntime.escalators.escalators.empty()) {
            auto asset=std::make_unique<CGameModel>();
            if(LoadGameEscalatorStep(gDtzArchive,gRuntime.escalators.stepModel,*asset,gEscalatorAssetStatus))
                gEscalatorStepAsset=std::move(asset);
            else if(gEscalatorAssetStatus.find("PS2 DMA/VIF/VU/FIFO [")!=std::string::npos) {
                gStatus=gEscalatorAssetStatus;
                return false;
            }
        }
        gRuntime.crime.vcs=true;
        if(!DecodePedestrianGroups(gDtzArchive.unpackedBytes(),true,
            gRuntime.pedestrianGroups,animationError)) {
            gStatus=animationError;return false;
        }
        UserFilesDirectory(true);
        gRuntime.playerCanSwim=true;
        gRuntime.livePaths=paths;
        gRuntime.playerStats=DecodePedStats(gDtzArchive.unpackedBytes(),0,
            true);
        for(const auto& asset:gPedestrianAssets) {
            gRuntime.pedestrianModelStats.push_back(asset.pedStats);
            gRuntime.pedestrianModelRoles.push_back(ServicePedestrianRole(asset.name,
                true,asset.pedStats));
        }
        for(auto& ped:gRuntime.pedestrians) {
            if(ped.model<gPedestrianAssets.size()&&gPedestrianAssets[ped.model].pedStats.pedType==10)ped.model=0;
            if(ped.model<gPedestrianAssets.size())ped.stats=gPedestrianAssets[ped.model].pedStats;
        }
        gRuntime.worldEffects=buildVcsWorldParticleEmitters();
        LoadArchivedEntryExits(gDtzArchive,gRuntime.entryExits);
        // Optional authored-map ENEX records are separate from native SCM markers.
        if(gArchiveBrowser.hasImgContext())
            LoadAreaEntryExits(gArchiveBrowser,gRuntime.entryExits);
        for(size_t index=0;index<gAreaArchives.size();++index) {
            const auto* area=loadedDtzAreaBrowser(index);
            if(area&&area!=&gArchiveBrowser&&area->hasImgContext())
                LoadAreaEntryExits(*area,gRuntime.entryExits);
        }
        for(const auto& asset:gRetailAssets.files) {
            auto extension=std::filesystem::path(asset.path).extension().wstring();
            std::transform(extension.begin(),extension.end(),extension.begin(),[](wchar_t c){return wchar_t(std::towlower(c));});
            if(extension!=L".ipl"&&extension!=L".enex")continue;
            if(asset.bytes>16u*1024u*1024u)continue;
            std::ifstream file{std::filesystem::path(asset.path)};
            const auto entries=ReadEntryExits(file,extension==L".enex");
            AppendEntryExits(gRuntime.entryExits,entries);
        }
        ResolveEntryExitAreas(gRuntime.entryExits);
        LoadGameWeapons(gDtzArchive,gRuntime.weapons,gWeaponAssets,gWeaponStatus);
        if(gWeaponStatus.find("PS2 DMA/VIF/VU/FIFO [")!=std::string::npos) {
            gStatus=gWeaponStatus;
            return false;
        }
        gPlayerAnimation.configureCombatDefinitions(gRuntime.weapons,&gPlayerModel);
        gWeaponStatus+=" | "+gPlayerAnimation.bankReport();
        gRuntime.inventory.resize(gRuntime.weapons.size());
        gCrashStage.store("preparing vehicle definitions",std::memory_order_relaxed);
        for(size_t index=0;index<gVehicleAssets.size();++index) {
            auto& asset=gVehicleAssets[index];
            float halfWidth=0.1f,halfLength=0.1f,minHeight=1e9f,maxHeight=-1e9f;
            for(const auto& point:asset.model.previewPoints()) {
                if(std::isfinite(point.x)) halfWidth=std::max(halfWidth,std::fabs(point.x));
                if(std::isfinite(point.y)) halfLength=std::max(halfLength,std::fabs(point.y));
                if(std::isfinite(point.z)) {minHeight=std::min(minHeight,point.z);maxHeight=std::max(maxHeight,point.z);}
            }
            gRuntime.modelExtents.push_back({std::clamp(halfWidth,0.2f,12.0f),
                std::clamp(halfLength,0.5f,18.0f),std::clamp(asset.vehicleDefinition.bodyRoofHeight(maxHeight-minHeight),.5f,10.0f)});
            auto& definition=asset.vehicleDefinition;
            gPlayerAnimation.configureVehicleAnimations(definition,&gPlayerModel);
            gPlayerAnimation.alignMotorcycleDriver(definition,asset.model,gPlayerModel);
            gRuntime.modelDefinitions.push_back(definition);
            gRuntime.modelServiceRoles.push_back(ServiceVehicleRole(asset.name));
            gRuntime.modelNames.push_back(ServiceModelStem(asset.name));
            gRuntime.modelWheelRadii.push_back(DecodedWheelRadius(asset.model.previewPoints(),asset.model.previewTriangles()));
            const auto domain=asset.vehicleDomain;
            if(domain==eVehicleDomain::Road) gRuntime.roadModels.push_back(index);
            if(domain==eVehicleDomain::Water) gRuntime.waterModels.push_back(index);
        }
        // # The first traffic refresh runs after the world scripts have ticked, so their initial density restrictions apply before any spawn.
        gRuntime.nextVehicleRefresh=0;

        gRuntime.walkSpeed = gPlayerAnimation.locomotionSpeed(ePedMotion::Walk);
        gRuntime.runSpeed = gPlayerAnimation.locomotionSpeed(ePedMotion::Run);
        gRuntime.sprintSpeed = gPlayerAnimation.locomotionSpeed(ePedMotion::Sprint);
        gRuntime.jumpLaunchDuration=gPlayerAnimation.movementActionDuration(ePedMotion::Jump);
        const float landingDuration=gPlayerAnimation.movementActionDuration(ePedMotion::Land);
        if(landingDuration>0)gRuntime.jumpLandingDuration=landingDuration;
        for(unsigned variant=0;variant<2;++variant)
            gRuntime.playerRunStopDuration[variant]=gPlayerAnimation.runStopDuration(variant);
        gRuntime.playerRunStopDistance=[](unsigned variant,float from,float to) {
            return gPlayerAnimation.runStopDistance(variant,from,to);
        };
        gRuntime.reactionBindings.duration=[](int32_t id,int32_t group) {
            return gPlayerAnimation.retailAnimationDuration(id,group);
        };
        gRuntime.reactionBindings.associationFlags=[](int32_t id,int32_t group,uint16_t& flags) {
            return gPlayerAnimation.retailAnimationAssociationFlags(id,group,flags);
        };
        gRuntime.reactionBindings.rootDelta=[](int32_t id,int32_t group,float from,float to) {
            return gPlayerAnimation.retailAnimationRootDelta(gPlayerModel,id,group,from,to);
        };
        gRuntime.reactionBindings.contactTime=[](int32_t id,int32_t group,uint32_t bone) {
            return gPlayerAnimation.retailAnimationContactTime(gPlayerModel,id,group,bone);
        };
        gRuntime.reactionBindings.fightMove=[](uint32_t entry) {
            return PlayerNativePairedMove(gRuntime,entry);
        };
        gRuntime.reactionBindings.frontGripDistance=[](const CReactionTarget& target) {
            const CModelFile* model=nullptr;
            if(target.kind==eReactionTargetKind::Ambient&&size_t(target.handle)<gRuntime.pedestrians.size()&&
                !gPedestrianAssets.empty()) {
                const auto index=gRuntime.pedestrians[size_t(target.handle)].model%gPedestrianAssets.size();
                model=&gPedestrianAssets[index].model;
            } else if(target.kind==eReactionTargetKind::Mission) {
                const auto found=gMissionCharacterAssets.find(int32_t(target.model));
                if(found!=gMissionCharacterAssets.end())model=&found->second.model;
            }
            return model?FrontGripDistance(gPlayerAnimation,gPlayerModel,*model):0.f;
        };
        gRuntime.sampleVehicleExitPosition=[](const CGame& runtime,
            const std::vector<CTrafficActor>& cars,CVector& position) {
            CAnimationBlendState query;VehicleMatrix frame;std::string error;
            return SamplePlayerVehicleQueryPose(gPlayerAnimation,gPlayerModel,
                runtime,cars,runtime.elapsed,query,frame,error,&position);
        };
        gRuntime.vehicleExitRootDelta=[](int32_t id,int32_t group,float from,float to) {
            return gPlayerAnimation.retailAnimationExtractedRootDelta(id,group,from,to);
        };
        gRuntime.pedestrianWalkSpeed = gPedestrianAnimation.locomotionSpeed(ePedMotion::Walk);
        gRuntime.pedestrianRunSpeed = gPedestrianAnimation.locomotionSpeed(ePedMotion::Run);
        gPlayerBlend.walkSpeed = gRuntime.walkSpeed;
        gPlayerBlend.runSpeed = gRuntime.runSpeed;
        gPedestrianBlends.resize(gNativePedestrians.size());
        gPedShotSeen.resize(gNativePedestrians.size());
        for (auto& blend : gPedestrianBlends) {
            blend.walkSpeed = gRuntime.pedestrianWalkSpeed;
            blend.runSpeed = gRuntime.pedestrianRunSpeed;
            blend.distanceDrivenPhase = true;
        }
        gJumpHeld=gVehicleKeyPressed=gAttackHeld=false;
        gVehicleButton.suspend();
        SuspendWeaponKeys();
        discoverVcsPlayTestSounds();
        discoverVcsPlayTestRadio();
        if(!gDtzArchive.isPsp()) {
            gRadioBroadcast.initializePs2([] {return gMissionEnvironment.nextNativeRandom();},
                [](unsigned channel)->uint64_t {
                    for(size_t i=0;i<gRadioStations.size();++i)
                        if(gRadioStations[i].key==RadioChannelKey(int(channel),true))
                            return RadioSourceInfo(gRadioTracks[i],false).length;
                    return 0;
                });
        }
        if (gDtzArchive.isPsp()) RetailFrontendPreferences(false);
        size_t initializedScripts=0;
        std::string restartCatalogWarning,placementWarning;
        gMissionEnvironment.zones=&gDtzArchive.nativeWorld().zones;
        if(gGameMode) {
            gMissionEnvironment.x=gPlayerWorldX;
            gMissionEnvironment.y=gPlayerWorldY;
            gMissionEnvironment.z=gPlayerWorldZ;
            gVcsAudioRandom.initialize();
            std::vector<uint32_t> offsets;
            for(const auto& mission:gGameScm.missions())offsets.push_back(mission.binaryOffset);
            if(!gMissionProgram.start(gGameScm.rawBytes(),gGameScm.header().mainScriptOffset,
                offsets,gMissionVm,gMissionEnvironment,true,opcodePlatform)) {
                gStatus=gMissionProgram.status();return false;
            }
            ConfigureIntroMission(gMissionEnvironment,gGameScm,true,true);
        } else {
            gMissionEnvironment.groundHeightAt=[](const std::array<float,3>& position,float& height) {
                if(!applyVcsBuildingSwaps())return false;
                const float bottom=std::min(-1000.0f,position[2]-1000.0f);
                const float hit=TraceNativeMapGround(gDtzArchive.nativeWorld(),
                    {position[0],position[1],position[2]},{position[0],position[1],bottom});
                if(hit>=1)return false;
                height=position[2]+(bottom-position[2])*hit;return true;
            };
            if(!LoadPlayerRestartDefinitions(gMissionEnvironment,gGameScm.rawBytes(),
                gGameScm.header().mainScriptOffset,gGameScm.header().mainScriptSize,true,contextError,
                opcodePlatform)) {
                restartCatalogWarning=contextError;
                contextError.clear();
            }
            if(!InitializeFreeplayScm(gGameScm,true,
                gMissionEnvironment,contextError,opcodePlatform,
                &gMissionProgram,&gMissionVm)) {
                gStatus=contextError;
                return false;
            }
        }
        gRuntime.missionEnvironment=&gMissionEnvironment;
        gPlayerHeading = spawnHeading;
        ResetStoriesCamera(gCamera,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading);
        gCameraRefocusRequested = false;
        gNativeTrafficLastTick = FrameTimeSeconds();
        gStatus = std::string("VCS | Player: ") + gPlayerName + "; " +
            std::to_string(gNativePedestrians.size()) + " pedestrians; " +
            std::to_string(gNativeVehicles.size()) + " vehicles";
        if(!placementWarning.empty())gStatus+="; world placements unavailable: "+placementWarning;
        if(!restartCatalogWarning.empty())
            gStatus += "; restart points unavailable: " + restartCatalogWarning;
        if (paths.nodes.empty()) gStatus += "; " + paths.status;
        if (!gTrafficLoaded) gStatus += "; no readable vehicle MDL";
        if (!gPedestrianLoaded) gStatus += "; no readable pedestrian MDL";
        if (gRuntime.extendedAndSaFeatures && !gAmbientPlaneStatus.empty())
            gStatus += "; " + gAmbientPlaneStatus;
        if(initializedScripts)gStatus += "; "+std::to_string(initializedScripts)+
            " startup scripts; "+std::to_string(gMissionEnvironment.pickups.size())+
            " pickups; "+std::to_string(gMissionEnvironment.carGenerators.size())+
            " car generators; "+std::to_string(gMissionEnvironment.garages.size())+" garages; "+
            std::to_string(gMissionEnvironment.policeRestarts.size())+" police restarts; "+
            std::to_string(gMissionEnvironment.hospitalRestarts.size())+" hospitals";
        gActive = true;
        // # Upload the area sectors and placed gta3PS models before the first shot.
        if(gGameMode&&!gGameStart.restoring()) {
            std::string streamingError;
            const auto start=IntroSceneAnchor(gDtzArchive.nativeWorld().zones,
                {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},true);
            if(!LoadGameScene({start.x,start.y,start.z},streamingError)) {
                gActive=false;gWorldLevel=0;
                gPlayerCameraEnabled=false;
                gStatus="VCS Intro scenery could not be loaded: "+streamingError;
                return false;
            }
        }
        gPlayNextSimulationTime = 0.0;
        gPlayerCameraEnabled = true;
        loading.step(6,L"Ready");
        if (gPreview) { SetFocus(gPreview); InvalidateRect(gPreview, nullptr, FALSE); }
        loadingResult.complete=true;
        gGameStartError.clear();
        gGameStartStage=nullptr;
        return true;
    } catch (const std::bad_alloc&) {
        FatalMemoryError();
    } catch (const std::exception& exception) {
        gActive = false;gWorldLevel=0;
        gPlayerCameraEnabled = false;
        gStatus = std::string("Test could not start during ")+
            (gGameStartStage?gGameStartStage:
                gCrashStage.load(std::memory_order_relaxed))+": "+exception.what();
        return false;
    }

}
