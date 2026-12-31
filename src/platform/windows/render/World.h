// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static bool ActiveGameLens(CCamera& camera,CVector& up) {
    if(!gCamera.initialized)return false;
    camera=gCamera;
    const auto& script=gMissionEnvironment.camera;
    const bool deathShot=camera.deathCameraActive;
    if(!deathShot) {
        camera.fieldOfView=script.active?script.fieldOfView:
            camera.firstPersonOnFoot||camera.manualAimActive||camera.aimLocked||camera.vehicleCameraActive||camera.idle.controller.active?
                camera.fieldOfView:70.0f;
        camera.fieldOfView=VcsCameraFieldOfView(
            camera.fieldOfView,script.vcsFieldOfViewOverride);
    }
    const bool nativeFollow=!deathShot&&VcsCameraProjection::ps2FollowPed(gMissionVm.vcs,
        gDtzArchive.isPsp(),script.active,camera.manualAimActive,camera.aimLocked,
        camera.freeAimActive,camera.vehicleCameraActive);
    const bool nativeVcsProjection = !script.active &&
        (camera.manualAimActive || camera.nativeLockActive);
    if(nativeFollow||(!script.active&&camera.vehicleCameraActive)) {
        float vertical=0;
        if(!VcsCameraProjection::verticalFieldOfView(camera.fieldOfView,camera.aspectRatio,vertical))return false;
        camera.fieldOfView=vertical;
    } else if (!nativeVcsProjection) {
        camera.fieldOfView = float(VcsRetailScreen::ps2VerticalFieldOfView(
            camera.fieldOfView, camera.aspectRatio, NativePs2WidescreenCrop()));
    }
    up=script.active&&!deathShot?CVector{script.upX,script.upY,1.0f+script.upZ}:
        camera.vehicleCameraActive?camera.vehicleUp:CVector{0,0,1};
    CVector forward{camera.target.x-camera.eye.x,camera.target.y-camera.eye.y,camera.target.z-camera.eye.z};
    const float length=std::hypot(forward.x,forward.y,forward.z);
    if(length<=.00001f)return false;
    forward={forward.x/length,forward.y/length,forward.z/length};
    CVector right{forward.y*up.z-forward.z*up.y,
        forward.z*up.x-forward.x*up.z,forward.x*up.y-forward.y*up.x};
    float rightLength=std::hypot(right.x,right.y,right.z);
    if(rightLength<=.00001f) {right={0,forward.z,-forward.y};rightLength=std::hypot(right.y,right.z);}
    if(rightLength<=.00001f)return false;
    right={right.x/rightLength,right.y/rightLength,right.z/rightLength};
    up={right.y*forward.z-right.z*forward.y,right.z*forward.x-right.x*forward.z,
        right.x*forward.y-right.y*forward.x};
    const float roll=deathShot?0.0f:script.active?script.roll:
        AdvancedSprintCameraRoll(gRuntime,camera,gMissionEnvironment);
    if(roll!=0) {
        const float angle=roll*.0174532925199433f,cosine=std::cos(angle),sine=std::sin(angle);
        up={up.x*cosine-right.x*sine,up.y*cosine-right.y*sine,up.z*cosine-right.z*sine};
    }
    return true;
}

static bool GameProjectionFieldOfView(double aspect,double& fieldOfView) {
    if(gActive&&gCamera.deathCameraActive) {
        fieldOfView=VcsRetailScreen::ps2VerticalFieldOfView(gCamera.fieldOfView,
            aspect,NativePs2WidescreenCrop());
        return true;
    }
    fieldOfView = gActive ? (gMissionEnvironment.camera.active ?
        double(gMissionEnvironment.camera.fieldOfView) :
        gCamera.firstPersonOnFoot || gCamera.manualAimActive || gCamera.aimLocked || gCamera.vehicleCameraActive ||
            gCamera.idle.controller.active ?
            double(gCamera.fieldOfView) : 70.0) : 45.0;
    if(gActive)fieldOfView=VcsCameraFieldOfView(
        float(fieldOfView),gMissionEnvironment.camera.vcsFieldOfViewOverride);
    const bool nativeFollow=gActive&&VcsCameraProjection::ps2FollowPed(
        gMissionVm.vcs,gDtzArchive.isPsp(),gMissionEnvironment.camera.active,
        gCamera.manualAimActive,gCamera.aimLocked,gCamera.freeAimActive,
        gCamera.vehicleCameraActive);
    const bool nativeVehicle=gActive&&!gMissionEnvironment.camera.active&&
        gCamera.vehicleCameraActive;
    if (!nativeVehicle&&!(gActive&&gCamera.firstPersonOnFoot)&&(!gActive || gMissionEnvironment.camera.active ||
        (!gCamera.manualAimActive&&!nativeFollow))) {
        const bool nativeVcsLock = gActive &&
            !gMissionEnvironment.camera.active && gCamera.nativeLockActive;
        if (!nativeVcsLock)
            fieldOfView = VcsRetailScreen::ps2VerticalFieldOfView(
                fieldOfView, aspect, NativePs2WidescreenCrop());
        return true;
    }
    float vertical = 0;
    if (!VcsCameraProjection::verticalFieldOfView(float(fieldOfView),float(aspect),vertical)) {
        gMissionVm.state = eMissionState::Fault;
        gMissionVm.diagnostic = "The camera has an invalid field of view or screen shape.";
        return false;
    }
    fieldOfView = vertical;
    return true;
}

static double GameProjectionNearClip(double previewNear) {
    if(!gActive)return previewNear;
    if(gCamera.deathCameraActive)return DeathCameraNearClip(gCamera);
    const auto& world=gMissionEnvironment;
    const float nearClip=gCamera.firstPersonOnFoot&&!world.camera.active?.05f:
        gCamera.vehicleCameraActive&&!world.camera.active?
        gCamera.vehicleNearClip:world.cameraNearClip;
    return std::clamp(double(nearClip),0.001,50.0);
}

static float WorldModelLodMultiplier(const CVector& cameraEye) {
    if (!gActive) return 1.0f;
    const auto& environment = gMissionEnvironment;
    CVcsPspModelLodState state;
    state.nativeFieldOfView = environment.camera.active ? environment.camera.fieldOfView :
        gCamera.firstPersonOnFoot || gCamera.manualAimActive || gCamera.aimLocked || gCamera.vehicleCameraActive ||
            gCamera.idle.controller.active ?
            gCamera.fieldOfView : 70.0f;
    state.nativeFieldOfView = VcsCameraFieldOfView(
        state.nativeFieldOfView, environment.camera.vcsFieldOfViewOverride);
    state.cameraHeight = cameraEye.z;
    state.playerAttached = environment.playerAttachedVehicle >= 0 ||
        environment.activeVcsCharacterAttachment(0);
    const auto& cutscene = environment.cutscene;
    state.cutscenePlaying = cutscene.loaded && (cutscene.playing || cutscene.finished) &&
        gNativeCutscene.scene().ready();
    const int vehicleIndex = gRuntime.occupiedVehicle;
    if (vehicleIndex >= 0 && size_t(vehicleIndex) < gRuntime.vehicles.size())
        state.occupiedVehicleHandlingFlags =
            gRuntime.vehicles[size_t(vehicleIndex)].nativeDefinition.handlingFlags;
    if (gDtzArchive.isPsp()) return VcsPspModelLodMultiplier(state);
    CVcsPs2ModelLodState ps2State;
    ps2State.nativeFieldOfView = state.nativeFieldOfView;
    ps2State.cameraHeight = state.cameraHeight;
    ps2State.occupiedVehicleHandlingFlags = state.occupiedVehicleHandlingFlags;
    ps2State.cutscenePlaying = state.cutscenePlaying;
    ps2State.playerAttached = state.playerAttached;
    return VcsPs2ModelLodMultiplier(ps2State);
}

static void applyVcsPlayerView() {
    constexpr float pi = 3.14159265358979323846f;
    const float yaw = gPlayerCameraYaw * pi / 180.0f;
    const float pitch = gPlayerCameraPitch * pi / 180.0f;
    const float forwardX = std::cos(yaw);
    const float forwardY = std::sin(yaw);
    const bool storiesCamera = gActive && gCamera.initialized;
    const float eyeX = storiesCamera ? gCamera.eye.x : gPlayerWorldX - forwardX * 5.5f;
    const float eyeY = storiesCamera ? gCamera.eye.y : gPlayerWorldY - forwardY * 5.5f;
    const float eyeZ = storiesCamera ? gCamera.eye.z : gPlayerWorldZ + 1.7f + std::sin(pitch) * 5.5f;
    const auto& cameraFocus=gCamera.target;
    const float targetX = storiesCamera ? cameraFocus.x : gPlayerWorldX + forwardX * 1.5f;
    const float targetY = storiesCamera ? cameraFocus.y : gPlayerWorldY + forwardY * 1.5f;
    const float targetZ = storiesCamera ? cameraFocus.z : gPlayerWorldZ + 1.2f;
    float fx = targetX - eyeX, fy = targetY - eyeY, fz = targetZ - eyeZ;
    const float length = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (length <= 0.00001f) return;
    fx /= length; fy /= length; fz /= length;
    float upX=0,upY=0,upZ=1;
    const auto& scriptedCamera=gMissionEnvironment.camera;
    if(storiesCamera&&scriptedCamera.active) {
        upX=scriptedCamera.upX;upY=scriptedCamera.upY;upZ+=scriptedCamera.upZ;
    } else if(storiesCamera&&gCamera.vehicleCameraActive) {
        upX=gCamera.vehicleUp.x;upY=gCamera.vehicleUp.y;upZ=gCamera.vehicleUp.z;
    }
    float sx=fy*upZ-fz*upY,sy=fz*upX-fx*upZ,sz=fx*upY-fy*upX;
    float rightLength=std::sqrt(sx*sx+sy*sy+sz*sz);
    if(rightLength<=.00001f) {
        sx=0;sy=fz;sz=-fy;rightLength=std::hypot(sy,sz);
        if(rightLength<=.00001f)return;
    }
    sx/=rightLength;sy/=rightLength;sz/=rightLength;
    float ux=sy*fz-sz*fy,uy=sz*fx-sx*fz,uz=sx*fy-sy*fx;
    const float roll=scriptedCamera.active?scriptedCamera.roll:AdvancedSprintCameraRoll(gRuntime,gCamera,gMissionEnvironment);
    if(storiesCamera&&roll!=0) {
        const float angle=roll*0.0174532925199433f;
        const float cosine=std::cos(angle),sine=std::sin(angle);
        const float rx=sx,ry=sy,rz=sz;
        sx=rx*cosine+ux*sine;sy=ry*cosine+uy*sine;sz=rz*cosine+uz*sine;
        ux=ux*cosine-rx*sine;uy=uy*cosine-ry*sine;uz=uz*cosine-rz*sine;
    }
    const GLfloat view[16] = {
        sx, ux, -fx, 0.0f,
        sy, uy, -fy, 0.0f,
        sz, uz, -fz, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    glLoadIdentity();
    glMultMatrixf(view);
    glTranslatef(-eyeX, -eyeY, -eyeZ);
}

static CGpuTextureCache uploadedArchiveTextures{96u<<20,4u<<20,releaseAeroMaterialDetail};

static GLuint uploadVcsWorldTexture(CGpuTextureCache& textures,
    const CArchiveBrowser& browser, const CDirectTextureResource* source, bool immediate = false,
    const CDirectTextureResource** displayed=nullptr) {
    const auto* selected=HdWorldTexture(source);
    GLuint handle=textures.get(selected,immediate);
    if(!handle&&selected!=source){selected=source;handle=textures.get(source,immediate);}
    if(displayed)*displayed=selected;
    return handle;
}

static CGpuTextureCache residentWorldTextures{256u<<20,4u<<20,releaseAeroMaterialDetail};
static std::map<const CArchiveBrowser*,
    std::map<uint64_t, const CWorldMesh*>> residentWorldMeshLookup;
static std::map<const CArchiveBrowser*,
    std::map<uint32_t, std::vector<const CDirectTextureResource*>>> residentWorldMaterialLookup;

static const auto& ResidentMeshes(const CArchiveBrowser* browser) {
    auto& meshes=residentWorldMeshLookup[browser];
    if(meshes.empty())for(const auto& mesh:browser->worldMeshes())
        meshes.emplace(CWorldFrameResources::meshKey(mesh.sectorIndex,mesh.resourceIndex),&mesh);
    return meshes;
}

static const auto& ResidentMaterials(const CArchiveBrowser* browser) {
    auto& materials=residentWorldMaterialLookup[browser];
    if(materials.empty())for(const auto& texture:browser->directTextures()) {
        if(!CWorldFrameResources::textureAvailable(texture,true))continue;
        materials[uint32_t(texture.materialId)].push_back(&texture);
    }
    return materials;
}

static const CDirectTextureResource* ResidentMaterial(
    const std::map<uint32_t,std::vector<const CDirectTextureResource*>>& materials,
    uint32_t id,const CWorldPlacement& placement,const CWorldMesh& mesh) {
    const auto found=materials.find(id);
    return found==materials.end()?nullptr:ResolveWorldTexture(found->second,mesh,placement);
}

static std::map<const CDirectTextureResource*, bool> residentFractionalAlpha;
static CWorldIndexStore<CWorldMesh> residentWorldIndexStore{96u * 1024u * 1024u};
static CWorldDetailPlan residentWorldDetailPlan;
static CViewerPlacementRange archiveViewerPlacements;
static std::vector<CViewerPlacementRange> areaViewerPlacements;
static std::vector<const CArchiveBrowser*> residentWorldDetailSources;
static uint64_t residentWorldGeneration = 0;
static HGLRC residentWorldContext = nullptr;

static void releaseVcsGpuTextureCaches() {
    if(gPspEnvironmentTexture)glDeleteTextures(1,&gPspEnvironmentTexture);
    gPspEnvironmentTexture=0;gPspEnvironmentReady=false;gPspEnvironmentDiagnostic.clear();
    gPs2EnvironmentRenderer.release(wglGetCurrentContext());
    gPspEnvironmentRenderer.release(wglGetCurrentContext());
    if(gPs2EnvironmentTexture)glDeleteTextures(1,&gPs2EnvironmentTexture);
    gPs2EnvironmentTexture=0;gPs2EnvironmentReady=false;gPs2EnvironmentProfile=-1;
    gPs2EnvironmentDiagnostic.clear();
    gVehicleEnvironmentTarget.release();
    if(gUltraDiffuseTexture)glDeleteTextures(1,&gUltraDiffuseTexture);
    gUltraDiffuseTexture=0;gUltraDiffuseUploaded=0;UltraProbeVolume.reset();
    if(gUltraCloudTexture)glDeleteTextures(1,&gUltraCloudTexture);
    gUltraCloudTexture=0;gUltraCloudUploaded=0;VcsUltraCloudShadow.reset();
    VcsDx::setAeroUltraCloudShadow(nullptr);
    VcsDx::setAeroUltraDiffuseVolume(nullptr);
    gSideMirrors={};
    gWaterReflectionTarget.release();gDiffuseProbeTarget.release();
    VcsDx::releaseVehicleEnvironmentCapture();
    gVehicleEnvironment.ready=false;gVehicleEnvironment.texture=0;
    gVehicleEnvironment.completedFaces=0;gVehicleEnvironment.nextCaptureFace=0;
    uploadedArchiveTextures.reset();
    residentWorldTextures.reset();
    gHdWorldTextures.clearBindings();
    residentWorldMeshLookup.clear();
    residentWorldMaterialLookup.clear();
    residentFractionalAlpha.clear();
    residentWorldIndexStore.clear();
    residentWorldDetailPlan = {};
    residentWorldDetailSources.clear();
    residentWorldContext = nullptr;
    residentWorldGeneration = 0;
}

static void resetVcsWorldRenderResources() {
    if (residentWorldGeneration != gDtzWorldTextureGeneration ||
        residentWorldContext != gOpenGlContext) {
        gVehicleEnvironment.ready=false;
        gVehicleEnvironment.completedFaces=0;gVehicleEnvironment.nextCaptureFace=0;
        residentWorldTextures.reset();
        gHdWorldTextures.clearBindings();
        residentWorldMeshLookup.clear();
        residentWorldMaterialLookup.clear();
        residentFractionalAlpha.clear();
        residentWorldIndexStore.clear();
        residentWorldDetailPlan = {};
        residentWorldDetailSources.clear();
        residentWorldGeneration = gDtzWorldTextureGeneration;
        residentWorldContext = gOpenGlContext;
    }
}

struct CPreviewContextScope {
    HWND window = nullptr;
    HDC device = nullptr;
    HDC previousDevice = wglGetCurrentDC();
    HGLRC previousContext = wglGetCurrentContext();
    bool restore = false;

    bool activate(HWND preview) {
        window = preview;
        if (!window || !IsWindow(window)) return false;
        if (gOpenGlReady && gOpenGlContext && previousContext == gOpenGlContext) return true;
        restore = true;
        if (!gOpenGlReady && !initializeOpenGlPreview(window)) return false;
        device = GetDC(window);
        return device && gOpenGlContext && wglMakeCurrent(device, gOpenGlContext);
    }

    ~CPreviewContextScope() {
        if (restore) wglMakeCurrent(previousDevice, previousContext);
        if (device) ReleaseDC(window, device);
    }
};

static bool LoadGameScene(const std::array<float,3>& point, std::string& error) {
    error.clear();
    if(!applyVcsBuildingSwaps()) {
        error=gMissionVm.diagnostic;
        return false;
    }
    synchronizeVcsNativeScenery();
    for (float coordinate : point) {
        if (!std::isfinite(coordinate)) {
            error = "LOAD_SCENE received a non-finite position.";
            return false;
        }
    }
    try {
        const bool standalone = gMode == eMode::ArchiveFile;
        std::vector<const CArchiveBrowser*> browsers;
        if (standalone) browsers.push_back(&gArchiveBrowser);
        else {
            browsers.reserve(gAreaArchives.size());
            for (size_t index = 0; index < gAreaArchives.size(); ++index)
                browsers.push_back(loadedDtzAreaBrowser(index));
        }
        const bool hasGeometry = std::any_of(browsers.begin(), browsers.end(),
            [](const CArchiveBrowser* browser) {
                return browser && !browser->placements().empty() && !browser->worldMeshes().empty();
            });
        if (!hasGeometry) {
            error = "LOAD_SCENE could not find loaded world objects from the LVZ and IMG files.";
            return false;
        }
        CPreviewContextScope context;
        if (!context.activate(gPreview)) {
            error = "LOAD_SCENE could not activate the world renderer.";
            return false;
        }
        resetVcsWorldRenderResources();
        auto& textures = standalone ? uploadedArchiveTextures : residentWorldTextures;
        textures.beginFrame(gStoriesConsoleProfile==2,WorldAnisotropy());

        std::vector<CWorldDetailSource> sources;
        std::vector<uint8_t> visibility;
        const uint32_t targetLevel=gDtzArchive.nativeWorld().zones.worldLevelAt(
            {point[0],point[1],point[2]},gWorldLevel);
        sources.reserve(browsers.size());
        std::vector<CWorldFrameResources> frames(browsers.size());
        const float nativeLodMultiplier = WorldModelLodMultiplier(WorldCameraEye());
        for (size_t area=0;area<browsers.size();++area) {
            const auto* browser=browsers[area];
            if (!browser) {
                sources.push_back({});
                continue;
            }
            sources.push_back({&browser->placements(), &browser->worldMeshes(),browser->hasAuthoredSectorLod()||browser->hasNativeScenery()});
            if(!WorldSectorOwnerVisible(*browser,targetLevel)) {
                visibility.resize(visibility.size()+browser->placements().size(),0);
                continue;
            }
            frames[area].build(browser->worldMeshes(),browser->directTextures(),true);
            const auto sectors = IntroVisibleSectors(*browser,
                {point[0],point[1],point[2]},
                IntroSceneAnchor(gDtzArchive.nativeWorld().zones,
                {gMissionEnvironment.x,gMissionEnvironment.y,gMissionEnvironment.z},gMissionEnvironment.introMissionProtected),
                gMissionEnvironment.introMissionProtected,
                gMissionEnvironment.camera.active||gMissionEnvironment.cutscene.playing);
            for (const auto& placement : browser->placements())
                visibility.push_back(browser->placementVisible(placement, sectors, gMissionEnvironment.hour) &&
                    browser->placementEnabled(placement, gMissionEnvironment.hour)&&
                    (placement.nativeInstanceIndex==UINT32_MAX || CArchiveBrowser::nativePlacementVisible(placement,
                        std::hypot(placement.x-point[0],placement.y-point[1],placement.z-point[2]),
                        uint8_t(gMissionEnvironment.area), nativeLodMultiplier)));
        }
        const auto& sky = gStoriesSky.state();
        const double farDistance = gStoriesSky.hasNativeTimecycle() && std::isfinite(sky.worldFarClip) ?
            std::clamp(double(sky.worldFarClip), 100.0, 2000.0) : 2000.0;
        const auto offsets=WorldDetailSourceOffsets(sources);
        const auto findDetailMesh=[&](size_t area,const CWorldPlacement& placement) {
            const auto* mesh=frames[area].findMesh(placement);
            return mesh?mesh->detail:nullptr;
        };
        const double nearDistance=std::min(300.0,farDistance*0.45);
        std::vector<uint8_t> selected;
        if(!SelectAuthoredWorldDetails(sources,{point[0],point[1],point[2]},
            visibility,findDetailMesh,selected,nearDistance,farDistance)) {
            CWorldDetailPlan detailPlan;
            detailPlan.build(sources,gDtzArchive.unpackedBytes());
            selected=detailPlan.select({point[0],point[1],point[2]},
                nearDistance,farDistance,visibility);
        }

        struct TextureUploadState {
            GLint alignment = 4;
            TextureUploadState() {
                glPushAttrib(GL_TEXTURE_BIT | GL_ENABLE_BIT);
                glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
            }
            ~TextureUploadState() {
                glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
                glPopAttrib();
            }
        } uploadState;
        for (size_t area = 0; area < browsers.size(); ++area) {
            const auto* browser = browsers[area];
            if (!browser) continue;
            std::vector<uint32_t> usedMaterials;
            const auto& placements = browser->placements();
            for (size_t index = 0; index < placements.size(); ++index) {
                const size_t selectedIndex = offsets[area] + index;
                if (selectedIndex >= selected.size() || !selected[selectedIndex]) continue;
                const auto& placement = placements[index];
                const auto* lookup=frames[area].findMesh(placement);
                const auto* mesh=lookup?lookup->draw:nullptr;
                if (!mesh) continue;
                CollectSceneMaterials(*mesh,usedMaterials);
                for (uint32_t material : usedMaterials) {
                    const auto* texture=frames[area].resolveTexture(int32_t(material),*mesh,placement);
                    if (texture && !uploadVcsWorldTexture(textures, *browser, texture, true)) {
                        error = "LOAD_SCENE exceeds the current texture residency budget.";
                        return false;
                    }
                }
            }
        }
        return true;
    } catch (const std::exception& failure) {
        error = failure.what();
        return false;
    }
}

static bool applyVcsWorldMeshEffect(const CWorldMesh& mesh,const float* placement) {
    if(!gActive||!mesh.bounds.valid||!gMeshEffects.enabled(eMeshCategory::World))return false;
    const auto effect=MeshEffectTransform(gMeshEffects,eMeshCategory::World,
        MeshEffectBounds(mesh.bounds),gAnimationTime,mesh.resourceIndex,placement);
    glMultMatrixf(effect.data());
    return true;
}

#include "src/renderer/GeometryAOWindows.h"
#include "src/renderer/RayShadowsWindows.h"

static CVector MapEye(const double* view) {
    if(gActive)return WorldCameraEye();
    const auto eye=ViewerEye(view);
    if(!std::isfinite(eye[0])||!std::isfinite(eye[1])||!std::isfinite(eye[2]))return WorldCameraEye();
    return {float(eye[0]),float(eye[1]),float(eye[2])};
}

// # Each LVZ owns one island. A full GAME.DTZ can show all of them.
struct CMapLights {
    const std::vector<CDtz2dfxWorldInstance>& sources;
    bool viewer=false;
    uint32_t level=0;
    const auto& leeds2dfxEffects() const {return gDtzArchive.leeds2dfxEffects();}
    const auto& leeds2dfxWorldInstances() const {return sources;}
    const auto& nativeWorld() const {return gDtzArchive.nativeWorld();}
};

static CMapLights MapLights(bool show,uint32_t level=0) {
    const auto& all=gDtzArchive.leeds2dfxWorldInstances();
    if(gActive)return {all};
    static const std::vector<CDtz2dfxWorldInstance> empty;
    if(!show||!MapViewerActive()||!gOpenGlShow2dfxLights||!DrawFlags.effects||
       gDtzArchive.gameVariant()==eDtzGameVariant::Unknown||all.empty())return {empty};
    if(!level)return {all,true};
    static std::vector<CDtz2dfxWorldInstance> island;
    static uint64_t generation=UINT64_MAX,revision=UINT64_MAX;
    static uint32_t owner=UINT32_MAX;
    if(generation!=gDtzWorldTextureGeneration||revision!=gDtzArchive.contentRevision()||owner!=level) {
        island.clear();
        for(const auto& source:all)if(!source.level||source.level==level)island.push_back(source);
        owner=level;
        generation=gDtzWorldTextureGeneration;
        revision=gDtzArchive.contentRevision();
    }
    return {island,true,level};
}

static CC2dLightClock WorldLightClock() {
    const bool vcs=gDtzArchive.gameVariant()==eDtzGameVariant::Vcs;
    if(gActive)return C2dClock(gMissionEnvironment,vcs);
    const float wet=NativeWetRoads(gStoriesSky.previousNativeWeather(),gStoriesSky.nativeWeather(),
        gStoriesSky.nativeWeatherInterpolation(),vcs);
    return C2dClock(uint32_t(GetTickCount64()),gStoriesSky.time(),wet,vcs);
}

static bool WorldTextureUsesFractionalAlpha(const uint8_t* rgba,size_t byteCount) {
    const size_t pixelCount=byteCount/4u;
    const size_t required=std::max<size_t>(32u,pixelCount/5u);
    if(required>pixelCount)return false;
    size_t fractional=0;
    // # Keep the cutout threshold exact while stopping once remaining pixels cannot change it.
    for(size_t first=0;first<pixelCount;) {
        const size_t end=first+std::min<size_t>(128u,pixelCount-first);
        for(size_t pixel=first;pixel<end;++pixel) {
            const uint8_t alpha=rgba[pixel*4u+3u];
            fractional+=alpha>8u&&alpha<247u;
        }
        if(fractional>=required)return true;
        if(required-fractional>pixelCount-end)return false;
        first=end;
    }
    return false;
}

static void bindVcsAeroWorldMaterial(GLuint diffuseTexture,const CDirectTextureResource* resource,
    bool lightEnabled,bool opaqueWorld,bool generatedSurface,const CArchiveBrowser& browser,
    bool pomVegetation,bool preparedGeometry,bool preparedGrass,const CDirectTextureResource* nativeTexture) {
    if(VcsDx::direct3D11()&&!gActive){VcsDx::aeroDetail11(0);return;}
    const bool textured=diffuseTexture!=0;
    const bool ultra=gAeroEnabled&&gAeroQuality==4;
    const bool window=ultra&&VcsDx::direct3D11()&&textured&&resource&&!pomVegetation&&
        (BuildingWindowTexture(resource->name)||
         (nativeTexture&&BuildingWindowTexture(WorldRasterHint(browser,*nativeTexture))));
    const int ultraMaterial=window?int(eUltraMaterialClass::BuildingGlass):
        ultra&&resource?int(UltraMaterialClass(resource->name,0,false,pomVegetation,opaqueWorld)):0;
    if(VcsDx::active())VcsDx::setAeroUltraMaterial(ultraMaterial);
    if(VcsDx::direct3D11()) {
        VcsDx::aeroGround11(opaqueWorld&&resource&&AeroGroundTexture(resource->name),
            preparedGeometry,preparedGrass);
        GLuint detail=0;
        if((generatedSurface||window||ultraMaterial==int(eUltraMaterialClass::Terrain))&&textured&&resource&&gAeroEnabled&&gAeroQuality>=3) {
            detail=gSurfaceNormals.bind<CDirectTextureResource>(diffuseTexture,*resource,
                &browser.directTextures(),nullptr,nullptr,window);
            glBindTexture(GL_TEXTURE_2D,diffuseTexture);
        }
        VcsDx::aeroDetail11(detail,window?.016f:pomVegetation&&gAeroQuality==4?.015f:0.f);
        return;
    }
    if((!gAeroEnabled)||!gStoriesShaderProgram||!pglGetUniformLocation)return;
    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uUltraMaterialClass"),ultraMaterial);
    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uAeroGroundTexture"),
        opaqueWorld && resource && AeroGroundTexture(resource->name) ? 1 : 0);
    const int width=textured&&resource?resource->width:0;
    const int height=textured&&resource?resource->height:0;
    pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uDitherTexel"),
        width>0?1.0f/float(width):0.0f,height>0?1.0f/float(height):0.0f,width>0?1.0f:0.0f);
    const bool objectNormal=generatedSurface&&gAeroQuality>=3&&textured&&resource;
    if(objectNormal){
        pglActiveTexture(GL_TEXTURE0+3);
        const GLuint normal=gSurfaceNormals.bind(diffuseTexture,*resource,&browser.directTextures());
        bindAeroNormal(normal,true,pomVegetation&&gAeroQuality==4?.015f:0.f);
        pglUniform2f(pglGetUniformLocation(gStoriesShaderProgram,"uAeroObjectTexel"),1.f/resource->width,1.f/resource->height);
    }else bindAeroNormal(resource?aeroNormalTexture(resource->rgba,resource->width,resource->height,resource->name):0);
    if (gAeroTessellationActive) {
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uTessellationLevel"),preparedGeometry?1.f:6.f);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uDisplacementEnabled"),
            textured && resource && opaqueWorld && !objectNormal && !preparedGeometry ? 1 : 0);
    }
    if(resource&&lightEnabled)bindAeroEmission(resource->name,resource->rgba);
    else pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uEmissiveStrength"),0.0f);
}

static void bindVcsWorldVertices(const CWorldDrawVertices& stream) {
    const auto* vertices=stream.vertices;
    const GLsizei stride=GLsizei(sizeof(CWorldMeshVertex));
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glVertexPointer(3,GL_FLOAT,stride,&vertices->x);
    glTexCoordPointer(2,GL_FLOAT,stride,&vertices->u);
    glNormalPointer(GL_FLOAT,stride,
        (gStoriesConsoleProfile==2)?&vertices->ps2Nx:&vertices->nx);
}

// # Compiled scenery can have only a hashed name. Resolve it against the open game's model table.
enum class eSolidModel : uint8_t { Other, Tree, Fixture };

static eSolidModel SolidModel(int32_t model) {
    if(model<0||gDtzArchive.unpackedBytes().empty())return eSolidModel::Other;
    static uint64_t generation=UINT64_MAX,revision=UINT64_MAX;
    static std::unordered_map<int32_t,eSolidModel> models;
    if(generation!=gDtzWorldTextureGeneration||revision!=gDtzArchive.contentRevision()) {
        models.clear();
        std::vector<std::string> names{"lampost_coast","lamppost1","lamppost2","lamppost3",
            "mlamppost","streetlamp1","streetlamp2","doublestreetlght1","bollardlight",
            "MTraffic1","MTraffic2","MTraffic3","MTraffic4","trafficlight1"};
        const size_t fixtures=names.size();
        names.insert(names.end(),HdPalm::christmasModels.begin(),HdPalm::christmasModels.end());
        names.insert(names.end(),{"veg_palwee03","veg_palmkb1","veg_palmkb2","veg_palmkb3",
            "veg_palmkb4","veg_palmkb5","veg_palmkb7","veg_palmkb8","veg_palmkb9","veg_palmkb10",
            "veg_palmkbb11","veg_palmkb13","veg_palmkb14","veg_tree1","veg_tree3","veg_treea1",
            "veg_treea3","veg_treeb1","veg_treenew01","veg_treenew03","veg_treenew05",
            "veg_treenew06","veg_treenew08","veg_treenew09","veg_treenew10","veg_treenew16",
            "veg_treenew17","veg_bush2","veg_bush14"});
        const auto ids=gDtzArchive.findModelIdsByNames(names);
        for(size_t i=0;i<ids.size();++i)if(ids[i]>=0)
            models.emplace(ids[i],i<fixtures?eSolidModel::Fixture:eSolidModel::Tree);
        revision=gDtzArchive.contentRevision();
        generation=gDtzWorldTextureGeneration;
    }
    const auto found=models.find(model);
    return found!=models.end()?found->second:eSolidModel::Other;
}

static bool SolidFixtureModel(int32_t model) {
    return SolidModel(model)==eSolidModel::Fixture;
}

static bool TreeModel(int32_t model) {
    return SolidModel(model)==eSolidModel::Tree;
}

static eSolidModel WorldMask(const CWorldMesh& mesh,std::string_view name,
        bool tree) {
    const auto kind=SolidModel(mesh.nativeModelInfoId);
    if(kind!=eSolidModel::Other)return kind;
    if(StreetFixture(name))return eSolidModel::Fixture;
    return tree||mesh.nativeVegetation?eSolidModel::Tree:eSolidModel::Other;
}

static eSolidModel MaterialMask(const CArchiveBrowser& browser,
        const CDirectTextureResource* texture) {
    if(!texture)return eSolidModel::Other;
    const auto hint=WorldRasterHint(browser,*texture);
    if(CanopyTexture(texture->name)||CanopyTexture(hint))return eSolidModel::Tree;
    if(StreetFixture(texture->name)||StreetFixture(hint))return eSolidModel::Fixture;
    return eSolidModel::Other;
}

static int MaskReference(eSolidModel kind,const CWorldPlacement& placement,
        const CVector& eye) {
    if(kind==eSolidModel::Fixture)return 1;
    const float x=placement.x-eye.x,y=placement.y-eye.y,z=placement.z-eye.z;
    return CanopyReference(x*x+y*y+z*z);
}

static void bindVcsTreeCutout(bool textured,int reference) {
    VcsDx::worldCutout11(true);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    if(textured) {
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GEQUAL,reference/255.f);
    } else glDisable(GL_ALPHA_TEST);
}

static void bindVcsWorldColors(CWorldDrawVertices& stream,
    const std::array<float,4>& fallback,bool prelight,bool nativeAlpha) {
    const auto source=stream.colorSource(fallback,prelight,nativeAlpha,
        gStoriesConsoleProfile==2);
    stream.temporalColorSource=source;stream.temporalColor=fallback;
    if(source==eWorldColorSource::Constant) {
        glDisableClientState(GL_COLOR_ARRAY);
        glColor4fv(fallback.data());
        return;
    }
    glEnableClientState(GL_COLOR_ARRAY);
    if(source==eWorldColorSource::FloatRgba)
        glColorPointer(4,GL_FLOAT,GLsizei(sizeof(stream.colors.front())),stream.colors.data());
    else if(source==eWorldColorSource::Ps2Rgba)
        glColorPointer(4,GL_UNSIGNED_BYTE,GLsizei(sizeof(CWorldMeshVertex)),stream.vertices->ps2Color.data());
    else glColorPointer(source==eWorldColorSource::VertexRgba?4:3,
        GL_UNSIGNED_BYTE,GLsizei(sizeof(CWorldMeshVertex)),&stream.vertices->red);
}

static void recordVcsWorldMotion(const uint32_t* indices,size_t count) {
    if(!CWorldTemporalDraw::current)return;
    GLint texture=0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
    CWorldTemporalDraw::current->record(indices,count,GLuint(texture));
}

static void DrawPreparedWorldRange(const CWorldIndexBatches& batches,
    const CWorldIndexRange& range) {
    if (!range.indexCount) return;
    const size_t batchLimit = 1048575u;
    for (size_t offset = 0; offset < range.indexCount;) {
        const size_t count = std::min(batchLimit,range.indexCount-offset);
        recordVcsWorldMotion(batches.indices.data()+range.firstIndex+offset,count);
        glDrawElements(gAeroTessellationActive?GLenum(0x000E):GL_TRIANGLES,GLsizei(count),GL_UNSIGNED_INT,
            batches.indices.data()+range.firstIndex+offset);
        offset += count;
    }
}

static void DrawPoolRange(PoolSurface& pools,const CWorldMesh& mesh,
        const CWorldMeshVertex* vertices,const float* matrix,unsigned alphaPass,
        const CWorldIndexBatches& batches,const CWorldIndexRange& range) {
    // # Keep walls and skirts in the normal indexed draw, even in mixed strips.
    auto walls=range;
    const auto flush=[&](size_t end) {
        walls.indexCount=end-walls.firstIndex;
        walls.triangleCount=walls.indexCount/3;
        if(walls.indexCount)DrawPreparedWorldRange(batches,walls);
    };
    const size_t end=range.firstIndex+range.indexCount;
    const auto& indices=batches.indices;
    for(size_t i=range.firstIndex;i+2<end;i+=3) {
        if(!CollectPoolFace(pools,mesh,vertices,matrix,indices[i],indices[i+1],indices[i+2],alphaPass))continue;
        flush(i);
        walls.firstIndex=i+3;
    }
    flush(end);
}

static void drawAeroWorldCasters(const std::vector<const CArchiveBrowser*>& browsers,
    const CWorldDetailPlan* details=nullptr,const std::vector<uint8_t>* selection=nullptr,
    GLint textureFlag=-1,const CC2dWorldLightState* frameLightState=nullptr,
    const CAeroWorldMotion* worldMotion=nullptr,
    const std::vector<CWorldPlacementRange>* viewerRanges=nullptr){
    static CGpuTextureCache textures;
    textures.beginFrame();
    std::vector<uint32_t> indices;
    indices.reserve(1536);
    CWorldDrawVertices shadowVertices;
    CNativeUvCoordinates shadowCoordinates;
    const double shadowUvSeconds = WorldUvSeconds();
    std::vector<std::array<float,4>> shadowColors;
    GLdouble projection[16],view[16];glGetDoublev(GL_PROJECTION_MATRIX,projection);glGetDoublev(GL_MODELVIEW_MATRIX,view);
    CViewFrustum shadowFrustum;shadowFrustum.set(projection,view);
    const auto cameraEye=WorldCameraEye();
    const float nativeLodMultiplier = WorldModelLodMultiplier(cameraEye);
    std::optional<CC2dWorldLightState> localLightState;
    if(!frameLightState) {
        localLightState.emplace(gDtzArchive.leeds2dfxEffects(),
            gDtzArchive.leeds2dfxWorldInstances(),WorldLightClock());
        frameLightState=&*localLightState;
    }
    const auto& worldLightState=*frameLightState;
    for(size_t area=0;area<browsers.size();++area){
        const auto* browser=browsers[area];
        if(!browser)continue;
        if(gActive&&!WorldSectorOwnerVisible(*browser,gWorldLevel))continue;
        auto& meshes = residentWorldMeshLookup[browser];
        if (meshes.empty()) for (const auto& mesh : browser->worldMeshes())
            meshes[(uint64_t(mesh.sectorIndex)<<32)|mesh.resourceIndex] = &mesh;
        auto& materials = residentWorldMaterialLookup[browser];
        if (materials.empty()) for (const auto& texture : browser->directTextures())
            if (texture.materialId >= 0) materials[uint32_t(texture.materialId)].push_back(&texture);
        const auto visible=gActive?IntroVisibleSectors(*browser,cameraEye,
                IntroSceneAnchor(gDtzArchive.nativeWorld().zones,
                {gMissionEnvironment.x,gMissionEnvironment.y,gMissionEnvironment.z},gMissionEnvironment.introMissionProtected),
                gMissionEnvironment.introMissionProtected,
                gMissionEnvironment.camera.active||gMissionEnvironment.cutscene.playing):
            browser->visibleSectors(false);
        const auto range=viewerRanges?(*viewerRanges)[area]:CWorldPlacementRange{nullptr,browser->placements().size()};
        for(size_t position=0;position<range.count;++position){
            const size_t index=range[position];
            const auto& placement=browser->placements()[index];
            if(!WorldCastsShadow(placement))continue;
            if(details&&selection) {
                const size_t selected=details->sourceOffsets[area]+index;
                if(selected>=selection->size()||!(*selection)[selected])continue;
            }else if(!viewerRanges&&!(gActive&&browser->hasAuthoredSectorLod())&&
                (placement.passName=="LOD"||placement.passName=="SUPERLOD"))continue;
            if(!browser->placementVisible(placement,visible,gActive?gRuntime.clockHour:gStoriesSky.time())||
                (gActive&&!browser->placementEnabled(placement,gRuntime.clockHour)))continue;
            if(placement.nativeInstanceIndex!=UINT32_MAX&&
                (gActive ? !CArchiveBrowser::nativePlacementVisible(placement,
                    std::hypot(placement.x-cameraEye.x,placement.y-cameraEye.y,placement.z-cameraEye.z),
                    uint8_t(gRuntime.visibleArea),nativeLodMultiplier) :
                    !ViewerNativePlacementVisible(placement)))continue;
            const auto it=meshes.find((uint64_t(placement.sectorIndex)<<32)|placement.resourceIndex);
            if(it==meshes.end())continue;
            const auto* replacement=gActive?browser->placementModelSwap(index):nullptr;
            const auto& original=replacement?*replacement:*it->second;
            float grassWeight=1.f;
            const auto& mesh=original.forVegetationDraw(UltraVegetation(),placement,cameraEye,UltraVegetation()&&gAeroQuality==4,&grassWeight);
            if(mesh.vertices.empty()||mesh.triangles.empty())continue;
            if(!worldLightState.object(mesh.nativeModelInfoId,placement.nativePoolHeader,
                placement.nativePoolIndex).visible)continue;
            // # Use the same geometry and transform as the colour pass.
            std::array<float,16> garageMatrix{};
            const float* matrix=placement.matrix;
            if(gActive&&placement.nativeInstanceIndex==UINT32_MAX&&
                revcsGarageMatrix(mesh.nativeModelInfoId,matrix,garageMatrix))matrix=garageMatrix.data();
            if(!shadowFrustum.visible(mesh.bounds,matrix))continue;
            glPushMatrix();glMultMatrixf(matrix);
            applyVcsWorldMeshEffect(mesh,matrix);
            indices.clear();
            bool materialBound=false;
            glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
            glEnableClientState(GL_VERTEX_ARRAY);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glDisableClientState(GL_NORMAL_ARRAY);
            glEnableClientState(GL_COLOR_ARRAY);
            shadowVertices.prepare(mesh,&gMeshEffects,gAnimationTime,matrix,false,mesh.nativeVegetation?worldMotion:nullptr,grassWeight);
            shadowColors.resize(shadowVertices.count);
            for(size_t vertex=0;vertex<shadowVertices.count;++vertex)
                shadowColors[vertex]={1.0f,1.0f,1.0f,
                    WorldShadowVertexAlpha(shadowVertices.vertices[vertex])};
            glVertexPointer(3,GL_FLOAT,sizeof(CWorldMeshVertex),&shadowVertices.vertices->x);
            glTexCoordPointer(2,GL_FLOAT,sizeof(CWorldMeshVertex),&shadowVertices.vertices->u);
            glColorPointer(4,GL_FLOAT,sizeof(shadowColors.front()),shadowColors.data());
            const bool maskedShadows=VcsDx::direct3D11()&&UltraVegetation()&&gAeroQuality==4;
            auto shadowMask=eSolidModel::Other;
            if(maskedShadows) {
                const auto name=browser->resourceDisplayName(original.resourceIndex);
                shadowMask=WorldMask(mesh,name,original.roundedTrunk||
                    SurfaceModelName(name)==eSurfaceOwner::Vegetation);
            }
            glEnable(GL_ALPHA_TEST);glAlphaFunc(GL_GREATER,.5f);
            glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
            const auto flushShadowTriangles=[&]() {
                if(!indices.empty())glDrawElements(GL_TRIANGLES,GLsizei(indices.size()),GL_UNSIGNED_INT,indices.data());
                indices.clear();
            };
            uint32_t previousMaterial=UINT32_MAX;
            for(const auto& t:mesh.triangles){
                if(t.a>=mesh.vertices.size()||t.b>=mesh.vertices.size()||t.c>=mesh.vertices.size())continue;
                if(!materialBound||t.textureId!=previousMaterial){
                flushShadowTriangles();
                previousMaterial=t.textureId;
                const auto material=materials.find(t.textureId);
                auto* resource=material==materials.end()?nullptr:ResolveWorldTexture(material->second,mesh,placement);
                GLuint texture=textures.get(resource);
                if(maskedShadows) {
                    const auto mask=shadowMask==eSolidModel::Other?
                        MaterialMask(*browser,resource):shadowMask;
                    const bool solid=mask!=eSolidModel::Other;
                    VcsDx::worldCutout11(solid);
                    if(solid)glAlphaFunc(GL_GEQUAL,MaskReference(mask,placement,cameraEye)/255.f);
                    else glAlphaFunc(GL_GREATER,.5f);
                }
                if(textureFlag>=0&&pglUniform1i)pglUniform1i(textureFlag,texture?1:0);
                bindVcsWorldUvCoordinates(shadowCoordinates, &shadowVertices.vertices->u,
                    shadowVertices.count, sizeof(CWorldMeshVertex),
                    texture ? resource : nullptr, shadowUvSeconds);
                if(texture){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);}
                else glDisable(GL_TEXTURE_2D);
                materialBound=true;
                }
                AppendWorldTriangle(indices,t);
                if(indices.size()>=1536)flushShadowTriangles();
            }
            flushShadowTriangles();
            if(maskedShadows)VcsDx::worldCutout11(false);
            glPopClientAttrib();
            glPopMatrix();
        }
    }
}

#include "src/vehicles/VehicleVolumeWindows.h"

#include "src/vehicles/VehicleEnvironment.h"

static void drawVcsNativeC2dCoronas(const CMapLights& lights,const CC2dLightClock& clock,
    const CViewFrustum& frustum,bool onlyPropSprites=false);

static void updateVcsPspLamps(const CMapLights& lights,const CC2dLightClock& clock,
        const CVector& eye) {
    gPspPointLights.clear();
    gPs2PointLights={};
    gPspEnvironmentReady=false;
    gPspEnvironmentStrength=1.0f;
    gVcsPickupVisuals.clear();
    if(gActive) {
        gVcsPickupVisuals=BuildVcsPickupVisualFrame(gDtzArchive.unpackedBytes(),
            gMissionEnvironment,gRuntime,{eye.x,eye.y,eye.z},gPickupVisualRandomState,
            UltraVegetation());
    }
    if((gStoriesConsoleProfile!=2&&gStoriesConsoleProfile!=3)||
       (!gActive&&!lights.viewer))return;
    if(gStoriesConsoleProfile==3)
        gPspPointLights=CollectPspPointLights(lights.leeds2dfxEffects(),lights.sources,lights.nativeWorld(),clock,eye);
    else
        gPs2PointLights=CollectPs2PointLights(lights.leeds2dfxEffects(),lights.sources,lights.nativeWorld(),
            clock,eye,gStoriesSky.state().spriteBrightness);
    if(!gActive)return;
    size_t muzzleCount=0;
    VisitMuzzleEmissionLights(gRuntime,[&](const CPs2PointLight& light) {
        if(muzzleCount>=8)return;
        CPs2PointLights nearby;
        if(!Ps2RegisterPointLight(nearby,light,{eye.x,eye.y,eye.z}))return;
        ++muzzleCount;
        if(gStoriesConsoleProfile==3) {
            CC2dPointLight point;
            point.position={light.position[0],light.position[1],light.position[2]};
            point.color=nearby.lights[0].color;point.radius=light.radius;point.muzzleFlash=true;
            gPspPointLights.push_back(point);
        } else if(gPs2PointLights.count<gPs2PointLights.lights.size())
            gPs2PointLights.lights[gPs2PointLights.count++]=nearby.lights[0];
        else gPs2PointLights.lights[gPs2PointLights.lights.size()-muzzleCount]=nearby.lights[0];
    });
    for(const auto& visual:gVcsPickupVisuals)if(visual.pointLightRadius>0) {
        CPs2PointLight light;
        light.position=visual.pointLightPosition;
        light.color=visual.pointLightColor;
        light.radius=visual.pointLightRadius;
        Ps2RegisterPointLight(gPs2PointLights,light,{eye.x,eye.y,eye.z});
    }
    if(DrawFlags.vehicles) {
        if(gStoriesConsoleProfile==2)
            RegisterVehiclePointLights(gPs2PointLights,gRuntime,gNativeVehicles,
                {eye.x,eye.y,eye.z},gMissionEnvironment.carDensityMultiplier,gRuntime.occupiedVehicle,
                float(gMissionEnvironment.gameMilliseconds)*.001f);
        else if(gStoriesConsoleProfile==3)
            RegisterPspVehiclePointLights(gPspPointLights,gRuntime,gNativeVehicles,
                {eye.x,eye.y,eye.z},gMissionEnvironment.carDensityMultiplier,gRuntime.occupiedVehicle,
                float(gMissionEnvironment.gameMilliseconds)*.001f);
    }
}

static std::vector<CDtz2dfxWorldInstance> gAeroSceneLights;

static int WorldPlacementPhase(const CWorldPlacement& placement) {
    if(placement.passName=="LIGHTS")return 3;
    if(placement.passName=="TRANSPARENT")return 2;
    if(placement.passName=="NOZWRITE")return 1;
    return 0;
}

static bool LocalAeroMaterialsEnabled() {
    return gAeroEnabled&&gAeroQuality>=2&&gActive&&gPlayerCameraEnabled;
}

static std::optional<VcsAeroNeon::Frame> WorldNeon(const CVector& eye) {
    if(gAeroQuality!=4||!LocalAeroMaterialsEnabled()||!DrawFlags.worldGeometry)
        return std::nullopt;
    const auto& sky=gStoriesSky.state();
    const float sunlight=VcsAeroCelestial(sky.sunDirectionZ,sky.moonDirectionZ,sky.moon.a,sky.rainIntensity).sun;
    return std::optional<VcsAeroNeon::Frame>{std::in_place,eye,WorldUvSeconds(),sunlight};
}

static const CDirectTextureResource* NeonTexture(const CDirectTextureResource* texture) {
    if(!texture||!false||!VcsAeroNeon::candidate(*texture))return texture;
    return HdWorldTexture(texture);
}

static void updateVcsAeroLamps(const CVector& focus,
    std::optional<VcsAeroNeon::Frame>& neon,const CMapLights& lights,
    const CC2dLightClock& clock) {
    UltraClusterBuffer.disable();
    VcsDx11::disableClusterLights();
    const auto& weatherSky=gStoriesSky.state();
    UltraWeather.advance(gActive?double(gAnimationTime):double(GetTickCount64())*.001,
        gDtzArchive.unpackedBytes().data(),weatherSky.rainIntensity,
        std::max(0.0f,weatherSky.sunDirectionZ),weatherSky.windStrength,
        false);
    gAeroPointLights.clear();
    gAeroNearestShadowLamps={};
    gAeroMaterialLights={};
    gClusterSources.clear();
    gFroxelSources={};
    gAeroSceneLights.clear();
    if((!gAeroEnabled)||(!gActive&&!lights.viewer)) {
        if(VcsDx11::active())VcsDx11::setAeroMaterialLights({});
        return;
    }
    const bool fullLighting=(gAeroQuality>=2);
    const bool worldGlow=AeroUltraLowWorldGlow(gAeroEnabled,gAeroQuality,false);
    const auto& world=gMissionEnvironment;
    const auto eye=lights.viewer?focus:WorldCameraEye();
    const bool volumes=gAeroEnabled&&gAeroQuality>=3&&gActive&&gPlayerCameraEnabled;
    const bool localMaterials=LocalAeroMaterialsEnabled();
    const auto addFixture=[&](CC2dPointLight light,float scale) {
        for(auto& channel:light.color)channel*=scale;
        if(volumes)SubmitAeroC2dVolume(gFroxelSources,light,{eye.x,eye.y,eye.z},1.0f,gAeroQuality==4);
        if(localMaterials)ShapeAeroSurfaceFixture(light);
        if(!light.coronaOnly||worldGlow)gAeroPointLights.push_back(light);
    };
    const auto addOtherLight=[&](const CC2dPointLight& light) {
        gAeroPointLights.push_back(light);
        if(volumes&&gAeroQuality==4)
            gFroxelSources.add({light.position.x,light.position.y,light.position.z},light.color,
                light.radius,{eye.x,eye.y,eye.z});
    };

    if(fullLighting)
        ForEachC2dPointLight(lights.leeds2dfxEffects(),lights.sources,lights.nativeWorld(),
            clock,focus,[&](const auto& light){addFixture(light,1.0f);},worldGlow||volumes,
            gActive?gRuntime.visibleArea:-1);
    if(fullLighting&&lights.viewer)
        ForEachAeroTrafficLight(lights,clock,eye,gStoriesSky.state().windStrength,false,addOtherLight);
    if(gActive){
        if(gDisplaySettings.showWater&&fullLighting&&gRuntime.waterIsLava)
            VisitLavaLights(gDtzArchive.nativeWorld(),{focus.x,focus.y,focus.z},
                [&](const auto& position,const auto& color,float radius) {
                    CC2dPointLight light;light.position={position[0],position[1],position[2]};
                    light.color=color;light.radius=radius;addOtherLight(light);
                });
        if(fullLighting) {
            gAeroSceneLights=VcsAeroSceneLights(gDtzArchive,world,
                gNativeCutscene.scene(),gMissionVm.vcs);
            ForEachC2dPointLight(gDtzArchive.leeds2dfxEffects(),gAeroSceneLights,
                gDtzArchive.nativeWorld(),clock,focus,[&](const auto& light){addFixture(light,.25f);},worldGlow||volumes,gActive?gRuntime.visibleArea:-1);
        }
        if(fullLighting)
            ForEachAeroTrafficLight(gDtzArchive,clock,eye,gStoriesSky.state().windStrength,
                gRuntime.trafficLightsForcedGreen,addOtherLight);
        if(fullLighting&&gNativeVehiclesEnabled&&DrawFlags.vehicles&&DrawFlags.effects)
            StreetLighting::visit(gRuntime,world,gNativeVehicles,
                gVehicleAssets.size(),{eye.x,eye.y,eye.z},[](const auto& effect) {
                    StreetLighting::lights(effect,[](const CPs2PointLight& light) {
                        gAeroPointLights.push_back(AeroSurfaceEmission(light,true));
                    });
                });
        if(fullLighting)
            VisitAeroEmissionLights(gRuntime,gNativeVehicles,{eye.x,eye.y,eye.z},
                float(world.gameMilliseconds)*.001f,world.carDensityMultiplier,[&](const auto& source) {
                    if(source.emergencySiren&&!DrawFlags.vehicles)return;
                    if(!DrawFlags.effects&&!source.emergencySiren)return;
                    const auto light=AeroSurfaceEmission(source,!source.muzzleFlash);
                    if(volumes&&gAeroQuality==4&&source.muzzleFlash)
                        SubmitFlashVolume(gFroxelSources,source.position,source.color,{eye.x,eye.y,eye.z});
                    if(source.rearVehicleLamp||source.traceSample||source.muzzleFlash)gAeroPointLights.push_back(light);
                    else addOtherLight(light);
                },worldGlow||localMaterials,MatrixBulletTrailsEnabled(),!localMaterials);
        if(volumes&&gAeroQuality==4&&DrawFlags.effects)
            SubmitTraceVolumes(gFroxelSources,gRuntime.shotTraces,{eye.x,eye.y,eye.z},BlueRiderFlames(gRuntime));
        size_t fires=0;
        if(fullLighting)for(const auto& particle:gRuntime.particles){
            if(fires>=4)break;
            // # VCS balloon fragments share the explosion sprite class but emit no firelight.
            if(gAeroQuality==4&&particle.nativePhysics&&particle.nativeType==79)continue;
            if(particle.kind!=eParticleKind::Flame&&
               particle.kind!=eParticleKind::Explosion)continue;
            if(std::abs(particle.position.x-focus.x)>60.0f||
               std::abs(particle.position.y-focus.y)>60.0f)continue;
            CC2dPointLight flameLight;
            flameLight.position=particle.position;
            flameLight.position.z+=particle.size*.65f;
            flameLight.radius=std::clamp(particle.size*7.5f,3.0f,22.0f);
            flameLight.color=particle.riderFire&&BlueRiderFlames(gRuntime)?
                std::array<float,3>{.055f,.33f,1.f}:particle.pumpkinFlame?
                std::array<float,3>{particle.nativeColor[0]/255.f,particle.nativeColor[1]/255.f,particle.nativeColor[2]/255.f}:
                std::array<float,3>{1.0f,.35f,.065f};
            flameLight.wetReflection=true;
            addOtherLight(flameLight);
            ++fires;
        }
    }
    if(volumes&&DrawFlags.effects) {
        VisitAeroPickupLights(gMissionVm.vcs,gVcsPickupVisuals,world,gRuntime,eye,
            gAnimationTime,gWeaponAssets,[&](const auto& pickup) {
                const int32_t key=pickup.modelNameOverride.empty()?pickup.model:INT32_MIN+std::max(0,pickup.handle);
                const auto found=gMissionCharacterAssets.find(key);
                if(found!=gMissionCharacterAssets.end())return found->second.name;
                return pickup.modelNameOverride.empty()?MissionModelName(pickup.model):pickup.modelNameOverride;
            },addOtherLight);
    }
    if(localMaterials&&gNativeVehiclesEnabled&&DrawFlags.vehicles) {
        const bool budget=volumes&&!VcsDx::active()&&gVehicleVolumeBudget.update(std::chrono::steady_clock::now());
        gAeroNearestShadowLamps=CollectAeroVehicleVolumes(gRuntime,gNativeVehicles,eye,
            world.carDensityMultiplier,gAeroQuality==4,budget,gFroxelSources,
            [&](const auto& lamps){AddVehicleSurfaceLights(gAeroPointLights,lamps);});
    }
    if(neon)neon->appendTo(gAeroPointLights);
    const size_t count=std::min<size_t>(8,gAeroPointLights.size());
    const bool clustered=localMaterials&&gAeroQuality==4&&(!VcsDx::active()||VcsDx11::active());
    const size_t ranked=clustered?std::min<size_t>(count+CAeroClusterGrid::MaxLights,
        gAeroPointLights.size()):count;
    RankAeroSurfaceLights(gAeroPointLights,eye,ranked);
    if(clustered)for(size_t index=count;index<ranked;++index) {
        const auto& light=gAeroPointLights[index];
        gClusterSources.push_back({{light.position.x,light.position.y,light.position.z},
            light.color,light.radius,light.direction,light.directional,light.coneCosine});
    }
    gAeroPointLights.resize(count);
    GLfloat view[16];glGetFloatv(GL_MODELVIEW_MATRIX,view);
    gAeroMaterialLights=AeroMaterialLightFrame(gAeroPointLights,count,view);
    UltraClusterBuffer.disable();
    if(clustered) {
        GLfloat projection[16]{};glGetFloatv(GL_PROJECTION_MATRIX,projection);
        if(VcsDx11::active())VcsDx11::setClusterLights(gClusterSources,view,projection);
        else UltraClusterBuffer.prepare(gClusterSources,view,projection,
            wglGetCurrentContext(),getOpenGlProcAddress);
    }
    if(VcsDx11::active())
        VcsDx11::setAeroMaterialLights((localMaterials||lights.viewer)?gAeroMaterialLights:CAeroMaterialLights{});
}
