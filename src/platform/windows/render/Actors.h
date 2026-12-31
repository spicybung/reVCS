// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/vehicles/ExtendedPaint.h"

// # The pager handoff uses a separate PLR actor after JERA1 releases CSPLR.
static int32_t FindScriptedVictor(const CScriptWorld& world) {
    if(!world.widescreen&&!world.cutscene.playing&&(!world.camera.active||world.control))return -1;
    // # VCS PLR, PLR2 through PLR14. A script can reuse these slots for special models.
    for(const auto& item:world.missionCharacters) {
        const auto& actor=item.second;
        if(item.first<=0||!actor.visible||actor.removeFromWorld||!actor.renderAlpha||!actor.alive)continue;
        if((actor.model==0||(actor.model>=155&&actor.model<=167))&&
            !world.specialModelNames.count(actor.model))return item.first;
    }
    return -1;
}

static void drawVcsPlayTestActors(unsigned pspAlphaReference,bool waterAfterActors,
        const PoolSurface& pools) {
    if(gActive)gCrashStage.store("drawing actors",std::memory_order_relaxed);
    if (!gActive) return;
    const int32_t victorStandIn=FindScriptedVictor(gMissionEnvironment);
    const bool showLocalPlayer=gMissionEnvironment.playerVisible&&victorStandIn<0;
    auto& visiblePlayerModel=gPlayerModel;
    const auto& visiblePlayerImages=gPlayerImages;
    const auto& visiblePlayerTextureNames=gPlayerTextureNames;
    synchronizeVcsCompiledScriptModels();
    CFrameTraceScope<> actorTiming(gFrameStageTraceEnabled,gFrameTraceStages.actors);
    const auto renderFocus=WorldRenderFocus();
    stopStoriesShaderProgram();
    setupFixedPipelineStoriesLighting(false);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);

    struct CachedTexture {
        GLuint handle = 0;
        const uint8_t* pixels = nullptr;
        int width = 0;
        int height = 0;
    };
    static uint64_t previousGraphicsRevision = UINT64_MAX;
    static bool previousPs2Textures = false;
    static bool previousHdTextures = false;
    static std::vector<CachedTexture> graphicsTextures;
    static std::unordered_map<GLuint,revcs_ray_shadows::ActorTextureCoverage> actorCoverage;
    static CActorDrawCache actorDrawCache;
    static std::vector<std::shared_ptr<const CGameModel>> fragmentGraphicsOwners;
    GLdouble actorProjection[16]{},actorView[16]{};
    glGetDoublev(GL_PROJECTION_MATRIX,actorProjection);
    glGetDoublev(GL_MODELVIEW_MATRIX,actorView);
    CViewFrustum actorVisibility;
    actorVisibility.set(actorProjection,actorView);
    const bool cullScriptActors=MayCullStaticScriptProps(
        gMissionEnvironment.cutscene.playing||gCutsceneActive,
        gMissionEnvironment.camera.active,
        gMeshEffects.enabled(eMeshCategory::World));
    const bool ps2Textures=gStoriesConsoleProfile==2;
    const bool hdTextures=false;
    const bool hdWeapons=false;
    const auto weaponPlatform=gDtzArchive.isPsp()?LeedsPlatform::Psp:LeedsPlatform::Ps2;
    if(previousGraphicsRevision!=gGraphicsRevision){gTaillightTrails={};gHeadlightTrails={};}
    if (previousGraphicsRevision != gGraphicsRevision || previousPs2Textures!=ps2Textures ||
        previousHdTextures!=hdTextures ||
        gHdWeapons.platform()!=(hdWeapons?weaponPlatform:LeedsPlatform::Auto)) {
        for(const auto& entry:graphicsTextures)if(entry.handle) {
            gSurfaceNormals.releaseMaterial(entry.handle);
            glDeleteTextures(1,&entry.handle);
        }
        gWeaponFinish.release();
        gHdWorldTextures.clearPropBindings();
        actorCoverage.clear();graphicsTextures.clear();actorDrawCache.clear();fragmentGraphicsOwners.clear();
        previousGraphicsRevision = gGraphicsRevision;
        previousPs2Textures=ps2Textures;
        previousHdTextures=hdTextures;
        gHdWeapons.setEnabled(hdWeapons,weaponPlatform);
    }
    for(auto owner=fragmentGraphicsOwners.begin();owner!=fragmentGraphicsOwners.end();) {
        const bool alive=std::any_of(gRuntime.detachedLimbs.begin(),gRuntime.detachedLimbs.end(),
            [&](const auto& fragment){return fragment.asset==*owner;});
        if(alive) {++owner;continue;}
        const auto& asset=**owner;
        graphicsTextures.erase(std::remove_if(graphicsTextures.begin(),graphicsTextures.end(),
            [&](const CachedTexture& texture) {
                const bool owned=std::any_of(asset.images.begin(),asset.images.end(),[&](const RgbaImage& image) {
                    return texture.pixels==image.rgba.data()&&texture.width==image.width&&texture.height==image.height;
                });
                if(owned&&texture.handle) {
                    actorCoverage.erase(texture.handle);
                    gSurfaceNormals.releaseMaterial(texture.handle);
                    glDeleteTextures(1,&texture.handle);
                }
                return owned;
            }),graphicsTextures.end());
        actorDrawCache.erase(asset.model);
        owner=fragmentGraphicsOwners.erase(owner);
    }
    std::unordered_map<GLuint,const RgbaImage*> actorSurfaceImages;
    const bool trackActorImages=hdTextures||(gAeroEnabled&&gAeroQuality>=3);
    const auto uploadImage = [&](const RgbaImage& image) -> GLuint {
        if (image.width<=0 || image.height<=0 ||
            image.rgba.size()<size_t(image.width)*size_t(image.height)*4) return GLuint(0);
        const CachedTexture key{0,image.rgba.data(),image.width,image.height};
        const auto found=std::lower_bound(graphicsTextures.begin(),graphicsTextures.end(),key,
            [](const CachedTexture& a,const CachedTexture& b) {
                if(a.pixels!=b.pixels)return std::less<const uint8_t*>{}(a.pixels,b.pixels);
                if(a.width!=b.width)return a.width<b.width;
                return a.height<b.height;
            });
        if (found!=graphicsTextures.end() && found->pixels==key.pixels &&
            found->width==key.width && found->height==key.height) {
            if(trackActorImages)actorSurfaceImages[found->handle]=&image;
            return found->handle;
        }
        GLuint handle = 0;
        glGenTextures(1,&handle);
        if (!handle) return GLuint(0);
        glBindTexture(GL_TEXTURE_2D,handle);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        UploadStoriesTexture(image,ps2Textures);
        graphicsTextures.insert(found,{handle,image.rgba.data(),image.width,image.height});
        if(trackActorImages)actorSurfaceImages[handle]=&image;
        return handle;
    };
    const auto uploadImages = [&](const std::vector<RgbaImage>& images,bool worldProp=false) {
        std::vector<GLuint> textures;
        textures.reserve(images.size());
        for(const auto& image:images) {
            const auto* selected=worldProp?gHdWorldTextures.selectProp(&image,gMissionVm.vcs,
                gDtzArchive.isPsp(),false):&image;
            textures.push_back(uploadImage(*selected));
        }
        return textures;
    };
    const auto playerTextures=uploadImages(visiblePlayerImages);
    const auto charredTextures=uploadImages(gCharredVehicleImages);
    std::vector<std::vector<GLuint>> pedestrianTextures(gPedestrianAssets.size());
    std::vector<std::vector<GLuint>> vehicleTextures(gVehicleAssets.size());
    std::vector<std::vector<GLuint>> weaponTextures(gWeaponAssets.size());
    std::vector<uint8_t> vehicleTexturesResolved(vehicleTextures.size(),0);
    std::vector<uint8_t> weaponTexturesResolved(weaponTextures.size(),0);
    const auto pedestrianTextureHandles = [&](size_t model)->const std::vector<GLuint>& {
        auto& handles=pedestrianTextures[model];
        if(handles.empty())handles=uploadImages(gPedestrianAssets[model].images);
        return handles;
    };
    const auto vehicleTextureHandles = [&](size_t model)->const std::vector<GLuint>& {
        if(!vehicleTexturesResolved[model]) {
            vehicleTextures[model]=uploadImages(gVehicleAssets[model].images);
            vehicleTexturesResolved[model]=1;
        }
        return vehicleTextures[model];
    };
    const auto weaponTextureHandles = [&](size_t model)->const std::vector<GLuint>& {
        if(!weaponTexturesResolved[model]) {
            weaponTextures[model]=uploadImages(gHdWeapons.select(gWeaponAssets[model]).images);
            weaponTexturesResolved[model]=1;
        }
        return weaponTextures[model];
    };
    std::map<const CGameModel*,std::vector<GLuint>> sharedWheelTextures;
    const auto sharedWheelTextureHandles = [&](const CGameModel& model)->const std::vector<GLuint>& {
        auto found=sharedWheelTextures.find(&model);
        if(found==sharedWheelTextures.end())
            found=sharedWheelTextures.emplace(&model,uploadImages(model.images)).first;
        return found->second;
    };
    const auto& playerColors=visiblePlayerModel.previewMaterialColors();
    const std::vector<std::array<uint8_t,3>> noPalette;
    const auto compiledAssetVisible=[&](const CGameModel& asset,
        const std::array<float,16>& transform) {
        bool directXActive=false;
#ifdef REVCS_ENABLE_DIRECTX
        directXActive=VcsDx::active();
#endif
        if(!MayCullScriptAsset(cullScriptActors,
            gMissionEnvironment.introMissionProtected,
            asset.model.modelKind()==eModelKind::SimpleModel,directXActive))return true;
        const auto& metadata=actorDrawCache.get(asset.model,asset.materialColors);
        CMeshBounds bounds;
        bounds.minimum={metadata.bounds[0],metadata.bounds[1],metadata.bounds[2]};
        bounds.maximum={metadata.bounds[3],metadata.bounds[4],metadata.bounds[5]};
        bounds.valid=std::all_of(bounds.minimum.begin(),bounds.minimum.end(),
            [](double value){return std::isfinite(value);})&&
            std::all_of(bounds.maximum.begin(),bounds.maximum.end(),
            [](double value){return std::isfinite(value);});
        return actorVisibility.visible(bounds,transform.data());
    };

    static CAeroShadowBudget actorShadowBudgeting;
    const unsigned aeroActorShadowBudget=actorShadowBudgeting.update(std::chrono::steady_clock::now());
    unsigned aeroActorShadowCount=0;
    gActorShadowPasses={};
    bool vehicleShadowForWheels=false;
    GLfloat shadowProjection[16]{};
    if(gAeroEnabled&&gAeroQuality==4)std::copy_n(actorProjection,16,shadowProjection);
    bool aeroPlayerShadowSeen=false;
    const auto& cutsceneState=gMissionEnvironment.cutscene;
    const bool nativeActorCutscene=cutsceneState.loaded&&(cutsceneState.playing||cutsceneState.finished)&&
        gNativeCutscene.scene().ready();
    const float playerHeadSpeed = gRuntime.occupiedVehicle >= 0 &&
        size_t(gRuntime.occupiedVehicle) < gRuntime.vehicles.size() ?
        std::fabs(gRuntime.vehicles[size_t(gRuntime.occupiedVehicle)].speed) * 0.18f :
        gRuntime.movementSpeed;
    const CHeadMotion playerHeadMotion{gRuntime.health > 0 ? playerHeadSpeed : -1.0f, 0, true,VoicePose(0)};
    auto renderActor = [&](CHeadMotion headMotion, const CModelFile& model, const std::vector<CModelPoint>& sourcePosed,
                           const std::vector<GLuint>& textures, const std::vector<std::string>& textureNames,
                           float x, float y, float z, float yaw, float height,
                           const std::vector<uint32_t>& colors,const std::vector<std::array<uint8_t,3>>& palette,
                           size_t variation,bool pedestrian,bool boat=false,bool item=false,
                           const CVehicleDefinition* vehicleDefinition=nullptr,int primary=-1,int secondary=-1,
                           const CVehicle* vehicleRuntime=nullptr,bool seated=false,bool sharedWheels=false,uint8_t actorAlpha=255,
                           const std::array<uint32_t,6>* clothingColors=nullptr,bool charredWheel=false,bool inheritDeformation=false,
                           const std::array<float,3>* lightEntityPosition=nullptr,bool sharedWheelComponent=false,
                           eTrafficPaint trafficPaint=eTrafficPaint::Original,
                           const VcsDismemberment::Mesh* severedMesh=nullptr,
                           float bodyWidth=1.0f,
                           eWeaponHolder weaponHolder=eWeaponHolder::None,
                           int cutoutReference=0) {
        const bool heldWeapon=weaponHolder!=eWeaponHolder::None;
        const bool charred=charredWheel||(vehicleRuntime&&vehicleRuntime->charred);
        const auto* finish=vehicleRuntime&&!sharedWheelComponent&&trafficPaint==eTrafficPaint::Original?
            VcsExtendedPaint::select(gRuntime,*vehicleRuntime):nullptr;
        const bool vehicleMaterial=vehicleDefinition||vehicleRuntime||sharedWheelComponent||
            model.modelKind()==eModelKind::VehicleModel;
        const bool skinnedCutscene=ActorIsSkinnedCutscene(model);
        const bool characterMaterial=!vehicleMaterial&&(pedestrian||
            model.modelKind()==eModelKind::PedModel||skinnedCutscene);
        if(DebugRender.enabled) {
            if(!DebugRender.fading&&actorAlpha<255)return;
            if(vehicleMaterial&&(!DebugRender.vehicles||(boat&&!DebugRender.boats)))return;
            if((characterMaterial||heldWeapon)&&!DebugRender.peds)return;
            if(!characterMaterial&&!vehicleMaterial&&!heldWeapon&&!DebugRender.objects)return;
        }
        const float actorEyeX=gStoriesView[0]*x+gStoriesView[4]*y+gStoriesView[8]*z+gStoriesView[12];
        const float actorEyeY=gStoriesView[1]*x+gStoriesView[5]*y+gStoriesView[9]*z+gStoriesView[13];
        const float actorEyeZ=gStoriesView[2]*x+gStoriesView[6]*y+gStoriesView[10]*z+gStoriesView[14];
        const float actorDistanceSquared=actorEyeX*actorEyeX+actorEyeY*actorEyeY+actorEyeZ*actorEyeZ;
        const bool ultraActorDetail=gAeroEnabled&&gAeroQuality==4;
        float hullWaterHeight=0,hullSun=0;
        if(boat&&vehicleMaterial&&ultraActorDetail&&gDisplaySettings.showWater&&
            !gRuntime.waterIsLava&&WaterVisibleInArea(gRuntime.visibleArea)&&
            (!vehicleRuntime||!vehicleRuntime->craneCarried)&&
            NativeWaterHeight(gDtzArchive.nativeWorld(),x,y,hullWaterHeight)) {
            const auto& sky=gStoriesSky.state();
            hullSun=VcsAeroCelestial(sky.sunDirectionZ,sky.moonDirectionZ,sky.moon.a,sky.rainIntensity).sun;
        }
        const bool closeActorDetail=std::isfinite(actorDistanceSquared)&&actorDistanceSquared<30.0f*30.0f;
        const bool gpuActorTessellation=(characterMaterial||vehicleMaterial)&&!severedMesh&&
            (!item||vehicleMaterial||model.modelKind()==eModelKind::PedModel||skinnedCutscene)&&
            closeActorDetail&&
            (AeroTessellationEnabled()||(VcsDx::direct3D11()&&VcsDx::tessellationAvailable11()&&gAeroEnabled&&gAeroQuality==4&&
                !gNeoEnabled&&gStoriesConsoleProfile<0));
        const bool clothingMaterial=pedestrian||
            (severedMesh&&model.modelKind()==eModelKind::PedModel);
        const bool weaponMaterial=item&&VcsReflectionWeaponModel(model);
        const bool hdActor=hdTextures&&(characterMaterial||vehicleMaterial)&&!weaponMaterial&&
            !charred&&!(item&&severedMesh);
        const auto& bindPoints=model.previewPoints();
        if(sourcePosed.empty()||(!severedMesh&&sourcePosed.size()!=bindPoints.size()))return;
        if(pedestrian&&!severedMesh&&sourcePosed.data()==bindPoints.data()) {
            gAnimationStatus="A skeletal actor has no sampled animation pose.";
            return;
        }
        const auto* nativePosed=severedMesh?&severedMesh->points:&sourcePosed;
        std::vector<CModelPoint> headPoints;
        if(!severedMesh&&ApplyHeadCheat(model,sourcePosed,
            gRuntime.cheats.headMode,gMissionVm.vcs,headMotion,gAnimationTime,headPoints))nativePosed=&headPoints;
        std::vector<CModelPoint> componentPoints;
        if(vehicleRuntime&&vehicleRuntime->nativeDefinition.vcsJetSki()) {
            if(!VcsJetSkiChassisPose(vehicleRuntime->nativeDefinition.vcsJetSkiChassis,
                VcsJetSkiNativeAngularZ(*vehicleRuntime),sourcePosed,componentPoints)) {
                gRuntime.vehiclePhysicsError="The VCS JetSki cannot be positioned correctly.";return;
            }
            nativePosed=&componentPoints;
        }
        std::vector<CModelPoint> speaking;
        if(characterMaterial&&!skinnedCutscene&&!severedMesh&&headMotion.speed>=0.f&&headMotion.speech.opening>.001f&&
            PoseHdSpeech(model,*nativePosed,headMotion.speech,speaking))nativePosed=&speaking;
        std::vector<CModelPoint> blinking;
        if(characterMaterial&&!severedMesh&&headMotion.speed>=0.f) {
            const auto identity=headMotion.identity^uint32_t(reinterpret_cast<uintptr_t>(&model)>>4);
            const float clock=skinnedCutscene?float(gMissionEnvironment.cutscene.elapsedMilliseconds)*.001f:
                float(gAnimationTime);
            if(BlinkPose(model,*nativePosed,BlinkAmount(clock,identity,skinnedCutscene),blinking))
                nativePosed=&blinking;
        }
        std::shared_ptr<const CSubdivMesh> subdiv;
        std::vector<CModelPoint> subdivPosed;
        if(!severedMesh&&!gpuActorTessellation&&gAeroEnabled&&VcsAeroQuality(gAeroQuality).subdivision&&
            (!ultraActorDetail||closeActorDetail)&&
            ShouldSubdivideActor(vehicleMaterial,characterMaterial)){
            CFrameTraceScope<> subdivisionTiming(gFrameStageTraceEnabled,gFrameTraceStages.actorSubdivision);
            subdiv=AeroSubdivide(bindPoints,model.previewTriangles(),model.previewTexcoords(),model.previewPrelights(),
                SubdivisionPreservesVehicleDetails(vehicleMaterial,sharedWheelComponent),
                &model.previewSkinWeights());
            if(subdiv&&!PoseSubdivision(*subdiv,*nativePosed,subdivPosed))subdiv.reset();
        }
        const auto& points=subdiv?subdivPosed:*nativePosed;
        const auto& triangles=severedMesh?severedMesh->triangles:subdiv?subdiv->triangles:model.previewTriangles();
        const auto& uvs=severedMesh?severedMesh->texcoords:subdiv?subdiv->uv:model.previewTexcoords();
        const auto& actorPrelights=severedMesh?severedMesh->prelights:
            subdiv?subdiv->colours:model.previewPrelights();
        const float pspCameraFactor=gStoriesConsoleProfile==3?PspCameraLodFactor():0.0f;
        if(triangles.empty())return;
        const auto& metadata=actorDrawCache.get(model,colors);
        const float minX=metadata.bounds[0],minY=metadata.bounds[1],minZ=metadata.bounds[2];
        const float maxX=metadata.bounds[3],maxY=metadata.bounds[4],maxZ=metadata.bounds[5];
        const float maxSpan = std::max(0.001f, std::max(maxX - minX, std::max(maxY - minY, maxZ - minZ)));
        const float scale = pedestrian&&!seated ? std::clamp(height / maxSpan, 0.001f, 10.0f) : 1.0f;
        auto category=pedestrian||model.modelKind()==eModelKind::PedModel||
            model.modelKind()==eModelKind::CutsceneModel?eMeshCategory::Characters:
            vehicleDefinition||vehicleRuntime||model.modelKind()==eModelKind::VehicleModel?
                eMeshCategory::Cars:eMeshCategory::World;
        if(heldWeapon)category=eMeshCategory::Weapons;
        if(category==eMeshCategory::World&&item&&(gMeshEffects.enabled(eMeshCategory::Weapons)||
            gMeshEffects.enabled(eMeshCategory::World)))
            if(gHdWeapons.owns(model)||std::any_of(gWeaponAssets.begin(),gWeaponAssets.end(),
                [&](const auto& weapon){return &weapon.model==&model;}))category=eMeshCategory::Weapons;
        glPushMatrix();
        if(vehicleDefinition&&vehicleRuntime&&!pedestrian&&!item) {
            const auto frame=VehicleRenderFrame(*vehicleDefinition,{x,y,z},yaw,minZ,vehicleRuntime->suspension,
                vehicleRuntime->bodyRoll-vehicleRuntime->roadRoll,vehicleRuntime->bodyPitch+vehicleRuntime->roadPitch,boat,
                vehicleRuntime->craneCarried?&vehicleRuntime->craneFrame:nullptr,vehicleRuntime->bikeVisualLean);
            glMultMatrixf(frame.data());
        } else {
            glTranslatef(x,y,z);
            glRotatef(yaw-(pedestrian?PedModelForwardAngle(model):item?0.0f:90.0f),0,0,1);
            glScalef(scale*bodyWidth,scale*bodyWidth,scale);
            if(pedestrian&&!seated)glTranslatef(-(minX+maxX)*.5f,-(minY+maxY)*.5f,-minZ);
            else if(!pedestrian&&!boat&&!item)glTranslatef(0,0,-minZ);
        }
        if(!inheritDeformation&&gMeshEffects.enabled(category)) {
            const auto effect=MeshEffectTransform(gMeshEffects,category,
                metadata.bounds,gAnimationTime,variation);
            glMultMatrixf(effect.data());
        }
        if(!vehicleRuntime&&!gMeshEffects.enabled(category)&&
            (!inheritDeformation||!gMeshEffects.enabled(eMeshCategory::Cars))&&!VcsDx::active()) {
            GLdouble clipProjection[16]{},clipModelView[16]{};
            glGetDoublev(GL_PROJECTION_MATRIX,clipProjection);
            glGetDoublev(GL_MODELVIEW_MATRIX,clipModelView);
            if(ActorOutsideClip(points,clipProjection,clipModelView)) {
                glPopMatrix();
                return;
            }
        }
        const bool ps2NativeNormals=gStoriesConsoleProfile==2;
        const bool missingNormals=std::any_of(points.begin(),points.end(),
            [ps2NativeNormals](const CModelPoint& point) {
                return !point.hasNormal&&!point.hasEnvironmentNormal&&!(ps2NativeNormals&&point.hasPs2Normal);
            });
        const auto actorNormals=missingNormals?buildPreviewGouraudNormals(points,triangles):
            std::vector<CModelPoint>{};
        glDisable(GL_TEXTURE_2D);
        const auto& materialNames=model.previewMaterialTextureNames();
        const auto& materialEffects=model.previewMaterialEffects();
        const auto& materialEnvironments=model.previewMaterialEnvironmentNames();
        const auto& uvAnimations=model.previewMaterialUVAnimations();
        const auto& rslUVAnimations=model.previewRslUVAnimations();
        std::vector<GLuint> materialTextures(materialNames.size(),0);
        std::vector<GLuint> materialNormalTextures(materialNames.size(),0);
        std::vector<std::array<float,2>> materialDetailTexels(materialNames.size());
        std::vector<GLuint> materialMicroNormalTextures(materialNames.size(),0);
        std::vector<eAeroCharacterMaterial> characterMaterials(materialNames.size(),
            eAeroCharacterMaterial::Unknown);
        std::vector<GLuint> environmentTextures(materialNames.size(),0);
        const bool aeroCharacterDetails = gAeroEnabled && gAeroQuality == 4 && characterMaterial;
        CGaze eyeMesh;
        if(skinnedCutscene&&aeroCharacterDetails&&VcsDx::direct3D11()&&!subdiv&&!severedMesh)
            eyeMesh.sample(model,points);
        const auto& cutsceneEye=eyeMesh.side;
        const bool propSurface=gAeroEnabled&&gAeroQuality>=3&&!characterMaterial&&
            !gHdWeapons.owns(model)&&std::none_of(gWeaponAssets.begin(),gWeaponAssets.end(),[&](const auto& weapon){return &weapon.model==&model;});
        const bool characterDetail=aeroCharacterDetails;
        const bool actorNormalMaps=(characterDetail||propSurface)&&(!VcsDx::active()||VcsDx::direct3D11());
        std::vector<std::string> normalizedTextureNames;
        normalizedTextureNames.reserve(textureNames.size());
        for(const auto& name:textureNames)normalizedTextureNames.push_back(normalizeMaterialTextureName(name));
        const bool nativeVehicleMaterials=VcsRetailModelTextures::usesNativeVehicleMaterials(model);
        std::vector<size_t> diffuseTextureSlots;
        for (size_t texture = 0; texture < normalizedTextureNames.size() && texture < textures.size(); ++texture) {
            if (ActorDiffuseTextureAllowed(normalizedTextureNames[texture],characterMaterial||propSurface))
                diffuseTextureSlots.push_back(texture);
        }
        for(size_t material=0;material<materialNames.size();++material) {
            const auto name=normalizeMaterialTextureName(nativeVehicleMaterials ?
                VcsRetailModelTextures::materialName(model,material) : MaterialTextureName(model,material));
            if(aeroCharacterDetails) characterMaterials[material]=AeroCharacterMaterial(name);
            if(nativeVehicleMaterials&&name.empty())continue;
            size_t diffuse = normalizedTextureNames.size();
            for(size_t texture=0;texture<normalizedTextureNames.size()&&texture<textures.size();++texture) {
                if(name==normalizedTextureNames[texture] &&
                    ActorDiffuseTextureAllowed(normalizedTextureNames[texture],characterMaterial||propSurface)) {
                    diffuse=texture; break;
                }
            }
            const bool unnamedMaterial=!name.empty() && (name.front()=='<' ||
                name.find("texture")==0 || name.find("material")==0);
            if(!nativeVehicleMaterials && diffuse==normalizedTextureNames.size() &&
                !diffuseTextureSlots.empty() && unnamedMaterial) {
                // # A normal map is never a diffuse fallback for a character.
                if(pedestrian || diffuseTextureSlots.size()==1 || material<diffuseTextureSlots.size())
                    diffuse=diffuseTextureSlots[material%diffuseTextureSlots.size()];
            }
            if (diffuse < textures.size()) {
                materialTextures[material]=textures[diffuse];
            }
            if(hdActor&&materialTextures[material]&&diffuse<normalizedTextureNames.size()&&
                ActorDiffuseTextureAllowed(normalizedTextureNames[diffuse],true)) {
                const auto found=actorSurfaceImages.find(materialTextures[material]);
                if(found!=actorSurfaceImages.end()) {
                    const auto* native=found->second;
                    const auto* selected=gHdWorldTextures.selectProp(native,true,gDtzArchive.isPsp(),true);
                    if(selected!=native) {
                        const GLuint handle=uploadImage(*selected);
                        if(handle)materialTextures[material]=handle;
                    }
                }
            }
            if (aeroCharacterDetails && diffuse < normalizedTextureNames.size() &&
                characterMaterials[material]==eAeroCharacterMaterial::Unknown)
                characterMaterials[material]=AeroCharacterMaterial(normalizedTextureNames[diffuse]);
            if (actorNormalMaps && diffuse < normalizedTextureNames.size()) {
                const size_t normal=ActorNormalTextureIndex(normalizedTextureNames,diffuse);
                if((propSurface||characterDetail)&&diffuse<textures.size()) {
                    const auto imageAt=[&](size_t slot)->const RgbaImage* {
                        if(slot>=textures.size())return nullptr;
                        const auto found=actorSurfaceImages.find(textures[slot]);
                        return found==actorSurfaceImages.end()?nullptr:found->second;
                    };
                    const auto displayed=actorSurfaceImages.find(materialTextures[material]);
                    if(displayed!=actorSurfaceImages.end()){
                        const auto* source=displayed->second;
                        const size_t height=ActorBumpTextureIndex(normalizedTextureNames,diffuse);
                        if(!VcsDx::active())pglActiveTexture(GL_TEXTURE0+3);
                        materialNormalTextures[material]=gSurfaceNormals.bind(materialTextures[material],*source,nullptr,imageAt(normal),imageAt(height));
                        if(!VcsDx::active())pglActiveTexture(GL_TEXTURE0);
                        else glBindTexture(GL_TEXTURE_2D,materialTextures[material]);
                        materialDetailTexels[material]={1.f/source->width,1.f/source->height};
                    }
                }else if(normal<textures.size())materialNormalTextures[material]=textures[normal];
                const size_t micro=ActorMicroNormalTextureIndex(normalizedTextureNames,diffuse);
                if (micro < textures.size()) materialMicroNormalTextures[material]=textures[micro];
            }
        }
        std::vector<uint8_t> chromeMaterials(materialEnvironments.size());
        for(size_t material=0;material<materialEnvironments.size();++material) {
            const std::string name=normalizeMaterialTextureName(materialEnvironments[material]);
            chromeMaterials[material]=name=="chromeenv";
            if(name.empty()||material>=environmentTextures.size())continue;
            for(size_t texture=0;texture<normalizedTextureNames.size()&&texture<textures.size();++texture)
                if(name==normalizedTextureNames[texture]) {
                    environmentTextures[material]=textures[texture];break;
                }
        }
        const auto& damagedParts=metadata.damagedParts;
        const auto poseActorPoint=[&](CModelPoint point,const CModelTriangle& triangle) {
        if (vehicleRuntime && triangle.vehicleWheel) {
            const auto& definition = vehicleRuntime->nativeDefinition;
            const size_t wheel = VehicleTyreIndex(definition.twoWheels(),
                triangle.vehicleFrontWheel, triangle.vehiclePivot.x < definition.previewRoot[12]);
            if(vehicleRuntime->tyreStatus[wheel]==VcsVehicleTyres::Burst&&!damagedParts.count(triangle.vehiclePart))
                DeformFlatWheel(point,triangle.vehiclePivot,
                    definition.wheelRadius(!triangle.vehicleFrontWheel,vehicleRuntime->wheelRadius));
            point=AnimateVehicleWheel(point,triangle.vehiclePivot,
                triangle.vehicleFrontWheel?vehicleRuntime->wheelRotation:vehicleRuntime->rearWheelRotation,
                VehicleWheelSteer(vehicleRuntime->originalDrivingSettings.mode,definition,
                    triangle.vehicleFrontWheel,triangle.vehiclePivot.x,vehicleRuntime->steeringAngle,
                    vehicleRuntime->handbrake,vehicleRuntime->speed),vehicleRuntime->tyreStatus[wheel],
                definition.twoWheels(),triangle.vehicleFrontWheel);
        }
        if(vehicleRuntime&&triangle.vehicleWheel&&vehicleRuntime->nativeDefinition.hasNativeSuspension) {
            const auto& definition=vehicleRuntime->nativeDefinition;
            for(size_t wheel=0;wheel<definition.wheels.size()&&wheel<vehicleRuntime->wheelPositions.size();++wheel) {
                const auto& pivot=definition.wheels[wheel].previewPivot;
                if(std::fabs(pivot[0]-triangle.vehiclePivot.x)+std::fabs(pivot[1]-triangle.vehiclePivot.y)+
                    std::fabs(pivot[2]-triangle.vehiclePivot.z)>.0001f)continue;
                point.z+=vehicleRuntime->wheelPositions[wheel]-definition.wheels[wheel].nativeZ;break;
            }
        }
        if(vehicleRuntime)point=AnimateVehiclePanel(point,triangle.vehiclePivot,
            triangle.vehiclePart,vehicleRuntime->doorOpenRatios,
            vehicleRuntime->bonnetOpenRatio,vehicleRuntime->bootOpenRatio);
        if(vehicleRuntime&&vehicleRuntime->nativeDefinition.hasNativeForklift)
            point=AnimateForklift(point,triangle.vehiclePart,
                vehicleRuntime->nativeDefinition.forkliftPart,vehicleRuntime->forklift);
        if (vehicleRuntime && vehicleRuntime->nativeDefinition.domain == eVehicleDomain::Air)
            point = AnimateAircraftRotor(point, triangle.vehiclePivot, triangle.vehiclePart,
                vehicleRuntime->rotorAngle, AircraftRotorFacesForward(vehicleRuntime->nativeDefinition));
        point=MeshEffectVertex(gMeshEffects,category,metadata.bounds,
            gAnimationTime,variation,point);
            return point;
        };
        CFirstPersonBody firstPersonBody;
        if(headMotion.localPlayer&&gCamera.firstPersonBodyVisible())
            firstPersonBody.prepare(model,severedMesh?gRuntime.playerDismemberment.body.get():nullptr,subdiv.get());
        const auto visibleActorTriangle=[&](const CModelTriangle& triangle) {
            if(DebugRender.enabled&&DebugRender.wheelsOnly&&vehicleMaterial&&!sharedWheelComponent&&
                !triangle.vehicleWheel)return false;
            if(!firstPersonBody.headWeight.empty()&&firstPersonBody.hides(triangle))return false;
            if(charred&&triangle.materialIndex<colors.size()&&uint8_t(colors[triangle.materialIndex]>>24)<255)return false;
            if(triangle.vehicleWheel&&(sharedWheels||(vehicleRuntime&&vehicleRuntime->charred)))return false;
            if(!vehicleRuntime)return !triangle.damagedPart;
            if(triangle.vehicleWheel) {
                const auto& definition=vehicleRuntime->nativeDefinition;
                const size_t tyre=VehicleTyreIndex(definition.twoWheels(),
                    triangle.vehicleFrontWheel,triangle.vehiclePivot.x<definition.previewRoot[12]);
                if(vehicleRuntime->tyreStatus[tyre]==VcsVehicleTyres::Missing)return false;
                if(damagedParts.count(triangle.vehiclePart))
                    return triangle.damagedPart==(vehicleRuntime->tyreStatus[tyre]==VcsVehicleTyres::Burst);
            }
            if(vehicleRuntime->explicitComponents&&
                !VehicleExtraVisible(triangle.vehicleExtraIndex,vehicleRuntime->components))return false;
            return VehiclePartVisible(triangle.vehiclePart,triangle.damagedPart,
                damagedParts.count(triangle.vehiclePart)!=0,vehicleRuntime->visiblyDamaged,
                vehicleRuntime->doorDamage,&vehicleRuntime->panelDamage);
        };
        const bool highSelfShadow=gAeroEnabled&&gAeroQuality==4;
        bool actorShadowMatrixPushed=false;
        bool dxActorShadowActive=false;
        GLint actorShadowPreviousMatrix=GL_MODELVIEW,actorShadowPreviousActive=GL_TEXTURE0;
        GLint actorShadowTextureUnits=0;
        const bool playerShadow=headMotion.localPlayer&&!item;
        const bool occupiedVehicleShadow=vehicleRuntime&&!sharedWheelComponent&&!item&&
            gRuntime.occupiedVehicle>=0&&
            size_t(gRuntime.occupiedVehicle)<gRuntime.vehicles.size()&&
            vehicleRuntime==&gRuntime.vehicles[size_t(gRuntime.occupiedVehicle)];
        const bool scriptedVictor=victorStandIn>=0&&characterMaterial&&headMotion.identity==uint32_t(victorStandIn)&&
            IsVictorCharacterModel(model);
        const bool priorityShadow=playerShadow||occupiedVehicleShadow||skinnedCutscene||scriptedVictor||
            weaponHolder==eWeaponHolder::LocalPlayer;
        const bool nativeCutsceneModel=model.modelKind()==eModelKind::CutsceneModel;
        const auto subject=heldWeapon?eShadowSubject::HeldWeapon:
            !vehicleMaterial?eShadowSubject::Character:
            vehicleDefinition&&vehicleDefinition->twoWheels()?eShadowSubject::Motorcycle:
            eShadowSubject::Vehicle;
        if(&model==&visiblePlayerModel)aeroPlayerShadowSeen=true;
        const bool legacyBudget=aeroActorShadowCount<(aeroPlayerShadowSeen?aeroActorShadowBudget:aeroActorShadowBudget-1);
        const bool shadowEligible=gAeroEnabled&&gAeroQuality>=3&&actorAlpha>=128&&
            (highSelfShadow?(!sharedWheelComponent&&(characterMaterial||vehicleMaterial||heldWeapon)):
                (gAeroShadowReady&&legacyBudget&&category==eMeshCategory::Characters&&!item&&
                    !gMeshEffects.spatial(category)));
        GLfloat actorView[16]{};
        float shadowDistanceSquared=std::numeric_limits<float>::infinity();
        const unsigned raysUsed=VcsDx::aeroActorRayCount();
        const bool rayProfile=ultraActorDetail&&gOpenGlRenderMode==eOpenGlRenderMode::Stories&&
            VcsDx::direct3D11()&&!gSafeGraphicsStartup;
        bool shadowCandidate=false,rayCandidate=false;
        if(shadowEligible) {
            glGetFloatv(GL_MODELVIEW_MATRIX,actorView);
            std::array<float,3> center{(minX+maxX)*.5f,(minY+maxY)*.5f,(minZ+maxZ)*.5f};
            if(nativeCutsceneModel) {
                // # CUT vertices include the actor's displacement from the shared scene origin.
                std::array<float,3> low{},high{};
                low.fill(std::numeric_limits<float>::infinity());
                high.fill(-std::numeric_limits<float>::infinity());
                for(const auto& vertex:points) {
                    const float value[]={vertex.x,vertex.y,vertex.z};
                    for(unsigned i=0;i<3;++i)if(std::isfinite(value[i])) {
                        low[i]=std::min(low[i],value[i]);
                        high[i]=std::max(high[i],value[i]);
                    }
                }
                for(unsigned i=0;i<3;++i)center[i]=(low[i]+high[i])*.5f;
            }
            shadowDistanceSquared=ActorDistanceSquared(gStoriesView,actorView,center);
            shadowCandidate=highSelfShadow?gActorShadowPasses.allows(subject,priorityShadow,
                shadowDistanceSquared,aeroActorShadowBudget):shadowDistanceSquared<=50.f*50.f;
            // # A nearby actor can still use the contact pass if another model # spent this class's last depth map. Both passes share the clip test.
            rayCandidate=(shadowCandidate||shadowDistanceSquared<=10.f*10.f)&&
                revcs_ray_shadows::actorRayEligible(rayProfile,characterMaterial,vehicleMaterial,
                    nativeCutsceneModel,actorAlpha,shadowDistanceSquared,raysUsed,priorityShadow,heldWeapon);
            if((shadowCandidate||rayCandidate)&&highSelfShadow&&!priorityShadow&&!gMeshEffects.spatial(category)&&
                ActorOutsideClip(points,shadowProjection,actorView))shadowCandidate=rayCandidate=false;
        }
        if(shadowCandidate&&!VcsDx::active())
            glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&actorShadowTextureUnits);
        const bool glSelfShadowSupport=!VcsDx::active()&&actorShadowTextureUnits>=5&&
            pglActiveTexture&&pglUseProgram&&aeroGenFramebuffers&&aeroBindFramebuffer&&
            aeroFramebufferTexture2D&&aeroCheckFramebufferStatus&&aeroDeleteFramebuffers;
        if(shadowCandidate&&(glSelfShadowSupport||(highSelfShadow&&VcsDx::active()))) {
            CFrameTraceScope<> selfShadowTiming(gFrameStageTraceEnabled,gFrameTraceStages.actorSelfShadows);
            std::map<uint32_t,std::vector<const CModelTriangle*>> shadowBatches;
            std::vector<CModelPoint> shadowBounds(2);
            shadowBounds[0].x=shadowBounds[0].y=shadowBounds[0].z=std::numeric_limits<float>::infinity();
            shadowBounds[1].x=shadowBounds[1].y=shadowBounds[1].z=-std::numeric_limits<float>::infinity();

            for(const auto& triangle:triangles) {
                if(!visibleActorTriangle(triangle)||triangle.a>=points.size()||triangle.b>=points.size()||
                    triangle.c>=points.size())continue;
                shadowBatches[triangle.materialIndex].push_back(&triangle);
                for(const auto index:{triangle.a,triangle.b,triangle.c}) {
                    const auto point=poseActorPoint(points[index],triangle);
                    if(!std::isfinite(point.x)||!std::isfinite(point.y)||!std::isfinite(point.z))continue;
                    shadowBounds[0].x=std::min(shadowBounds[0].x,point.x);
                    shadowBounds[0].y=std::min(shadowBounds[0].y,point.y);
                    shadowBounds[0].z=std::min(shadowBounds[0].z,point.z);
                    shadowBounds[1].x=std::max(shadowBounds[1].x,point.x);
                    shadowBounds[1].y=std::max(shadowBounds[1].y,point.y);
                    shadowBounds[1].z=std::max(shadowBounds[1].z,point.z);
                }
            }
            const auto drawActorCaster=[&]() {
                    for(const auto& entry:shadowBatches) {
                        const GLuint texture=charred&&!charredTextures.empty()&&!charredWheel?charredTextures.front():
                            entry.first<materialTextures.size()?materialTextures[entry.first]:0;
                        const uint8_t materialAlpha=entry.first<colors.size()?uint8_t(colors[entry.first]>>24):255;
                        const float opacity=float(materialAlpha)*float(actorAlpha)/(255.0f*255.0f);
                        if(opacity<=.5f)continue;
                        if(texture){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);}
                        else glDisable(GL_TEXTURE_2D);
                        glColor4f(1,1,1,opacity);
                        glBegin(GL_TRIANGLES);
                        for(const auto* triangle:entry.second) {
                            bool finite=true;
                            for(const auto index:{triangle->a,triangle->b,triangle->c}) {
                                const auto& point=points[index];
                                finite=finite&&std::isfinite(point.x)&&std::isfinite(point.y)&&std::isfinite(point.z);
                            }
                            if(!finite)continue;
                            for(const auto index:{triangle->a,triangle->b,triangle->c}) {
                                const auto uv=index<uvs.size()?uvs[index]:CModelTexcoord{};
                                float u=std::isfinite(uv.u)?uv.u:0.0f,v=std::isfinite(uv.v)?uv.v:0.0f;
                                if(entry.first<rslUVAnimations.size()&&rslUVAnimations[entry.first].animated()) {
                                    const auto animated=rslUVAnimations[entry.first].transform(u,v,gAnimationTime);
                                    u=animated[0];v=animated[1];
                                } else if(entry.first<uvAnimations.size()) {
                                    const auto animated=uvAnimations[entry.first].transform(u,v,gAnimationTime);
                                    u=animated[0];v=animated[1];
                                }
                                glTexCoord2f(u,v);
                                const auto point=poseActorPoint(points[index],*triangle);glVertex3f(point.x,point.y,point.z);
                            }
                        }
                        glEnd();
                    }
                };
            const bool interior=highSelfShadow&&UltraTemporalRecording?!UltraFrame.outdoors:
                gActive&&(gRuntime.visibleArea!=0||gMissionEnvironment.area!=0);
            const auto& actorSky=gStoriesSky.state();
            const float directionalEnergy=gAeroNightLight.active?
                .2126f*gAeroNightLight.direct[0]+.7152f*gAeroNightLight.direct[1]+.0722f*gAeroNightLight.direct[2]:
                gAeroSunVisibility*(.2126f*actorSky.directional.r+.7152f*actorSky.directional.g+.0722f*actorSky.directional.b);
            CAeroActorShadowLight actorLight(shadowBounds,actorView,
                {gAeroLightEye[0],gAeroLightEye[1],gAeroLightEye[2]},highSelfShadow?directionalEnergy:1.0f,
                !highSelfShadow||!interior);
            if(highSelfShadow&&gActive&&gPlayerCameraEnabled&&gArchiveSoloResourceId<0&&
                (!VcsDx::active()||VcsDx11::active())) {
                for(unsigned index=0;index<gAeroMaterialLights.count;++index) {
                    const auto& position=gAeroMaterialLights.positionsAndRadii[index];
                    const auto& color=gAeroMaterialLights.colorsAndCutoffs[index];
                    const auto& direction=gAeroMaterialLights.directionsAndWet[index];
                    actorLight.consider({position[0],position[1],position[2]},{color[0],color[1],color[2]},
                        position[3],{direction[0],direction[1],direction[2]},color[3]);
                }
                for(const auto& light:AeroShadowClusterLights())
                    actorLight.considerWorld(light.position,light.color,light.radius,light.direction,
                        light.directional?light.coneCosine:-1.0f,gAeroView);
            }
            if(highSelfShadow&&!actorLight.valid&&actorLight.boundsValid) {
                // # The material shader still uses the game's key light in rooms without a local lamp.
                const auto key=gAeroNightLight.active?gAeroNightLight.direction:StoriesLightDirection(actorSky);
                std::array<float,3> eyeKey{};
                for(unsigned i=0;i<3;++i)
                    eyeKey[i]=gStoriesView[i]*key[0]+gStoriesView[i+4]*key[1]+gStoriesView[i+8]*key[2];
                actorLight=CAeroActorShadowLight(shadowBounds,actorView,eyeKey,1.f,true);
            }
            const auto* actorLocalPosition=actorLight.local?&actorLight.position:nullptr;
            bool selfShadowDrawn=false;
            if(!shadowBatches.empty()&&actorLight.valid) {
                if(VcsDx::active()) {
                    const auto frame=AeroActorFrame(shadowBounds,actorView,actorLight.direction,512,actorLocalPosition);
                    if(VcsDx::beginAeroActor(frame,512,actorLocalPosition)) {
                        drawActorCaster();VcsDx::endAeroShadow();
                        dxActorShadowActive=true;selfShadowDrawn=true;
                    }
                } else selfShadowDrawn=gAeroActorShadow.render(shadowBounds,actorLight.direction,0,wglGetCurrentContext(),
                    drawActorCaster,true,highSelfShadow?512:256,actorLocalPosition);
            }
            if(selfShadowDrawn) {
                ++aeroActorShadowCount;
                if(highSelfShadow)gActorShadowPasses.record(subject,priorityShadow,shadowDistanceSquared);
            }
            if(selfShadowDrawn&&!VcsDx::active()) {
                glGetIntegerv(GL_MATRIX_MODE,&actorShadowPreviousMatrix);
                glGetIntegerv(GL_ACTIVE_TEXTURE,&actorShadowPreviousActive);
                pglActiveTexture(GL_TEXTURE0+4);glMatrixMode(GL_TEXTURE);glPushMatrix();
                glLoadMatrixf(gAeroActorShadow.matrix().data());
                glMatrixMode(GLenum(actorShadowPreviousMatrix));
                pglActiveTexture(GLenum(actorShadowPreviousActive));
                actorShadowMatrixPushed=true;gAeroActorShadowActive=true;
                gAeroActorLocalShadowLight={actorLight.position[0],actorLight.position[1],actorLight.position[2],
                    actorLight.local?gAeroActorShadow.texel():0.0f};
            }
        }
        bool rayActor=false;
        if(rayCandidate) {
            const auto& meshView=actorView;
            const auto solid=[&](const CModelTriangle& triangle,const auto& coordinates) {
                if(!visibleActorTriangle(triangle))return false;
                const auto material=triangle.materialIndex;
                if(material<colors.size()&&uint8_t(colors[material]>>24)!=255u)return false;
                if(gStoriesConsoleProfile==3&&!subdiv)for(const auto index:{triangle.a,triangle.b,triangle.c})
                    if(index<actorPrelights.size()&&actorPrelights[index].valid&&actorPrelights[index].alpha<250u)
                        return false;
                const auto texture=charred&&!charredTextures.empty()&&!charredWheel?charredTextures.front():
                    material<materialTextures.size()?materialTextures[material]:0u;
                if(!texture)return true;
                auto coverage=actorCoverage.find(texture);
                if(coverage==actorCoverage.end()) {
                    const auto image=actorSurfaceImages.find(texture);
                    if(image==actorSurfaceImages.end()||!image->second)return false;
                    coverage=actorCoverage.try_emplace(texture,*image->second).first;
                }
                if(coverage->second.opaque)return true;
                if((material<rslUVAnimations.size()&&rslUVAnimations[material].animated())||
                    (material<uvAnimations.size()&&uvAnimations[material].animated()))return false;
                return coverage->second.covers(coordinates,triangle);
            };
            try {
                auto scene=revcs_ray_shadows::buildActor(points,triangles,meshView,
                    [&](const auto& triangle){return solid(triangle,uvs);},poseActorPoint);
                if(scene.nodes.empty()&&subdiv)
                    scene=revcs_ray_shadows::buildActor(*nativePosed,model.previewTriangles(),meshView,
                        [&](const auto& triangle){return solid(triangle,model.previewTexcoords());},poseActorPoint);
                rayActor=VcsDx::setAeroActorRayScene(&scene);
            } catch(...) {
                // # Standard actor shadows stay active on allocation failure.
            }
        }
        if(VcsDx::active())VcsDx::setAeroCharacterMaterial(0);
        if(UltraTemporalRecording) {
            GLfloat temporalModelView[16]{};glGetFloatv(GL_MODELVIEW_MATRIX,temporalModelView);
            UltraTemporalObjects.start(TemporalObjectIdentity(&model,vehicleRuntime,headMotion.identity,
                headMotion.localPlayer,variation),model.previewPoints().data(),temporalModelView,
                UltraTemporalCamera.projection,triangles.size()*3);
        }
        GLuint boundTexture=GLuint(-1);
        GLuint boundNormalTexture=GLuint(-1);
        GLuint boundMicroNormalTexture=GLuint(-1);
        int boundCharacterMaterial=-1,boundUltraMaterial=-1;
        uint8_t boundAlpha=255;
        float boundMaterialEffect=-1.0f;
        GLuint boundEnvironmentTexture=GLuint(-1);
        float boundPspLodSlope=-2.0f;
        int boundPspPrelit=-1;
        std::array<std::array<GLfloat,14>,1536> drawVertices;
        size_t drawVertexCount=0;
        std::array<GLfloat,4> textureCoordinate{};
        std::array<GLfloat,4> actorColor{};
        bool haveActorColor=false;
        glGetFloatv(GL_CURRENT_TEXTURE_COORDS,textureCoordinate.data());
        if(cutoutReference)glPushAttrib(GL_POLYGON_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_INDEX_ARRAY);
        glDisableClientState(GL_EDGE_FLAG_ARRAY);
        const GLsizei stride=GLsizei(sizeof(drawVertices.front()));
        const GLfloat* vertexData=drawVertices.front().data();
        glTexCoordPointer(4,GL_FLOAT,stride,vertexData);
        glColorPointer(4,GL_FLOAT,stride,vertexData+4);
        glVertexPointer(3,GL_FLOAT,stride,vertexData+8);
        glNormalPointer(GL_FLOAT,stride,vertexData+11);
        const auto flushActorTriangles=[&]() {
            if(drawVertexCount==0)return;
            if(DebugRender.enabled&&DebugRender.cullingChanged)ApplyDebugCulling();
            if(DebugAlphaDisabled())glDisable(GL_ALPHA_TEST);
            glDrawArrays(gpuActorTessellation&&gAeroTessellationActive?GLenum(0x000E):GL_TRIANGLES,
                0,GLsizei(drawVertexCount));
            drawVertexCount=0;
        };
        std::vector<size_t> refinedOrder;
        if(subdiv||severedMesh){refinedOrder.resize(triangles.size());for(size_t i=0;i<triangles.size();++i)refinedOrder[i]=i;
            std::stable_sort(refinedOrder.begin(),refinedOrder.end(),[&](size_t a,size_t b){return triangles[a].materialIndex<triangles[b].materialIndex;});}
        const auto& materialOrder=subdiv||severedMesh?refinedOrder:metadata.materialOrder;
        for(const auto triangleIndex:materialOrder) {
            const auto& triangle=triangles[triangleIndex];
            if(!visibleActorTriangle(triangle))continue;
            const uint32_t indices[] = {triangle.a, triangle.b, triangle.c};
            if (triangle.a >= points.size() || triangle.b >= points.size() || triangle.c >= points.size()) continue;
            bool finite=true;
            for (uint32_t index : indices) {
                const auto& point=points[index];
                if (!std::isfinite(point.x)||!std::isfinite(point.y)||!std::isfinite(point.z)) finite=false;
            }
            if (!finite) continue;
            GLuint triangleTexture=0;
            if (triangle.materialIndex<materialTextures.size())triangleTexture=materialTextures[triangle.materialIndex];

            std::array<uint8_t,3> color = severedMesh && triangle.materialIndex == VcsDismemberment::CapMaterial ?
                std::array<uint8_t,3>{112,12,16} : std::array<uint8_t,3>{255,255,255};
            const uint8_t materialAlpha=triangle.materialIndex<colors.size()?uint8_t(colors[triangle.materialIndex]>>24):255;
            const uint8_t alpha=uint8_t(unsigned(materialAlpha)*actorAlpha/255u);
            uint8_t minimumAlpha=alpha,maximumAlpha=alpha;
            if(gStoriesConsoleProfile==3) {
                minimumAlpha=255;
                maximumAlpha=0;
                for(uint32_t index:indices) {
                    const uint8_t sourceAlpha=index<actorPrelights.size()&&actorPrelights[index].valid?
                        actorPrelights[index].alpha:materialAlpha;
                    const uint8_t vertexAlpha=uint8_t(unsigned(sourceAlpha)*actorAlpha/255u);
                    minimumAlpha=std::min(minimumAlpha,vertexAlpha);
                    maximumAlpha=std::max(maximumAlpha,vertexAlpha);
                }
            }
            if(maximumAlpha==0)continue;
            if(cutoutReference)minimumAlpha=255;
            bool chromePaint=false,paintSurface=false;
            if(triangle.materialIndex<colors.size()) {
                const uint32_t rgba=colors[triangle.materialIndex];
                color={uint8_t(rgba),uint8_t(rgba>>8),uint8_t(rgba>>16)};
                int slot=clothingMaterial?NativeClothingSlot(rgba):-1;
                if(!pedestrian&&!item&&vehicleDefinition) {
                    slot=TrafficMaterialPaintSlot(*vehicleDefinition,triangle.materialIndex,rgba);
                } else if(!pedestrian&&!item) {
                    const auto rgb=rgba&0xFFFFFFu;
                    if(rgb==0x0000FF3Cu||rgb==0x00FF00FFu) slot=0;
                    else if(rgb==0x00AF00FFu||rgb==0x0000FFFFu) slot=1;
                }
                paintSurface=vehicleMaterial&&slot>=0&&!charred&&trafficPaint!=eTrafficPaint::Chrome;
                if(clothingMaterial&&clothingColors&&slot>=0&&size_t(slot)<clothingColors->size()) {
                    const uint32_t selected=NativePedMaterialColor(rgba,*clothingColors);
                    color={uint8_t(selected),uint8_t(selected>>8),uint8_t(selected>>16)};
                } else if(!pedestrian&&slot>=0&&trafficPaint!=eTrafficPaint::Original) {
                    color=TrafficPaintColor(trafficPaint,gMissionEnvironment.gameMilliseconds+
                        (slot==1?1200u:0u),variation);
                    chromePaint=trafficPaint==eTrafficPaint::Chrome;
                } else if(finish&&slot>=0&&slot<2) {
                    color=finish->channel(slot);
                } else if(!pedestrian&&slot>=0&&!palette.empty()) {
                    const bool defaultPaint=vehicleDefinition&&
                        vehicleDefinition->vcsModelLayout&&vehicleDefinition->colors.empty();
                    size_t selected=defaultPaint?SIZE_MAX:(variation*17+size_t(slot)*23+1)%palette.size();
                    if(vehicleDefinition&&!vehicleDefinition->colors.empty()&&slot<2)
                        selected=vehicleDefinition->colors[variation%vehicleDefinition->colors.size()][size_t(slot)];
                    if(!pedestrian&&slot==0&&primary>=0) selected=size_t(primary);
                    if(!pedestrian&&slot==1&&secondary>=0) selected=size_t(secondary);
                    if(defaultPaint && selected==SIZE_MAX)
                        color=VcsVehiclePaint::defaultDarkColor;
                    else if(vehicleDefinition && vehicleDefinition->vcsModelLayout && selected>=240 && selected<256)
                        color=vehicleDefinition->customPaintColors[selected-240];
                    else if(selected<palette.size()) color=palette[selected];
                }
            }
            if(charred) {
                // # Burnt glass is absent; opaque bodywork uses the shared grunge raster and charcoal material, never the paint palette.
                if(materialAlpha<255)continue;
                if(!charredTextures.empty()&&!triangle.vehicleWheel&&!charredWheel)
                    triangleTexture=charredTextures.front();
                color={48,48,48};
            }
            const bool authoredChrome = triangle.materialIndex < chromeMaterials.size() && chromeMaterials[triangle.materialIndex];
            const bool hasChrome = triangle.materialIndex < environmentTextures.size() &&
                environmentTextures[triangle.materialIndex] != 0;
            float materialEffect=(charred||(authoredChrome&&!hasChrome))?0.0f:chromePaint?1.0f:
                triangle.materialIndex<materialEffects.size()?materialEffects[triangle.materialIndex]:0.0f;
            const auto reflection=VcsSelectVehicleReflectionMaterial(gStoriesConsoleProfile,
                vehicleMaterial,weaponMaterial,charred,materialEffect,
                triangle.materialIndex<environmentTextures.size()?environmentTextures[triangle.materialIndex]:0,
                gPs2EnvironmentReady?gPs2EnvironmentTexture:0,gPspEnvironmentReady?gPspEnvironmentTexture:0,
                &gVehicleEnvironment,false,authoredChrome);
            const GLuint environmentTexture=reflection.texture;
            const float pspLodSlope=gStoriesConsoleProfile==3?triangle.pspTextureLodSlope:-1.0f;
            const auto& prelitPoints=severedMesh?points:bindPoints;
            const int pspPrelit=(gStoriesConsoleProfile==2||
                gStoriesConsoleProfile==3)&&triangle.a<prelitPoints.size()&&
                !prelitPoints[triangle.a].hasNormal?1:0;
            GLuint triangleNormal=actorNormalMaps && triangleTexture &&
                triangle.materialIndex < materialNormalTextures.size() ? materialNormalTextures[triangle.materialIndex] : 0;
            const GLuint triangleMicroNormal=actorNormalMaps && triangleTexture &&
                triangle.materialIndex < materialMicroNormalTextures.size() ? materialMicroNormalTextures[triangle.materialIndex] : 0;
            const bool trackingEye=(headMotion.gaze[0]!=0.f||headMotion.gaze[1]!=0.f)&&
                triangle.materialIndex<materialNames.size()&&
                materialNames[triangle.materialIndex].compare(0,7,"eyehand")==0&&
                HdEye(uvs,triangle.a,triangle.b,triangle.c);
            const bool eyeTriangle=triangle.a<cutsceneEye.size()&&triangle.b<cutsceneEye.size()&&
                triangle.c<cutsceneEye.size()&&cutsceneEye[triangle.a]&&cutsceneEye[triangle.b]&&cutsceneEye[triangle.c];
            int characterMaterialKind=eyeTriangle?int(eAeroCharacterMaterial::Eye):
                aeroCharacterDetails && triangle.materialIndex<characterMaterials.size() ?
                int(characterMaterials[triangle.materialIndex]) : 0;
            if(characterMaterialKind==int(eAeroCharacterMaterial::EyeHand))
                characterMaterialKind=int(HdEye(uvs,triangle.a,triangle.b,triangle.c)?
                    eAeroCharacterMaterial::Eye:eAeroCharacterMaterial::Skin);
            if(characterMaterialKind==int(eAeroCharacterMaterial::Eye)) {
                triangleNormal=0;
            }
            const int ultraMaterial=gAeroEnabled&&gAeroQuality==4?
                int(UltraMaterialClass(MaterialTextureName(model,triangle.materialIndex),
                    characterMaterialKind,paintSurface&&!authoredChrome,false)):0;
            if(triangleTexture!=boundTexture||triangleNormal!=boundNormalTexture||
                triangleMicroNormal!=boundMicroNormalTexture||characterMaterialKind!=boundCharacterMaterial||ultraMaterial!=boundUltraMaterial||
                minimumAlpha!=boundAlpha||materialEffect!=boundMaterialEffect||
                environmentTexture!=boundEnvironmentTexture||pspLodSlope!=boundPspLodSlope||pspPrelit!=boundPspPrelit) {
                flushActorTriangles();
                const bool shaderChanged=boundTexture==GLuint(-1)||(boundTexture==0)!=(triangleTexture==0);
                boundTexture=triangleTexture;boundNormalTexture=triangleNormal;
                boundMicroNormalTexture=triangleMicroNormal;boundCharacterMaterial=characterMaterialKind;boundUltraMaterial=ultraMaterial;
                boundAlpha=minimumAlpha;
                boundMaterialEffect=materialEffect;
                boundEnvironmentTexture=environmentTexture;
                boundPspLodSlope=pspLodSlope;
                boundPspPrelit=pspPrelit;
                if(minimumAlpha<255) {glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);}
                else {glDisable(GL_BLEND);glDepthMask(GL_TRUE);}
                const bool startShader=gOpenGlRenderMode==eOpenGlRenderMode::Stories&&
                    (shaderChanged||gAeroEnabled||VcsDx::active());
                if(triangleTexture) {
                    glEnable(GL_TEXTURE_2D);
                    glBindTexture(GL_TEXTURE_2D,triangleTexture);
                    if(!startShader)applyVcsMaterialTextureQuality();
                    glEnable(GL_ALPHA_TEST);
                    StoriesAlphaFunction(0.04f,pspAlphaReference);
                } else {
                    glDisable(GL_TEXTURE_2D);
                    if(gStoriesConsoleProfile==3) {
                        glEnable(GL_ALPHA_TEST);
                        StoriesAlphaFunction(0.04f,pspAlphaReference);
                    } else glDisable(GL_ALPHA_TEST);
                }
                if(startShader)
                    beginStoriesShaderProgram(triangleTexture!=0,vehicleMaterial?eShaderKind::Vehicle:
                        characterMaterial?eShaderKind::Pedestrian:
                        gAeroEnabled&&gAeroQuality==4&&model.modelKind()==eModelKind::WorldModel?eShaderKind::World:eShaderKind::Generic,
                        false,gpuActorTessellation);
                if(cutoutReference)bindVcsTreeCutout(triangleTexture!=0,cutoutReference);
                if(VcsDx::active()) {
                    VcsDx::setAeroCharacterMaterial(characterMaterialKind);
                    VcsDx::setAeroUltraMaterial(ultraMaterial,hullWaterHeight,hullSun);
                }
                const float materialPom=propSurface&&vehicleMaterial&&gAeroQuality==4&&materialAlpha==255&&
                    triangle.materialIndex<materialNames.size()&&SurfacePomEligible(
                        MaterialTextureName(model,triangle.materialIndex),materialEffect,hasChrome||authoredChrome)?.007f:0.f;
                if(VcsDx::direct3D11())VcsDx::aeroDetail11(triangleNormal,materialPom);
                if(gOpenGlRenderMode==eOpenGlRenderMode::Stories&&!VcsDx::active()&&gStoriesShaderProgram) {
                    if (actorNormalMaps) {
                        bindAeroNormal(triangleNormal,propSurface||characterDetail,materialPom);
                        if((propSurface||characterDetail)&&triangle.materialIndex<materialDetailTexels.size()) {
                            const auto& texel=materialDetailTexels[triangle.materialIndex];
                            pglUniform2f(pglGetUniformLocation(gStoriesShaderProgram,"uAeroObjectTexel"),texel[0],texel[1]);
                        }
                        bindAeroMicroNormal(triangleMicroNormal);
                        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uAeroCharacterMaterial"),characterMaterialKind);
                    }
                    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uUltraMaterialClass"),ultraMaterial);
                    if(hullSun>0)pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uUltraHullLight"),
                        hullWaterHeight,gAnimationTime,hullSun);
                    bindVcsPspTextureUniforms(triangleTexture!=0);
                    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPs2BudokaiReflection"),reflection.budokai?1:0);
                    pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uNativeMaterialEffect"),materialEffect);
                    const bool nativeEnvironment=environmentTexture!=0&&materialEffect>0&&pglActiveTexture;
                    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uDualTextureMode"),reflection.mode);
                    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uDualTextureUvSet"),0);
                    pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uDualTextureStrength"),materialEffect);
                    pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uDualTextureScale"),1.0f,1.0f,0.0f);
                    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"tex1"),1);
                    const auto basis=EnvironmentEyeToWorld(gVehicleEnvironment.cameraView.data());
                    pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uEnvironmentViewRight"),basis[0][0],basis[0][1],basis[0][2]);
                    pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uEnvironmentViewUp"),basis[1][0],basis[1][1],basis[1][2]);
                    pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uEnvironmentViewBack"),basis[2][0],basis[2][1],basis[2][2]);
                    pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uEnvironmentFaceSize"),float(gVehicleEnvironment.faceSize));
                    if(pglActiveTexture) {
                        pglActiveTexture(GL_TEXTURE1);
                        glBindTexture(GL_TEXTURE_2D,nativeEnvironment?environmentTexture:0);
                        pglActiveTexture(GL_TEXTURE0);
                    }
                    bindVcsPspEnvironmentUniforms(nativeEnvironment?environmentTexture:0);
                }
                else if(gOpenGlRenderMode==eOpenGlRenderMode::Stories&&VcsDx::active()) {
                    VcsDx::setPs2BudokaiReflection(reflection.budokai);
                    VcsDx::setMaterialEffect(materialEffect);
                    VcsDx::setDualTexture(environmentTexture,reflection.mode,
                        materialEffect,gVehicleEnvironment.cameraView.data(),gVehicleEnvironment.faceSize);
                }
                bindVcsPs2Material(materialEffect,pspPrelit!=0);
                if(startShader||gOpenGlRenderMode!=eOpenGlRenderMode::Stories)
                    bindVcsPs2LocalLights(lightEntityPosition,gActive||gPlayerCameraEnabled,actorAlpha);
                if(gStoriesConsoleProfile==3) {
                    GLint textureWidth=0;
                    if(triangleTexture)glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&textureWidth);
                    const bool haveSlope=pspLodSlope>=0.0f;
                    bindVcsPspModelState(pspPrelit!=0,haveSlope?2:0,
                        haveSlope?PspModelTextureLodSlope(pspLodSlope,float(textureWidth),pspCameraFactor):1.0f);
                    bindVcsPspLocalLights(lightEntityPosition);
                }
                if(gAeroEnabled&&charred&&gStoriesShaderProgram)
                    pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uAeroSurface"),0);
            }
            actorColor={color[0]/255.0f,color[1]/255.0f,color[2]/255.0f,alpha/255.0f};
            haveActorColor=true;
            unsigned temporalCorner=0;
            for (uint32_t index : indices) {
                if (triangleTexture != 0 && index < uvs.size()) {
                    float u=std::isfinite(uvs[index].u)?uvs[index].u:0;
                    float v=std::isfinite(uvs[index].v)?uvs[index].v:0;
                    if(trackingEye)VcsMissionGaze::shift(u,v,headMotion.gaze);
                    if(triangle.materialIndex<rslUVAnimations.size() &&
                       rslUVAnimations[triangle.materialIndex].animated()) {
                        const auto animated=rslUVAnimations[triangle.materialIndex].transform(
                            u,v,gAnimationTime);
                        u=animated[0];v=animated[1];
                    } else if(triangle.materialIndex<uvAnimations.size()) {
                        const auto animated=uvAnimations[triangle.materialIndex].transform(
                            u,v,gAnimationTime);
                        u=animated[0];v=animated[1];
                    }
                    textureCoordinate={u,v,0,1};
                }
                auto point=points[index];
                // A PS2-authored normal already supplies this vertex to the
                // shader; regenerating thousands of fallback normals every
                // frame for moving cars and wheels does no visual work.
                if(!point.hasNormal&&!point.hasEnvironmentNormal&&!(ps2NativeNormals&&point.hasPs2Normal)) {
                    point.nx=actorNormals[index].x;
                    point.ny=actorNormals[index].y;
                    point.nz=actorNormals[index].z;
                    point.hasNormal=true;
                }
                point=poseActorPoint(point,triangle);
                auto vertexColor=actorColor;
                if(gStoriesConsoleProfile==3&&index<actorPrelights.size()&&actorPrelights[index].valid) {
                    const auto& prelight=actorPrelights[index];
                    vertexColor={prelight.red/255.0f,prelight.green/255.0f,prelight.blue/255.0f,
                        float(unsigned(prelight.alpha)*actorAlpha/255u)/255.0f};
                }
                if((gStoriesConsoleProfile==2)&&pspPrelit&&
                    index<actorPrelights.size()&&actorPrelights[index].valid) {
                    const auto prelight=Ps2ModelPrelightColor(actorPrelights[index]);
                    vertexColor={prelight[0]/255.0f,prelight[1]/255.0f,prelight[2]/255.0f,
                        prelight[3]/255.0f};
                }
                if(cutoutReference)vertexColor[3]=1.f;
                const bool ps2Normal=(gStoriesConsoleProfile==2)&&point.hasPs2Normal;
                if(UltraTemporalRecording)
                    UltraTemporalObjects.vertex(triangleIndex*3+temporalCorner,
                        {point.x,point.y,point.z},{textureCoordinate[0],textureCoordinate[1]},
                        float(minimumAlpha)/255.f,triangleTexture,ultraMaterial,
                        cutoutReference?(cutoutReference-.5f)/255.f:.5f);
                ++temporalCorner;
                drawVertices[drawVertexCount++]={textureCoordinate[0],textureCoordinate[1],
                    textureCoordinate[2],textureCoordinate[3],vertexColor[0],vertexColor[1],vertexColor[2],vertexColor[3],
                    point.x,point.y,point.z,ps2Normal?point.ps2Nx:point.nx,
                    ps2Normal?point.ps2Ny:point.ny,ps2Normal?point.ps2Nz:point.nz};
            }
            if(drawVertexCount==drawVertices.size())flushActorTriangles();
        }
        flushActorTriangles();
        if(cutoutReference)glPopAttrib();
        if(UltraTemporalRecording)UltraTemporalObjects.finish();
        if(rayActor)VcsDx::setAeroActorRayScene(nullptr);
        if(VcsDx::active())VcsDx::setAeroCharacterMaterial(0);
        if(dxActorShadowActive) {
            if(sharedWheels&&vehicleRuntime&&!charred&&VcsDx::direct3D11())vehicleShadowForWheels=true;
            else VcsDx::clearAeroActor();
        }
        if(actorShadowMatrixPushed) {
            gAeroActorShadowActive=false;
            pglActiveTexture(GL_TEXTURE0+4);glMatrixMode(GL_TEXTURE);glPopMatrix();
            glMatrixMode(GLenum(actorShadowPreviousMatrix));
            pglActiveTexture(GLenum(actorShadowPreviousActive));
        }
        if(pglActiveTexture) {
            pglActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D,0);
            pglActiveTexture(GL_TEXTURE0);
        }
        glPopClientAttrib();
        if(haveActorColor)glColor4fv(actorColor.data());
        glTexCoord4fv(textureCoordinate.data());
        stopStoriesShaderProgram();
        glDepthMask(GL_TRUE);glDisable(GL_BLEND);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_TEXTURE_2D);
        if(occupiedVehicleShadow&&highSelfShadow&&VcsDx::direct3D11()&&!charred&&actorAlpha==255) {
            for(const auto& mirror:gSideMirrors) {
                if(!mirror.target.ready||mirror.owner!=gRuntime.occupiedVehicle||mirror.model!=&model)continue;
                glPushAttrib(GL_ALL_ATTRIB_BITS);
                glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);
                glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(0,-2);
                glDisable(GL_CULL_FACE);glDisable(GL_LIGHTING);glDisable(GL_FOG);
                glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,mirror.target.texture);
                glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE);
                glBegin(GL_TRIANGLES);
                for(size_t index:mirror.glass.triangles) {
                    if(index>=model.previewTriangles().size())continue;
                    const auto& triangle=model.previewTriangles()[index];
                    if(!visibleActorTriangle(triangle))continue;
                    for(auto corner:{triangle.a,triangle.b,triangle.c}) {
                        const auto& vertex=model.previewPoints()[corner];
                        const auto uv=mirror.camera.uv(VcsSideMirror::transform(mirror.frame,VcsSideMirror::point(vertex)));
                        const auto posed=poseActorPoint(vertex,triangle);
                        glTexCoord2f(uv[0],uv[1]);glVertex3f(posed.x,posed.y,posed.z);
                    }
                }
                glEnd();
                glPopAttrib();
            }
        }
        if(item&&!charred&&!gMeshEffects.spatial(category)&&
            !gHdWeapons.owns(model)) {
            const GLuint nativeMap=gStoriesConsoleProfile==3&&gPspEnvironmentReady?gPspEnvironmentTexture:
                gStoriesConsoleProfile==2&&gPs2EnvironmentReady?gPs2EnvironmentTexture:0;
            gWeaponFinish.draw(model,VcsWeaponFinishDraw::lighting(gStoriesSky.state(),gStoriesView,
                actorAlpha,nativeMap,&gVehicleEnvironment));
        }
        if(gOpenGlShowBounds&&!inheritDeformation) {
            glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_DEPTH_BUFFER_BIT);
            glDisable(GL_LIGHTING);glDepthMask(GL_FALSE);
            if(gCollisionShowThroughGeometry)glDisable(GL_DEPTH_TEST);
            drawVcsBoundingBox({minX,minY,minZ},{maxX,maxY,maxZ});
            glPopAttrib();
        }
        glPopMatrix();
    };

    if(gActive && gMissionEnvironment.area==0 &&
       !gMissionEnvironment.cutscene.playing && gMissionEnvironment.planesAllowedToMove) {
        stopStoriesShaderProgram();
        BlimpGraphics::draw(gRuntime.blimp,WorldCameraEye(),gStoriesSky.state(),
            gStoriesSky.time(),gStoriesSky.state().worldFarClip);
    }
    const auto renderWeapon=[&](const auto& asset,const std::vector<GLuint>& textures,
        CVector position,float yaw,uint8_t alpha,eWeaponHolder holder) {
        renderActor({},asset.model,asset.model.previewPoints(),textures,asset.textureNames,
            position.x,position.y,position.z,yaw,1,asset.materialColors,noPalette,0,false,false,true,
            nullptr,-1,-1,nullptr,false,false,alpha,nullptr,false,false,nullptr,false,
            eTrafficPaint::Original,nullptr,1.f,holder);
    };
    const auto renderWorldProp=[&](const CGameModel& asset,int32_t model,
        const std::array<float,16>& placement) {
        const auto textures=uploadImages(asset.images);
        glPushMatrix();glMultMatrixf(placement.data());
        renderActor({},asset.model,asset.model.previewPoints(),textures,asset.textureNames,
            0,0,0,0,1,asset.materialColors,noPalette,0,false,false,true,
            nullptr,-1,-1,nullptr,false,false,255,nullptr,false,false,nullptr,false,
            eTrafficPaint::Original,nullptr,1.f,
            eWeaponHolder::None,PropCutoutReference(model,placement,asset.name));
        glPopMatrix();
    };
    if(gEscalatorStepAsset) {
        const auto& asset=*gEscalatorStepAsset;
        const auto textures=uploadImages(asset.images);
        for(const auto& escalator:gRuntime.escalators.escalators)if(escalator.active)
            for(const auto& step:escalator.steps) {
                if(step.worldIndex>=gDtzArchive.nativeWorld().instances.size())continue;
                glPushMatrix();glMultMatrixf(gDtzArchive.nativeWorld().instances[step.worldIndex].matrix.data());
                renderActor({},asset.model,asset.model.previewPoints(),textures,asset.textureNames,
                    0,0,0,0,0,asset.materialColors,noPalette,0,false,false,true);
                glPopMatrix();
            }
    }

    if(gRuntime.visibleArea==0) {
        std::vector<std::pair<uint32_t,std::array<float,16>>> compiledEmpireObjects;
        for(const auto& entity:gMissionEnvironment.animatedEmpireEntities) {
            if (!WindowsObjectTimeAllowsDraw(entity.model)) continue;
            if(entity.site<0 || size_t(entity.site)>=VcsEmpireSites.size() || entity.model<0)continue;
            const int32_t model=entity.model;
            if(gCompiledScriptModels.count(uint32_t(model))) {
                compiledEmpireObjects.push_back({uint32_t(model),AnimatedEmpireMatrix(entity.site)});
                continue;
            }
            const auto found=gMissionCharacterAssets.find(model);
            if(found==gMissionCharacterAssets.end())continue;
            const auto& transform=VcsEmpireSites[size_t(entity.site)];
            const auto& asset=found->second;
            const auto empireFrame=ScriptObjectMatrix(transform[0],transform[1],
                transform[2],0,0,transform[3]*57.2957763671875f);
            if(!compiledAssetVisible(asset,empireFrame))continue;
            const auto textures=uploadImages(asset.images);
            renderActor({},asset.model,asset.model.previewPoints(),textures,asset.textureNames,
                transform[0],transform[1],transform[2],transform[3]*57.2957763671875f,1,
                asset.materialColors,noPalette,0,false,false,true);
        }
        if(!compiledEmpireObjects.empty())drawVcsCompiledScriptObjects(compiledEmpireObjects);
    }
    if(gRuntime.visibleArea==0) {
        CFrameTraceScope<> nativeTiming(gFrameStageTraceEnabled,gFrameTraceStages.nativeProps);
        std::set<int32_t> missingPropsThisFrame;
        std::vector<std::pair<uint32_t,std::array<float,16>>> compiledNativeProps;
        const bool nativeCutsceneGeometry=VcsCinematicNativeProps(
            gMissionEnvironment.camera.active,
            gMissionEnvironment.cutscene.playing,
            gMissionEnvironment.introMissionProtected,
            gMissionEnvironment.control);
        const auto nativePropVisible=[&](const auto& instance) {
            const CVector position{instance.matrix[12],instance.matrix[13],instance.matrix[14]};
            return VcsNativePropCandidate(instance.poolHeader,position.x,position.y,
                renderFocus.x,renderFocus.y,nativeCutsceneGeometry,[&] {
                    // # Scripted shots can see native props far from the player.
                    if(gMissionEnvironment.sphereOnScreen)
                        return gMissionEnvironment.sphereOnScreen(
                            {position.x,position.y,position.z},18.0f);
                    const auto eye=WorldCameraEye();
                    return std::hypot(position.x-eye.x,position.y-eye.y)<425.0f;
                },gMissionEnvironment.introMissionProtected);
        };
        CVcsNativeSceneryOwners nativeSceneryOwners(
            gDtzArchive.nativeWorld().instances.size());
        const auto indexNativeScenery=[&](const CArchiveBrowser& browser) {
            if(!browser.hasNativeScenery())return;
            for(const auto& placement:browser.placements())
                if(placement.nativeInstanceIndex!=UINT32_MAX)
                    nativeSceneryOwners.insert(VcsNativePropOwner(
                        placement.nativePoolHeader,placement.nativePoolIndex));
        };
        {
            CFrameTraceScope<> timing(gFrameStageTraceEnabled,gFrameTraceStages.nativeOwnerBuild);
            indexNativeScenery(gArchiveBrowser);
            for(const auto& area:gAreaArchives)if(area.browser)indexNativeScenery(*area.browser);
        }
        std::unordered_set<uint64_t> scriptOwners;
        for(const auto& object:gMissionEnvironment.objects)
            if(object.nativePoolIndex>=0&&object.model>=0&&
                object.area==gMissionEnvironment.area&&object.damage.visible&&
                !gMissionEnvironment.invisibleScriptObjects.count(object.handle))
                scriptOwners.insert(VcsNativeScriptObjectKey(
                    uint32_t(object.nativePoolIndex),uint32_t(object.model)));
        std::set<int32_t> nearbyProps;
        std::vector<const CNativeCollisionInstance*> nativeCandidates;
        {
            CFrameTraceScope<> timing(gFrameStageTraceEnabled,gFrameTraceStages.nativeSelection);
            for(const auto& instance:gDtzArchive.nativeWorld().instances)
                if(VcsNativePropAdmitted(nativeCutsceneGeometry,
                    [&] {return nativePropVisible(instance);},
                    [&] {return VcsNativePropUnrepresented(instance.poolHeader,instance.poolIndex,
                        instance.modelId,nativeSceneryOwners,gMissionEnvironment.invisibleNativeObjects,
                        scriptOwners);})) {
                    nearbyProps.insert(int32_t(instance.modelId));
                    nativeCandidates.push_back(&instance);
                }
        }
        if(gFrameStageTraceEnabled) {
            gFrameTraceStages.nativeCandidates+=nativeCandidates.size();
            gFrameTraceStages.nativeModels+=nearbyProps.size();
        }
        struct StreamedPropPositions {
            std::vector<CVector> points;
            bool ordered = false;
        };
        std::map<int32_t,StreamedPropPositions> streamedProps;
        const auto indexProps=[&](const CArchiveBrowser& browser) {
            if(browser.hasNativeScenery())return;
            std::map<uint64_t,int32_t> models;
            for(const auto& mesh:browser.worldMeshes())if(nearbyProps.count(mesh.nativeModelInfoId))
                models.emplace((uint64_t(mesh.sectorIndex)<<32)|mesh.resourceIndex,mesh.nativeModelInfoId);
            if(models.empty())return;
            for(const auto& placement:browser.placements()) {
                const auto model=models.find((uint64_t(placement.sectorIndex)<<32)|placement.resourceIndex);
                if(model!=models.end())streamedProps[model->second].points.push_back({placement.x,placement.y,placement.z});
            }
        };
        if(!nearbyProps.empty()) {
            CFrameTraceScope<> timing(gFrameStageTraceEnabled,gFrameTraceStages.nativeStreamIndex);
            indexProps(gArchiveBrowser);
            for(const auto& area:gAreaArchives)if(area.browser)indexProps(*area.browser);
            if(!streamedProps.empty()) {
                std::map<int32_t,size_t> nativeCandidateCounts;
                for(const auto* candidate:nativeCandidates)++nativeCandidateCounts[int32_t(candidate->modelId)];
                for(auto& entry:streamedProps) {
                    const auto count=nativeCandidateCounts.find(entry.first);
                    size_t minimumQueries=4;
                    for(size_t size=entry.second.points.size();size>1;size>>=1)++minimumQueries;
                    if(entry.second.points.size()>=32&&count!=nativeCandidateCounts.end()&&count->second>=minimumQueries) {
                        VcsOrderStreamedPropPositions(entry.second.points);
                        entry.second.ordered=true;
                    }
                }
            }
        }
        for(const auto* candidate:nativeCandidates) {
            const auto& instance=*candidate;
            const int32_t model=int32_t(instance.modelId);
            if (!WindowsObjectTimeAllowsDraw(model)) continue;
            if(missingPropsThisFrame.count(model)) {
                if(gFrameStageTraceEnabled)++gFrameTraceStages.nativeMissingSkips;
                continue;
            }
            bool represented=false;
            const auto placements=streamedProps.find(model);
            if(placements!=streamedProps.end()) {
                CFrameTraceScope<> timing(gFrameStageTraceEnabled,gFrameTraceStages.nativeRepresentation);
                represented=VcsStreamedPropNearby(placements->second.points,placements->second.ordered,
                    instance.matrix[12],instance.matrix[13],instance.matrix[14],
                    gFrameStageTraceEnabled?&gFrameTraceStages.nativeRepresentationChecks:nullptr);
            }
            if(represented) {
                if(gFrameStageTraceEnabled)++gFrameTraceStages.nativeRepresented;
                continue;
            }
            auto asset=gMissionCharacterAssets.find(model);
            if(VcsUseKnownCompiledNativeProp(model,
                asset!=gMissionCharacterAssets.end(),
                gMissionEnvironment.specialModelNames,gCompiledScriptModels)) {
                compiledNativeProps.push_back({uint32_t(model),instance.matrix});
                if(gFrameStageTraceEnabled)++gFrameTraceStages.nativeCompiledQueued;
                continue;
            }
            if(asset==gMissionCharacterAssets.end()) {
                std::string name,error;std::vector<CGameModel> decoded;
                bool nameFound=false,loaded=false;
                {
                    CFrameTraceScope<> timing(gFrameStageTraceEnabled,gFrameTraceStages.nativeModelResolve);
                    if(gFrameStageTraceEnabled)++gFrameTraceStages.nativeAssetAttempts;
                    nameFound=MissionModelAssetName(model,name);
                    if(!nameFound) {
                        if(gFrameStageTraceEnabled)++gFrameTraceStages.nativeNameFailures;
                    } else {
                        if(gFrameStageTraceEnabled)++gFrameTraceStages.nativeLoadAttempts;
                        loaded=LoadWindowsGameplayModels(gDtzArchive,{name},decoded,error);
                        if((!loaded||decoded.empty())&&gFrameStageTraceEnabled)
                            ++gFrameTraceStages.nativeLoadFailures;
                    }
                }
                if(!nameFound||!loaded||decoded.empty()) {
                    bool ensured=false;
                    if(model>=0) {
                        CFrameTraceScope<> timing(gFrameStageTraceEnabled,gFrameTraceStages.nativeCompiledEnsure);
                        if(gFrameStageTraceEnabled) {
                            ++gFrameTraceStages.nativeEnsureAttempts;
                            if(gCompiledScriptModels.count(uint32_t(model)))++gFrameTraceStages.nativeEnsureKnown;
                        }
                        ensured=ensureVcsCompiledScriptModel(uint32_t(model),error);
                        if(!ensured&&gFrameStageTraceEnabled)++gFrameTraceStages.nativeEnsureFailures;
                    }
                    if(ensured) {
                        compiledNativeProps.push_back({uint32_t(model),instance.matrix});
                        if(gFrameStageTraceEnabled)++gFrameTraceStages.nativeCompiledQueued;
                    } else missingPropsThisFrame.insert(model);
                    continue;
                }
                asset=gMissionCharacterAssets.emplace(model,std::move(decoded.front())).first;
            } else if(gFrameStageTraceEnabled)++gFrameTraceStages.nativeAssetHits;
            const auto& native=asset->second;
            if(!compiledAssetVisible(native,instance.matrix))continue;
            {
                CFrameTraceScope<> timing(gFrameStageTraceEnabled,gFrameTraceStages.nativeActorDraw);
                if(gFrameStageTraceEnabled)++gFrameTraceStages.nativeActorDrawn;
                renderWorldProp(native,model,instance.matrix);
            }
        }
        if(!compiledNativeProps.empty()) {
            CFrameTraceScope<> timing(gFrameStageTraceEnabled,gFrameTraceStages.nativeCompiledDraw);
            drawVcsCompiledScriptObjects(compiledNativeProps);
        }
    }
    // # Script objects retain their native origin and scale as SLIDE_OBJECT moves them.
    std::vector<std::pair<uint32_t,std::array<float,16>>> compiledScriptObjects;
    const bool nativePspObjectLod = gDtzArchive.isPsp();
    const auto objectEye = WorldCameraEye();
    const float objectLodMultiplier = nativePspObjectLod ? WorldModelLodMultiplier(objectEye) : 1.0f;
    const auto drawScriptObject=[&](const CScriptWorld::Object& object) {
        if(gMissionEnvironment.invisibleScriptObjects.count(object.handle))return;
        if(!object.damage.visible||(!VcsScriptObjectAreaVisible(object.area,gMissionEnvironment.area)))return;
        int32_t objectModel=object.model;
        if (!WindowsObjectTimeAllowsDraw(objectModel)) return;
        if(objectModel>=0&&gCompiledScriptModels.count(uint32_t(objectModel))) {
            compiledScriptObjects.push_back({uint32_t(objectModel),ScriptObjectMatrix(
                object.x,object.y,object.z,object.rotationX,object.rotationY,object.heading)});
            return;
        }
        auto found=gMissionCharacterAssets.find(objectModel);
        if(found==gMissionCharacterAssets.end()) {
            std::string name,error;std::vector<CGameModel> assets;
            if(!MissionModelAssetName(objectModel,name)||
                !LoadWindowsGameplayModels(gDtzArchive,{name},assets,error)||assets.empty()) {
                if(objectModel>=0&&ensureVcsCompiledScriptModel(uint32_t(objectModel),error))
                    compiledScriptObjects.push_back({uint32_t(objectModel),ScriptObjectMatrix(
                        object.x,object.y,object.z,object.rotationX,object.rotationY,object.heading)});
                return;
            }
            found=gMissionCharacterAssets.emplace(objectModel,std::move(assets.front())).first;
        }
        CGameModel* selected=&found->second;
        if(selected->model.modelKind()==eModelKind::SimpleModel) {
            size_t atomic=0;
            std::string atomicError;
            const auto distance = nativePspObjectLod ? std::optional<float>(std::hypot(
                object.x-objectEye.x, object.y-objectEye.y, object.z-objectEye.z)) : std::nullopt;
            if(!NativeObjectAtomicIndex(gDtzArchive.unpackedBytes(),gDtzArchive.gameVariant(),
                objectModel,object.damage.renderDamaged,atomic,atomicError,distance,objectLodMultiplier)) {
                gAnimationStatus=atomicError;return;
            }
            if (atomic == NoObjectAtomic) return;
            const auto key=std::make_pair(object.model,atomic);
            auto variant=gObjectAtomicAssets.find(key);
            if(variant==gObjectAtomicAssets.end()) {
                auto cloned=found->second;std::string error;
                if(!cloned.model.selectSimpleModelAtomic(atomic,error))return;
                cloned.materialColors=cloned.model.previewMaterialColors();
                variant=gObjectAtomicAssets.emplace(key,std::move(cloned)).first;
            }
            selected=&variant->second;
        }
        const int weaponId=gHdWeapons.isEnabled()?PickupWeaponNativeId(objectModel,selected->name,
            gRuntime.weapons,[&](const std::string& name) {
                return gMissionEnvironment.modelIdByName?gMissionEnvironment.modelIdByName(name):-1;
            }):-1;
        const auto& asset=weaponId>=0?gHdWeapons.select(*selected):*selected;
        const auto objectFrame=ScriptObjectMatrix(object.x,object.y,object.z,object.rotationX,object.rotationY,object.heading);
        if(!compiledAssetVisible(asset,objectFrame))return;
        renderWorldProp(asset,objectModel,objectFrame);
    };
    std::vector<const CScriptWorld::Object*> delayedObjects,deferredObjects;
    for(const auto& object:gMissionEnvironment.objects) {
        if(object.deferredRender)deferredObjects.push_back(&object);
        else if(object.drawLast)delayedObjects.push_back(&object);else drawScriptObject(object);
    }
    drawVcsCompiledScriptObjects(compiledScriptObjects);
    const auto drawDelayedScriptObjects=[&]() {
        // # Delayed props remain visible during native cutscenes as well as gameplay.
        const auto eye=gCamera.initialized?gCamera.eye:
            CVector{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
        std::stable_sort(delayedObjects.begin(),delayedObjects.end(),[&](const auto* a,const auto* b) {
            return std::hypot(a->x-eye.x,a->y-eye.y,a->z-eye.z)>
                std::hypot(b->x-eye.x,b->y-eye.y,b->z-eye.z);
        });
        compiledScriptObjects.clear();
        for(const auto* object:delayedObjects)drawScriptObject(*object);
        drawVcsCompiledScriptObjects(compiledScriptObjects);
        compiledScriptObjects.clear();
        for(const auto* object:deferredObjects)drawScriptObject(*object);
        drawVcsCompiledScriptObjects(compiledScriptObjects);
    };
    if(nativeActorCutscene) {
        const auto& scene=gNativeCutscene.scene();
        const float dx=cutsceneState.offsetX-scene.origin().x,dy=cutsceneState.offsetY-scene.origin().y;
        const float dz=cutsceneState.offsetZ-scene.origin().z;
        const bool vcsScene=gMissionVm.vcs;
        const bool trackEyes=vcsScene&&false;
        const bool legacyEyes=!trackEyes&&VcsDx::direct3D11()&&gAeroEnabled&&gAeroQuality==4;
        const bool hdSurfaces=vcsScene&&false;
        const auto directory=HdCharacterDirectory().parent_path()/L"hd_cutscenes";
        std::vector<CGaze> cast(scene.actors().size());
        if(trackEyes||legacyEyes) {
            for(size_t k=0;k<cast.size();++k) {
                const auto& actor=scene.actors()[k];
                auto& gaze=cast[k];
                if(actor.staticBindPose||actor.originalPlayerVisual||
                   !gaze.sample(actor.asset.model,actor.posed)||(trackEyes&&!gaze.fitSockets(actor.asset.model,actor.posed)))
                    gaze.side.clear();
            }
        }
        size_t actorIndex=0;
        for(const auto& actor:scene.actors()) {
            auto& state=actor.hdScene;
            const auto& gaze=cast[actorIndex++];
            std::vector<CModelPoint> gazePose;
            if(!gaze.side.empty()) {
                gazePose=actor.posed;
                if(legacyEyes)gaze.aim(gazePose,cast);
                else gaze.follow(gazePose,cast,state,float(cutsceneState.elapsedMilliseconds)*.001f);
            } else state.previousTime=-1;
            const bool detailed=hdSurfaces&&!actor.originalPlayerVisual&&ActorIsSkinnedCutscene(actor.asset.model)&&
                state.load(directory,gDtzArchive.isPsp(),actor.asset.name);
            const auto textures=uploadImages(detailed?state.images:actor.asset.images);
            const auto& sceneNames=detailed?state.names:actor.asset.textureNames;
            const std::array<float,3> lightEntityPosition{actor.entityMatrix[12],
                actor.entityMatrix[13],actor.entityMatrix[14]};
            auto motion=CutsceneHeadMotion(gRuntime.cheats.headMode,actor.animation,
                cutsceneState.elapsedMilliseconds,cutsceneState.playing&&!actor.staticBindPose);
            renderActor(motion,actor.asset.model,gazePose.empty()?actor.posed:gazePose,textures,sceneNames,
                scene.origin().x+dx,scene.origin().y+dy,scene.origin().z+dz,0,1,
                actor.asset.materialColors,noPalette,0,false,false,true,nullptr,-1,-1,nullptr,
                false,false,255,nullptr,false,false,&lightEntityPosition);
        }
        if(vcsScene&&gAeroEnabled&&gAeroQuality==4&&std::abs(scene.origin().x+1604.569f)<.25f&&std::abs(scene.origin().y+126.782f)<.25f&&
           std::abs(scene.origin().z-14.435f)<.25f) {
            static const COfficeCrt monitor(HdCharacterDirectory().parent_path());
            if(monitor.ready) {
                const auto handles=uploadImages(monitor.images);
                renderActor({},monitor.model,monitor.model.previewPoints(),handles,monitor.names,
                    monitor.x,monitor.y,monitor.z,0,1,monitor.colors,noPalette,0,false,false,true);
            }
        }
        drawDelayedScriptObjects();
        if(waterAfterActors)drawVcsRetailWater(pools);
        glEnable(GL_CULL_FACE);return;
    }
    for(const auto& entry:gMissionEnvironment.missionCharacters) {
        const auto handle=entry.first;const auto& character=entry.second;
        CHeadMotion headMotion{character.alive ? std::max(0.0f,character.movementSpeed) : -1.0f,uint32_t(handle),false,MissionVoicePose(handle)};
        const auto physicalState = gRuntime.missionCombat.find(handle);
        const bool suppressBody = physicalState != gRuntime.missionCombat.end() && physicalState->second.bloodBurst;
        const bool dead=!character.alive||(character.health<=0&&!character.behavior.leavingVehicleToDie);
        if(!character.visible||character.removeFromWorld||
            (dead&&character.vehicle>=0&&!character.attached))continue;
        if(character.vehicle<0&&!character.attached&&gMissionEnvironment.sphereOnScreen&&
            !gMissionEnvironment.sphereOnScreen({character.x,character.y,character.z+1},
                physicalState != gRuntime.missionCombat.end() && physicalState->second.ragdoll.active ? 7.0f : 3.0f))continue;
        auto found=gMissionCharacterAssets.find(character.model);
        if(found==gMissionCharacterAssets.end()) {
            std::string name,error;std::vector<CGameModel> assets;
            if(!MissionModelAssetName(character.model,name)||
                !LoadWindowsGameplayModels(gDtzArchive,{name},assets,error)||assets.empty())continue;
            found=gMissionCharacterAssets.emplace(character.model,std::move(assets.front())).first;
        }
        auto& asset=found->second;
        std::array<uint32_t,6> resolvedClothing{};
        const std::array<uint32_t,6>* clothingColors=character.clothingColorsSet?&character.clothingColors:nullptr;
        if(!clothingColors) {
            if(TrySelectNativePedClothing(DecodePedClothing(gDtzArchive.unpackedBytes(),
                uint32_t(character.model),true),character.scriptColorSet,character.colorSet,resolvedClothing))
                clothingColors=&resolvedClothing;
        }
        std::vector<CModelPoint> points;std::string error;
        auto& blend=gMissionCharacterBlends[handle];
        blend.allowAimedLocomotion=gRuntime.extendedAndSaFeatures;
        const int32_t locomotionGroup=gMissionEnvironment.vcsFollowerLocomotionGroup(character,character.animationGroup);
        if(!gPedestrianAnimation.selectLocomotionGroup(locomotionGroup,error)&&
            (!gPedestrianAnimation.selectLocomotionGroup(0,error))) {
            gMissionVm.state=eMissionState::Unsupported;
            gMissionVm.diagnostic="Character "+std::to_string(handle)+" locomotion: "+error;
            continue;
        }
        prepareVcsMissionWeaponPose(handle,asset,blend);
        blend.boneFrames.clear();
        const auto vehicleTask=gMissionEnvironment.characterVehicleTasks.find(handle);
        const bool vehicleAnimating=!dead&&vehicleTask!=gMissionEnvironment.characterVehicleTasks.end()&&
            vehicleTask->second.animating;
        const auto characterMotion=MissionPedMotion(gPedestrianAnimation,
            character,true,blend,&gMissionEnvironment.missionCharacters.at(handle).vcsFootstepMarks);
        if(!dead&&character.vehicle>=0&&!character.attached&&
            (character.passengerSeat<0||character.passengerSideCarjack)) {
            const auto car=gMissionEnvironment.missionVehicles.find(character.vehicle);
            if(car!=gMissionEnvironment.missionVehicles.end()&&car->second.spawnedSlot>=0) {
                const size_t slot=size_t(car->second.spawnedSlot);
                if(slot<gRuntime.vehicles.size()&&slot<gNativeVehicles.size()) {
                    const auto& vehicle=gRuntime.vehicles[slot];const auto& actor=gNativeVehicles[slot];
                    const auto carjack=VehicleCarjackSample(gRuntime,slot,actor);
                    const auto frame=VehicleOccupantFrame(vehicle.nativeDefinition,
                        {actor.position.x,actor.position.y,actor.position.z},actor.yaw,vehicle.nativeDefinition.previewMinimumZ,
                        vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                        unsigned(character.passengerSeat+1),actor.water,nullptr,VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
                    std::array<float,3> anchor{};
                    if(SampleVehicleCarjackVictim(gPedestrianAnimation,asset.model,
                        vehicle.nativeDefinition,carjack,frame,gAnimationTime,points,anchor,error,
                        &blend.boneFrames,&blend.poseTransition)) {
                        const auto textures=uploadImages(asset.images);
                        glPushMatrix();glMultMatrixf(frame.data());
                        if (!suppressBody) renderActor(headMotion,asset.model,points,textures,asset.textureNames,anchor[0],anchor[1],anchor[2],90,1.75f,
                            asset.materialColors,noPalette,0,true,false,false,nullptr,-1,-1,nullptr,true,false,character.renderAlpha,clothingColors,
                    false,false,nullptr,false,eTrafficPaint::Original,nullptr);
                        glPopMatrix();continue;
                    }
                }
            }
        }
        if(vehicleAnimating) {
            const auto& task=vehicleTask->second;
            const auto phase=ScriptVehiclePhase(task,gMissionEnvironment.gameMilliseconds);
            if(phase.phase==eVehiclePhase::Approach) {
                const auto approachMotion=character.movementSpeed>2.0f?
                    ePedMotion::Run:ePedMotion::Walk;
                if(gPedestrianAnimation.sampleTree(asset.model,approachMotion,
                    gAnimationTime,blend,points,error)) {
                    const auto textures=uploadImages(asset.images);
                    if (!suppressBody) renderActor(headMotion,asset.model,points,textures,asset.textureNames,
                        character.x,character.y,character.z,character.heading+90.0f,1.8f,
                        asset.materialColors,noPalette,0,true,false,false,nullptr,-1,-1,
                        nullptr,false,false,character.renderAlpha,clothingColors,
                    false,false,nullptr,false,eTrafficPaint::Original,nullptr);
                } else gRuntime.vehiclePhysicsError="Mission pedestrian vehicle approach: "+error;
                continue;
            }
            const auto scriptedCar=gMissionEnvironment.missionVehicles.find(task.vehicle);
            if(scriptedCar!=gMissionEnvironment.missionVehicles.end()&&scriptedCar->second.spawnedSlot>=0) {
                const size_t slot=size_t(scriptedCar->second.spawnedSlot);
                if(slot<gRuntime.vehicles.size()&&slot<gNativeVehicles.size()) {
                    const auto& vehicle=gRuntime.vehicles[slot];const auto& actor=gNativeVehicles[slot];
                    const auto& definition=vehicle.nativeDefinition;
                    auto frame=VehicleOccupantFrame(definition,
                        {actor.position.x,actor.position.y,actor.position.z},actor.yaw,definition.previewMinimumZ,
                        vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                        task.seat<0?0u:unsigned(task.seat+1),actor.water,vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
                    std::array<float,3> anchor{};
                    if(SampleScriptVehicleAnimation(gPedestrianAnimation,asset.model,task,
                        gMissionEnvironment.gameMilliseconds,frame,points,anchor,error,&blend.boneFrames,&blend.poseTransition,&definition)) {
                        if(!ApplyScriptedPedLook(gMissionEnvironment,gMissionVm.vcs,handle,asset.model,
                            PedLookSeatFrame(asset.model,frame,anchor),
                            {frame[12],frame[13],frame[14]},blend,points,error))continue;
                        const auto textures=uploadImages(asset.images);
                        glPushMatrix();glMultMatrixf(frame.data());
                        if (!suppressBody) renderActor(headMotion,asset.model,points,textures,asset.textureNames,anchor[0],anchor[1],anchor[2],90,1.75f,
                            asset.materialColors,noPalette,0,true,false,false,nullptr,-1,-1,nullptr,true,false,character.renderAlpha,clothingColors,
                    false,false,nullptr,false,eTrafficPaint::Original,nullptr);
                        glPopMatrix();continue;
                    }
                }
            }
        }
        if(vehicleAnimating) {
            gRuntime.vehiclePhysicsError="Mission ped " + std::to_string(handle) +
                " missing vehicle transition animation: " + error;
            // # Never substitute an on-foot pose at the moving seat position.
            continue;
        }
        const auto combat=gRuntime.missionCombat.find(handle);
        const bool inWater=combat!=gRuntime.missionCombat.end()&&combat->second.water.active;
        const bool handoff=!dead&&VcsPagerHandoff(character.animationGroup,character.animationId);
        const bool usingPhone=!dead&&!handoff&&sampleVcsMobilePhone(handle,gPedestrianAnimation,asset.model,points,error);
        bool poseReady=usingPhone;
        const bool physicsDeathMesh = dead && character.vehicle < 0 && !character.attached &&
            combat != gRuntime.missionCombat.end() && VcsRagdoll::suppliesGeometry(combat->second.ragdoll);
        const auto sampleDeathPose = [&](bool skinGeometry) {
            const float deathSeconds=character.deathRecorded?
                float(gMissionEnvironment.gameMilliseconds-character.deathStartedAt)/1000.0f:0.0f;
            const int32_t death=NativeDeathAnimation(gMissionVm.vcs,character.animationId)?character.animationId:-1;
            const auto ground=FindDeathGround(gDtzArchive,
                character.vehicle<0&&!character.attached&&!inWater&&(!physicsDeathMesh||skinGeometry),
                asset.model,{character.x,character.y,character.z},character.heading+90,1.8f);
            return gPedestrianAnimation.sampleDeathAnimation(asset.model,death,
                deathSeconds,points,error,&blend.boneFrames,skinGeometry,&blend.poseTransition,
                gDtzArchive.isPsp()&&death>=0?character.animationBlend:4.0f,1.0f,gAnimationTime,&ground);
        };
        const auto pairedPose=HeldVictimPose(gRuntime,
            eReactionTargetKind::Mission,handle,uint32_t(character.model),
            dead&&combat!=gRuntime.missionCombat.end()?
                combat->second.pairedDeathPose:CPlayerReactionPose{});
        const auto fall=gMissionEnvironment.vcsPedFalls.find(handle);
        const auto airPose=combat!=gRuntime.missionCombat.end()?
            VcsMissionAirPose(combat->second):CVcsAirPose{};
        if(handoff) {
            blend.upperActive=false;
            blend.weaponAiming=false;
            blend.weaponAimBlend=0;
            const float seconds=float(gMissionEnvironment.gameMilliseconds-character.animationStartedAt)*.001f;
            poseReady=gPedestrianAnimation.sampleScriptAnimation(asset.model,character.animationId,
                character.animationGroup,seconds,1.f,blend,points,error,true,ePedMotion::Idle,-1.f,false);
        } else if(pairedPose.animation>=0) {
            blend.upperActive=false;blend.weaponAimBlend=0;blend.weaponAiming=false;
            poseReady=gPedestrianAnimation.sampleScriptAnimation(asset.model,
                pairedPose.animation,pairedPose.group,pairedPose.seconds,1,blend,points,error);
        } else if(!dead&&fall!=gMissionEnvironment.vcsPedFalls.end()&&
            VehicleFallSupported(fall->second,true)) {
            poseReady=SampleVehicleFall(gPedestrianAnimation,asset.model,
                gRuntime,gNativeVehicles,fall->second,gDtzArchive.nativeWorld(),
                {character.x,character.y,character.z},character.heading+90,gAnimationTime,
                blend,points,error);
        } else if(inWater&&SampleSurfaceSwimmingPose(gPedestrianAnimation,
            asset.model,combat->second.water,!dead,gAnimationTime,blend,points,error)) {
            poseReady=true;
        } else if(dead) {
            poseReady=sampleDeathPose(!physicsDeathMesh);
        }
        else if(inWater) {
            poseReady=gPedestrianAnimation.sampleTree(asset.model,
                VcsPedWaterMotion(true,combat->second.water,character.movementSpeed),
                gAnimationTime,blend,points,error);
        } else if(combat!=gRuntime.missionCombat.end()&&combat->second.coughTime>0) {
            poseReady=gPedestrianAnimation.sampleTree(asset.model,ePedMotion::Cough,
                gAnimationTime,blend,points,error);
        } else if(airPose.animation<0&&characterMotion==ePedMotion::Idle&&
            (character.crouch.active||character.crouch.poseFade.present)&&
            !MissionBulletReactionOwnsMovement(gRuntime,handle)) {
            poseReady=sampleVcsCrouch(handle,gPedestrianAnimation,asset.model,blend,points,error);
        } else if(usingPhone) {}
        else if(MissionBulletReactionOwnsMovement(gRuntime,handle)) {
            blend.upperActive=false;blend.weaponAiming=false;blend.weaponAimBlend=0;
            poseReady=gPedestrianAnimation.sampleRetailAnimationId(asset.model,
                combat->second.bulletReaction.animation,
                combat->second.bulletReaction.time(gRuntime.elapsed),points,error,0,
                &blend.boneFrames,ePedMotion::Idle,-1,1,true,&blend.poseTransition,
                combat->second.bulletReaction.blendRate());
            if(!poseReady)poseReady=gPedestrianAnimation.sampleTree(asset.model,characterMotion,
                gAnimationTime,blend,points,error);
        }
        else if(character.animationId>=0)
        {
            const bool sampled=gPedestrianAnimation.sampleScriptAnimation(asset.model,character.animationId,
                    character.animationGroup,gMissionEnvironment.characterAnimationTime(handle,character.animationStartedAt),
                    character.animationBlend,blend,points,error,true,characterMotion,blend.locomotionPhase,
                    character.vcsOpcodePartialGroup==character.animationGroup && character.vcsOpcodePartialAnimation==character.animationId);
            poseReady=sampled;
            if(!sampled) {
                gAnimationStatus="Character "+std::to_string(handle)+": "+error;
                // # Never submit the untouched bind pose after a failed sample. Keep the actor animated while exposing the missing association.
                poseReady=gPedestrianAnimation.sampleTree(asset.model,characterMotion,
                    gAnimationTime,blend,points,error);
            }
        } else if(PlayerReactionHoldsTarget(gRuntime.playerReaction,
            eReactionTargetKind::Mission,handle,uint32_t(character.model))) {
            const auto reaction=PlayerReactionPose(gRuntime.playerReaction,true);
            poseReady=gPedestrianAnimation.sampleScriptAnimation(asset.model,reaction.animation,
                reaction.group,reaction.seconds,1,blend,points,error);
        } else if(airPose.animation>=0) {
            poseReady=SampleVcsAirPose(gPedestrianAnimation,asset.model,airPose,
                gDtzArchive.nativeWorld(),{character.x,character.y,character.z},character.heading+90,
                combat->second.grounded,gAnimationTime,blend,points,error);
        } else if(combat!=gRuntime.missionCombat.end()&&combat->second.contact.active()&&
            character.vehicle<0&&!character.attached&&!character.positionFrozen&&!character.stayInSamePlace) {
            poseReady=gPedestrianAnimation.sampleRetailAnimationId(asset.model,combat->second.contact.animation,
                combat->second.contact.animationTime,points,error,0,&blend.boneFrames,characterMotion,
                blend.locomotionPhase,combat->second.contact.weight(),true,&blend.poseTransition,8);
            if(!poseReady)poseReady=gPedestrianAnimation.sampleTree(asset.model,characterMotion,
                gAnimationTime,blend,points,error);
        } else {
            poseReady=gPedestrianAnimation.sampleTree(asset.model,characterMotion,gAnimationTime,blend,points,error);
        }
        if(poseReady&&MissionBulletReactionActive(gRuntime,handle))
            poseReady=gPedestrianAnimation.layerHitReaction(asset.model,combat->second.bulletReaction,
                gRuntime.elapsed,blend,points,error);
        if(!poseReady) {
            if(!physicsDeathMesh) {
                gAnimationStatus="Character "+std::to_string(handle)+": "+error;
                continue;
            }
            points.clear();
        }
        const auto textures=uploadImages(asset.images);
        const auto car=gMissionEnvironment.missionVehicles.find(character.vehicle);
        if(!vehicleAnimating&&!character.attached&&car!=gMissionEnvironment.missionVehicles.end()&&car->second.spawnedSlot>=0&&
            size_t(car->second.spawnedSlot)<gRuntime.vehicles.size()) {
            const size_t slot=size_t(car->second.spawnedSlot);const auto& vehicle=gRuntime.vehicles[slot];
            if(vehicle.model<gVehicleAssets.size()&&slot<gNativeVehicles.size()) {
                const auto& definition=gVehicleAssets[vehicle.model].vehicleDefinition;
                const auto& actor=gNativeVehicles[slot];
                const auto frame=VehicleOccupantFrame(definition,
                    {actor.position.x,actor.position.y,actor.position.z},actor.yaw,definition.previewMinimumZ,
                    vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                    character.passengerSeat<0?0u:unsigned(character.passengerSeat+1),actor.water,
                    vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
                auto seatOptions=gPedestrianAnimation.vehicleAnimationOptions(definition,
                    &vehicle.vcsJetSkiPose.sample,&gRuntime.vehiclePhysicsError);
                seatOptions.seatRelative=true;
                seatOptions.passenger=character.passengerSeat>=0;seatOptions.rightHandSide=character.passengerSeat>=0&&(character.passengerSeat%2==0);
                seatOptions.boat=actor.water;
                seatOptions.elapsedSeconds=gAnimationTime;seatOptions.transition=&blend.poseTransition;
                SetDriverPose(seatOptions, vehicle);
                float exitFraction=0;
                if(character.behavior.leavingVehicleToDie) {
                    const float duration=gPedestrianAnimation.vehicleActionDuration("exit",seatOptions,true);
                    if(duration>0)exitFraction=float(gMissionEnvironment.gameMilliseconds-
                        character.behavior.dyingExitStartedAt)*.001f/duration;
                }
                bool seatedPoseReady=gPedestrianAnimation.sampleVehicleAction(asset.model,
                    character.behavior.leavingVehicleToDie?"exit":"sit",exitFraction,seatOptions,points,error,nullptr,&blend.boneFrames);
                if(!seatedPoseReady&&character.behavior.leavingVehicleToDie)
                    seatedPoseReady=gPedestrianAnimation.sampleVehicleAction(asset.model,
                        "sit",0,seatOptions,points,error,nullptr,&blend.boneFrames);
                if(seatedPoseReady)seatedPoseReady=ApplyScriptedPedLook(
                    gMissionEnvironment,gMissionVm.vcs,handle,asset.model,PedLookSeatFrame(asset.model,frame),
                    {frame[12],frame[13],frame[14]},blend,points,error,true,!character.behavior.leavingVehicleToDie);
                if(!seatedPoseReady) {
                    gAnimationStatus="Character "+std::to_string(handle)+" seated pose: "+error;
                    continue;
                }
                glPushMatrix();glMultMatrixf(frame.data());
                if (!suppressBody) renderActor(headMotion,asset.model,points,textures,asset.textureNames,0,0,0,90,1.75f,
                    asset.materialColors,noPalette,0,true,false,false,nullptr,-1,-1,nullptr,true,false,character.renderAlpha,
                    clothingColors,
                    false,false,nullptr,false,eTrafficPaint::Original,nullptr);
                glPopMatrix();continue;
            }
        }
        const bool nativeAttached=character.attached&&((gMissionEnvironment.vcsCharacterAttachments.count(handle)>0));
        std::array<float,16> nativeRoot{};
        if(nativeAttached) {
            if(!VcsCharacterEntityFrame(gMissionEnvironment,handle,nativeRoot))continue;
            glPushMatrix();glMultMatrixf(nativeRoot.data());
            if (!suppressBody) renderActor(headMotion,asset.model,points,textures,asset.textureNames,0,0,0,90,1.75f,
                asset.materialColors,noPalette,0,true,false,false,nullptr,-1,-1,nullptr,true,false,character.renderAlpha,clothingColors,
                    false,false,nullptr,false,eTrafficPaint::Original,nullptr);
            glPopMatrix();
        } else {
            if(!ApplyStandingPedLook(gMissionEnvironment,gMissionVm.vcs,handle,asset.model,
                {character.x,character.y,character.z},character.heading+90,blend,points,error,true,1.75f)) {
                gAnimationStatus="Character "+std::to_string(handle)+" looking: "+error;continue;
            }
            if(false&&!dead) {
                VcsMissionGaze::Offset goal{};
                std::array<float,16> head{};
                if(gRuntime.health>0&&
                    VcsMissionGaze::tracksPlayer(gMissionEnvironment,handle,character)&&
                    PoseBoneWorldFrame(asset.model,blend.boneFrames,5,
                        {character.x,character.y,character.z},character.heading+90.f,1.8f,head)) {
                    const bool low=gMissionEnvironment.playerCrouch.active||
                        gRuntime.extendedMovement.crouched||gRuntime.occupiedVehicle>=0;
                    goal=VcsMissionGaze::project(head,{gPlayerWorldX,gPlayerWorldY,
                        gPlayerWorldZ+(low?1.09f:1.65f)});
                }
                headMotion.gaze=VcsMissionGaze::update(blend,goal,gAnimationTime);
            }
            auto& physical = gRuntime.missionCombat[handle];
            auto& severance = physical.dismemberment;
            if (character.health > 0 && severance.removedMask) severance = {};
            severance.removedMask = character.dismemberedParts;
            const auto limbRoot = VcsDismemberment::groundFrame(asset.model,
                {character.x, character.y, character.z}, character.heading+90.0f, 1.8f);
            if (!VcsRagdoll::applyPedestrianPose(physical.ragdoll, gPedestrianAnimation,
                asset.model, limbRoot, {character.x,character.y,character.z}, severance.removedMask,
                points, blend.boneFrames, error) && physicsDeathMesh && points.empty())
                sampleDeathPose(true);
            if (gRuntime.extendedAndSaFeatures)
                VcsDismemberment::updateHitSpheres(severance, asset.model, blend.boneFrames, limbRoot,
                    gRuntime.elapsed,{character.x,character.y,character.z},character.heading+90.0f);
            VcsDismemberment::Mesh body;
            const bool hasCut = VcsDismemberment::prepareBody(gRuntime,
                severance, asset, points, limbRoot, body, clothingColors);
            if (!suppressBody) renderActor(headMotion,asset.model,points,textures,asset.textureNames,character.x,character.y,character.z,
                character.heading+90.0f,1.8f,asset.materialColors,noPalette,0,true,false,false,nullptr,-1,-1,
                nullptr,false,false,character.renderAlpha,clothingColors,false,false,nullptr,false,
                eTrafficPaint::Original,hasCut?&body:nullptr);
        }
    }

    const auto drawWeapon=[&](size_t index,CVector position,float yaw,uint8_t alpha=255,
        size_t overrideVisual=SIZE_MAX,bool playerGun=false,bool held=false) {
        if(index>=gRuntime.weapons.size()) return;
        const size_t visual=overrideVisual==SIZE_MAX?gRuntime.weapons[index].visual:overrideVisual;
        if(visual>=gWeaponAssets.size()||visual>=weaponTextures.size()) return;
        const auto& asset=gHdWeapons.select(gWeaponAssets[visual]);
        const auto holder=!held?eWeaponHolder::None:
            playerGun?eWeaponHolder::LocalPlayer:eWeaponHolder::Other;
        renderWeapon(asset,weaponTextureHandles(visual),position,yaw,alpha,holder);
    };
    gRuntime.playerMuzzleValid=false;
    for(auto& ped:gRuntime.pedestrians)ped.weaponMuzzleValid=false;
    const auto drawHeldWeapon=[&](size_t weapon,const CModelFile& model,
        const CAnimationBlendState& blend,CVector position,float yaw,int pedIndex=-1,
        int32_t missionHandle=-1,uint8_t alpha=255,const std::array<float,16>* nativeRoot=nullptr) {
        std::array<float,16> attachment;
        const bool attached=nativeRoot?NativeRootWeaponAttachmentFrame(model.armatureBones(),blend.boneFrames,
            *nativeRoot,PedModelForwardAngle(model),attachment):
            WeaponAttachmentFrame(model.armatureBones(),blend.boneFrames,model.previewPoints(),
                position,yaw,PedModelForwardAngle(model),attachment);
        if(!attached) {
            if(missionHandle>=0) {
                const auto combat=gRuntime.missionCombat.find(missionHandle);
                if(combat!=gRuntime.missionCombat.end())combat->second.muzzleValid=false;
            }
            return;
        }
        CVector muzzle{};
        bool muzzleValid=weapon<gRuntime.weapons.size()&&gRuntime.weapons[weapon].fireOffsetValid&&
            (!nativeRoot||missionHandle>=0||blend.seatedDriveBy.ready||
                (pedIndex==-1&&missionHandle<0&&
                    gRuntime.occupiedVehicle<0&&
                    gMissionEnvironment.activeVcsCharacterAttachment(0)));
        if(muzzleValid) {
            muzzleValid=WeaponFirePoint(attachment,
                gRuntime.weapons[weapon].fireOffset,muzzle);
        }
        if(pedIndex>=0&&size_t(pedIndex)<gRuntime.pedestrians.size()) {
            auto& ped=gRuntime.pedestrians[size_t(pedIndex)];ped.weaponMuzzle=muzzle;ped.weaponMuzzleValid=muzzleValid;
        } else if(missionHandle>=0) {
            auto& combat=gRuntime.missionCombat[missionHandle];combat.muzzle=muzzle;combat.muzzleValid=muzzleValid;
        } else if(pedIndex==-1) {gRuntime.playerMuzzle=muzzle;gRuntime.playerMuzzleValid=muzzleValid;}
        glPushMatrix();glMultMatrixf(attachment.data());
        drawWeapon(weapon,{0,0,0},0,alpha,SIZE_MAX,pedIndex==-1&&missionHandle<0,true);
        glPopMatrix();
    };
    for(const auto& entry:gMissionEnvironment.missionCharacters) {
        const auto& character=entry.second;
        if(!character.alive||!character.visible||(character.vehicle>=0&&!character.attached)||
            gMissionEnvironment.mobilePhones.count(entry.first))continue;
        const auto asset=gMissionCharacterAssets.find(character.model);
        const auto combat=gRuntime.missionCombat.find(entry.first);
        const auto blend=gMissionCharacterBlends.find(entry.first);
        if(asset==gMissionCharacterAssets.end()||combat==gRuntime.missionCombat.end()||
            blend==gMissionCharacterBlends.end())continue;
        if (combat->second.bloodBurst || combat->second.psychicControlled ||
            combat->second.ragdoll.active || combat->second.ragdoll.requested) continue;
        std::array<float,16> root{};
        if(character.attached&&!VcsCharacterEntityFrame(gMissionEnvironment,entry.first,root))continue;
        drawHeldWeapon(combat->second.weapon,asset->second.model,blend->second,
            {character.x,character.y,character.z},character.heading+90.0f,-1,entry.first,character.renderAlpha,
            character.attached?&root:nullptr);
    }
    const auto prepareWeaponPose=[&](CPedAnimations& animation,CAnimationBlendState& blend,
        size_t weapon,bool aiming,bool reloading,int pedGroup,uint32_t serial,uint32_t attackSerial,
        bool moving,bool police=false,float sampleTime=-1.0f) {
        const float seconds=sampleTime>=0?sampleTime:gAnimationTime;
        if(weapon>=gRuntime.weapons.size()) {
            blend.weaponAiming=false;blend.weaponReloading=false;blend.upperActive=false;
            blend.weaponAimBlend=0;blend.weaponAimTime=0;blend.weaponAimWasActive=false;
            blend.weaponAimIk={};blend.weaponAimDirectionValid=false;
            blend.weaponIndex=SIZE_MAX;
            return;
        }
        if(blend.weaponIndex!=weapon) {
            blend.weaponIndex=weapon;blend.upperActive=false;blend.weaponReloading=false;
            blend.weaponAimBlend=0;blend.weaponAimTime=0;blend.weaponAimWasActive=false;
            blend.weaponAimIk={};blend.weaponAimDirectionValid=false;
            blend.weaponAnimationTime=-1;
            blend.upperStartedAt=seconds;
        }
        const bool fired=serial!=blend.weaponShotSerial;
        if(fired||reloading!=blend.weaponReloading) {
            blend.upperStartedAt=seconds;
            blend.upperActive=reloading||fired;
        }
        blend.weaponShotSerial=serial;
        const auto& definition=gRuntime.weapons[weapon];
        blend.weaponAiming=aiming&&definition.fireType!=0;
        blend.weaponReloading=reloading;
        blend.weaponAnimationTime=-1;
        if(!animation.selectWeaponAction(definition,reloading?"reload":blend.upperActive?"fire":"aim",
            moving,attackSerial,pedGroup,aiming,police)) {
            blend.weaponAiming=false;blend.weaponReloading=false;blend.upperActive=false;
        }
    };
    if(gRuntime.pickupsEnabled)for(size_t index=0;index<gRuntime.pickups.size();++index) {
        const auto& pickup=gRuntime.pickups[index];
        const float dx=pickup.position.x-renderFocus.x,dy=pickup.position.y-renderFocus.y;
        if(pickup.respawn>0||pickup.ammunition<=0||dx*dx+dy*dy>140.0f*140.0f)continue;
        auto position=pickup.position;position.z+=0.5f;
        {
            if(index>=gVcsPickupVisuals.size()||!gVcsPickupVisuals[index].valid)continue;
            glPushMatrix();glMultMatrixf(gVcsPickupVisuals[index].matrix.data());
            drawWeapon(pickup.weapon,{0,0,0},0);glPopMatrix();
        }
        const int weaponId=pickup.weapon<gRuntime.weapons.size()?
            gRuntime.weapons[pickup.weapon].nativeId:-1;
    }
    for(size_t index=0;index<gMissionEnvironment.pickups.size();++index) {
        const auto& pickup=gMissionEnvironment.pickups[index];
        if(pickup.unavailable || pickup.removed || pickup.type==0 ||
            pickup.area!=gRuntime.visibleArea) continue;
        const float dx=pickup.x-renderFocus.x,dy=pickup.y-renderFocus.y;
        if(dx*dx+dy*dy>140.0f*140.0f) continue;
        const int32_t assetKey=pickup.modelNameOverride.empty()?pickup.model:INT32_MIN+std::max(0,pickup.handle);
        auto found=gMissionCharacterAssets.find(assetKey);
        if(found==gMissionCharacterAssets.end()) {
            std::string name,error;std::vector<CGameModel> assets;
            name=pickup.modelNameOverride.empty()?MissionModelName(pickup.model):pickup.modelNameOverride;
            if(name.empty()||!LoadWindowsGameplayModels(gDtzArchive,{name},assets,error)||assets.empty())continue;
            found=gMissionCharacterAssets.emplace(assetKey,std::move(assets.front())).first;
        }
        const int weaponId=PickupWeaponNativeId(pickup.model,found->second.name,
            gRuntime.weapons,[&](const std::string& name) {
                return gMissionEnvironment.modelIdByName?
                    gMissionEnvironment.modelIdByName(name):-1;
            });
        const auto& asset=weaponId>=0?gHdWeapons.select(found->second):found->second;
        const auto textures=uploadImages(asset.images,weaponId<0);
        {
            const size_t nativeIndex=gRuntime.pickups.size()+index;
            if(nativeIndex>=gVcsPickupVisuals.size()||!gVcsPickupVisuals[nativeIndex].valid)continue;
            glPushMatrix();glMultMatrixf(gVcsPickupVisuals[nativeIndex].matrix.data());
            renderActor({},asset.model,asset.model.previewPoints(),textures,asset.textureNames,
                0,0,0,0,1,asset.materialColors,noPalette,0,false,false,true);
            glPopMatrix();
        }

    }
    {
        stopStoriesShaderProgram();
        const auto eye=WorldCameraEye();
        VcsDrawVcsPickupVisuals(gVcsPickupVisuals,gDtzArchive.nativeWorld(),{eye.x,eye.y,eye.z},
            [](const char* name) {return LightingSprite(name);},
            0,false,AeroUltraLowWorldGlow(gAeroEnabled,gAeroQuality,false),gStoriesSky.improvedCoronaMask());
    }
    std::string error;
    static std::vector<CModelPoint> posed;
    posed.clear();
    const bool playerFirearm=gRuntime.equippedWeapon<gRuntime.weapons.size()&&
        gRuntime.weapons[gRuntime.equippedWeapon].fireType!=0;
    gPlayerBlend.allowAimedLocomotion=gRuntime.extendedAndSaFeatures;
    const bool playerFiring=playerFirearm&&(gRuntime.playerShotSerial!=gPlayerBlend.weaponShotSerial||
        (gPlayerBlend.weaponIndex==gRuntime.equippedWeapon&&
            gPlayerBlend.upperActive&&!gPlayerBlend.weaponReloading));
    const bool playerLocked=revcsHasTarget(gRuntime);
    prepareWeaponPose(gPlayerAnimation,gPlayerBlend,gRuntime.equippedWeapon,
        gRuntime.health>0&&(playerLocked||gRuntime.manualAimActive||gRuntime.freeAimActive||playerFiring||
            gRuntime.playerMelee.active||gRuntime.playerMelee.recovery<1.0f),gRuntime.equippedWeapon<gRuntime.inventory.size() &&
        gRuntime.heldWeaponInventory().reloading>0,-1,
        gRuntime.playerShotSerial,gRuntime.playerMelee.sequence,gRuntime.playerMelee.active?
            gRuntime.playerMelee.moving:gRuntime.movementSpeed>0.15f);
    if(gRuntime.equippedWeapon<gRuntime.weapons.size()&&
        gRuntime.weapons[gRuntime.equippedWeapon].fireType==0) {
        gPlayerBlend.weaponAnimationTime=gRuntime.playerMelee.active?gRuntime.playerMelee.elapsed:-1.0f;
        gPlayerBlend.upperActive=gRuntime.playerMelee.active&&
            gPlayerAnimation.selectWeaponAction(gRuntime.weapons[gRuntime.equippedWeapon],
                "fire",gRuntime.playerMelee.moving,gRuntime.playerMelee.sequence,-1,true,false);
    }
    ClearPoseTarget(gPlayerBlend);
    gPlayerBlend.presentationTime=gAnimationTime;
    if(playerLocked||gRuntime.manualAimActive||gRuntime.freeAimActive) {
        const auto& aim=gRuntime.freeAimActive?gRuntime.freeAimTarget:
            gRuntime.manualAimActive?gRuntime.manualAimTarget:gRuntime.targetPosition;
        std::array<float,16> frame{};
        if(PlayerPoseWorldFrame(gMissionVm.vcs,gMissionEnvironment,
            visiblePlayerModel,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,1.8f,frame))
            SetPoseTarget(gPlayerBlend,visiblePlayerModel,frame,aim);
    } else if(playerFiring&&!playerLocked&&!gRuntime.manualAimActive&&
        (gRuntime.weapons[gRuntime.equippedWeapon].nativeFlags&0x80u)) {
        // # Native1D1080 points an untargeted arm-aim shot along the actor's heading. Losing a lock alone does not request another aiming pose.
        gPlayerBlend.weaponAimDirectionValid=true;
    }
    using VehicleAction = CGame::VehicleAction;
    const bool vehicleTransition = gRuntime.health>0&&
        gRuntime.vehicleAction != VehicleAction::None;
    if (vehicleTransition&&gPlayerLoaded&&showLocalPlayer) {
        const auto action = gRuntime.vehicleAction;
        std::string name = action == VehicleAction::Exit ? "exit" : action == VehicleAction::Hijack ? "hijack" : "enter";
        float fraction = gRuntime.vehicleActionTime / std::max(0.01f,gRuntime.vehicleActionDuration);
        if(action==VehicleAction::Hijack&&gRuntime.transitionVehicle>=0&&
            size_t(gRuntime.transitionVehicle)<gRuntime.vehicles.size()) {
            const auto& definition=gRuntime.vehicles[size_t(gRuntime.transitionVehicle)].nativeDefinition;
            if(gRuntime.vehicleActionTime>=definition.jackSeconds) {
                name="enter";fraction=(gRuntime.vehicleActionTime-definition.jackSeconds)/std::max(.05f,definition.entrySeconds);
            } else fraction=gRuntime.vehicleActionTime/std::max(.05f,definition.jackSeconds);
        }
        CVehicleAnimationOptions transitionOptions;
        if(gRuntime.transitionVehicle>=0&&size_t(gRuntime.transitionVehicle)<gNativeVehicles.size()) {
            const auto& runtimeVehicle=gRuntime.vehicles[size_t(gRuntime.transitionVehicle)];
            transitionOptions=gPlayerAnimation.vehicleAnimationOptions(runtimeVehicle.nativeDefinition,&runtimeVehicle.vcsJetSkiPose.sample,&gRuntime.vehiclePhysicsError);
            transitionOptions.boat=gNativeVehicles[size_t(gRuntime.transitionVehicle)].water;
            transitionOptions.rightHandSide=gRuntime.vehicleExitRight;
            transitionOptions.rearExit=gRuntime.vehicleExitRear;
            transitionOptions.variant=gRuntime.vehicleEntryVariant;
            transitionOptions.strongWaterContact=gRuntime.vehicleJetSkiWaterContact;
            transitionOptions.highAlign=gRuntime.vehicleJetSkiHighAlign;
            transitionOptions.rearDoor=gRuntime.playerVehicleSeat>=1;
            transitionOptions.passenger=gRuntime.playerVehicleSeat>=0;
            const unsigned door=VehicleSeatDoor(gRuntime.playerVehicleSeat<0?0u:
                unsigned(gRuntime.playerVehicleSeat+1),gRuntime.vehicleExitRight);
            transitionOptions.doorMissing=door+2<runtimeVehicle.doorDamage.size()&&runtimeVehicle.doorDamage[door+2]==3;
        }
        transitionOptions.elapsedSeconds=gAnimationTime;transitionOptions.transition=&gPlayerBlend.poseTransition;
        const int target=gRuntime.transitionVehicle;
        const bool retail=target>=0&&size_t(target)<gNativeVehicles.size()&&
            gRuntime.vehicles[size_t(target)].nativeDefinition.retailTransitions&&
            gRuntime.vehicleTransitionPrepared;
        if(retail&&gRuntime.vehiclePhase.phase!=eVehiclePhase::Approach) {
            const auto& vehicle=gRuntime.vehicles[size_t(target)];
            const auto& car=gNativeVehicles[size_t(target)];
            const auto phase=gRuntime.vehiclePhase.phase;
            const bool helicopterBailout=VcsHelicopterBailout(vehicle.nativeDefinition,transitionOptions.variant);
            transitionOptions.rootMotion=true;transitionOptions.seatRelative=true;
            CVehicleRootMotion root;
            if(gPlayerAnimation.sampleVehicleAction(visiblePlayerModel,VehiclePhaseAction(phase),
                gRuntime.vehiclePhase.fraction,transitionOptions,posed,error,&root,&gPlayerBlend.boneFrames)) {
                const bool liftingBike=vehicle.nativeDefinition.twoWheels()&&
                    (gRuntime.vehicleEntryVariant==eVehicleEntryVariant::BikePickup||
                     gRuntime.vehicleEntryVariant==eVehicleEntryVariant::BikePullup)&&
                    (phase==eVehiclePhase::Align||phase==eVehiclePhase::Open||phase==eVehiclePhase::PullOut);
                auto frame=VehicleOccupantFrame(vehicle.nativeDefinition,
                    {car.position.x,car.position.y,car.position.z},car.yaw,vehicle.nativeDefinition.previewMinimumZ,
                    vehicle.suspension,liftingBike?0:vehicle.bodyRoll-vehicle.roadRoll,liftingBike?0:vehicle.bodyPitch+vehicle.roadPitch,
                    gRuntime.playerVehicleSeat<0?0u:unsigned(gRuntime.playerVehicleSeat+1),
                    vehicle.nativeDefinition.vcsJetSki()&&car.water,
                    vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),
                    liftingBike?0:vehicle.bikeVisualLean);
                OrientVehicleEntryFrame(vehicle.nativeDefinition,transitionOptions.variant,phase,gRuntime.vehiclePhase.fraction,frame);
                if(helicopterBailout&&!VcsHelicopterBailoutFrame(vehicle.nativeDefinition,
                    {car.position.x,car.position.y,car.position.z},car.yaw,vehicle.suspension,
                    vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,frame)) {
                    gRuntime.vehiclePhysicsError="The helicopter exit animation cannot be positioned correctly.";
                    return;
                }
                // Anchor the authored pelvis trajectory at the native seat and at
                // the collision-checked door position. Keep its lateral/vertical arc.
                const auto& door=gRuntime.vehicleActionDoor;
                float minZ=1e9f,maxZ=-1e9f;
                for(const auto& point:visiblePlayerModel.previewPoints()) {minZ=std::min(minZ,point.z);maxZ=std::max(maxZ,point.z);}
                float hipHeight=(maxZ-minZ)*.56f;
                for(const auto& bone:visiblePlayerModel.armatureBones())if(bone.boneId==1&&bone.hasPreviewPosition)
                    hipHeight=bone.previewPosition.z-minZ;
                const auto doorLocal=VehicleInversePoint(frame,{door.x,door.y,door.z+(root.endGroundClearance>=0?root.endGroundClearance:hipHeight)});
                auto anchor=VehicleEntryPoseAnchor(vehicle.nativeDefinition,
                    gRuntime.vehicleEntryVariant,phase,gRuntime.vehiclePhase.fraction,
                    transitionOptions.doorMissing,root.start,root.current,root.end,doorLocal,
                    90.0f-PedModelForwardAngle(visiblePlayerModel));
                if(helicopterBailout)anchor={};
                if(!ApplyScriptedPedLook(gMissionEnvironment,gMissionVm.vcs,(0),
                    visiblePlayerModel,PedLookSeatFrame(visiblePlayerModel,frame,anchor),
                    {frame[12],frame[13],frame[14]},gPlayerBlend,posed,error))posed.clear();
                glPushMatrix();glMultMatrixf(frame.data());
                renderActor(playerHeadMotion,visiblePlayerModel,posed,playerTextures,visiblePlayerTextureNames,
                    anchor[0],anchor[1],anchor[2],90,1.8f,playerColors,noPalette,0,true,false,false,nullptr,-1,-1,nullptr,true);
                glPopMatrix();
            } else if(helicopterBailout) {
                gRuntime.vehiclePhysicsError="Helicopter exit animation: "+error;
                return;
            }
        } else {
            const bool approach=VehicleApproachLocomotion(
                action,gRuntime.vehicleTransitionPrepared,gRuntime.vehiclePhase.phase);
            gPlayerBlend.vehicleApproachOwnsLocomotion=approach;
            if(approach) {
                gPlayerBlend.distanceDrivenPhase=true;
                gPlayerBlend.measuredSpeed=gRuntime.vehicleApproachSpeed;
                gPlayerBlend.movementForward=gRuntime.vehicleApproachSpeed;
                gPlayerBlend.movementRight=0;
                gPlayerBlend.nativeMoveRatio=gRuntime.vehicleApproachMoveRatio;
                gPlayerBlend.nativeSprintWeight=gRuntime.playerSprintBlend;
                gPlayerBlend.nativeStopVariant=-1;
            }
            const auto approachMotion=gRuntime.playerSprintActive?ePedMotion::Sprint:
                gRuntime.vehicleApproachMoveRatio>1.0f?ePedMotion::Run:ePedMotion::Walk;
            const bool exitWaiting=action==VehicleAction::Exit&&!gRuntime.vehicleTransitionPrepared;
            const bool sampled=approach?gPlayerAnimation.sampleTree(visiblePlayerModel,approachMotion,
                gAnimationTime,gPlayerBlend,posed,error):
                !exitWaiting&&gPlayerAnimation.sampleVehicleAction(
                    visiblePlayerModel,name,fraction,transitionOptions,posed,error,nullptr,&gPlayerBlend.boneFrames);
            if(sampled)renderActor(playerHeadMotion,visiblePlayerModel,posed,playerTextures,visiblePlayerTextureNames,
                gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ,gPlayerHeading,1.8f,playerColors,noPalette,0,true);
            // # A pending exit must not place an upright player at the car's current world position before the native door/seat frame exists.

        }
    }
    const bool scriptedAnimation=gScmCutsceneAnimationActive;
    const int32_t playerScriptHandle=gDtzArchive.gameVariant()==eDtzGameVariant::Vcs?0:1;
    const auto scriptedPedAnimation=gMissionEnvironment.pedAnimationRequests.find(playerScriptHandle);
    if(scriptedPedAnimation!=gMissionEnvironment.pedAnimationRequests.end()&&
        scriptedPedAnimation->second.serial!=gPlayerScriptAnimationSerial) {
        gPlayerScriptAnimationSerial=scriptedPedAnimation->second.serial;
        gPlayerScriptAnimationStart=gAnimationTime;
    }
    const float playerScriptAnimationDuration=scriptedPedAnimation!=gMissionEnvironment.pedAnimationRequests.end()?
        gPlayerAnimation.retailAnimationDuration(scriptedPedAnimation->second.animationId,scriptedPedAnimation->second.animationGroup):0;
    const bool playerScriptAnimationActive=scriptedPedAnimation!=gMissionEnvironment.pedAnimationRequests.end()&&
        ((gMissionEnvironment.playerWaitState!=0&&
            gMissionEnvironment.playerWaitVersionB)||
            (scriptedPedAnimation->second.durationMilliseconds<0&&
            gPlayerAnimation.retailAnimationLoops(scriptedPedAnimation->second.animationId,
                scriptedPedAnimation->second.animationGroup))||
            gAnimationTime-gPlayerScriptAnimationStart<
                std::min(float(scriptedPedAnimation->second.durationMilliseconds)/1000.0f,playerScriptAnimationDuration));
    const bool hasPlayerCrouch=(gMissionEnvironment.playerCrouch.active||gMissionEnvironment.playerCrouch.poseFade.present);
    const bool exitPoseActive=gRuntime.health>0&&gRuntime.vehicleExitPose.active;
    const auto reactionPose=PlayerReactionPose(gRuntime.playerReaction);
    bool playerPoseReady=false;
    bool playerSurfacePose=false;
    if(!vehicleTransition&&gRuntime.occupiedVehicle<0) {
        if(gRuntime.health>0&&gRuntime.playerWater.diving&&
            !gRuntime.playerWater.drowning&&gExtendedDivingAnimations.available) {
            playerPoseReady=SampleSaDivingPose(gPlayerAnimation,visiblePlayerModel,
                gExtendedDivingAnimations,gRuntime.playerWater,posed,error,&gPlayerBlend.boneFrames,
                &gPlayerBlend.poseTransition,gAnimationTime);
        } else if((playerSurfacePose=SampleSurfaceSwimmingPose(gPlayerAnimation,
            visiblePlayerModel,gRuntime.playerWater,gRuntime.health>0,
            gAnimationTime,gPlayerBlend,posed,error)))playerPoseReady=true;
        else if(gRuntime.health<=0) {
            const auto ground=FindDeathGround(gDtzArchive,
                !gRuntime.playerWater.active&&!gMissionEnvironment.activeVcsCharacterAttachment(0)&&
                gRuntime.vehicleAction==eVehicleAction::None&&!VcsRagdoll::suppliesGeometry(gRuntime.playerRagdoll),
                visiblePlayerModel,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,1.8f);
            playerPoseReady=gPlayerAnimation.sampleDeathAnimation(visiblePlayerModel,
                gRuntime.playerDeath.animation,gRuntime.playerDeathTime,posed,error,
                &gPlayerBlend.boneFrames,true,&gPlayerBlend.poseTransition,
                gRuntime.playerDeath.blendRate,gRuntime.playerDeath.speed,gAnimationTime,&ground);
        } else if(scriptedAnimation)playerPoseReady=gScmMocapLoaded?
            gPlayerAnimation.sampleExternalClip(visiblePlayerModel,gScmMocapAnimation,
                float(gMissionEnvironment.cutscene.elapsedMilliseconds)/1000.0f,posed,error):
            gPlayerAnimation.sampleNamedClip(visiblePlayerModel,gScmCutsceneAnimation,
                float(gMissionEnvironment.cutscene.elapsedMilliseconds)/1000.0f,
                posed,error);
        else if(exitPoseActive||gRuntime.playerJetSkiFallActive)
            playerPoseReady=SamplePlayerVehicleExit(gPlayerAnimation,visiblePlayerModel,
                gRuntime,gNativeVehicles,gDtzArchive.nativeWorld(),{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},
                gPlayerHeading,gAnimationTime,gPlayerBlend,posed,error);
        else if(sampleVcsScriptAssociation(playerScriptHandle,gPlayerAnimation,
                    visiblePlayerModel,gPlayerBlend,posed,error)||
                (sampleVcsMobilePhone(playerScriptHandle,gPlayerAnimation,visiblePlayerModel,posed,error))||
                (playerScriptAnimationActive&&gPlayerAnimation.sampleRetailAnimationId(
                visiblePlayerModel,scriptedPedAnimation->second.animationId,
                gMissionEnvironment.playerWaitState&&gMissionEnvironment.playerWaitVersionB&&playerScriptAnimationDuration>0?
                    std::fmod(gAnimationTime-gPlayerScriptAnimationStart,playerScriptAnimationDuration):
                    gAnimationTime-gPlayerScriptAnimationStart,posed,error,scriptedPedAnimation->second.animationGroup,
                &gPlayerBlend.boneFrames,gPlayerMotion,gPlayerBlend.locomotionPhase,1,true,&gPlayerBlend.poseTransition,
                8,-1,-1,false,scriptedPedAnimation->second.vcsOpcodePartial)))playerPoseReady=true;
        else if(PlayerBulletReactionOwnsMovement(gRuntime)) {
            const auto& hit=gRuntime.playerBulletReaction;
            gPlayerBlend.upperActive=false;gPlayerBlend.weaponAiming=false;
            gPlayerBlend.weaponAimBlend=0;
            playerPoseReady=gPlayerAnimation.sampleRetailAnimationId(visiblePlayerModel,
                hit.animation,hit.time(gRuntime.elapsed),posed,error,0,
                &gPlayerBlend.boneFrames,ePedMotion::Idle,-1,1,true,
                &gPlayerBlend.poseTransition,hit.blendRate());
        }
        else if(gRuntime.health>0&&reactionPose.animation>=0)playerPoseReady=gPlayerAnimation.sampleScriptAnimation(
            visiblePlayerModel,reactionPose.animation,reactionPose.group,reactionPose.seconds,
            1,gPlayerBlend,posed,error);
        else if(const auto pose=VcsPlayerAirPose(gRuntime);pose.animation>=0) {
            playerPoseReady=SampleVcsAirPose(gPlayerAnimation,visiblePlayerModel,pose,
                gDtzArchive.nativeWorld(),{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,
                gRuntime.grounded,gAnimationTime,gPlayerBlend,posed,error);
            if(!playerPoseReady)playerPoseReady=gPlayerAnimation.sampleTree(
                visiblePlayerModel,ePedMotion::Fall,gAnimationTime,
                gPlayerBlend,posed,error);
        }
        else if(gRuntime.extendedMovement.busy()) {
            const auto& action=gRuntime.extendedMovement;
            const char* clip=ExtendedActionClip(action.action);
            const bool climb=action.climbing();
            CAnimFile& bank=climb?gExtendedClimbAnimations:gExtendedCrouchAnimations;
            const bool loaded=climb?gExtendedClimbAnimationsLoaded:gExtendedCrouchAnimationsLoaded;
            playerPoseReady=loaded&&(climb?
                gPlayerAnimation.sampleExternalClimbPose(visiblePlayerModel,bank,clip,
                    action.elapsed,ExtendedActionLoops(action.action),gAnimationTime,
                    gPlayerBlend,posed,error):
                gPlayerAnimation.sampleExternalNamedClip(visiblePlayerModel,
                    bank,clip,action.elapsed,ExtendedActionLoops(action.action),
                    posed,error,&gPlayerBlend.boneFrames,true,
                    &gPlayerBlend.poseTransition,gAnimationTime));
            if(playerPoseReady&&climb)AlignClimbVisual(visiblePlayerModel,action,
                {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,
                posed,gPlayerBlend.boneFrames);
            if(!playerPoseReady)
                playerPoseReady=gPlayerAnimation.sampleTree(visiblePlayerModel,
                    ePedMotion::Land,gAnimationTime,gPlayerBlend,posed,error);
        }
        else if((gRuntime.extendedMovement.crouched||
            gRuntime.extendedMovement.crouchStanceBlend>0)&&
            !hasPlayerCrouch&&(gRuntime.advancedSaAnimations()||gExtendedCrouchAnimationsLoaded)) {
            const auto& crouch=gRuntime.extendedMovement;
            playerPoseReady=gPlayerAnimation.samplePlayerCrouch(visiblePlayerModel,gExtendedCrouchAnimations,
                crouch,gRuntime.advancedSaAnimations(),gAnimationTime,gPlayerBlend,posed,error,
                true,gPlayerTurnBank.weaponPose(gRuntime));
            if(!playerPoseReady)playerPoseReady=gPlayerAnimation.sampleTree(visiblePlayerModel,
                ePedMotion::Idle,gAnimationTime,gPlayerBlend,posed,error);
        }
        else if(gRuntime.playerSprint.pose(gMissionVm.vcs)>=0&&
            gRuntime.grounded&&!hasPlayerCrouch) {
            playerPoseReady=gPlayerAnimation.sampleRetailAnimationId(visiblePlayerModel,
                gRuntime.playerSprint.pose(gMissionVm.vcs),
                gRuntime.playerSprint.poseTime(),posed,error,0,&gPlayerBlend.boneFrames,
                ePedMotion::Idle,-1,gRuntime.playerSprint.poseWeight(),true,
                &gPlayerBlend.poseTransition,4.0f);
        }
        else if(hasPlayerCrouch)playerPoseReady=sampleVcsCrouch(0,gPlayerAnimation,
            visiblePlayerModel,gPlayerBlend,posed,error);
        else playerPoseReady=gPlayerTurnBank.sampleLocomotion(gRuntime,gPlayerAnimation,
            visiblePlayerModel,gPlayerMotion,gAnimationTime,gPlayerBlend,posed,error);
    }
    if(playerPoseReady&&PlayerBulletReactionActive(gRuntime))
        playerPoseReady=gPlayerAnimation.layerHitReaction(visiblePlayerModel,
            gRuntime.playerBulletReaction,gRuntime.elapsed,gPlayerBlend,posed,error);
    if(playerPoseReady)playerPoseReady=ApplyStandingPedLook(
        gMissionEnvironment,gMissionVm.vcs,(0),visiblePlayerModel,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},
        gPlayerHeading,gPlayerBlend,posed,error);
    const bool playerNativeAttached=gMissionEnvironment.activeVcsCharacterAttachment(0)&&gRuntime.occupiedVehicle<0&&
        gRuntime.vehicleAction==eVehicleAction::None;
    std::array<float,16> playerNativeRoot{};
    if(playerPoseReady&&playerNativeAttached&&
        !VcsCharacterEntityFrame(gMissionEnvironment,0,playerNativeRoot)) {
        playerPoseReady=false;error="The attached player cannot be positioned correctly.";
    }
    if(!playerPoseReady&&gRuntime.health<=0&&!playerNativeAttached&&gRuntime.occupiedVehicle<0&&
        VcsRagdoll::suppliesGeometry(gRuntime.playerRagdoll)) {
        posed.clear();
        playerPoseReady=true;
    }
    if(playerPoseReady&&gPlayerLoaded&&showLocalPlayer&&
        true) {
        const auto& scene=gMissionEnvironment.cutscene;
        const bool cutsceneOffset=scriptedAnimation&&scene.offsetSet&&gRuntime.health>0;
        const float actorX=cutsceneOffset?scene.offsetX:gPlayerWorldX;
        const float actorY=cutsceneOffset?scene.offsetY:gPlayerWorldY;
        const float actorZ=cutsceneOffset?scene.offsetZ:gPlayerWorldZ;
        const bool fallbackDeath=!playerSurfacePose&&gRuntime.health<=0&&!gPlayerAnimation.hasDeathAnimation()&&
            !gRuntime.playerRagdoll.active&&!gRuntime.playerRagdoll.requested;
        if(playerNativeAttached) {
            glPushMatrix();glMultMatrixf(playerNativeRoot.data());
        } else if(fallbackDeath) {
            const float fall=std::clamp(gRuntime.playerDeathTime/0.7f,0.0f,1.0f);
            glPushMatrix();glTranslatef(actorX,actorY,actorZ+0.17f);
            glRotatef(gPlayerHeading,0,0,1);glRotatef(85.0f*fall,1,0,0);
        }
        auto& playerSeverance = gRuntime.playerDismemberment;
        auto playerLimbRoot = VcsDismemberment::groundFrame(visiblePlayerModel,
            {actorX, actorY, actorZ}, gPlayerHeading);
        if(fallbackDeath) {
            constexpr float radians=.01745329251994329577f;
            const float fall=85.0f*std::clamp(gRuntime.playerDeathTime/0.7f,0.0f,1.0f)*radians;
            const float c=std::cos(gPlayerHeading*radians),s=std::sin(gPlayerHeading*radians);
            const float cf=std::cos(fall),sf=std::sin(fall);
            const std::array<float,16> fallFrame{c,s,0,0,-s*cf,c*cf,sf,0,s*sf,-c*sf,cf,0,
                actorX,actorY,actorZ+0.17f,1};
            playerLimbRoot=VehicleMatrixProduct(fallFrame,
                VcsDismemberment::groundFrame(visiblePlayerModel,{},0));
        }
        if (!playerNativeAttached && !fallbackDeath)
            VcsRagdoll::apply(gRuntime.playerRagdoll, visiblePlayerModel,
                playerLimbRoot, {actorX,actorY,actorZ}, playerSeverance.removedMask,
                posed, gPlayerBlend.boneFrames, error);
        if (gRuntime.extendedAndSaFeatures && !playerNativeAttached)
            VcsDismemberment::updateHitSpheres(playerSeverance, visiblePlayerModel,
                gPlayerBlend.boneFrames, playerLimbRoot,gRuntime.elapsed,
                {actorX,actorY,actorZ},gPlayerHeading);
        VcsDismemberment::Mesh playerBody;
        const bool playerHasCut = VcsDismemberment::prepareBody(gRuntime,
            playerSeverance, visiblePlayerModel, posed, playerLimbRoot, playerBody, [&]() {
                auto asset = std::make_shared<CGameModel>();
                asset->model = visiblePlayerModel;
                asset->images = visiblePlayerImages;
                asset->textureNames = visiblePlayerTextureNames;
                asset->materialColors = playerColors;
                return asset;
            });
        renderActor(playerHeadMotion,visiblePlayerModel,posed,playerTextures,visiblePlayerTextureNames,
            playerNativeAttached||fallbackDeath?0.0f:actorX,
            playerNativeAttached||fallbackDeath?0.0f:actorY,
            playerNativeAttached||fallbackDeath?0.0f:actorZ,
            playerNativeAttached?90.0f:fallbackDeath?0.0f:gPlayerHeading,1.8f,playerColors,noPalette,0,
            true,false,false,nullptr,-1,-1,nullptr,playerNativeAttached,false,gMissionEnvironment.playerRenderAlpha,
            nullptr,false,false,nullptr,false,eTrafficPaint::Original,playerHasCut ? &playerBody : nullptr);
        const bool handVisible=!scriptedAnimation&&!exitPoseActive&&reactionPose.animation<0&&
            gRuntime.health>0&&!gRuntime.playerWater.active&&
            !gMissionEnvironment.mobilePhones.count(playerScriptHandle);
        if(playerNativeAttached||fallbackDeath)glPopMatrix();
        if(handVisible)drawHeldWeapon(gRuntime.equippedWeapon,visiblePlayerModel,gPlayerBlend,
            {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,-1,-1,255,
            playerNativeAttached?&playerNativeRoot:nullptr);
    }
    else if(!playerPoseReady&&gRuntime.occupiedVehicle<0) gAnimationStatus=error;
    if (!gPedestrianAssets.empty()) {
        const bool drawAmbientPedestrians=gMissionEnvironment.pedDensityMultiplier>0&&gNativePedestriansEnabled;
        gPedestrianBlends.resize(gNativePedestrians.size());
        gPedShotSeen.resize(gNativePedestrians.size());
        for (size_t index=0;index<gNativePedestrians.size()&&index<gRuntime.pedestrians.size();++index) {
            const auto& actor=gNativePedestrians[index];
            auto& ped=gRuntime.pedestrians[index];
            const float pedX=actor.position.x-renderFocus.x;
            const float pedY=actor.position.y-renderFocus.y;
            if (pedX*pedX+pedY*pedY > 115.0f*115.0f) continue;
            if(gMissionEnvironment.sphereOnScreen&&
                !gMissionEnvironment.sphereOnScreen({actor.position.x,actor.position.y,actor.position.z+1},
                    ped.ragdoll.active ? 7.0f : 3.0f))continue;
            if(CheatHideAmbientPed(gRuntime,ped))continue;
            if(ped.scriptHandle>=0||ped.renderAlpha==0)continue;
            if(!drawAmbientPedestrians&&!ped.serviceVehicleIdentity)continue;
            const size_t modelIndex=ped.model%gPedestrianAssets.size();
            const auto& asset=gPedestrianAssets[modelIndex];
            if(ped.serviceVehicleIdentity) {
                const size_t slot=ServiceCrewVehicleSlot(gRuntime,gNativeVehicles,ped.serviceVehicleIdentity);
                if(slot>=gNativeVehicles.size()||slot>=gRuntime.vehicles.size())continue;
                const auto& vehicle=gRuntime.vehicles[slot];
                auto& blend=gPedestrianBlends[index];
                auto options=gPedestrianAnimation.vehicleAnimationOptions(vehicle.nativeDefinition);
                options.seatRelative=true;options.passenger=true;
                options.rightHandSide=(ped.servicePassengerSeat%2==0);
                options.elapsedSeconds=gAnimationTime;options.transition=&blend.poseTransition;
                std::vector<CModelPoint> seated;std::string seatError;
                VehicleMatrix seat;
                if(!VcsServicePassengerFrame(gRuntime,gNativeVehicles,ped,seat))continue;
                const bool sampled=ped.policeCrewExit.active?SamplePoliceCrewExit(gPedestrianAnimation,
                    asset.model,ped.policeCrewExit,ped.servicePassengerSeat+1u,
                    seat,options,seated,seatError,&blend.boneFrames):
                    gPedestrianAnimation.sampleVehicleAction(asset.model,"sit",0,options,seated,seatError,
                        nullptr,&blend.boneFrames);
                if(!sampled)continue;
                std::array<uint32_t,6> clothing{};
                const bool hasClothing=TrySelectNativePedClothing(
                    DecodePedClothing(gDtzArchive.unpackedBytes(),asset.pedStats.modelId,true),-1,-1,clothing);
                glPushMatrix();glMultMatrixf(seat.data());
                if (!ped.bloodBurst) renderActor({ped.health>0?0.f:-1.f,uint32_t(index),false,VoicePose(index+1)},asset.model,seated,pedestrianTextureHandles(modelIndex),asset.textureNames,
                    0,0,0,90,1.8f,asset.materialColors,gClothingPalette,index,true,false,false,
                    nullptr,-1,-1,nullptr,true,false,ped.renderAlpha,hasClothing?&clothing:nullptr,
                    false,false,nullptr,false,eTrafficPaint::Original,nullptr);
                glPopMatrix();
                continue;
            }
            const bool useWeapon=true;
            const int32_t authoredGroup=ped.stats.valid?ped.stats.animationGroup:asset.pedStats.animationGroup;
            const int32_t animationGroup=authoredGroup;
            auto& ambientBlend=gPedestrianBlends[index];
            ambientBlend.selectAmbientMovement(authoredGroup,false);
            ambientBlend.setPedFrame(actor.position,actor.yaw,
                1.8f,
                1.0f);
            const bool stepping=ambientBlend.distanceDrivenPhase&&ambientBlend.measuredSpeed>=0?
                ambientBlend.measuredSpeed>.001f:ped.combatSpeed>.001f;
            const bool police=ped.isPolice(gMissionVm.vcs);
            const bool policeWeaponAnimation=ped.usesPoliceWeaponAnimation(gMissionVm.vcs,gDtzArchive.isPsp());
            CVector assailantAim{};
            const bool hasAssailantAim=VcsPoliceAssailantAimTarget(
                gRuntime,gNativePedestrians,index,assailantAim)||
                GangRivalPoseTarget(gRuntime,gNativePedestrians,index,assailantAim);
            const bool combatTarget=ped.hostile||hasAssailantAim;
            ambientBlend.pspPoliceCombatPose=gDtzArchive.isPsp()&&police&&
                (ped.state==ePedState::Combat||ambientBlend.weaponAimBlend>0);
            const bool lawGun=police&&ped.weapon<gRuntime.weapons.size()&&
                gRuntime.weapons[ped.weapon].fireType!=0;
            const bool lawReload=lawGun&&PoliceReloadPose(ped);
            const bool aimCombat=combatTarget&&(!lawGun||ped.lawCombatAim);
            {
                if(!gPedestrianAnimation.selectLocomotionGroup(animationGroup,error)) {
                    gAnimationStatus=error;
                    if(!gPedestrianAnimation.selectLocomotionGroup(0,error))continue;
                }
                gPedestrianBlends[index].walkSpeed=gPedestrianAnimation.locomotionSpeed(ePedMotion::Walk);
                gPedestrianBlends[index].runSpeed=gPedestrianAnimation.locomotionSpeed(ePedMotion::Run);
            }
            if(useWeapon&&ped.weapon<gRuntime.weapons.size()) {
                const auto& weapon=gRuntime.weapons[ped.weapon];
                const bool action=gPedestrianAnimation.selectWeaponAction(weapon,"fire",
                    ped.melee.active?ped.melee.moving:stepping,ped.melee.sequence,
                    animationGroup,combatTarget,policeWeaponAnimation);
                if(gPedShotSeen[index]!=ped.shotSerial) {
                    gPedShotSeen[index]=ped.shotSerial;
                    gPedestrianBlends[index].upperStartedAt=gAnimationTime+float(index)*0.17f;
                    gPedestrianBlends[index].upperActive=action;
                }
            }
            auto& pedestrianBlend=gPedestrianBlends[index];
            const float pedestrianPresentationTime=gAnimationTime+float(index)*0.17f;
            pedestrianBlend.presentationTime=pedestrianPresentationTime;
            pedestrianBlend.allowAimedLocomotion=useWeapon&&gRuntime.extendedAndSaFeatures&&!lawGun;
            const bool nativeRanged=useWeapon&&ped.ranged.active&&ped.ranged.weapon==ped.weapon&&
                ped.health>0&&!ped.water.active&&ped.weapon<gRuntime.weapons.size()&&
                (!lawGun||ped.lawCombatAim||lawReload);
            const bool leavingNativeRanged=pedestrianBlend.weaponAnimationTime>=0&&!nativeRanged&&
                !ped.melee.active;
            if(leavingNativeRanged) {
                pedestrianBlend.upperActive=false;
                pedestrianBlend.weaponReloading=false;
            }
            pedestrianBlend.weaponAnimationTime=nativeRanged?ped.ranged.time:-1.0f;
            pedestrianBlend.weaponAnimationWeight=nativeRanged?ped.ranged.blend:1.0f;
            if(nativeRanged) {
                if(pedestrianBlend.weaponIndex!=ped.weapon) {
                    pedestrianBlend.weaponAimIk={};pedestrianBlend.weaponAimBlend=0;
                    pedestrianBlend.weaponAimTime=0;pedestrianBlend.weaponAimWasActive=false;
                }
                pedestrianBlend.weaponIndex=ped.weapon;
                pedestrianBlend.upperActive=true;
                pedestrianBlend.weaponReloading=ped.ranged.reloading;
                pedestrianBlend.weaponAiming=aimCombat&&ped.state==ePedState::Combat;
                gPedestrianAnimation.selectWeaponAction(gRuntime.weapons[ped.weapon],
                    ped.ranged.reloading?"reload":"fire",stepping,ped.melee.sequence,
                    animationGroup,combatTarget,policeWeaponAnimation);
            } else {
                prepareWeaponPose(gPedestrianAnimation,pedestrianBlend,useWeapon?ped.weapon:SIZE_MAX,
                    aimCombat&&ped.health>0&&ped.state==ePedState::Combat,
                    ped.reloading>0&&(!lawGun||ped.lawCombatAim||lawReload),animationGroup,ped.shotSerial,ped.melee.sequence,
                    ped.melee.active?ped.melee.moving:stepping,policeWeaponAnimation,
                    gAnimationTime+float(index)*0.17f);
            }
            if(useWeapon&&ped.weapon<gRuntime.weapons.size()&&gRuntime.weapons[ped.weapon].fireType==0) {
                pedestrianBlend.weaponAnimationTime=ped.melee.active?ped.melee.elapsed:-1.0f;
                pedestrianBlend.upperActive=ped.melee.active&&
                    gPedestrianAnimation.selectWeaponAction(gRuntime.weapons[ped.weapon],
                        "fire",ped.melee.moving,ped.melee.sequence,animationGroup,combatTarget,policeWeaponAnimation);
            }
            if(lawGun&&!ped.lawCombatAim&&!lawReload) {
                pedestrianBlend.upperActive=false;pedestrianBlend.weaponAiming=false;
                pedestrianBlend.weaponReloading=false;
                if(!pedestrianBlend.pspPoliceCombatPose)pedestrianBlend.weaponAimBlend=0;
                pedestrianBlend.weaponAnimationTime=-1.0f;
            }
            pedestrianBlend.walkSpeed=gPedestrianAnimation.locomotionSpeed(ePedMotion::Walk);
            pedestrianBlend.runSpeed=gPedestrianAnimation.locomotionSpeed(ePedMotion::Run);
            ClearPoseTarget(pedestrianBlend);
            if(useWeapon&&ped.health>0&&pedestrianBlend.weaponAiming&&
                (hasAssailantAim||(ped.hostile&&gRuntime.health>0)))
                SetStandingPoseTarget(pedestrianBlend,asset.model,
                    hasAssailantAim?assailantAim:PlayerPoseFocus(gRuntime));
            if(!pedestrianBlend.distanceDrivenPhase&&ped.state==ePedState::Combat)
                pedestrianBlend.measuredSpeed=std::max(0.0f,ped.combatSpeed);
            const auto motion=AmbientPedMotion(ped,true,pedestrianBlend);
            const bool bulletReaction=ped.health>0&&!ped.water.active&&
                ped.coughTime<=0&&ped.bulletReaction.knockdown&&ped.bulletReaction.active(gRuntime.elapsed);
            const bool gunThreat=false;
            const auto victimPose=HeldVictimPose(gRuntime,
                eReactionTargetKind::Ambient,int32_t(index),ped.stats.modelId,
                ped.health<=0?ped.pairedDeathPose:CPlayerReactionPose{});
            const bool grabbed=victimPose.animation>=0;
            const bool contactReaction=ped.contact.active()&&ped.health>0&&!ped.water.active&&ped.coughTime<=0&&
                !ped.melee.active&&!ped.ranged.active;
            const bool routineEligible=!stepping&&ped.state==ePedState::Idle&&ped.health>0&&!ped.water.active&&
                ped.coughTime<=0&&!ped.hostile&&!ped.fleeActive&&!ped.melee.active&&!ped.ranged.active;
            if(grabbed||bulletReaction) {
                pedestrianBlend.upperActive=false;pedestrianBlend.weaponAimBlend=0;pedestrianBlend.weaponAiming=false;
            }
            const bool arrestPose=gRuntime.busted&&gRuntime.arrestOfficer==int(index)&&
                ped.lawArrestTime>=0&&ped.health>0&&!ped.water.active;
            const float arrestDuration=arrestPose?gPedestrianAnimation.retailAnimationDuration(151,0):0;
            const bool surfacePose=!grabbed&&
                SampleSurfaceSwimmingPose(gPedestrianAnimation,asset.model,ped.water,
                    ped.health>0,pedestrianPresentationTime,pedestrianBlend,posed,error);
            const bool physicsDeathMesh = ped.state == ePedState::Dead &&
                VcsRagdoll::suppliesGeometry(ped.ragdoll);
            const auto sampleDeathPose = [&](bool skinGeometry) {
                const auto ground=FindDeathGround(gDtzArchive,!ped.water.active&&(!physicsDeathMesh||skinGeometry),
                    asset.model,actor.position,actor.yaw,1.8f,
                    1.0f);
                return gPedestrianAnimation.sampleDeathAnimation(asset.model,ped.death.animation,ped.deathTime,
                    posed,error,&pedestrianBlend.boneFrames,skinGeometry,&pedestrianBlend.poseTransition,
                    ped.death.blendRate,ped.death.speed,pedestrianPresentationTime,&ground);
            };
            bool poseReady=surfacePose?true:arrestPose&&arrestDuration>0?gPedestrianAnimation.sampleRetailAnimationId(asset.model,151,
                std::min(std::max(0.0f,gRuntime.elapsed-ped.lawArrestTime),std::max(0.0f,arrestDuration-.001f)),
                posed,error,0,&pedestrianBlend.boneFrames,ePedMotion::Idle,-1,1,true,
                &pedestrianBlend.poseTransition,4,-1,pedestrianPresentationTime):
                grabbed?gPedestrianAnimation.sampleScriptAnimation(asset.model,
                victimPose.animation,victimPose.group,victimPose.seconds,1,pedestrianBlend,posed,error):
                ped.state==ePedState::Dead?
                sampleDeathPose(!physicsDeathMesh):bulletReaction?
                gPedestrianAnimation.sampleRetailAnimationId(asset.model,ped.bulletReaction.animation,
                    ped.bulletReaction.time(gRuntime.elapsed),posed,error,0,&pedestrianBlend.boneFrames,
                    ePedMotion::Idle,-1,1,true,&pedestrianBlend.poseTransition,
                    ped.bulletReaction.blendRate(),-1,pedestrianPresentationTime):
                ped.emergencyTreating&&ped.health>0&&!ped.water.active?
                gPedestrianAnimation.sampleScriptAnimation(asset.model,223,26,
                    ped.emergencyTreatmentTime,1,pedestrianBlend,posed,error):gunThreat?
                gPedestrianAnimation.sampleRetailAnimationId(asset.model,ped.threatAnimation,
                    ped.threatAnimationTime,posed,error,0,&gPedestrianBlends[index].boneFrames,
                    motion,gPedestrianBlends[index].locomotionPhase,ped.threatBlend,true,
                    &pedestrianBlend.poseTransition,8,-1,pedestrianPresentationTime):contactReaction?
                gPedestrianAnimation.sampleRetailAnimationId(asset.model,ped.contact.animation,
                    ped.contact.animationTime,posed,error,0,&pedestrianBlend.boneFrames,motion,
                    pedestrianBlend.locomotionPhase,ped.contact.weight(),true,&pedestrianBlend.poseTransition,
                    8,-1,pedestrianPresentationTime):
                gRuntime.extendedAndSaFeatures&&(ped.partner.paired()||routineEligible&&ped.routine.chatting())&&
                    gPedestrianAnimation.sampleCivilian(asset.model,ped,gCivilianAnimations,stepping,
                    pedestrianPresentationTime,pedestrianBlend,posed,error)?true:
                routineEligible&&SamplePedRoutinePose(gPedestrianAnimation,asset.model,
                    ped.routine,gMissionVm.vcs,pedestrianPresentationTime,pedestrianBlend,posed,error)?true:
                gPedestrianAnimation.sampleTree(asset.model,motion,
                    pedestrianPresentationTime,pedestrianBlend,posed,error);
            if(!stepping&&useWeapon&&ped.extendedCrouchBlend>0&&ped.health>0&&!ped.water.active&&!grabbed&&
                !bulletReaction&&!gunThreat&&!contactReaction&&!ped.emergencyTreating&&
                ped.weapon<gRuntime.weapons.size()) {
                const auto& weapon=gRuntime.weapons[ped.weapon];
                const int crouchId=ped.extendedCrouch?215:155;
                const int crouchGroup=ped.extendedCrouch?weapon.animationGroup:0;
                const float duration=gPedestrianAnimation.retailAnimationDuration(crouchId,crouchGroup);
                const float elapsed=duration>0?std::clamp(ped.extendedCrouch?
                    (ped.fireFlash>0?weapon.crouchFireTime:weapon.crouchLoopStart):0.0f,
                    0.0f,std::max(0.0f,duration-.001f)):0.0f;
                poseReady=SamplePspOfficerCrouch(gPedestrianAnimation,asset.model,ped,weapon,
                    pedestrianBlend,posed,error)||
                    gPedestrianAnimation.sampleCrouchPose(asset.model,crouchId,crouchGroup,
                    elapsed,ped.extendedCrouchBlend,pedestrianBlend,posed,error)||poseReady;
            }
            if(!poseReady&&(contactReaction||bulletReaction||ped.emergencyTreating))poseReady=gPedestrianAnimation.sampleTree(asset.model,motion,
                pedestrianPresentationTime,pedestrianBlend,posed,error);
            if(poseReady&&ped.health>0&&!ped.water.active&&ped.coughTime<=0&&!grabbed)
                poseReady=gPedestrianAnimation.layerHitReaction(asset.model,ped.bulletReaction,
                    gRuntime.elapsed,pedestrianBlend,posed,error);
            if(poseReady||physicsDeathMesh) {
                if(!poseReady)posed.clear();
                const bool fallbackDeath=!surfacePose&&!grabbed&&ped.state==ePedState::Dead&&
                    !gPedestrianAnimation.hasDeathAnimation()&&!ped.ragdoll.active&&!ped.ragdoll.requested;
                if(fallbackDeath) {
                    const float fall=std::clamp(ped.deathTime/0.7f,0.0f,1.0f);
                    glPushMatrix();glTranslatef(actor.position.x,actor.position.y,actor.position.z+0.17f);
                    glRotatef(actor.yaw,0,0,1);glRotatef(85.0f*fall,1,0,0);
                }
                std::array<uint32_t,6> resolvedClothing{};
                const std::array<uint32_t,6>* clothingColors=nullptr;
                {
                    if(TrySelectNativePedClothing(DecodePedClothing(
                        gDtzArchive.unpackedBytes(),asset.pedStats.modelId,true),-1,-1,resolvedClothing))
                        clothingColors=&resolvedClothing;
                }
                auto limbRoot = VcsDismemberment::groundFrame(asset.model, actor.position, actor.yaw,1.8f,1.0f);
                if(fallbackDeath) {
                    constexpr float radians=.01745329251994329577f;
                    const float fall=85.0f*std::clamp(ped.deathTime/0.7f,0.0f,1.0f)*radians;
                    const float c=std::cos(actor.yaw*radians),s=std::sin(actor.yaw*radians);
                    const float cf=std::cos(fall),sf=std::sin(fall);
                    const std::array<float,16> fallFrame{c,s,0,0,-s*cf,c*cf,sf,0,s*sf,-c*sf,cf,0,
                        actor.position.x,actor.position.y,actor.position.z+0.17f,1};
                    limbRoot=VehicleMatrixProduct(fallFrame,
                        VcsDismemberment::groundFrame(asset.model,{},0,1.8f,1.0f));
                }
                if (!VcsRagdoll::applyPedestrianPose(ped.ragdoll, gPedestrianAnimation,
                    asset.model, limbRoot, actor.position, ped.dismemberment.removedMask,
                    posed, pedestrianBlend.boneFrames, error) && physicsDeathMesh && posed.empty())
                    sampleDeathPose(true);
                if (gRuntime.extendedAndSaFeatures) {
                    std::vector<VcsRagdoll::Matrix> partnerFrames;
                    const auto& displayed=grabbed?pedestrianBlend.boneFrames:
                        VcsWalkPartnerPose::apply(ped,asset.model,limbRoot,actor.yaw,
                            pedestrianBlend.boneFrames,partnerFrames,posed);
                    VcsDismemberment::updateHitSpheres(ped.dismemberment, asset.model,
                        displayed, limbRoot,gRuntime.elapsed,actor.position,actor.yaw);
                }
                VcsDismemberment::Mesh body;
                const bool hasCut = VcsDismemberment::prepareBody(gRuntime,
                    ped.dismemberment, asset, posed, limbRoot, body, clothingColors);
                if (!ped.bloodBurst) {
                    renderActor({ped.health > 0 ? std::max(0.0f,pedestrianBlend.measuredSpeed) : -1.0f,uint32_t(index),false,VoicePose(index+1),
                        {},0.f},
                        asset.model,posed,pedestrianTextureHandles(modelIndex),asset.textureNames,
                        fallbackDeath?0.0f:actor.position.x,fallbackDeath?0.0f:actor.position.y,
                        fallbackDeath?0.0f:actor.position.z,fallbackDeath?0.0f:actor.yaw,1.8f,
                        asset.materialColors,gClothingPalette,index,true,false,false,nullptr,-1,-1,
                        nullptr,false,false,ped.renderAlpha,clothingColors,false,false,nullptr,false,
                        eTrafficPaint::Original,hasCut ? &body : nullptr);
                }
                if(fallbackDeath)glPopMatrix();
                if(useWeapon&&ped.state!=ePedState::Dead&&!ped.water.active&&!grabbed&&!ped.bloodBurst&&
                    !ped.psychicControlled&&!ped.ragdoll.active&&!ped.ragdoll.requested)
                    drawHeldWeapon(ped.weapon,asset.model,gPedestrianBlends[index],
                        actor.position,actor.yaw,int(index),-1,ped.renderAlpha);
            }
            else gAnimationStatus=error;
        }
    }
    if (gRuntime.extendedAndSaFeatures && !gMissionEnvironment.cutscene.playing) {
        if (gRuntime.advancedSaAnimations() && !gRuntime.headFragments.empty()) {
            stopStoriesShaderProgram();
            VcsDrawHeadFragments(gRuntime.headFragments, gMissionEnvironment.area);
        }
        for (const auto& fragment : gRuntime.detachedLimbs) {
            if (!fragment.asset || fragment.area != gMissionEnvironment.area) continue;
            if(std::find(fragmentGraphicsOwners.begin(),fragmentGraphicsOwners.end(),fragment.asset)==fragmentGraphicsOwners.end())
                fragmentGraphicsOwners.push_back(fragment.asset);
            glPushMatrix();
            glTranslatef(fragment.position.x, fragment.position.y, fragment.position.z);
            glRotatef(fragment.angles[2],0,0,1);glRotatef(fragment.angles[1],0,1,0);glRotatef(fragment.angles[0],1,0,0);
            const auto alpha=uint8_t(255.0f*std::clamp(fragment.remaining,0.0f,1.0f));
            const auto textures=uploadImages(fragment.asset->images);
            renderActor({},fragment.asset->model,fragment.mesh.points,textures,fragment.asset->textureNames,
                0,0,0,0,1,fragment.asset->materialColors,noPalette,0,false,false,true,
                nullptr,-1,-1,nullptr,false,false,alpha,
                fragment.hasClothingColors?&fragment.clothingColors:nullptr,false,false,nullptr,false,
                eTrafficPaint::Original,&fragment.mesh);
            glPopMatrix();
        }
    }
    if ((!DebugRender.enabled||DebugRender.vehicles)&&DrawFlags.vehicles&&gNativeVehiclesEnabled&&!gVehicleAssets.empty()) {
        const size_t localCars=std::min(gNativeVehicles.size(),gRuntime.vehicles.size());
        for(size_t index=0;index<localCars;++index) {
            const auto& actor=gNativeVehicles[index];
            const auto& runtimeVehicle=gRuntime.vehicles[index];
            if(DebugRender.enabled&&!DebugRender.boats&&actor.water)continue;
            if(CheatHideVehicle(gRuntime,runtimeVehicle,index))continue;
            const bool managedHelicopter=ManagedHelicopter(runtimeVehicle);
            {
                const float vehicleX=actor.position.x-renderFocus.x;
                const float vehicleY=actor.position.y-renderFocus.y;
                const bool distantCinematicVehicle=gGameMode&&
                    gMissionEnvironment.introMissionProtected&&
                    (gMissionEnvironment.camera.active||
                        gMissionEnvironment.cutscene.playing)&&runtimeVehicle.scriptHandle>=0;
                const bool localVehicle=int(index)==gRuntime.occupiedVehicle;
                const bool cameraVisible=!gMissionEnvironment.sphereOnScreen||
                    gMissionEnvironment.sphereOnScreen(
                        {actor.position.x,actor.position.y,actor.position.z},
                        std::max(5.0f,runtimeVehicle.halfLength*1.5f));
                if(!localVehicle&&!distantCinematicVehicle&&!cameraVisible)continue;
                if(!managedHelicopter&&vehicleX*vehicleX+vehicleY*vehicleY>135.0f*135.0f&&
                    (!distantCinematicVehicle||!cameraVisible))continue;
            }
            const size_t modelIndex=runtimeVehicle.model;
            if(modelIndex>=gVehicleAssets.size()) continue;
            const auto& asset=gVehicleAssets[modelIndex];
            if(asset.vehicleDomain!=eVehicleDomain::Air&&
                asset.vehicleDomain!=(actor.water?eVehicleDomain::Water:eVehicleDomain::Road)) continue;

            bool scriptedDriver=false;
            if(runtimeVehicle.scriptHandle>=0) {
                const auto found=gMissionEnvironment.missionVehicles.find(runtimeVehicle.scriptHandle);
                if(found!=gMissionEnvironment.missionVehicles.end()&&found->second.deleted)continue;
                scriptedDriver=found!=gMissionEnvironment.missionVehicles.end()&&found->second.driver>=0;
            } else if(!managedHelicopter&&gMissionEnvironment.carDensityMultiplier<=0&&
                runtimeVehicle.generator<0&&runtimeVehicle.savedGarage<0&&!runtimeVehicle.coopControlled&&
                int(index)!=gRuntime.occupiedVehicle)continue;
            const bool playerOccupant = int(index) == gRuntime.occupiedVehicle;
            const bool playerDriving = playerOccupant&&gRuntime.playerVehicleSeat<0;
            const auto& vehicleDrawMetadata=actorDrawCache.get(asset.model,asset.materialColors);
            const float carMinimumZ=asset.vehicleDefinition.hasNativeSuspension?
                asset.vehicleDefinition.previewMinimumZ:vehicleDrawMetadata.bounds[2];
            auto seatOptions=gPlayerAnimation.vehicleAnimationOptions(asset.vehicleDefinition,
                &runtimeVehicle.vcsJetSkiPose.sample,
                &gRuntime.vehiclePhysicsError);
            seatOptions.boat=actor.water;
            seatOptions.seatRelative=true;
            seatOptions.passenger=playerOccupant&&!playerDriving;
            seatOptions.rightHandSide=seatOptions.passenger&&gRuntime.playerVehicleSeat%2==0;
            SetDriverPose(seatOptions, runtimeVehicle);
            seatOptions.elapsedSeconds=gAnimationTime;
            seatOptions.transition=
                playerOccupant?&gPlayerBlend.poseTransition:&gVehicleDriverTransitions[index];
            const auto seatFrame=VehicleOccupantFrame(asset.vehicleDefinition,
                {actor.position.x,actor.position.y,actor.position.z},actor.yaw,carMinimumZ,
                runtimeVehicle.suspension,runtimeVehicle.bodyRoll-runtimeVehicle.roadRoll,
                runtimeVehicle.bodyPitch+runtimeVehicle.roadPitch,
                playerOccupant&&!playerDriving?unsigned(gRuntime.playerVehicleSeat+1):0u,actor.water,
                runtimeVehicle.craneCarried?&runtimeVehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(runtimeVehicle),runtimeVehicle.bikeVisualLean);
            const auto playerCarjack=playerDriving?
                VehicleCarjackSample(gRuntime,index,actor):CVehicleCarjackSample{};
            const bool hiddenByCamera=gCamera.vehicleCameraActive&&!gCamera.firstPersonVehicle&&
                gCamera.vehicleMode==0&&!gMissionEnvironment.camera.active;
            if (playerOccupant && !vehicleTransition && gPlayerLoaded&&showLocalPlayer&&
                (playerCarjack.active||!hiddenByCamera)) {
                std::array<float,16> driveByFrame{};
                std::array<float,3> playerAnchor{};
                const bool sideAim=gRuntime.driveBySide&&
                    gRuntime.lastDriveByWeapon<gRuntime.weapons.size();
                if(sideAim)seatOptions.driveBySide=gRuntime.driveBySide;
                const bool driveBy=gRuntime.health>0&&
                    gRuntime.equippedWeapon<gRuntime.weapons.size()&&
                    PlayerSeatedDriveByVehicle(gMissionEnvironment,
                        gRuntime.weapons[gRuntime.equippedWeapon].nativeId,&driveByFrame);
                bool sampled=playerCarjack.active?SampleVehicleCarjackVictim(gPlayerAnimation,visiblePlayerModel,
                    asset.vehicleDefinition,playerCarjack,seatFrame,gAnimationTime,posed,playerAnchor,error,
                    &gPlayerBlend.boneFrames,&gPlayerBlend.poseTransition):
                    driveBy?gPlayerAnimation.sampleSeatedDriveBy(visiblePlayerModel,
                    gMissionEnvironment.occupiedMissionVehicle,gRuntime.playerVehicleSeat,
                    SeatedDriveByLocalTarget(gMissionEnvironment,driveByFrame,gRuntime.manualAimActive),
                    gAnimationTime,gPlayerBlend,posed,error):
                    gPlayerAnimation.sampleVehicleAction(visiblePlayerModel,"sit",0,seatOptions,posed,error,
                        nullptr,&gPlayerBlend.boneFrames);
                if(sampled)sampled=ApplyScriptedPedLook(
                    gMissionEnvironment,gMissionVm.vcs,(0),visiblePlayerModel,
                    PedLookSeatFrame(visiblePlayerModel,seatFrame,playerAnchor),
                    {seatFrame[12],seatFrame[13],seatFrame[14]},gPlayerBlend,posed,error,true,true);
                if(sampled) {
                    glPushMatrix();glMultMatrixf(seatFrame.data());
                    renderActor(playerHeadMotion,visiblePlayerModel,posed,playerTextures,visiblePlayerTextureNames,
                        playerAnchor[0],playerAnchor[1],playerAnchor[2],90,1.8f,playerColors,noPalette,0,true,false,false,nullptr,-1,-1,nullptr,true,false,
                        gMissionEnvironment.playerRenderAlpha);
                    glPopMatrix();
                    if((driveBy||sideAim)&&!playerCarjack.active)drawHeldWeapon(
                        sideAim?gRuntime.lastDriveByWeapon:gRuntime.equippedWeapon,
                        visiblePlayerModel,gPlayerBlend,
                        {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,-1,-1,
                        gMissionEnvironment.playerRenderAlpha,&seatFrame);
                }
            }
            const size_t driverIndex=VehicleDriverModel(gRuntime,runtimeVehicle,uint32_t(index));
            std::array<uint32_t,6> driverClothing{};
            const std::array<uint32_t,6>* driverClothingColors=nullptr;
            if(driverIndex<gPedestrianAssets.size()) {
                if(TrySelectNativePedClothing(DecodePedClothing(gDtzArchive.unpackedBytes(),
                    gPedestrianAssets[driverIndex].pedStats.modelId,true),-1,-1,driverClothing))
                    driverClothingColors=&driverClothing;
            }
            if (!gRuntime.cheats.invisiblePeds&&
                !playerDriving && !scriptedDriver && runtimeVehicle.hasDriver&&runtimeVehicle.visible&&runtimeVehicle.clumpVisible&&
                runtimeVehicle.renderAlpha>0&&driverIndex<gPedestrianAssets.size()) {
                const auto& driver = gPedestrianAssets[driverIndex];
                seatOptions.passenger=false;seatOptions.rightHandSide=false;
                seatOptions.transition=&gVehicleDriverTransitions[index];
                const auto driverFrame=VehicleOccupantFrame(asset.vehicleDefinition,
                    {actor.position.x,actor.position.y,actor.position.z},actor.yaw,carMinimumZ,
                    runtimeVehicle.suspension,runtimeVehicle.bodyRoll-runtimeVehicle.roadRoll,
                    runtimeVehicle.bodyPitch+runtimeVehicle.roadPitch,0,actor.water,nullptr,VcsJetSkiNativeAngularZ(runtimeVehicle),runtimeVehicle.bikeVisualLean);
                std::array<float,3> driverAnchor{};
                const auto carjack=VehicleCarjackSample(gRuntime,index,actor);
                const bool sampled=carjack.active?SampleVehicleCarjackVictim(gPedestrianAnimation,
                    driver.model,asset.vehicleDefinition,carjack,driverFrame,gAnimationTime,posed,driverAnchor,error,
                    nullptr,&gVehicleDriverTransitions[index]):
                    runtimeVehicle.policeRoutine.driverExit.active?SamplePoliceCrewExit(gPedestrianAnimation,
                        driver.model,runtimeVehicle.policeRoutine.driverExit,0,driverFrame,seatOptions,posed,error):
                    gPedestrianAnimation.sampleVehicleAction(driver.model,"sit",0,seatOptions,posed,error);
                if(sampled) {
                    glPushMatrix();glMultMatrixf(driverFrame.data());
                    renderActor({std::fabs(runtimeVehicle.speed)*0.18f,uint32_t(index),false,
                        VoicePose(1+gRuntime.pedestrians.size()+index)},driver.model,posed,
                        pedestrianTextureHandles(driverIndex),driver.textureNames,
                        driverAnchor[0],driverAnchor[1],driverAnchor[2],90,1.8f,driver.materialColors,gClothingPalette,index,true,false,false,
                        nullptr,-1,-1,nullptr,true,false,runtimeVehicle.renderAlpha,driverClothingColors);
                    glPopMatrix();
                }
            }
            if (!gRuntime.cheats.invisiblePeds&&
                runtimeVehicle.displacedDriverTime > 0 && driverIndex<gPedestrianAssets.size()) {
                const auto& driver = gPedestrianAssets[driverIndex];
                if (gPedestrianAnimation.sample(driver.model,ePedMotion::Idle,gAnimationTime,posed,error)) {
                    const auto& position = runtimeVehicle.displacedDriverPosition;
                    renderActor({},driver.model,posed,pedestrianTextureHandles(driverIndex),driver.textureNames,
                        position.x,position.y,position.z,actor.yaw,1.8f,driver.materialColors,gClothingPalette,index,
                        true,false,false,nullptr,-1,-1,nullptr,false,false,255,driverClothingColors);
                }
            }
            if(!runtimeVehicle.visible || !runtimeVehicle.clumpVisible)continue;
            const auto trafficPaint=CheatTrafficPaint(gRuntime,runtimeVehicle,index);
            renderActor({},asset.model,asset.model.previewPoints(),vehicleTextureHandles(modelIndex),asset.textureNames,
                actor.position.x,actor.position.y,actor.position.z,actor.yaw,3.5f,asset.materialColors,gCarPalette,index,false,actor.water,false,&asset.vehicleDefinition,
                runtimeVehicle.primaryColor,runtimeVehicle.secondaryColor,
                &runtimeVehicle,false,!actor.water&&asset.sharedWheel&&asset.vehicleDefinition.hasNativeSuspension,
                runtimeVehicle.renderAlpha,nullptr,false,false,nullptr,false,trafficPaint,nullptr);
            drawVcsVehicleLights(asset,actor,runtimeVehicle,index);
            bool nativeWheels=vehicleDrawMetadata.containsVehicleWheels;
            if(!runtimeVehicle.charred&&!actor.water&&asset.sharedWheel&&asset.vehicleDefinition.hasNativeSuspension) {
                const auto& wheelAsset=*asset.sharedWheel;
                const auto& definition=asset.vehicleDefinition;
                const auto frame=VehicleRenderFrame(definition,
                    {actor.position.x,actor.position.y,actor.position.z},actor.yaw,definition.previewMinimumZ,
                    runtimeVehicle.suspension,runtimeVehicle.bodyRoll-runtimeVehicle.roadRoll,
                    runtimeVehicle.bodyPitch+runtimeVehicle.roadPitch,false,
                    runtimeVehicle.craneCarried?&runtimeVehicle.craneFrame:nullptr,runtimeVehicle.bikeVisualLean);
                glPushMatrix();glMultMatrixf(frame.data());
                if(gMeshEffects.enabled(eMeshCategory::Cars)) {
                    const auto& bounds=actorDrawCache.get(asset.model,asset.materialColors).bounds;
                    const auto effect=MeshEffectTransform(gMeshEffects,eMeshCategory::Cars,
                        bounds,gAnimationTime,index);
                    glMultMatrixf(effect.data());
                }
                const auto drawWheel=[&](const CVehicleWheelDefinition& wheel,size_t contact) {
                    const bool left=wheel.previewPivot[0]<definition.previewRoot[12];
                    const size_t tyre=VehicleTyreIndex(definition.twoWheels(),wheel.front,left);
                    if(runtimeVehicle.tyreStatus[tyre]==VcsVehicleTyres::Missing)return;
                    const float roll=wheel.front?runtimeVehicle.wheelRotation:runtimeVehicle.rearWheelRotation;
                    auto attachment=wheel.previewFrame;
                    attachment[14]+=runtimeVehicle.wheelPositions[contact]-definition.wheels[contact].nativeZ;
                    glPushMatrix();glMultMatrixf(attachment.data());
                    glRotatef(VehicleWheelSteer(runtimeVehicle.originalDrivingSettings.mode,
                        definition,wheel.front,wheel.previewPivot[0],
                        runtimeVehicle.steeringAngle,runtimeVehicle.handbrake,runtimeVehicle.speed)+
                        VcsVehicleTyres::steeringWobble(definition.twoWheels(),wheel.front,
                            runtimeVehicle.tyreStatus[tyre],roll),0,0,1);
                    // # Native PreRender mirrors left wheels by PI and reverses local spin.
                    if(left)glRotatef(180,0,0,1);
                    glRotatef((left?1.0f:-1.0f)*roll*57.2957795f,1,0,0);
                    const float scale=wheel.front?definition.wheelScale:definition.rearWheelScale;
                    glScalef(scale,scale,scale);
                    const auto& wheelPoints=wheelAsset.model.previewPoints();
                    std::vector<CModelPoint> flatPoints;
                    if(runtimeVehicle.tyreStatus[tyre]==VcsVehicleTyres::Burst) {
                        flatPoints=wheelPoints;
                        for(auto& point:flatPoints)DeformFlatWheel(point,{},.5f);
                    }
                    renderActor({},wheelAsset.model,flatPoints.empty()?wheelPoints:flatPoints,sharedWheelTextureHandles(wheelAsset),
                        wheelAsset.textureNames,0,0,0,0,1,wheelAsset.materialColors,noPalette,0,false,false,true,
                        nullptr,-1,-1,nullptr,false,false,runtimeVehicle.renderAlpha,nullptr,runtimeVehicle.charred,true,
                        nullptr,true);
                    glPopMatrix();
                };
                for(size_t i=0;i<definition.wheels.size()&&i<runtimeVehicle.wheelPositions.size();++i)
                    drawWheel(definition.wheels[i],i);
                for(const auto& wheel:definition.auxiliaryWheels) {
                    size_t nearest=definition.wheels.size();float distance=std::numeric_limits<float>::max();
                    for(size_t i=0;i<definition.wheels.size()&&i<runtimeVehicle.wheelPositions.size();++i) {
                        const auto& candidate=definition.wheels[i];
                        if(candidate.front)continue;
                        const float delta=std::hypot(candidate.previewPivot[0]-wheel.previewPivot[0],
                            candidate.previewPivot[1]-wheel.previewPivot[1]);
                        if(delta<distance) {distance=delta;nearest=i;}
                    }
                    if(nearest<definition.wheels.size())drawWheel(wheel,nearest);
                }
                glPopMatrix();nativeWheels=true;
            }
            if(vehicleShadowForWheels) {
                VcsDx::clearAeroActor();
                vehicleShadowForWheels=false;
            }
            if (!runtimeVehicle.charred && !actor.water && !nativeWheels) {
                const auto& vehicle=runtimeVehicle;
                const float halfWidth=std::clamp(vehicle.halfWidth,0.5f,2.4f);
                const float halfLength=std::clamp(vehicle.halfLength,1.1f,6.0f);
                const bool decoded=asset.vehicleDefinition.hasNativeSuspension;
                glPushMatrix();
                if(decoded||vehicle.craneCarried) {
                    const auto frame=VehicleRenderFrame(asset.vehicleDefinition,
                        {actor.position.x,actor.position.y,actor.position.z},actor.yaw,asset.vehicleDefinition.previewMinimumZ,
                        vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,false,
                        vehicle.craneCarried?&vehicle.craneFrame:nullptr,vehicle.bikeVisualLean);
                    glMultMatrixf(frame.data());
                } else {
                    glTranslatef(actor.position.x,actor.position.y,actor.position.z);
                    glRotatef(actor.yaw-90.0f,0,0,1);
                    glTranslatef(0,0,std::clamp(vehicle.suspension,-0.15f,0.15f));
                }
                if(gMeshEffects.enabled(eMeshCategory::Cars)) {
                    const auto& bounds=actorDrawCache.get(asset.model,asset.materialColors).bounds;
                    const auto effect=MeshEffectTransform(gMeshEffects,eMeshCategory::Cars,
                        bounds,gAnimationTime,index);
                    glMultMatrixf(effect.data());
                }
                glDisable(GL_TEXTURE_2D);glDisable(GL_LIGHTING);
                const size_t count=decoded?asset.vehicleDefinition.wheels.size():4;
                for(size_t wheelIndex=0;wheelIndex<count;++wheelIndex) {
                    const auto* wheel=decoded?&asset.vehicleDefinition.wheels[wheelIndex]:nullptr;
                    const int axle=wheel?(wheel->front?0:1):int(wheelIndex/2);
                    const int side=wheel?(wheel->previewPivot[0]<asset.vehicleDefinition.previewRoot[12]?-1:1):
                        (wheelIndex%2?-1:1);
                    if(!decoded&&asset.vehicleDefinition.twoWheels()&&side==1)continue;
                    const size_t tyre=VehicleTyreIndex(asset.vehicleDefinition.twoWheels(),axle==0,side<0);
                    if(vehicle.tyreStatus[tyre]==VcsVehicleTyres::Missing)continue;
                    const float roll=axle==0?vehicle.wheelRotation:vehicle.rearWheelRotation;
                    const bool flat=vehicle.tyreStatus[tyre]==VcsVehicleTyres::Burst;
                    const float fullRadius=wheel?wheel->radius:vehicle.wheelRadius;
                    const float radius=fullRadius*(flat?.70f:1.f);
                    const float rimFraction=flat?.86f:.60f;
                    const float tyreWidth=fullRadius*.58f;
                    const int wheelSide=asset.vehicleDefinition.twoWheels()?0:side;
                    glPushMatrix();
                    if(wheel)glTranslatef(wheel->previewPivot[0],wheel->previewPivot[1],
                        vehicle.wheelPositions[wheelIndex]+asset.vehicleDefinition.previewRoot[14]);
                    else glTranslatef(wheelSide*(halfWidth-tyreWidth*.3f),
                        (axle==0?.66f:-.66f)*halfLength,radius*.85f);
                    glRotatef(VehicleWheelSteer(vehicle.originalDrivingSettings.mode,
                        asset.vehicleDefinition,axle==0,wheel?wheel->previewPivot[0]:0.f,
                        vehicle.steeringAngle,vehicle.handbrake,vehicle.speed)+
                        VcsVehicleTyres::steeringWobble(asset.vehicleDefinition.twoWheels(),axle==0,
                            vehicle.tyreStatus[tyre],roll),0,0,1);
                    glRotatef(-roll*57.2957795f,1,0,0);
                    const float outerX=side*tyreWidth*0.5f;
                    const float innerX=-side*tyreWidth*0.5f;
                    glBegin(GL_TRIANGLES);
                    for(int segment=0;segment<16;++segment) {
                        const float a=float(segment)*6.28318530718f/16.0f;
                        const float b=float(segment+1)*6.28318530718f/16.0f;
                        const float ya=std::cos(a)*radius,za=std::sin(a)*radius;
                        const float yb=std::cos(b)*radius,zb=std::sin(b)*radius;
                        glColor3f(0.075f,0.075f,0.08f);
                        glVertex3f(innerX,ya,za);glVertex3f(outerX,ya,za);
                        glVertex3f(outerX,yb,zb);
                        glVertex3f(innerX,ya,za);glVertex3f(outerX,yb,zb);
                        glVertex3f(innerX,yb,zb);
                        glColor3f(0.055f,0.055f,0.06f);
                        for (float face : {innerX, outerX}) {
                            glVertex3f(face,0,0); glVertex3f(face,ya,za); glVertex3f(face,yb,zb);
                        }
                        const bool spoke=(segment%4)==0;
                        glColor3f(spoke?0.75f:0.19f,spoke?0.76f:0.20f,spoke?0.78f:0.22f);
                        glVertex3f(outerX*1.02f,0,0);
                        glVertex3f(outerX*1.02f,ya*rimFraction,za*rimFraction);
                        glVertex3f(outerX*1.02f,yb*rimFraction,zb*rimFraction);
                    }
                    glEnd();
                    glPopMatrix();
                }
                glPopMatrix();
            }
        }
    }
    if(pglUseProgram)pglUseProgram(0);
    if (gRuntime.extendedAndSaFeatures && gRuntime.visibleArea == 0 &&
        !gMissionEnvironment.cutscene.playing && !gMissionEnvironment.camera.active &&
        gRuntime.ambientPlanes.exterior) {
        for (const auto& flight : gRuntime.ambientPlanes.flights) {
            if (!flight.active || flight.alpha == 0 || flight.model >= gAmbientPlaneAssets.size()) continue;
            const auto& asset = gAmbientPlaneAssets[flight.model];
            const float radius = gRuntime.ambientPlanes.models[flight.model].radius;
            if (gMissionEnvironment.sphereOnScreen &&
                !gMissionEnvironment.sphereOnScreen(
                    {flight.position.x, flight.position.y, flight.position.z}, radius)) continue;
            CVehicle appearance;
            appearance.nativeDefinition = asset.vehicleDefinition;
            appearance.rotorAngle = flight.rotorAngle;
            appearance.renderAlpha = flight.alpha;
            const auto matrix = AmbientPlaneFrame(asset, flight);
            const std::array<float, 3> position{flight.position.x, flight.position.y, flight.position.z};
            const auto textures = uploadImages(asset.images);
            glPushMatrix();
            glMultMatrixf(matrix.data());
            renderActor({},asset.model, asset.model.previewPoints(), textures, asset.textureNames,
                0, 0, 0, 0, 1, asset.materialColors, gCarPalette, flight.model, false,
                false, true, &asset.vehicleDefinition, -1, -1, &appearance, false, false,
                flight.alpha, nullptr, false, true, &position);
            glPopMatrix();
        }
    }
    if(pglUseProgram)pglUseProgram(0);
    VcsDrawWeaponTraces(gRuntime.shotTraces,gAeroEnabled&&gAeroQuality>=2,
        MatrixBulletTrailsEnabled(),false);
    for(const auto& projectile:gRuntime.projectiles) {
        if(projectile.kind!=eProjectileKind::Rocket) {
            const bool seaMine=projectile.kind==eProjectileKind::SeaMine;
            const size_t visual=seaMine&&projectile.weapon<gRuntime.weapons.size()?
                gRuntime.weapons[projectile.weapon].projectileVisual:SIZE_MAX;
            drawWeapon(projectile.weapon,projectile.position,
                seaMine||projectile.settled?projectile.yaw:gAnimationTime*180,255,visual);
            continue;
        }
        const auto& velocity=projectile.velocity;
        const float length=std::max(0.001f,std::hypot(velocity.x,velocity.y,velocity.z));
        const size_t nativeVisual=projectile.weapon<gRuntime.weapons.size()?
            gRuntime.weapons[projectile.weapon].projectileVisual:SIZE_MAX;
        if(nativeVisual<gWeaponAssets.size()&&nativeVisual<weaponTextures.size()) {
            const auto& missile=gHdWeapons.select(gWeaponAssets[nativeVisual]);
            const float horizontal=std::hypot(velocity.x,velocity.y);
            const CVector forward{velocity.x/length,velocity.y/length,velocity.z/length};
            const CVector right=horizontal>0.001f?CVector{velocity.y/horizontal,-velocity.x/horizontal,0}:
                CVector{1,0,0};
            const CVector up{right.y*forward.z,right.z*forward.x-right.x*forward.z,
                right.x*forward.y-right.y*forward.x};
            const GLfloat transform[16]={right.x,right.y,right.z,0,forward.x,forward.y,forward.z,0,
                up.x,up.y,up.z,0,projectile.position.x,projectile.position.y,projectile.position.z,1};
            glPushMatrix();glMultMatrixf(transform);
            renderActor({},missile.model,missile.model.previewPoints(),weaponTextureHandles(nativeVisual),missile.textureNames,
                0,0,0,0,1,missile.materialColors,noPalette,0,false,false,true);
            glPopMatrix();continue;
        }
        glPushMatrix();glTranslatef(projectile.position.x,projectile.position.y,projectile.position.z);
        const float angle=std::acos(std::clamp(velocity.z/length,-1.0f,1.0f))*57.2957795f;
        if(std::hypot(velocity.x,velocity.y)>0.001f)glRotatef(angle,-velocity.y,velocity.x,0);
        else if(velocity.z<0)glRotatef(180,1,0,0);
        glDisable(GL_TEXTURE_2D);glColor3f(0.3f,0.32f,0.29f);
        glBegin(GL_TRIANGLES);
        for(int side=0;side<8;++side) {
            const float a=side*6.28318530718f/8,b=(side+1)*6.28318530718f/8;
            glVertex3f(std::cos(a)*0.055f,std::sin(a)*0.055f,-0.25f);
            glVertex3f(std::cos(b)*0.055f,std::sin(b)*0.055f,-0.25f);glVertex3f(0,0,0.25f);
        }
        glEnd();glPopMatrix();
    }
    drawDelayedScriptObjects();
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_LINE_BIT);
    glDisable(GL_TEXTURE_2D);glDisable(GL_LIGHTING);glColor3f(.12f,.12f,.1f);glLineWidth(2);
    glBegin(GL_LINES);
    for(const auto& entry:gMissionEnvironment.vehicleRopes) {
        const auto& rope=entry.second;
        glVertex3f(rope.anchor[0],rope.anchor[1],rope.anchor[2]);
        glVertex3f(rope.end[0],rope.end[1],rope.end[2]);
    }
    glEnd();
    glPopAttrib();
    if(waterAfterActors)drawVcsRetailWater(pools);
    drawVcsActorShadows();
    drawVcsScriptShadows();
    if(DrawFlags.effects) {
        stopStoriesShaderProgram();
        VcsDrawVcsLandingPrints(gRuntime,[](const char* name) {
            return GLuint(RetailSpriteTexture(&gHudAssets,std::string("particle:")+name));
        });
    }
    drawVcsUnderwaterScene();
    drawVcsScriptCheckpoints();
    const bool showRubbish=gRuntime.visibleArea==0 && !gRuntime.playerWater.active &&
        (!gRuntime.missionEnvironment ||
         (gRuntime.missionEnvironment->rubbishEnabled &&
          !gRuntime.missionEnvironment->cutscene.playing));
    if(DrawFlags.effects)
        drawVcsParticleSprites(gRuntime.particles,&gRuntime.waterCannons,
            gRuntime.elapsed,showRubbish?&gRuntime.rubbish:nullptr);
    if(DrawFlags.effects&&gAeroEnabled&&gAeroQuality>=2) {
        stopStoriesShaderProgram();
        const auto eye=WorldCameraEye();
        VcsDrawMuzzleEmission(gRuntime,gDtzArchive.nativeWorld(),{eye.x,eye.y,eye.z},
            [](const char* name){return LightingSprite(name);});
    }
    if(DrawFlags.effects)drawVcsScriptCoronas();
    {
        stopStoriesShaderProgram();
        GLfloat sunView[16];glGetFloatv(GL_MODELVIEW_MATRIX,sunView);
        CVector sunEye;
        sunEye.x=-(sunView[0]*sunView[12]+sunView[1]*sunView[13]+sunView[2]*sunView[14]);
        sunEye.y=-(sunView[4]*sunView[12]+sunView[5]*sunView[13]+sunView[6]*sunView[14]);
        sunEye.z=-(sunView[8]*sunView[12]+sunView[9]*sunView[13]+sunView[10]*sunView[14]);
        const auto& sun=gStoriesSky.state();
        const CVector sunPosition{sunEye.x+sun.sunDirectionX*150.0f,
            sunEye.y+sun.sunDirectionY*150.0f,sunEye.z+sun.sunDirectionZ*150.0f};
        const bool clearSun=TraceNativeBuildings(gDtzArchive.nativeWorld(),sunPosition,sunEye)>=.999f;
        const auto& sunCamera=gMissionEnvironment.camera;
        float sunFieldOfView=sunCamera.active?sunCamera.fieldOfView:
            gCamera.firstPersonOnFoot||gCamera.manualAimActive||gCamera.aimLocked||gCamera.vehicleCameraActive||
                gCamera.idle.controller.active?
                gCamera.fieldOfView:70.0f;
        sunFieldOfView=VcsCameraFieldOfView(sunFieldOfView,sunCamera.vcsFieldOfViewOverride);
        gStoriesSky.drawNativeSunCoronas(clearSun,gMissionEnvironment.gameMilliseconds,
            gMissionEnvironment.nativeScriptTimeStep,gRuntime.visibleArea!=0,sunFieldOfView);
    }
    drawVcsEntryMarkers();
    glLineWidth(1);
    glBindTexture(GL_TEXTURE_2D,0);

}
