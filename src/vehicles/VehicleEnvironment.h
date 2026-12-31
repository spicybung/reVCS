// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/renderer/BoatReflection.h"

static void captureVcsUltraProbeFace(CVehicleEnvironmentState& state,unsigned face,bool directx) {
    if(face>=6||state.faceSize<1||state.faceSize>256)return;
    std::vector<uint8_t> rgba;
    if(directx) {
        if(VcsDx::readVehicleEnvironmentFace(face,rgba))
            ProjectUltraProbeFace(state,face,rgba.data(),rgba.size(),unsigned(state.faceSize));
        return;
    }
    using BindBufferProc=void(APIENTRY*)(GLenum,GLuint);
    const auto bindBuffer=reinterpret_cast<BindBufferProc>(getOpenGlProcAddress("glBindBuffer"));
    GLint alignment=0,rowLength=0,skipRows=0,skipPixels=0,buffer=0;
    glGetIntegerv(GL_PACK_ALIGNMENT,&alignment);glGetIntegerv(0x0D02,&rowLength);
    glGetIntegerv(0x0D03,&skipRows);glGetIntegerv(0x0D04,&skipPixels);
    if(bindBuffer){glGetIntegerv(0x88ED,&buffer);bindBuffer(0x88EB,0);}
    glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(0x0D02,0);
    glPixelStorei(0x0D03,0);glPixelStorei(0x0D04,0);
    rgba.resize(size_t(state.faceSize)*size_t(state.faceSize)*4);
    glReadPixels(int(face%3)*state.faceSize,int(face/3)*state.faceSize,
        state.faceSize,state.faceSize,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    glPixelStorei(GL_PACK_ALIGNMENT,alignment);glPixelStorei(0x0D02,rowLength);
    glPixelStorei(0x0D03,skipRows);glPixelStorei(0x0D04,skipPixels);
    if(bindBuffer)bindBuffer(0x88EB,GLuint(buffer));
    ProjectUltraProbeFace(state,face,rgba.data(),rgba.size(),unsigned(state.faceSize));
}

static void captureVcsVehicleEnvironment(
    const std::vector<const CArchiveBrowser*>& browsers,
    const CVector& eye,float farClip,
    const CWorldDetailPlan* details=nullptr,
    const std::vector<uint8_t>* selected=nullptr,bool reflectivePreview=false,
    const CC2dWorldLightState* frameLightState=nullptr,bool waterReflection=false,float waterHeight=0,
    CVehicleEnvironmentState* diffuseProbe=nullptr,unsigned diffuseFace=0,
    CMirrorCapture* mirror=nullptr) {
    auto& state=mirror?mirror->target:diffuseProbe?*diffuseProbe:waterReflection?gWaterReflectionState:gVehicleEnvironment;
    if(VcsDx::directGameplayRendering()) {
        state.ready=false;state.completedFaces=0;state.nextCaptureFace=0;
        return;
    }
    auto& captureTarget=diffuseProbe?gDiffuseProbeTarget:waterReflection?gWaterReflectionTarget:gVehicleEnvironmentTarget;
    const bool high=gAeroEnabled&&gAeroQuality==4;
    std::array<float,16> cameraProjection{};glGetFloatv(GL_PROJECTION_MATRIX,cameraProjection.data());
    glGetFloatv(GL_MODELVIEW_MATRIX,state.cameraView.data());
    if(!state.enabled&&!waterReflection&&!diffuseProbe) {state.ready=false;state.completedFaces=0;state.nextCaptureFace=0;return;}
    const bool directx=VcsDx::active();
    if(directx&&!mirror&&!waterReflection&&!diffuseProbe&&state.texture!=VcsDx::vehicleEnvironmentTexture()) {
        state.ready=false;
        state.completedFaces=0;
        state.nextCaptureFace=0;
    }
    if(!high&&!waterReflection&&!diffuseProbe&&!VehicleEnvironmentHasConsumers(gStoriesConsoleProfile,state.viewerOpen,
        !gVehicleAssets.empty(),!gWeaponAssets.empty(),reflectivePreview))return;
    const bool progressive=!mirror&&!waterReflection&&!diffuseProbe&&gActive&&gGameMode&&!state.viewerOpen;
    const uint64_t captureTimeMs=GetTickCount64();
    const double uvSeconds = WorldUvSeconds();
    const std::array<float,3> capturePosition{eye.x,eye.y,eye.z};
    if(!mirror&&!waterReflection&&!diffuseProbe&&(!VehicleEnvironmentProbeMoved(state,capturePosition,captureTimeMs,
        gActive&&gGameMode,progressive)||
        !VehicleEnvironmentCaptureDue(state,captureTimeMs,
            gActive&&gGameMode,progressive)))return;
    const unsigned firstFace=diffuseProbe?diffuseFace%6u:progressive?state.nextCaptureFace:0u;
    const unsigned endFace=mirror||waterReflection||diffuseProbe||progressive?firstFace+1u:6u;
    if(!directx&&!loadStoriesShaderFunctions()) {
        state.diagnostic="OpenGL environment capture functions are unavailable.";
        return;
    }
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    GLint previousProgram=0,previousActive=0,previousClient=0;
    using ClientActiveTextureProc=void(APIENTRY*)(GLenum);
    ClientActiveTextureProc clientActive=nullptr;
    if(!directx) {
        glGetIntegerv(0x8B8D,&previousProgram);
        glGetIntegerv(0x84E0,&previousActive);
        glGetIntegerv(0x84E1,&previousClient);
        clientActive=reinterpret_cast<ClientActiveTextureProc>(getOpenGlProcAddress("glClientActiveTexture"));
        GLint textureUnits=1;
        glGetIntegerv(0x84E2,&textureUnits);
        if(!pglActiveTexture)textureUnits=1;
        for(GLint unit=0;unit<textureUnits;++unit) {
            if(pglActiveTexture)pglActiveTexture(GL_TEXTURE0+unit);
            glDisable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,0);
            glDisable(GL_TEXTURE_1D);glDisable(0x806F);glDisable(0x8513);
        }
        if(pglActiveTexture)pglActiveTexture(GL_TEXTURE0);
        if(clientActive)clientActive(GL_TEXTURE0);
        auto& api=captureTarget.api;
        api.genFramebuffers=reinterpret_cast<decltype(api.genFramebuffers)>(getOpenGlProcAddress("glGenFramebuffers"));
        api.bindFramebuffer=reinterpret_cast<decltype(api.bindFramebuffer)>(getOpenGlProcAddress("glBindFramebuffer"));
        api.framebufferTexture2D=reinterpret_cast<decltype(api.framebufferTexture2D)>(getOpenGlProcAddress("glFramebufferTexture2D"));
        api.checkFramebufferStatus=reinterpret_cast<decltype(api.checkFramebufferStatus)>(getOpenGlProcAddress("glCheckFramebufferStatus"));
        api.deleteFramebuffers=reinterpret_cast<decltype(api.deleteFramebuffers)>(getOpenGlProcAddress("glDeleteFramebuffers"));
        api.genRenderbuffers=reinterpret_cast<decltype(api.genRenderbuffers)>(getOpenGlProcAddress("glGenRenderbuffers"));
        api.bindRenderbuffer=reinterpret_cast<decltype(api.bindRenderbuffer)>(getOpenGlProcAddress("glBindRenderbuffer"));
        api.renderbufferStorage=reinterpret_cast<decltype(api.renderbufferStorage)>(getOpenGlProcAddress("glRenderbufferStorage"));
        api.framebufferRenderbuffer=reinterpret_cast<decltype(api.framebufferRenderbuffer)>(getOpenGlProcAddress("glFramebufferRenderbuffer"));
        api.deleteRenderbuffers=reinterpret_cast<decltype(api.deleteRenderbuffers)>(getOpenGlProcAddress("glDeleteRenderbuffers"));
    }
    const GLuint directTarget=directx?(mirror||waterReflection||diffuseProbe?
        VcsDx::beginAuxiliaryEnvironmentCapture(mirror?2u+mirror->side:diffuseProbe?1u:0u,state.faceSize,state.diagnostic):
        VcsDx::beginVehicleEnvironmentCapture(state.faceSize,state.diagnostic)):0;
    const bool captureReady=directx?directTarget!=0:
        captureTarget.begin(state.faceSize,state.diagnostic);
    if(!captureReady) {
        if(clientActive)clientActive(GLenum(previousClient));
        if(!directx&&pglActiveTexture)pglActiveTexture(GLenum(previousActive));
        glPopClientAttrib();glPopAttrib();
        return;
    }
    if(!progressive || firstFace==0u) {
        const std::array<float,3> origin=diffuseProbe?state.position:std::array<float,3>{eye.x,eye.y,eye.z};
        const bool moved=origin!=state.position;
        state.position=origin;
        if(!mirror&&!waterReflection&&firstFace==0u) {
            if(diffuseProbe||moved)state.irradianceFaces=0;
            VcsUpdateUltraProbeBounds(state,gDtzArchive.nativeWorld());
        }
        state.renderedTriangles=0;
    }
    state.faceSize=std::clamp(state.faceSize,32,256);
    const auto projection=mirror?mirror->camera.projection:waterReflection?cameraProjection:EnvironmentProjection(std::min(farClip,250.0f));
    stopStoriesShaderProgram();
    glDisable(GL_LIGHTING);glDisable(GL_FOG);glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);glDepthMask(GL_TRUE);
    if(!directx)glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glViewport(0,0,state.faceSize*3,state.faceSize*2);
    const auto& sky=gStoriesSky.state();
    glClearColor(sky.fog.r,sky.fog.g,sky.fog.b,1.0f);
    if(!progressive)glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();
    glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();glMultMatrixf(projection.data());
    glMatrixMode(GL_MODELVIEW);glPushMatrix();
    struct EnvironmentArea {
        const std::map<uint64_t,const CWorldMesh*>* meshes=nullptr;
        const std::map<uint32_t,std::vector<const CDirectTextureResource*>>* materials=nullptr;
        std::vector<uint8_t> visible;
    };
    std::vector<EnvironmentArea> areas(browsers.size());
    std::optional<CC2dWorldLightState> localLightState;
    if(!frameLightState) {
        localLightState.emplace(gDtzArchive.leeds2dfxEffects(),
            gDtzArchive.leeds2dfxWorldInstances(),WorldLightClock());
        frameLightState=&*localLightState;
    }
    const auto& worldLightState=*frameLightState;
    for(size_t area=0;area<browsers.size();++area)if(browsers[area]) {
        const auto& browser=*browsers[area];
        auto& frame=areas[area];
        auto& meshes=residentWorldMeshLookup[&browser];
        if(meshes.empty())for(const auto& mesh:browser.worldMeshes())
            meshes.emplace((uint64_t(mesh.sectorIndex)<<32)|mesh.resourceIndex,&mesh);
        auto& materials=residentWorldMaterialLookup[&browser];
        if(materials.empty())for(const auto& texture:browser.directTextures())if(texture.materialId>=0)
            materials[uint32_t(texture.materialId)].push_back(&texture);
        frame.meshes=&meshes;
        frame.materials=&materials;
        frame.visible.resize(browser.placements().size());
        const auto sectors=gActive?IntroVisibleSectors(browser,eye,
            IntroSceneAnchor(gDtzArchive.nativeWorld().zones,
                {gMissionEnvironment.x,gMissionEnvironment.y,gMissionEnvironment.z},
                gMissionEnvironment.introMissionProtected),gMissionEnvironment.introMissionProtected,
            gMissionEnvironment.camera.active||gMissionEnvironment.cutscene.playing):
            browser.visibleSectors(false);
        const bool ownerVisible=!gActive||WorldSectorOwnerVisible(browser,gWorldLevel);
        const float hour=gActive?gRuntime.clockHour:gStoriesSky.time();
        for(size_t index=0;index<browser.placements().size();++index) {
            const auto& placement=browser.placements()[index];
            bool visible=ownerVisible&&browser.placementVisible(placement,sectors,hour);
            if(details&&selected) {
                const size_t offset=details->sourceOffsets[area]+index;
                visible=visible&&offset<selected->size()&&(*selected)[offset];
            } else visible=visible&&placement.passName!="LOD"&&placement.passName!="SUPERLOD";
            visible=visible&&VehicleEnvironmentInsideProbe(
                state.position,placement.x,placement.y,placement.z)&&
                (!gActive||browser.placementEnabled(placement,gRuntime.clockHour));
            if(visible)visible=CArchiveBrowser::nativePlacementVisible(placement,
                std::hypot(placement.x-state.position[0],placement.y-state.position[1],
                    placement.z-state.position[2]),
                gActive?uint8_t(gRuntime.visibleArea):uint8_t(0));
            frame.visible[index]=visible?1:0;
        }
    }
    for(unsigned face=firstFace;face<endFace;++face) {
        if(progressive) {
            // # Retain the other five atlas cells. Clearing the full target for a single updated face would turn the rest of the reflection black.
            glEnable(GL_SCISSOR_TEST);
            glScissor(int(face%3)*state.faceSize,int(face/3)*state.faceSize,
                state.faceSize,state.faceSize);
            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            glDisable(GL_SCISSOR_TEST);
        }
        const auto view=mirror?mirror->camera.view:waterReflection?WaterReflectionView(state.cameraView,waterHeight):
            EnvironmentFaceView(face,state.position);
        if(mirror||waterReflection)glViewport(0,0,state.faceSize*3,state.faceSize*2);
        else glViewport(int(face%3)*state.faceSize,int(face/3)*state.faceSize,state.faceSize,state.faceSize);
        glLoadIdentity();glMultMatrixf(view.data());
        gStoriesSky.drawBackground({},100.0f,true);
        glEnable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glDisable(GL_LIGHTING);glDisable(GL_FOG);
        glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
        std::array<double,16> projectionDouble{},viewDouble{};
        std::copy(projection.begin(),projection.end(),projectionDouble.begin());
        std::copy(view.begin(),view.end(),viewDouble.begin());
        CViewFrustum frustum;frustum.set(projectionDouble.data(),viewDouble.data());
        for(unsigned phase=0;phase<2;++phase)for(size_t area=0;area<browsers.size();++area) {
            const auto* browser=browsers[area];
            if(!browser)continue;
            const auto& frame=areas[area];
            for(size_t index=0;index<browser->placements().size();++index) {
                if(!frame.visible[index])continue;
                const auto& placement=browser->placements()[index];
                if(placement.passName=="LIGHTS")continue;
                const bool transparent=placement.passName=="TRANSPARENT"||placement.passName=="NOZWRITE";
                if(transparent!=(phase==1))continue;
                const auto found=frame.meshes->find((uint64_t(placement.sectorIndex)<<32)|placement.resourceIndex);
                const auto* mesh=gActive?browser->placementModelSwap(index):nullptr;
                if(!mesh&&found!=frame.meshes->end())mesh=found->second;
                if(!mesh)continue;
                if(!worldLightState.object(mesh->nativeModelInfoId,placement.nativePoolHeader,
                    placement.nativePoolIndex).visible)continue;
                std::array<float,16> garageMatrix{};
                const float* matrix=placement.matrix;
                if(gActive&&placement.nativeInstanceIndex==UINT32_MAX&&
                    revcsGarageMatrix(mesh->nativeModelInfoId,matrix,garageMatrix))matrix=garageMatrix.data();
                if(!frustum.visible(mesh->bounds,matrix))continue;
                glPushMatrix();glMultMatrixf(matrix);
                state.renderedTriangles+=VcsDrawVehicleEnvironmentMesh(*mesh,placement,
                    [&](uint32_t material) {
                        const auto texture=frame.materials->find(material);
                        return texture==frame.materials->end()?GLuint(0):residentWorldTextures.get(
                            ResolveWorldTexture(texture->second,*mesh,placement));
                    }, [&](uint32_t material) {
                        const auto texture = frame.materials->find(material);
                        const auto* source = texture == frame.materials->end() ? nullptr :
                            ResolveWorldTexture(texture->second, *mesh, placement);
                        return WorldUvOffset(source, uvSeconds);
                    },waterReflection?matrix:nullptr,waterHeight);
                glPopMatrix();
            }
        }
        if(waterReflection&&gActive&&gNativeVehiclesEnabled&&DrawFlags.vehicles&&
            !gMissionEnvironment.cutscene.playing&&!gCutsceneActive)
            state.renderedTriangles+=VcsDrawReflectedBoats(gRuntime,gMissionEnvironment,
                gDtzArchive.nativeWorld(),gNativeVehicles,gVehicleAssets,gCarPalette,
                sky,frustum,state.position,waterHeight);
        if(mirror)
            state.renderedTriangles+=VcsDrawReflectedBoats(gRuntime,gMissionEnvironment,
                gDtzArchive.nativeWorld(),gNativeVehicles,gVehicleAssets,gCarPalette,
                sky,frustum,state.position,0,mirror->owner);
        if(!mirror&&((high&&!waterReflection)||diffuseProbe))captureVcsUltraProbeFace(state,face,directx);
    }
    glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();
    glMatrixMode(GL_TEXTURE);glPopMatrix();glMatrixMode(GL_MODELVIEW);
    if(directx) {
        if(mirror||waterReflection||diffuseProbe)VcsDx::endAuxiliaryEnvironmentCapture();
        else VcsDx::endVehicleEnvironmentCapture();
    }
    else captureTarget.end();
    if(!directx)pglUseProgram(GLuint(previousProgram));
    if(clientActive)clientActive(GLenum(previousClient));
    if(!directx&&pglActiveTexture)pglActiveTexture(GLenum(previousActive));
    glPopClientAttrib();glPopAttrib();
    state.texture=directx?directTarget:captureTarget.texture;
    state.lastCaptureTimeMs=GetTickCount64();
    state.nextCaptureFace=progressive?endFace%6u:0u;
    state.completedFaces=progressive?std::min(6u,state.completedFaces+1u):6u;
    state.ready=waterReflection||diffuseProbe||state.completedFaces==6u;
    if(!progressive||state.nextCaptureFace==0u)++state.captures;
}

static void captureVcsDiffuseVolume(const std::vector<const CArchiveBrowser*>& browsers,
    const CVector& eye,float farClip,const CWorldDetailPlan* details,
    const std::vector<uint8_t>* selected,const CC2dWorldLightState* lightState) {
    if(!gAeroEnabled||gAeroQuality!=4)return;
    const std::array<float,3> camera{eye.x,eye.y,eye.z};
    auto& volume=UltraProbeVolume;
    if(!volume.locate(camera,gDtzArchive.unpackedBytes().data()))return;
    if(auto* probe=volume.next(camera)) {
        const auto captures=probe->capture.captures;
        captureVcsVehicleEnvironment(browsers,eye,farClip,details,selected,false,lightState,
            false,0,&probe->capture,volume.activeFace);
        const bool captured=probe->capture.captures!=captures;
        if(captured)volume.captureVisibility(gDtzArchive.nativeWorld());
        volume.finishFace(captured);
    }
    uploadUltraDiffuseVolume();
}

static void captureVcsWaterReflection(const std::vector<const CArchiveBrowser*>& browsers,
    const CVector& eye,float farClip,const CWorldDetailPlan* details=nullptr,
    const std::vector<uint8_t>* selected=nullptr,const CC2dWorldLightState* lightState=nullptr) {
    gWaterReflectionState.ready=false;
    // # Map/model inspection must not traverse and render the entire city again just to produce a reflection or a diffuse probe.
    if(VcsDx::direct3D11()&&!gActive)return;
    captureVcsDiffuseVolume(browsers,eye,farClip,details,selected,lightState);
    if(!gAeroEnabled||gAeroQuality!=4||
        !gDisplaySettings.showWater||(gActive&&gRuntime.waterIsLava)||
        !WaterReflectionPlane(gDtzArchive.nativeWorld().water,eye.x,eye.y,eye.z,gWaterReflectionHeight))return;
    gWaterReflectionState.faceSize=128;
    captureVcsVehicleEnvironment(browsers,eye,farClip,details,selected,false,lightState,true,gWaterReflectionHeight);
    std::array<float,16> projection{};glGetFloatv(GL_PROJECTION_MATRIX,projection.data());
    gWaterReflectionMatrix=WaterReflectionMatrix(projection.data(),gWaterReflectionState.cameraView,gWaterReflectionHeight);
}

static void captureVcsSideMirrors(const std::vector<const CArchiveBrowser*>& browsers,
    const CVector& eye,const CC2dWorldLightState& lights) {
    using namespace VcsSideMirror;
    const int owner=gRuntime.occupiedVehicle;
    for(auto& mirror:gSideMirrors)mirror.target.ready=false;
    if(!VcsDx::direct3D11()||VcsDx::directGameplayRendering()||
        !gAeroEnabled||gAeroQuality!=4||
        !gActive||!gNativeVehiclesEnabled||!DrawFlags.vehicles||
        gMissionEnvironment.cutscene.playing||gCutsceneActive||
        owner<0||size_t(owner)>=gNativeVehicles.size()||size_t(owner)>=gRuntime.vehicles.size())return;
    const auto& vehicle=gRuntime.vehicles[size_t(owner)];
    const auto& actor=gNativeVehicles[size_t(owner)];
    if(vehicle.model>=gVehicleAssets.size()||vehicle.charred||vehicle.craneCarried||
        !vehicle.visible||!vehicle.clumpVisible||vehicle.renderAlpha!=255||actor.water)return;
    const auto& asset=gVehicleAssets[vehicle.model];
    const auto& definition=asset.vehicleDefinition;
    if(asset.vehicleDomain!=eVehicleDomain::Road)return;
    const auto& model=asset.model;
    const auto& points=model.previewPoints();
    const auto& triangles=model.previewTriangles();
    const auto bounds=MeshBounds(points);
    if(!bounds.valid)return;
    const auto frame=VehicleRenderFrame(definition,
        {actor.position.x,actor.position.y,actor.position.z},actor.yaw,float(bounds.minimum[2]),
        vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
        false,nullptr,vehicle.bikeVisualLean);
    auto surfaces=locate(points,triangles,model.previewMaterialTextureNames(),definition.twoWheels());
    std::array<double,16> projection{},view{};
    glGetDoublev(GL_PROJECTION_MATRIX,projection.data());
    glGetDoublev(GL_MODELVIEW_MATRIX,view.data());
    CViewFrustum frustum;
    frustum.set(projection.data(),view.data());
    const uint64_t now=GetTickCount64();
    CMirrorCapture* next=nullptr;
    Camera nextCamera;
    VehicleMatrix nextFrame{};
    for(unsigned side=0;side<2;++side) {
        auto& mirror=gSideMirrors[side];
        if(mirror.owner!=owner||mirror.model!=&model)mirror={};
        mirror.owner=owner;mirror.side=side;mirror.model=&model;
        mirror.glass=std::move(surfaces[side]);
        if(mirror.glass.triangles.empty())continue;
        auto glassFrame=frame;
        const auto& panel=triangles[mirror.glass.triangles.front()];
        if(VehicleDoorPart(panel.vehiclePart)>=2) {
            const auto onDoor=[&](float x,float y) {
                return point(AnimateVehicleDoor({x,y,0},panel.vehiclePivot,
                    panel.vehiclePart,vehicle.doorOpenRatios));
            };
            const auto pivot=onDoor(0,0);
            const auto axisX=onDoor(1,0)-pivot,axisY=onDoor(0,1)-pivot;
            glassFrame=VehicleMatrixProduct(frame,{axisX.x,axisX.y,0,0,
                axisY.x,axisY.y,0,0,0,0,1,0,pivot.x,pivot.y,0,1});
        }
        const auto center=transform(glassFrame,mirror.glass.center);
        CMeshBounds region;
        region.minimum=region.maximum={center.x,center.y,center.z};region.valid=true;
        if(!frustum.visibleWorld(region,.25))continue;
        Camera camera;
        if(!reflectCamera(camera,{eye.x,eye.y,eye.z},glassFrame,mirror.glass,points,triangles))continue;
        auto& target=mirror.target;
        target.ready=target.texture&&now-target.lastCaptureTimeMs<160;
        if(target.ready&&now-target.lastCaptureTimeMs<32)continue;
        if(!next||target.lastCaptureTimeMs<next->target.lastCaptureTimeMs) {
            next=&mirror;
            nextCamera=camera;
            nextFrame=glassFrame;
        }
    }
    if(!next)return;
    next->frame=nextFrame;
    next->camera=nextCamera;
    next->target.faceSize=64;
    next->target.ready=false;
    const auto& virtualEye=nextCamera.eye;
    captureVcsVehicleEnvironment(browsers,{virtualEye.x,virtualEye.y,virtualEye.z},
        100.f,nullptr,nullptr,false,&lights,false,0,nullptr,0,next);
    if(!next->target.ready)next->target.texture=0;
}
