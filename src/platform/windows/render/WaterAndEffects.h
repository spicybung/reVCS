// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/renderer/AeroWater.h"

static CAeroWorldMotion WorldMotion(const CVector& eye) {
    const auto& sky=gStoriesSky.state();
    const bool vegetation=(gAeroEnabled&&gAeroQuality==4);
    return {vegetation,{eye.x,eye.y,eye.z},
        gActive?gAnimationTime:float(GetTickCount64()%600000u)*.001f,
        sky.windX,sky.windY,sky.windStrength,0.f,vegetation};
}

static CHeatHazeFrame WorldHeatHaze(CAeroWorldMotion& motion) {
    const bool ultraHigh=gAeroEnabled&&gAeroQuality==4;
    const bool extended=gActive&&gRuntime.extendedAndSaFeatures;
    if(!(ultraHigh||extended)||!gPlayerCameraEnabled||gOpenGlRenderMode!=eOpenGlRenderMode::Stories||
        !DrawFlags.effects||gOpeningMovies.active())return {};
    const auto& env=gMissionEnvironment;
    const auto& world=gDtzArchive.nativeWorld();
    const CVector eye{motion.camera[0],motion.camera[1],motion.camera[2]};
    const bool indoors=gActive&&VcsSceneInterior(world,gRuntime.visibleArea,env.area,eye);
    float waterHeight=0;
    const bool submerged=gUnderwaterFrame.immersion>0||(gActive&&gRuntime.playerWater.underwater)||
        (NativeWaterHeight(world,eye.x,eye.y,waterHeight)&&eye.z<waterHeight);
    GLfloat projection[16];
    glGetFloatv(GL_PROJECTION_MATRIX,projection);
    const auto frame=HeatHazeFrame(ultraHigh,extended,true,
        !indoors&&!gCutsceneActive&&!env.cutscene.playing,submerged,gActive&&gRuntime.cheats.christmas,
        gStoriesSky.time(),motion.time,gStoriesSky.state(),env.weatherState,projection,gStoriesView);
    motion.heatStrength=frame.strength;
    return frame;
}

static void drawVcsHeatHaze(const CHeatHazeFrame& frame) {
    if(!(frame.strength>0))return;
    if(VcsDx::active())VcsDx::drawHeatHaze(frame);
    else {
        stopStoriesShaderProgram();
        gUnderwater.draw(frame,wglGetCurrentContext(),getOpenGlProcAddress);
    }
}

static void prepareVcsUnderwaterFrame() {
    gUnderwaterRendered=false;
    gUnderwaterFrame={};
    VcsDx::setUnderwater(gUnderwaterFrame);
    if((DebugRender.enabled&&!DebugRender.water)||!gDisplaySettings.showWater||!gDtzArchive.nativeWorld().waterEnabled||
        !gActive||
        !gPlayerCameraEnabled||gOpeningMovies.active())return;
    GLfloat projection[16],inverseView[16];glGetFloatv(GL_PROJECTION_MATRIX,projection);
    if(!aeroInverse(gStoriesView,inverseView))return;
    const CVector eye{inverseView[12],inverseView[13],inverseView[14]};
    const auto& environment=gMissionEnvironment;
    const auto& cutscene=environment.cutscene;
    const bool nativeCutscene=cutscene.loaded&&(cutscene.playing||cutscene.finished)&&
        gNativeCutscene.scene().ready();
    if(VcsSceneInterior(gDtzArchive.nativeWorld(),gRuntime.visibleArea,
        environment.area,eye,nativeCutscene?&gNativeCutscene.scene():nullptr,
        {cutscene.offsetX,cutscene.offsetY,cutscene.offsetZ}))return;
    const auto& sky=gStoriesSky.state();
    std::array<float,3> underwaterExtraColour{};
    const bool hasUnderwaterExtraColour=gStoriesSky.underwaterExtraColour(underwaterExtraColour);
    gUnderwaterFrame=UnderwaterFrame(gDtzArchive.nativeWorld().water,
        {eye.x,eye.y,eye.z},gAnimationTime,
        gMissionEnvironment.vcsSwimmingBoundary.waterWind(sky.windStrength),gAeroEnabled,
        gRuntime.visibleArea,{sky.ambient.r,sky.ambient.g,sky.ambient.b},projection,gStoriesView,
        gStoriesSky.time(),hasUnderwaterExtraColour?&underwaterExtraColour:nullptr,
        gDtzArchive.gameVariant()==eDtzGameVariant::Vcs&&
        gDtzArchive.isPsp()&&gDtzArchive.nativeWorld().waterGrid.valid?
            &gDtzArchive.nativeWorld().pspWaterSurface:nullptr,
        gRuntime.waterIsLava?eUnderwaterProfile::Lava:
        eUnderwaterProfile::ViceCity);
    gUnderwaterFrame.highOptics=gAeroEnabled&&gAeroQuality==4&&!gUnderwaterFrame.lava;
    gUnderwaterFrame.wind=sky.windStrength;
    gUnderwaterFrame.sunDirection={sky.sunDirectionX,sky.sunDirectionY,sky.sunDirectionZ};
    gUnderwaterFrame.moonDirection={sky.moonDirectionX,sky.moonDirectionY,sky.moonDirectionZ};
    const auto waterCelestial=VcsAeroCelestial(sky.sunDirectionZ,sky.moonDirectionZ,sky.moon.a,sky.rainIntensity);
    gUnderwaterFrame.sunRadiance={sky.sunCore.r*waterCelestial.sun,sky.sunCore.g*waterCelestial.sun,sky.sunCore.b*waterCelestial.sun};
    gUnderwaterFrame.moonRadiance={sky.moon.r*waterCelestial.moon,sky.moon.g*waterCelestial.moon,sky.moon.b*waterCelestial.moon};
    gUnderwaterFrame.halloweenSeabedGlow=!gUnderwaterFrame.lava&&gRuntime.cheats.halloween;
    VcsDx::setUnderwater(gUnderwaterFrame);
}

using PoolSurface = std::vector<CVector>;

static bool DrawPoolsWithSea() {
    const auto& world=gDtzArchive.nativeWorld();
    return gActive&&VcsDx::direct3D11()&&!VcsDx::directGameplayRendering()&&
        gAeroEnabled&&gAeroQuality==4&&gDisplaySettings.showWater&&world.waterEnabled&&
        WaterVisibleInArea(gRuntime.visibleArea)&&!gRuntime.waterIsLava;
}

// # Keep the pool boundary at its placed height. The sea shader supplies # surface motion, reflections and refraction without moving the coping.
static bool CollectPoolFace(PoolSurface& surface,const CWorldMesh& mesh,
        const CWorldMeshVertex* vertices,const float* matrix,
        uint32_t a,uint32_t b,uint32_t c,unsigned alphaPass) {
    if(!DecorativeWaterTriangle(mesh,a,b,c,matrix))return false;
    if(alphaPass==0)for(const auto index:{a,b,c}) {
        const auto& v=vertices[index];
        surface.push_back({matrix[0]*v.x+matrix[4]*v.y+matrix[8]*v.z+matrix[12],
            matrix[1]*v.x+matrix[5]*v.y+matrix[9]*v.z+matrix[13],
            matrix[2]*v.x+matrix[6]*v.y+matrix[10]*v.z+matrix[14]});
    }
    return true;
}

static void drawVcsRetailWater(const PoolSurface& pools={}) {
    if(DebugRender.enabled&&!DebugRender.water)return;
    if(!gDisplaySettings.showWater||!gDtzArchive.nativeWorld().waterEnabled)return;
    if(gActive&&!WaterVisibleInArea(gRuntime.visibleArea))return;
    const auto& water=gDtzArchive.nativeWorld().water;
    const auto& sky=gStoriesSky.state();
    if(water.empty()&&pools.empty())return;
    const bool lava=gActive&&gRuntime.waterIsLava;
    const bool highWaterScene=prepareAeroHighWaterScene();
    if(highWaterScene)gUnderwaterRendered=true;
    if(!lava&&!VcsDx::active()&&gUnderwaterFrame.immersion<=.535f&&!highWaterScene)
        drawVcsUnderwaterScene();
    stopStoriesShaderProgram();
    static GLuint texture=0,lavaTexture=0;
    static HGLRC lavaTextureContext=nullptr;
    static uint64_t lavaTextureRevision=UINT64_MAX;
    static HGLRC textureContext=nullptr;
    static uint64_t textureRevision=UINT64_MAX;
    static uint64_t artworkGeneration=UINT64_MAX;
    static bool previousUltraArtwork=false;
    const bool ultraArtwork=!VcsDx::directGameplayRendering()&&gAeroEnabled&&gAeroQuality==4;
    const HGLRC context=wglGetCurrentContext();
    if(!context)return;
    const auto selectTexture=[](GLenum unit){if(pglActiveTexture)pglActiveTexture(unit);};
    const auto renderState=VcsBeginTransparentPass(pglActiveTexture&&!VcsDx::active(),selectTexture);
    std::vector<CBoatWaterMask> boatMasks;
    if(gActive&&(!gDtzArchive.isPsp())&&gNativeVehiclesEnabled) {
        const size_t count=std::min(gNativeVehicles.size(),gRuntime.vehicles.size());
        for(size_t index=0;index<count;++index) {
            const auto& actor=gNativeVehicles[index];
            const auto& vehicle=gRuntime.vehicles[index];
            if(!actor.water||!vehicle.visible||!vehicle.clumpVisible||!vehicle.renderAlpha||
                vehicle.model>=gVehicleAssets.size())continue;
            if(vehicle.scriptHandle>=0) {
                const auto found=gMissionEnvironment.missionVehicles.find(vehicle.scriptHandle);
                if(found!=gMissionEnvironment.missionVehicles.end()&&found->second.deleted)continue;
            } else if(gMissionEnvironment.carDensityMultiplier<=0&&vehicle.generator<0&&
                vehicle.savedGarage<0&&!vehicle.coopControlled&&int(index)!=gRuntime.occupiedVehicle)continue;
            const auto& asset=gVehicleAssets[vehicle.model];
            const auto& definition=vehicle.nativeDefinition;
            auto frame=VehicleRenderFrame(definition,
                {actor.position.x,actor.position.y,actor.position.z},actor.yaw,0,
                vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                true,vehicle.craneCarried?&vehicle.craneFrame:nullptr,vehicle.bikeVisualLean);
            if(vehicle.craneCarried||(definition.vcsModelLayout&&definition.domain==eVehicleDomain::Water&&
                (definition.nativeType==1||definition.nativeType==2)))
                frame=VehicleMatrixProduct(frame,definition.previewRoot);
            const auto quads=VcsPs2BoatWaterQuads(int(definition.modelId));
            for(const auto& quad:quads)boatMasks.push_back({frame,quad});
        }
    }
    const bool boatStencil=VcsBeginBoatWaterStencil(boatMasks);
    if(textureContext!=context||textureRevision!=gGraphicsRevision||
        artworkGeneration!=gHudAssets.generation||previousUltraArtwork!=ultraArtwork) {
        if(texture&&textureContext==context)glDeleteTextures(1,&texture);
        texture=0;textureContext=context;textureRevision=gGraphicsRevision;
        artworkGeneration=gHudAssets.generation;
        previousUltraArtwork=ultraArtwork;
        RgbaImage image;std::string error;
        if(ultraArtwork) {
            const auto* water=gHudAssets.ultraParticles.image("waterclear256",
                gDtzArchive.gameVariant()==eDtzGameVariant::Vcs,gDtzArchive.isPsp());
            if(water)image=*water;
        }
        const auto pcWater=gHudAssets.sprites.find("pc:particle:waterclear256");
        if(image.rgba.empty()&&gDtzArchive.gameVariant()!=eDtzGameVariant::Vcs&&gHudAssets.pcMode&&
            pcWater!=gHudAssets.sprites.end()&&pcWater->second)
            image=*pcWater->second;
        if(image.rgba.empty()&&!LoadGameWaterTexture(gDtzArchive,image,error)) {
            auto folder=std::filesystem::path(executableDirectory());
            for(unsigned level=0;level<5;++level) {
                const auto path=folder/L"assets"/L"water"/L"waterclear256.png";
                if(loadImageWithWic(path.wstring(),image,error))break;
                const auto parent=folder.parent_path();
                if(parent==folder)break;
                folder=parent;
            }
        }
        if(image.width>0&&image.height>0&&image.width<=2048&&image.height<=2048&&
            image.rgba.size()==size_t(image.width)*size_t(image.height)*4) {
            GLint alignment=4;glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
            glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
            glPixelStorei(GL_UNPACK_ALIGNMENT,1);
            UploadRgbaTexture(image);
            glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
        }
    }
    if(lava&&(lavaTextureContext!=context||lavaTextureRevision!=gGraphicsRevision||!lavaTexture)) {
        if(lavaTexture&&lavaTextureContext==context)glDeleteTextures(1,&lavaTexture);
        lavaTexture=0;lavaTextureContext=context;lavaTextureRevision=gGraphicsRevision;
        RgbaImage image;std::string error;
        auto folder=std::filesystem::path(executableDirectory());
        for(unsigned level=0;level<5;++level) {
            if(loadImageWithWic((folder/L"assets"/L"water"/L"lava.png").wstring(),image,error)&&
               MakeLavaOpaque(image))break;
            image={};
            const auto parent=folder.parent_path();if(parent==folder)break;folder=parent;
        }
        if(!MakeLavaOpaque(image))image=FallbackLavaSurface();
        GLint alignment=4;glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
        glGenTextures(1,&lavaTexture);glBindTexture(GL_TEXTURE_2D,lavaTexture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        UploadRgbaTexture(image);
        glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
    }
    glDisable(GL_LIGHTING);glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);
    glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    if(texture&&(!lava||gAeroEnabled)) {
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
        glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    } else glDisable(GL_TEXTURE_2D);
    const float phase=gActive?gAnimationTime:
        float(GetTickCount64()%600000u)*0.001f;
    static CWaterReaction waterReaction;
    static CWaterSpectrum waterSpectrum;
    static GLuint spectrumTexture=0;
    static HGLRC spectrumTextureContext=nullptr;
    const bool spectralWater=ultraArtwork&&!lava;
    if(spectralWater) {
        waterSpectrum.update(phase,gMissionEnvironment.vcsSwimmingBoundary.waterWind(sky.windStrength));
        if(spectrumTextureContext!=context) {spectrumTexture=0;spectrumTextureContext=context;}
        if(!spectrumTexture) {
            glGenTextures(1,&spectrumTexture);glBindTexture(GL_TEXTURE_2D,spectrumTexture);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,CWaterSpectrum::Width,CWaterSpectrum::Width,
                0,GL_RGBA,GL_UNSIGNED_BYTE,waterSpectrum.image().data());
        } else {
            glBindTexture(GL_TEXTURE_2D,spectrumTexture);
            glTexSubImage2D(GL_TEXTURE_2D,0,0,0,CWaterSpectrum::Width,CWaterSpectrum::Width,
                GL_RGBA,GL_UNSIGNED_BYTE,waterSpectrum.image().data());
        }
        glBindTexture(GL_TEXTURE_2D,texture);
    }
    static uint64_t waterReactionRevision=UINT64_MAX;
    static float waterReactionLastTime=-1.0f;
    static CVector waterReactionLastPosition{};
    static GLuint reactionTexture=0;
    static HGLRC reactionTextureContext=nullptr;
    const bool ultraWater=!VcsDx::directGameplayRendering()&&gAeroEnabled&&gAeroQuality>=3&&gActive;
    if(waterReactionRevision!=gDtzArchive.contentRevision()||
       (waterReactionLastTime>=0&&phase<waterReactionLastTime)) {
        waterReaction.clear();waterReactionLastTime=-1.0f;
        waterReactionRevision=gDtzArchive.contentRevision();
    }
    if(ultraWater) {
        const auto& player=gRuntime.playerPosition;
        bool playerInWater=false;
        if(gRuntime.playerWater.active)for(const auto& region:water) {
            if(player.x>=region.west&&player.x<=region.east&&
               player.y>=region.south&&player.y<=region.north&&
               player.z>=region.height-2.5f&&player.z<=region.height+1.6f) {
                playerInWater=true;break;
            }
        }
        const float delta=waterReactionLastTime>=0?
            std::clamp(phase-waterReactionLastTime,0.0f,.1f):1.0f/60.0f;
        const float speed=waterReactionLastTime>=0&&delta>.0001f?
            std::hypot(player.x-waterReactionLastPosition.x,
                       player.y-waterReactionLastPosition.y)/delta:0.0f;
        waterReaction.follow(player.x,player.y);
        waterReaction.bulletImpacts(gRuntime.particles);
        if(spectralWater) {
            const size_t boatCount=std::min(gNativeVehicles.size(),gRuntime.vehicles.size());
            for(size_t boat=0;boat<boatCount;++boat) {
                const auto& actor=gNativeVehicles[boat];const auto& vehicle=gRuntime.vehicles[boat];
                if(actor.water&&vehicle.visible&&vehicle.clumpVisible&&vehicle.renderAlpha)
                    waterReaction.boatWake(actor.position.x,actor.position.y,actor.yaw,vehicle.speed,delta);
            }
        }
        waterReaction.advance(delta,player.x,player.y,playerInWater,speed);
        waterReactionLastPosition=player;
        waterReactionLastTime=phase;
        if(!VcsDx::active()&&pglActiveTexture) {
            if(reactionTextureContext!=context) {
                reactionTexture=0;reactionTextureContext=context;
            }
            pglActiveTexture(GL_TEXTURE1);
            if(!reactionTexture) {
                glGenTextures(1,&reactionTexture);
                glBindTexture(GL_TEXTURE_2D,reactionTexture);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,CWaterReaction::Width,
                    CWaterReaction::Height,0,GL_RGBA,GL_UNSIGNED_BYTE,waterReaction.image().data());
            } else {
                glBindTexture(GL_TEXTURE_2D,reactionTexture);
                glTexSubImage2D(GL_TEXTURE_2D,0,0,0,CWaterReaction::Width,
                    CWaterReaction::Height,GL_RGBA,GL_UNSIGNED_BYTE,waterReaction.image().data());
            }
            pglActiveTexture(GL_TEXTURE0);
        }
    } else waterReactionLastTime=-1.0f;
    GLfloat waterView[16];glGetFloatv(GL_MODELVIEW_MATRIX,waterView);
    VcsDx::WaterSettings dxWater{};
    if(VcsDx::active()&&gAeroEnabled) {
        const auto& sky=gStoriesSky.state();
        auto rgb=[](const CSkyColor& value) {
            return std::array<float,3>{value.r,value.g,value.b};
        };
        float inverse[16]{};
        if(aeroInverse(waterView,inverse))
            dxWater.camera={inverse[12],inverse[13],inverse[14]};
        dxWater.time=phase;
        dxWater.wind=gMissionEnvironment.vcsSwimmingBoundary.waterWind(sky.windStrength);
        dxWater.rain=std::clamp(sky.rainIntensity,0.0f,1.0f);
        const auto celestial=VcsAeroCelestial(sky.sunDirectionZ,sky.moonDirectionZ,sky.moon.a,sky.rainIntensity);
        dxWater.sunVisibility=celestial.sun;dxWater.moonVisibility=celestial.moon;
        const float scale=std::sqrt(waterView[0]*waterView[0]+waterView[1]*waterView[1]+waterView[2]*waterView[2]);
        dxWater.fogStart=sky.worldFogStart*scale;
        dxWater.fogEnd=sky.worldFarClip*scale;
        dxWater.horizon=rgb(sky.horizon);dxWater.zenith=rgb(sky.zenith);
        dxWater.lower=rgb(sky.lower);dxWater.sunColor=rgb(sky.sunCore);
        dxWater.fogColor=rgb(sky.fog);
        dxWater.sunDirection={sky.sunDirectionX,sky.sunDirectionY,sky.sunDirectionZ};
        dxWater.moonDirection={sky.moonDirectionX,sky.moonDirectionY,sky.moonDirectionZ};
        dxWater.moonColor=rgb(sky.moon);
        dxWater.textured=texture!=0;
        dxWater.ultraHigh=gAeroQuality==4;
        dxWater.spectrumTexture=spectralWater?spectrumTexture:0;
        dxWater.reflectionTexture=spectralWater&&gWaterReflectionState.ready?gWaterReflectionState.texture:0;
        dxWater.reflectionHeight=gWaterReflectionHeight;
        dxWater.reflectionMatrix=gWaterReflectionMatrix;
        if(!pools.empty()&&gVehicleEnvironment.ready)
            dxWater.environmentTexture=gVehicleEnvironment.texture;
        dxWater.lava=lava;
        dxWater.lavaUltra=lava&&gAeroQuality>=3;
        if(ultraWater) {
            dxWater.reactionPixels=waterReaction.image().data();
            dxWater.reactionWidth=CWaterReaction::Width;
            dxWater.reactionHeight=CWaterReaction::Height;
            dxWater.reactionOriginX=waterReaction.west();
            dxWater.reactionOriginY=waterReaction.south();
            dxWater.reactionExtent=waterReaction.extent();
        }
    }
    const bool aeroWater=VcsDx::active()?
        !VcsDx::directGameplayRendering()&&gAeroEnabled&&VcsDx::beginWater(dxWater):
        beginAeroWater(phase,texture!=0,ultraWater?&waterReaction:nullptr,reactionTexture,
            spectralWater?spectrumTexture:0);
    const bool solidLava=lava&&!aeroWater;
    const float waterOffsetU=phase*.015f;
    const float waterOffsetV=phase*.01f;
    const auto& nativeWater=gDtzArchive.nativeWorld().pspWaterSurface;
    const bool pspWater=gDtzArchive.gameVariant()==eDtzGameVariant::Vcs&&
        gDtzArchive.isPsp()&&gDtzArchive.nativeWorld().waterGrid.valid&&nativeWater.active&&!aeroWater&&!solidLava;
    const auto nativeWaterVertices=pspWater?nativeWater.vertices():std::array<float,256>{};
    if(solidLava) {
        glDisable(GL_BLEND);glDepthMask(GL_TRUE);
        if(lavaTexture) {
            glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,lavaTexture);
            glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
        } else glDisable(GL_TEXTURE_2D);
    }
    const float cameraX=-(waterView[0]*waterView[12]+waterView[1]*waterView[13]+waterView[2]*waterView[14]);
    const float cameraY=-(waterView[4]*waterView[12]+waterView[5]*waterView[13]+waterView[6]*waterView[14]);
    const float waterDistance=std::max(200.0f,gStoriesSky.state().worldFarClip)+40.0f;
    const int occupied=gRuntime.occupiedVehicle;
    const bool waterVehicle=gActive&&occupied>=0&&size_t(occupied)<gRuntime.vehicles.size()&&
        (gRuntime.vehicles[size_t(occupied)].nativeDefinition.nativeType==1||
         gRuntime.vehicles[size_t(occupied)].nativeDefinition.nativeType==2);
    for(const auto& region:water) {
        const float height=region.height,west=region.west,east=region.east;
        const float south=region.south,north=region.north;
        if(!std::isfinite(height)||!std::isfinite(west)||!std::isfinite(east)||
            !std::isfinite(south)||!std::isfinite(north)||west>=east||south>=north)continue;
        auto grid=VcsWaterGrid(west,east,south,north);
        if (!grid.columns || !grid.rows) continue;
        // # Only densify the water region immediately around the player in Ultra [High]. No large, persistent tessellated mesh is allocated.
        if(ultraWater&&!pspWater&&gRuntime.playerPosition.x>=west-35.0f&&
           gRuntime.playerPosition.x<=east+35.0f&&
           gRuntime.playerPosition.y>=south-35.0f&&
           gRuntime.playerPosition.y<=north+35.0f) {
            grid.columns=std::clamp(int(std::ceil((east-west)/2.5f)),grid.columns,192);
            grid.rows=std::clamp(int(std::ceil((north-south)/2.5f)),grid.rows,192);
        }
        const auto range=gActive||pspWater?VisibleWaterGrid(grid,cameraX,cameraY,waterDistance):
            CWaterGridRange{0,grid.columns,0,grid.rows};
        if(range.firstColumn>=range.lastColumn||range.firstRow>=range.lastRow)continue;
        const bool underside=gUnderwaterFrame.immersion>.535f;
        glNormal3f(0,0,underside?-1.0f:1.0f);
        if(solidLava)glColor4f(lavaTexture?1.0f:.85f,lavaTexture?1.0f:.24f,lavaTexture?1.0f:.04f,1.0f);
        else if(underside) {
            const auto& tint=gUnderwaterFrame.waterColor;
            glColor4f(tint[0]*.55f,tint[1]*.68f,tint[2]*.72f,.82f);
        } else {
            if(gDtzArchive.gameVariant()==eDtzGameVariant::Vcs&&!gAeroEnabled)
                glColor4f(sky.water.r,sky.water.g,sky.water.b,sky.water.a);
            else glColor4f(.12f,.34f,.43f,.78f);
        }
        const auto emitWaterVertex=[&](float x,float py,bool waves) {
            float ripple=aeroWater||pspWater?0.0f:
                WaterVisualWave(x,py,phase,0,false)*(solidLava?.22f:1.0f);
            if(waves&&CVcsPspWaterSurface::insideMap(x,py)) {
                const auto point=CVcsPspWaterSurface::vertexAt(x,py);
                ripple=nativeWaterVertices[point[1]*16+point[0]];
            }
            const float chemicalHeight=aeroWater&&ultraWater?waterReaction.sample(x,py)*.11f:0.0f;
            if(solidLava)glTexCoord2f(x/16+phase*.003f,py/16+phase*.002f);
            else glTexCoord2f(x/32+waterOffsetU,py/32+waterOffsetV);
            const auto spectral=aeroWater&&spectralWater?waterSpectrum.sample(x,py):CSpectralWaterSample{};
            glVertex3f(x+spectral.displacementX,py+spectral.displacementY,
                height+ripple+chemicalHeight+spectral.height);
        };
        const auto drawGrid=[&](const CWaterGrid& patch,const CWaterGridRange& visible,bool waves) {
            for(int row=visible.firstRow;row<visible.lastRow;++row) {
                glBegin(GL_TRIANGLE_STRIP);
                for(int column=visible.firstColumn;column<=visible.lastColumn;++column) {
                    const float x=patch.x(column);
                    emitWaterVertex(x,patch.y(row),waves);
                    emitWaterVertex(x,patch.y(row+1),waves);
                }
                glEnd();
            }
        };
        if(pspWater) {
            CPspWaterStrip strip;
            glBegin(GL_TRIANGLE_STRIP);
            ForEachPspWaterGrid(west,east,south,north,cameraX,cameraY,waterDistance,
                waterVehicle,[&](const CWaterGrid& patch,bool waves) {
                    strip.append(patch,waves,emitWaterVertex,[] {
                        glEnd();
                        glBegin(GL_TRIANGLE_STRIP);
                    });
            });
            glEnd();
        } else drawGrid(grid,range,false);
    }
    if(aeroWater) {
        if(!pools.empty()&&VcsDx::direct3D11()) {
            VcsDx::setPoolSurface11(true);
            glNormal3f(0,0,1);
            glBegin(GL_TRIANGLES);
            for(const auto& vertex:pools)glVertex3f(vertex.x,vertex.y,vertex.z);
            glEnd();
            VcsDx::setPoolSurface11(false);
        }
        if(VcsDx::active())VcsDx::endWater();
        else endAeroWater();
        if(!VcsDx::active()&&pglActiveTexture) {
            pglActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D,0);
            glDisable(GL_TEXTURE_2D);
            pglActiveTexture(GL_TEXTURE0);
        }
    }
    VcsEndBoatWaterStencil(boatStencil);
    VcsEndTransparentPass(renderState,selectTexture);
}

static bool GameWaterContact(float x,float y,float z) {
    float height=0;
    return std::isfinite(z)&&NativeWaterHeight(gDtzArchive.nativeWorld(),x,y,height)&&
        std::fabs(z-height)<0.65f;
}

#include "src/control/ScriptCoronaFrame.h"
#include "src/renderer/DotMatrixRender.h"
static GLuint LightingSprite(const char* name) {
    if(const GLuint texture=gStoriesSky.improvedLightingTexture(name))return texture;
    return GLuint(RetailSpriteTexture(&gHudAssets,name));
}

static void drawVcsScriptCoronas() {
    if(!gActive)return;
    const bool vcs=gMissionVm.vcs;
    static CScriptCoronaFrame frame;
    CFrameTraceScope<> timing(gFrameStageTraceEnabled,gFrameTraceStages.scriptCoronas);
    static std::map<std::string,GLuint> textures;
    static HGLRC textureContext=nullptr;
    static uint64_t generation=UINT64_MAX;
    const auto context=wglGetCurrentContext();if(!context)return;
    const auto& world=gMissionEnvironment;
    const uint32_t now=world.gameMilliseconds;
    GLfloat view[16],projection[16];GLint viewport[4];
    glGetFloatv(GL_MODELVIEW_MATRIX,view);glGetFloatv(GL_PROJECTION_MATRIX,projection);glGetIntegerv(GL_VIEWPORT,viewport);
    if(textureContext!=context||generation!=gHudAssets.generation) {
        if(textureContext==context)for(const auto& entry:textures)glDeleteTextures(1,&entry.second);
        textures.clear();textureContext=context;generation=gHudAssets.generation;frame={};
    }
    UpdateScriptCoronaFrame(frame,world.scriptCoronas,world.frameScriptCoronas,vcs,
        now,world.nativeScriptTimeStep,view,projection);
    if(frame.slots.empty()&&!DotMatrixVisible(world))return;
    stopStoriesShaderProgram();
    const auto unitAxis=[](float x,float y,float z) {
        const float length=std::sqrt(x*x+y*y+z*z);
        if(length<0.000001f)return CVector{0,0,0};
        return CVector{x/length,y/length,z/length};
    };
    const auto right=unitAxis(view[0],view[4],view[8]);
    const auto up=unitAxis(view[1],view[5],view[9]);
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_CURRENT_BIT|GL_TEXTURE_BIT|GL_LIGHTING_BIT);
    glDisable(GL_LIGHTING);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);glDisable(GL_FOG);
    if(AeroUltraLowWorldGlow(gAeroEnabled,gAeroQuality,false))glShadeModel(GL_SMOOTH);
    glEnable(GL_BLEND);glBlendFunc(gAeroEnabled?GL_SRC_ALPHA:GL_ONE,GL_ONE);glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
    glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();glMatrixMode(GL_MODELVIEW);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    const auto textureFor=[&](int type) -> GLuint {
        const char* name=CoronaTextureName(type);if(!name)return 0;
        if(const auto enhanced=gStoriesSky.improvedLightingTexture(name))return enhanced;
        const auto found=textures.find(name);if(found!=textures.end())return found->second;
        const auto sprite=gHudAssets.sprites.find(name);
        if(sprite==gHudAssets.sprites.end()||!sprite->second)return 0;
        const auto& image=*sprite->second;
        if(image.width<=0||image.height<=0||image.rgba.size()!=size_t(image.width)*image.height*4)return 0;
        GLuint texture=0;glGenTextures(1,&texture);if(!texture)return 0;
        GLint alignment=4;glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
        UploadRgbaTexture(image);
        glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);textures.emplace(name,texture);return texture;
    };
    const auto sprite=[&](CVector position,float width,float height,int type,
        const std::array<float,3>& color,float alpha,float rotation=0) {
        if(AeroUltraLowWorldGlow(gAeroEnabled,gAeroQuality,false)&&
            (type<0||type>=32||!(gStoriesSky.improvedCoronaMask()&(1u<<type)))) {
            VcsDrawSoftCoronaGlow({position.x,position.y,position.z},
                {right.x,right.y,right.z},{up.x,up.y,up.z},width*1.4f,height*1.4f,color,alpha*.7f);
            return;
        }
        const GLuint texture=textureFor(type);
        if(texture) {
            glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
            glColor4f(color[0]*alpha,color[1]*alpha,color[2]*alpha,1);
            glBegin(GL_QUADS);
            for(const auto corner:std::array<std::array<float,2>,4>{{{-1,-1},{1,-1},{1,1},{-1,1}}}) {
                const float x=width*(corner[0]*std::cos(rotation)-corner[1]*std::sin(rotation));
                const float y=height*(corner[0]*std::sin(rotation)+corner[1]*std::cos(rotation));
                glTexCoord2f((corner[0]+1)*.5f,(1-corner[1])*.5f);
                glVertex3f(position.x+right.x*x+up.x*y,position.y+right.y*x+up.y*y,position.z+right.z*x+up.z*y);
            }
            glEnd();
        }
    };
    VcsDrawDotMatrixSigns(world, vcs, view, [&] { return textureFor(0); });
    ForEachScriptCoronaSprite(frame,view,projection,viewport[3],gStoriesSky.state().spriteSize,
        gStoriesSky.previousNativeWeather()==3u?1.0f:0.0f,[&](const CScriptCoronaSprite& value) {
        sprite({value.position[0],value.position[1],value.position[2]},value.halfWidth,value.halfHeight,
            value.texture,value.color,1,value.rotation);
    });
    glMatrixMode(GL_TEXTURE);glPopMatrix();glMatrixMode(GL_MODELVIEW);
    glPopAttrib();
}

static void drawVcsActorShadows() {
    if(!gActive||!gMissionEnvironment.groundHeightAt||gMissionEnvironment.cutscene.playing)return;
    CFrameTraceScope<> shadowTiming(gFrameStageTraceEnabled,gFrameTraceStages.actorShadows);
    static std::map<std::string,GLuint> textures;
    static HGLRC textureContext=nullptr;
    static uint64_t generation=UINT64_MAX;
    const auto context=wglGetCurrentContext();if(!context)return;
    if(textureContext!=context||generation!=gHudAssets.generation) {
        if(textureContext==context)for(const auto& texture:textures)if(texture.second)glDeleteTextures(1,&texture.second);
        textures.clear();textureContext=context;generation=gHudAssets.generation;
    }
    stopStoriesShaderProgram();
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_CURRENT_BIT|GL_TEXTURE_BIT|GL_POLYGON_BIT);
    const auto selectTexture=[](GLenum unit) {if(pglActiveTexture)pglActiveTexture(unit);};
    const auto shadowTextureState=VcsBeginActorShadowTextureState(
        pglActiveTexture&&!VcsDx::active(),selectTexture);
    glDisable(GL_LIGHTING);glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(0.0f,-2.0f);glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    const float strength=gStoriesSky.hasNativeTimecycle()?gStoriesSky.state().shadowStrength:128.0f;
    const auto drawActorShadow=[&](const CActorShadow& shadow) {
        if(gMissionEnvironment.sphereOnScreen&&
            !gMissionEnvironment.sphereOnScreen(shadow.position,
                2.0f+std::hypot(shadow.halfWidth,shadow.halfLength)))return;
        auto found=textures.find(shadow.texture);GLuint texture=0;
        if(found!=textures.end())texture=found->second;
        else {
            const auto sprite=gHudAssets.sprites.find(shadow.texture);
            if(sprite!=gHudAssets.sprites.end()&&sprite->second) {
                const auto& image=*sprite->second;
                if(image.width>0&&image.height>0&&image.rgba.size()==size_t(image.width)*image.height*4) {
                    glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
                    UploadRgbaTexture(image);
                }
            }
            textures.emplace(shadow.texture,texture);
        }
        if(!texture)return;
        glBindTexture(GL_TEXTURE_2D,texture);glColor4f(0,0,0,std::clamp(shadow.opacity,0.0f,1.0f));
        glBegin(GL_TRIANGLES);
        VisitNativeActorShadow(shadow,gDtzArchive.nativeWorld(),[](const auto& triangle) {
            for(const auto& vertex:triangle) {
                glTexCoord2f(vertex.uv[0],vertex.uv[1]);glVertex3fv(vertex.position.data());
            }
        });
        glEnd();
    };
    const CVector eye{gCamera.eye.x,gCamera.eye.y,gCamera.eye.z};
    const bool vehiclesVisible=!DebugRender.enabled||(DebugRender.vehicles&&!DebugRender.wheelsOnly);
    if(vehiclesVisible)VisitVehicleActorShadows(gRuntime,gMissionEnvironment,gNativeVehicles,
        gVehicleAssets.size(),eye,strength,drawActorShadow,gNativeVehiclesEnabled&&DrawFlags.vehicles);
    if((!DebugRender.enabled||DebugRender.peds)&&ActorShadowSpriteVisible(gAeroEnabled&&gAeroQuality>=3,true)) {
        VisitPedActorShadows(gRuntime,gMissionEnvironment,gNativePedestrians,
            {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,eye,strength,drawActorShadow,
            {gStoriesSky.state().sunDirectionX,gStoriesSky.state().sunDirectionY,gStoriesSky.state().sunDirectionZ},
            gNativePedestriansEnabled&&gMissionEnvironment.pedDensityMultiplier>0&&
                !gPedestrianAssets.empty());
    }
    if(vehiclesVisible&&gNativeVehiclesEnabled&&DrawFlags.vehicles&&DrawFlags.effects)
        StreetLighting::drawStreetEffects(gRuntime,gMissionEnvironment,
            gNativeVehicles,gVehicleAssets.size(),eye,gDtzArchive.nativeWorld(),LightingSprite);
    VcsEndActorShadowTextureState(shadowTextureState,selectTexture);
}

static void drawVcsScriptShadows() {
    if(!gActive||gMissionEnvironment.frameScriptShadows.empty())return;
    CFrameTraceScope<> timing(gFrameStageTraceEnabled,gFrameTraceStages.scriptShadows);
    static std::map<std::string,GLuint> textures;
    static HGLRC textureContext=nullptr;
    static uint64_t generation=UINT64_MAX;
    const auto context=wglGetCurrentContext();if(!context)return;
    if(textureContext!=context||generation!=gHudAssets.generation) {
        if(textureContext==context)for(const auto& texture:textures)glDeleteTextures(1,&texture.second);
        textures.clear();textureContext=context;generation=gHudAssets.generation;
    }
    stopStoriesShaderProgram();
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_CURRENT_BIT|GL_TEXTURE_BIT|GL_POLYGON_BIT);
    glDisable(GL_LIGHTING);glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(0.0f,-2.0f);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    for(const auto& entry:gMissionEnvironment.frameScriptShadows) {
        const auto& shadow=entry.second;
        if(!ActorShadowSpriteVisible(gAeroEnabled&&gAeroQuality>=3,shadow.pedestrian))continue;
        if(shadow.intensity<=0||shadow.radius<=0||std::hypot(shadow.position[0]-gCamera.eye.x,
            shadow.position[1]-gCamera.eye.y)>float(shadow.pedestrian?240:200))continue;
        const std::string name=shadow.pedestrian?"shad_ped":"fight_ring";
        GLuint texture=0;
        const auto cached=textures.find(name);
        if(cached!=textures.end())texture=cached->second;
        else {
            const auto sprite=gHudAssets.sprites.find(name);
            if(sprite!=gHudAssets.sprites.end()&&sprite->second) {
                const auto& image=*sprite->second;
                if(image.width>0&&image.height>0&&image.rgba.size()==size_t(image.width)*image.height*4) {
                    glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
                    UploadRgbaTexture(image);
                }
            }
            textures.emplace(name,texture);
        }
        if(texture) {glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);}
        else glDisable(GL_TEXTURE_2D);
        glColor4ub(shadow.color[0],shadow.color[1],shadow.color[2],uint8_t(std::clamp(int(shadow.intensity),0,255)));
        // # Small terrain-projected tiles keep the retained native sprite on uneven ground. No new material or texture replaces the original.
        for(int y=0;y<4;++y)for(int x=0;x<4;++x) {
            std::array<std::array<float,3>,4> vertices{};
            bool supported=true;
            const std::array<std::array<int,2>,4> corners{{{x,y},{x+1,y},{x+1,y+1},{x,y+1}}};
            for(size_t index=0;index<4;++index) {
                const auto& corner=corners[index];
                auto& vertex=vertices[index];
                vertex={shadow.position[0]+(float(corner[0])*.5f-1)*shadow.radius,
                    shadow.position[1]+(float(corner[1])*.5f-1)*shadow.radius,shadow.position[2]+2};
                float ground=0;
                if(!gMissionEnvironment.groundHeightAt||
                    !gMissionEnvironment.groundHeightAt(vertex,ground)||ground<shadow.position[2]-8) {
                    supported=false;break;
                }
                vertex[2]=ground+.025f;
            }
            if(!supported)continue;
            glBegin(GL_QUADS);
            for(size_t index=0;index<4;++index) {
                glTexCoord2f(float(corners[index][0])*.25f,float(corners[index][1])*.25f);
                glVertex3fv(vertices[index].data());
            }
            glEnd();
        }
    }
    glPopAttrib();
}

static void drawVcsScriptCheckpoints() {
    const auto& world=gMissionEnvironment;
    if(world.frameScriptCheckpoints.empty()&&!world.pointerArrowActive)return;
    stopStoriesShaderProgram();
    const auto selectTexture=[](GLenum unit){if(pglActiveTexture)pglActiveTexture(unit);};
    const auto renderState=VcsBeginNativeMarkers(pglActiveTexture&&!VcsDx::active(),selectTexture);
    const auto nativeMarkerTexture=[](const char* name) {
        return LightingSprite(name);
    };
    const auto focus=WorldRenderFocus();
    const auto draw=[&](const CScriptWorld::ScriptCheckpoint& checkpoint) {
        if(checkpoint.area!=gRuntime.visibleArea)return;
        const auto model=gNativeMarkerModels.find(checkpoint.type);
        if(model!=gNativeMarkerModels.end()) {
            VcsDrawNativeMarker(model->second,checkpoint.type,[&](const auto& drawVertex) {
                VisitNativeFrameMarker(model->second,checkpoint,world,
                    {focus.x,focus.y,focus.z},drawVertex);
            },nativeMarkerTexture);
            return;
        }
    };
    for(const auto& entry:world.frameScriptCheckpoints)draw(entry.second);
    if(world.pointerArrowActive) {
        CScriptWorld::ScriptCheckpoint pointer;
        const auto eye=WorldCameraEye();
        if(NativePointerArrow(world.pointerArrowPosition,{eye.x,eye.y,eye.z},
            {-gStoriesView[2],-gStoriesView[6],-gStoriesView[10]},gRuntime.visibleArea,pointer)) {
            draw(pointer);
        }
    }
    VcsEndNativeMarkers(renderState,selectTexture);
}

static bool UltraVegetation() {
    return gAeroEnabled&&gAeroQuality>=3;
}

static void drawVcsRoadSkids(GLuint texture);

static void DrawBalloonScrap(const CParticle& particle,float life) {
    const int spin=particle.nativePresentation.rotationStep;
    const float rank=float(std::clamp(std::abs(spin)-4,0,11))/11.f;
    const float length=.043f+.182f*rank*rank;
    const float halfWidth=length*(.10f+.14f*std::abs(std::sin(float(spin)*2.3f)));
    const float time=particle.lifetime-particle.remaining;
    const float phase=float(spin)*2.39996323f;
    const float angle=phase+time*(spin<0?-1.f:1.f)*(19.f-11.f*rank);
    const float tilt=phase*.71f+time*(15.f-6.f*rank);
    const float ca=std::cos(angle),sa=std::sin(angle),ct=std::cos(tilt),st=std::sin(tilt);
    const auto& center=particle.position;
    const float opacity=std::min(1.f,life*3.f);
    glDisable(GL_TEXTURE_2D);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_TRIANGLE_STRIP);
    for(int row=0;row<=7;++row) {
        const float t=float(row)/7.f;
        const float u=(t-.5f)*length;
        const float curl=phase+5.f*t+time*11.f;
        const float bend=length*.105f*std::sin(curl);
        const float twist=tilt+2.3f*t;
        const float taper=.14f+.86f*std::sin(3.14159265f*t);
        for(int side:{-1,1}) {
            const float tooth=.76f+.24f*std::sin(phase*float(side)+float(row)*4.7f);
            const float v=float(side)*halfWidth*taper*tooth;
            const float across=v*std::cos(twist)+halfWidth*.27f*std::sin(curl);
            const float depth=bend+v*std::sin(twist);
            const float x=u*ct-depth*st;
            const float light=.64f+.32f*std::abs(std::cos(twist+float(side)*.28f));
            glColor4f(light,.025f*light,.052f*light,opacity);
            glVertex3f(center.x+ca*x-sa*across,center.y+sa*x+ca*across,center.z+u*st+depth*ct);
        }
    }
    glEnd();
}

static bool BalloonMistEnabled() {
    return gAeroEnabled&&gAeroQuality==4;
}

static void AddBalloonMist(const std::vector<CScriptWorld::ScriptParticle>& burst,size_t firstNew,
    std::vector<CParticle>& particles) {
    if(!BalloonMistEnabled()||burst.size()!=12||firstNew>=particles.size())return;
    const auto& origin=burst.front().position;
    for(const auto& fragment:burst)
        if(fragment.type!=79||fragment.position!=origin)return;

    // # The native burst is camera-facing. Redistribute only its new fragments in world space.
    const float phase=std::remainder(origin[0]*.37f+origin[1]*.61f+burst.front().size*13.f,6.2831853f);
    const auto direction=[phase](int i,int count,float offset) {
        const float z=1.f-2.f*(float(i)+.5f)/float(count);
        const float radial=std::sqrt(std::max(0.f,1.f-z*z));
        const float angle=phase+offset+2.39996323f*float(i);
        return CVector{radial*std::cos(angle),radial*std::sin(angle),z};
    };
    int fragmentIndex=0;
    for(size_t n=firstNew;n<particles.size();++n) {
        auto& fragment=particles[n];
        if(!fragment.nativePhysics||fragment.nativeType!=79)continue;
        const int i=fragmentIndex++;
        const auto axis=direction(i,12,0.f);
        const int rank=(i*7+int(std::abs(phase)*10.f))%12;
        fragment.nativePresentation.rotationStep=int16_t((i%2?-1:1)*(rank+4));
        fragment.nativeGravity=.0031f;
        const float speed=3.75f-float(rank)*.19f;
        fragment.velocity={axis.x*speed,axis.y*speed,axis.z*speed+.24f};
    }
    const auto wind=gRuntime.windVelocity;
    for(int i=0;i<32&&particles.size()<2048;++i) {
        const bool core=i>=22;
        const auto axis=direction(core?i-22:i,core?10:22,core?1.3f:.48f);
        const float variation=float((i*13)%31)/30.f;
        const float speed=core?.18f+.38f*variation:.76f+1.02f*variation;
        const float radius=core?.025f:.095f;
        CParticle puff;
        puff.kind=eParticleKind::Smoke;
        puff.nativeType=79;
        puff.nativeColor={238,14,28,uint8_t(core?96:74)};
        puff.position={origin[0]+radius*axis.x,origin[1]+radius*axis.y,origin[2]+radius*axis.z};
        puff.velocity={speed*axis.x+.18f*wind.x,speed*axis.y+.18f*wind.y,speed*axis.z+.06f};
        puff.lifetime=puff.remaining=(core?.44f:.69f)+.48f*variation;
        puff.size=(core?.16f:.105f)+.08f*(1.f-variation);
        puff.coopSent=true;
        particles.push_back(puff);
    }
}

static void drawVcsParticleSprites(const std::vector<CParticle>& particles,
    const std::array<CWaterCannon,3>* cannons=nullptr,float seconds=0,
    const CPlayRubbish* rubbish=nullptr) {
    if(&particles==&gRuntime.particles) {
        GLint viewport[4];glGetIntegerv(GL_VIEWPORT,viewport);
        if(viewport[2]>0&&viewport[3]>0)
            gRuntime.particleViewportSize={float(viewport[2]),float(viewport[3])};
    }
    const bool drawSkids=&particles==&gRuntime.particles&&
        (!gRuntime.roadSkids.empty()||!gRuntime.roadSkidTrails.empty()||!gRuntime.riderTrails.empty());
    if(!drawSkids&&particles.empty()&&(!cannons||!WaterCannonActive(*cannons))&&
       (!rubbish||rubbish->sheets().empty()))return;
    const auto context=wglGetCurrentContext();if(!context)return;
    static HGLRC textureContext=nullptr;
    static uint64_t generation=UINT64_MAX,fingerprint=0;
    static std::map<std::string,GLuint> textures;
    if(textureContext!=context||generation!=gHudAssets.generation||
        fingerprint!=gHudAssets.loadedFingerprint) {
        if(textureContext==context)for(const auto& entry:textures)
            if(entry.second)glDeleteTextures(1,&entry.second);
        textures.clear();textureContext=context;generation=gHudAssets.generation;
        fingerprint=gHudAssets.loadedFingerprint;
    }
    stopStoriesShaderProgram();
    GLfloat view[16];glGetFloatv(GL_MODELVIEW_MATRIX,view);
    GLfloat projection[16];glGetFloatv(GL_PROJECTION_MATRIX,projection);
    const auto& scriptCamera=gMissionEnvironment.camera;
    float nativeFieldOfView=scriptCamera.active?scriptCamera.fieldOfView:
        gCamera.firstPersonOnFoot||gCamera.manualAimActive||gCamera.aimLocked||gCamera.vehicleCameraActive||
            gCamera.idle.controller.active?
            gCamera.fieldOfView:70.0f;
    nativeFieldOfView=VcsCameraFieldOfView(
        nativeFieldOfView,scriptCamera.vcsFieldOfViewOverride);
    CNativeParticleRenderContext nativeRenderContext;
    if(&particles==&gRuntime.particles) {
        nativeRenderContext.nextRandom=[]{return gMissionEnvironment.nextNativeRandom();};
        nativeRenderContext.milliseconds=gMissionEnvironment.gameMilliseconds;
        nativeRenderContext.lookDirection=gRuntime.nativeParticleLookDirection;
        nativeRenderContext.windVelocity=gRuntime.windVelocity;
        nativeRenderContext.viewport=gRuntime.particleViewportSize;
    }
    nativeRenderContext.psp=gDtzArchive.isPsp();
    float rightAxis[3],upAxis[3];
    if(!ParticleBillboardAxes(view,rightAxis,upAxis))return;
    const CVector right{rightAxis[0],rightAxis[1],rightAxis[2]},
        up{upAxis[0],upAxis[1],upAxis[2]};
    const auto order=ParticleDrawOrder(particles,view);
    const auto selectTexture=[](GLenum unit){if(pglActiveTexture)pglActiveTexture(unit);};
    const auto renderState=VcsBeginTransparentPass(pglActiveTexture&&!VcsDx::active(),selectTexture);
    const bool ultraArtwork=gAeroEnabled&&gAeroQuality==4;
    const auto textureFor=[&](const char* name,bool nativePixels=false,bool infected=false)->GLuint {
        if(name)if(const auto enhanced=gStoriesSky.improvedLightingTexture(name))return enhanced;
        if(!name)return 0;
        const auto* overrideImage=ultraArtwork?
            gHudAssets.ultraParticles.image(name,gMissionVm.vcs,gDtzArchive.isPsp()):nullptr;
        const auto key=(overrideImage?"ultra:":"")+ParticleTextureKey(name,nativePixels,infected);
        const auto cached=textures.find(key);if(cached!=textures.end())return cached->second;
        const RgbaImage* source=overrideImage;
        if(!source) {
            const auto found=gHudAssets.sprites.find("particle:"+std::string(name));
            if(found==gHudAssets.sprites.end()||!found->second)return textures[key]=0;
            source=found->second.get();
        }
        const auto& image=*source;
        if(image.width<=0||image.height<=0||image.width>2048||image.height>2048||
            image.rgba.size()!=size_t(image.width)*size_t(image.height)*4)return textures[key]=0;
        GLuint texture=0;glGenTextures(1,&texture);if(!texture)return textures[key]=0;
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
        GLint alignment=4;glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        bool uploaded=false;
        try {
            RgbaImage adjusted;
            if(infected&&BloodTexture(name))adjusted=InfectedBloodMask(image);
            else if(infected&&FireMaskTexture(name))adjusted=TintableFlameMask(image);
            else if(!overrideImage&&!nativePixels&&ParticleSmokeTexture(name)) {
                adjusted=image;
                PrepareSmokeTexture(name,adjusted);
            }
            const auto& pixels=adjusted.rgba.empty()?image.rgba:adjusted.rgba;
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            uploaded=true;
        } catch(const std::exception&) {
            // # The DirectX bridge throws on allocation/lock failure.
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
        if(uploaded&&!VcsDx::active()) {
            GLint uploadedWidth=0;glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&uploadedWidth);
            uploaded=uploadedWidth==image.width;
        }
        if(!uploaded) {glDeleteTextures(1,&texture);texture=0;}
        textures[key]=texture;return texture;
    };
    if(drawSkids) {
        const GLuint nativeSkid=textureFor("particleskid",true);
        drawVcsRoadSkids(nativeSkid?nativeSkid:textureFor("skid",true));
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(0.0f,-2.0f);
    bool surfaceOffset=false;
    const bool ultraLow=AeroUltraLowWorldGlow(gAeroEnabled,gAeroQuality,false);
    const bool ultraLowParticles=ultraLow&&!VcsDx::direct3D11()&&
        (VcsDx::active()||gUltraLowParticleProgram.ready());
    static CSoftParticlesGl softParticles;
    const bool dxSoftParticles=(ultraArtwork||ultraLow)&&VcsDx::beginSoftParticles(projection,view);
    const bool softParticleFrame=ultraArtwork&&!VcsDx::active()&&
        softParticles.begin(projection,view,wglGetCurrentContext(),getOpenGlProcAddress);
    const bool gpuParticleWind=dxSoftParticles&&ultraArtwork?
        VcsDx::prepareParticleWind(particles,gAnimationTime,gRuntime.windVelocity):
        softParticleFrame&&softParticles.prepareWind(particles,gAnimationTime,
            gRuntime.windVelocity,getOpenGlProcAddress);
    GLuint previousNativeTexture=0;
    for(size_t index:order) {
        glDisable(GL_TEXTURE_2D);
        const auto& particle=particles[index];
        const bool blueFire=particle.riderFire&&BlueRiderFlames(gRuntime);
        if(softParticleFrame) {softParticles.material(0,false);softParticles.selectParticle(index);}
        if(dxSoftParticles) {VcsDx::setSoftParticleMaterial(0,false);VcsDx::setParticleWindIndex(index);}
        if(NativeParticleScreenSpace(particle)) {
            VcsDrawNativeScreenParticle(particle,gMissionVm.vcs,textureFor,
                gDtzArchive.isPsp(),nativeRenderContext);
            continue;
        }
        const CParticleWindDraw windDraw(particle,gAnimationTime,gRuntime.windVelocity,ultraArtwork&&!gpuParticleWind&&!NativeParticleScreenSpace(particle));
        if(particle.kind==eParticleKind::BloodPool&&particle.bloodSurfaceArea>=0&&
            particle.bloodSurfaceArea!=gRuntime.visibleArea)continue;
        using Material=eUltraLowParticleMaterial;
        auto material=ultraLowParticles?UltraLowParticleMaterial(particle):Material::None;
        if(material!=Material::None&&VcsDx::active()&&!VcsDx::prepareUltraLowParticle(material))
            material=Material::None;
        const bool nextSurfaceOffset=material==Material::BloodPool||material==Material::SurfaceWake||
            ParticleUsesSurfaceDepthOffset(particle);
        if(nextSurfaceOffset!=surfaceOffset) {
            if(nextSurfaceOffset)glEnable(GL_POLYGON_OFFSET_FILL);else glDisable(GL_POLYGON_OFFSET_FILL);
            surfaceOffset=nextSurfaceOffset;
        }
        const float life=std::clamp(particle.remaining/std::max(0.001f,particle.lifetime),0.0f,1.0f);
        if(life<=0)continue;
        if(particle.riderFire&&particle.waterSurface&&particle.kind==eParticleKind::Water) {
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            glBegin(GL_TRIANGLES);
            VcsDrawBoilingBubble(particle,gRuntime.waterIsLava,[](const auto& point,const auto& color) {
                glColor4fv(color.data());glVertex3f(point.x,point.y,point.z);
            });
            glEnd();
            continue;
        }
        const bool balloonMist=particle.kind==eParticleKind::Smoke&&
            !particle.nativePhysics&&particle.nativeType==79;
        if(balloonMist&&!BalloonMistEnabled())continue;
        if(ultraArtwork&&particle.nativePhysics&&particle.nativeType==79) {
            DrawBalloonScrap(particle,life);
            continue;
        }
        if(particle.kind==eParticleKind::Blood&&!particle.nativePhysics&&particle.nativeType==7&&
            VcsInfectedBloodColor(particle.nativeColor)) {
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            glBegin(GL_TRIANGLE_FAN);
            AlexiaBloodDrop(particle,right,up,[&](float x,float y,float z,float opacity) {
                glColor4f(InfectedBloodColor[0]/255.f,1.f,InfectedBloodColor[2]/255.f,
                    opacity*std::min(1.f,life*4.f));
                glVertex3f(x,y,z);
            });
            glEnd();
            continue;
        }
        const float age=1-life;
        const bool flame=particle.kind==eParticleKind::Flame;
        const bool flash=particle.kind==eParticleKind::Flash||
            particle.kind==eParticleKind::MuzzleFlash||particle.kind==eParticleKind::Explosion;
        const bool spark=particle.kind==eParticleKind::Spark;
        const bool lamp=particle.kind==eParticleKind::Headlight||particle.kind==eParticleKind::Taillight||
            particle.kind==eParticleKind::PickupGlow;
        glBlendFunc(GL_SRC_ALPHA,flame||flash||spark||lamp?GL_ONE:GL_ONE_MINUS_SRC_ALPHA);
        if(particle.kind==eParticleKind::Water)glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        float red=0.3f,green=0.3f,blue=0.32f,alpha=life*0.35f;
        if(flame||flash||spark) {red=1;green=0.25f+life*0.55f;blue=0.04f;alpha=life*0.9f;}
        else if(particle.kind==eParticleKind::Headlight) {red=1;green=0.97f;blue=0.8f;alpha=life;}
        else if(particle.kind==eParticleKind::Taillight) {red=1;green=0.02f;blue=0.01f;alpha=life;}
        else if(particle.kind==eParticleKind::PickupGlow) {
            red=particle.nativeColor[0]/255.0f;green=particle.nativeColor[1]/255.0f;
            blue=particle.nativeColor[2]/255.0f;alpha=life*particle.nativeColor[3]/255.0f;
        }
        else if(particle.kind==eParticleKind::Blood||particle.kind==eParticleKind::BloodPool) {
            red=0.4f;green=0.015f;blue=0.02f;alpha=std::min(0.85f,life*4.0f);
            if(VcsInfectedBloodColor(particle.nativeColor)) {
                red=particle.nativeColor[0]/255.f;green=1.f;blue=particle.nativeColor[2]/255.f;
            }
        }
        else if(particle.kind==eParticleKind::Gas) {red=0.68f;green=0.73f;blue=0.58f;alpha=life*0.25f;}
        else if(particle.kind==eParticleKind::Steam) {red=green=blue=0.82f;alpha=life*0.22f;}
        else if(particle.kind==eParticleKind::Water) {
            red=particle.swimmingParticle?.90f:.65f;
            green=particle.swimmingParticle?.95f:.82f;blue=1;alpha=life*.55f;
        }
        else if(particle.kind==eParticleKind::Debris) {red=0.12f;green=0.12f;blue=0.13f;alpha=life;}
        else if(particle.kind==eParticleKind::Fly) {red=0.11f;green=0.14f;blue=0.08f;alpha=life*0.8f;}
        else if(particle.kind==eParticleKind::Dollar) {red=green=blue=1;alpha=std::min(1.0f,life*8);}
        if(particle.nativePhysics) {
            red=particle.nativeColor[0]/255.0f;green=particle.nativeColor[1]/255.0f;
            blue=particle.nativeColor[2]/255.0f;alpha=life*particle.nativeColor[3]/255.0f;
        }
        if(balloonMist) {
            glBlendFunc(GL_SRC_ALPHA,GL_ONE);
            red=particle.nativeColor[0]/255.f;
            green=particle.nativeColor[1]/255.f;
            blue=particle.nativeColor[2]/255.f;
            alpha=particle.nativeColor[3]/255.f*life*life*std::min(1.f,age*19.f);
        }
        if(blueFire) {
            const auto color=RiderFlameColor({1.f,.25f+life*.55f,.04f,alpha},true);
            red=color[0];green=color[1];blue=color[2];
        }
        const auto position=MuzzleFlashPosition(particle,gRuntime);
        if(ultraArtwork&&spark) {
            const float depth=-(view[2]*position.x+view[6]*position.y+view[10]*position.z+view[14]);
            const float pixels=gRuntime.particleViewportSize[1]*std::abs(projection[5]);
            const float scale=std::hypot(view[0],view[4],view[8]);
            if(!(depth>0&&pixels>0&&scale>0))continue;
            const auto streak=VcsUltraSparks::project(particle,right,up,2.f*depth/(pixels*scale));
            if(streak.opacity<=0)continue;
            if(dxSoftParticles)VcsDx::setSoftParticleMaterial(.028f,false);
            if(softParticleFrame)softParticles.material(.028f,false);
            glBegin(GL_TRIANGLES);
            VcsUltraSparks::triangles(streak,[blueFire](const CVector& point,float r,float g,float b,float a) {
                const auto tint=RiderFlameColor({r,g,b,a},blueFire);
                glColor4fv(tint.data());
                glVertex3f(point.x,point.y,point.z);
            });
            glEnd();
            continue;
        }
        if(spark&&!particle.nativePresentation.enabled) {
            DrawImpactSpark(particle,textureFor,view,projection,nativeFieldOfView,nativeRenderContext,life);
            continue;
        }
        if(ultraArtwork&&particle.kind==eParticleKind::Water&&!gRuntime.waterIsLava) {
            const auto water=UltraWater::classify(particle);
            if(water.opacity>0) {
                const auto& sky=gStoriesSky.state();
                const auto vertex=[&](const CVector& point,float weight) {
                    glColor4f(.65f+.35f*sky.water.r,.74f+.26f*sky.water.g,.81f+.19f*sky.water.b,weight);
                    glVertex3f(point.x,point.y,point.z);
                };
                glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
                if(water.foam) {
                    float surface=0;
                    if(NativeWaterHeight(gDtzArchive.nativeWorld(),position.x,position.y,surface)&&
                        std::isfinite(surface)&&std::abs(position.z-surface)<1.f) {
                        glBegin(GL_TRIANGLES);
                        UltraWater::foam(particle,water,surface,vertex);
                        glEnd();
                    }
                } else {
                    if(softParticleFrame)softParticles.material(water.softDistance,false);
                    if(dxSoftParticles)VcsDx::setSoftParticleMaterial(water.softDistance,false);
                    glBegin(GL_TRIANGLES);
                    UltraWater::spray(particle,water,right,up,vertex);
                    glEnd();
                    if(softParticleFrame)softParticles.material(0,false);
                    if(dxSoftParticles)VcsDx::setSoftParticleMaterial(0,false);
                }
            }
        }
        const bool blood=particle.kind==eParticleKind::Blood||particle.kind==eParticleKind::BloodPool;
        const bool dollar=particle.kind==eParticleKind::Dollar;
        const float radius=particle.size*(particle.nativePhysics||particle.swimmingParticle||dollar||blood||lamp||particle.kind==eParticleKind::Fly?1.0f:flame?0.6f+life*0.5f:1+age*1.8f);
        const float height=dollar?radius*.5f:flame&&!particle.nativePhysics?radius*2.3f:radius;
        if(VcsDrawUltraLowLightParticle(particle.kind,
            AeroUltraLowWorldGlow(gAeroEnabled,gAeroQuality,false),
            {position.x,position.y,position.z},{right.x,right.y,right.z},{up.x,up.y,up.z},
            radius,height,{red,green,blue},alpha))continue;
        GLuint texture=0;
        if(particle.kind==eParticleKind::PickupGlow)
            texture=textureFor(CoronaTextureName(7));
        if(particle.kind==eParticleKind::Exhaust&&particle.nativeColor==WinterExhaustColor)
            texture=textureFor("smoke1");
        const unsigned textureFrame=flame&&!particle.nativePhysics?std::min(4u,unsigned(age*5)):particle.nativeFrame;
        for(const auto* name:ParticleTextureCandidates(particle.kind,textureFrame,
            particle.nativePhysics||particle.nativePresentation.enabled||particle.swimmingParticle?particle.nativeType:-1,
            gMissionVm.vcs,gDtzArchive.isPsp()))
            if(texture || (texture=textureFor(name,particle.nativePresentation.enabled,
                (blood&&VcsInfectedBloodColor(particle.nativeColor))||particle.pumpkinFlame||blueFire))!=0)break;
        const bool inheritedRaster=particle.nativePhysics&&(particle.nativeType==17||particle.nativeType==11);
        if(inheritedRaster)texture=previousNativeTexture;
        else if(particle.nativePhysics&&texture)previousNativeTexture=texture;
        // # Only the original GAME.DTZ gunflash frames are accepted here.
        if(!texture&&particle.kind==eParticleKind::MuzzleFlash)continue;
        if(material!=Material::None) {
            CUltraLowParticleQuad quad;
            if(BuildUltraLowParticle(particle,right,up,view,projection,nativeFieldOfView,
                nativeRenderContext,quad,texture||inheritedRaster)) {
                if(blueFire) {quad.tint[0]*=red;quad.tint[1]*=green;quad.tint[2]*=blue;}
                glDisable(GL_TEXTURE_2D);
                glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
                if(VcsDx::active())VcsDx::drawUltraLowParticle(material,quad);
                else gUltraLowParticleProgram.draw(quad);
            }
            continue;
        }
        if(softParticleFrame)softParticles.material(ParticleSoftDistance(particle),texture!=0,
            particle.nativePresentation.enabled&&NativeParticleBlend(particle)==eNativeParticleBlend::Additive);
        if(dxSoftParticles)VcsDx::setSoftParticleMaterial(ParticleSoftDistance(particle),
            particle.nativePresentation.enabled&&NativeParticleBlend(particle)==eNativeParticleBlend::Additive);
        const CUltraFireMotion fireMotion{
            gAeroEnabled&&gAeroQuality>=3,
            gAnimationTime,gRuntime.windVelocity,particle.fireSourceVelocity,
            uint32_t(index*29u+particle.nativeFrame),
            particle.kind==eParticleKind::Explosion?1.0f:particle.fireVortex};
        if(particle.nativePresentation.enabled && (texture||inheritedRaster||spark)) {
            if(blueFire||particle.kind==eParticleKind::MuzzleFlash) {
                auto attached=particle;attached.position=position;
                if(blueFire)attached.nativeColor={uint8_t(red*255),uint8_t(green*255),uint8_t(blue*255),particle.nativeColor[3]};
                VcsDrawNativeParticle(attached,texture,view,projection,nativeFieldOfView,nativeRenderContext,&fireMotion);
            } else VcsDrawNativeParticle(particle,texture,view,projection,nativeFieldOfView,nativeRenderContext,&fireMotion);
            continue;
        }
        if(texture) {
            glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
            // # Native fire/explosion pixels already carry their warm colouring.
            const bool untinted=!blueFire&&(flame||flash)&&!particle.nativePhysics;
            glColor4f(untinted?1:red,untinted?1:green,untinted?1:blue,alpha);
            if(fireMotion.enabled&&(flame||particle.kind==eParticleKind::Explosion)) {
                CNativeParticleQuad quad;
                const auto corner=[&](float x,float y) {
                    return CVector{position.x+right.x*x+up.x*y,
                        position.y+right.y*x+up.y*y,position.z+right.z*x+up.z*y};
                };
                quad.vertices={corner(-radius,height),corner(-radius,-height),
                    corner(radius,-height),corner(radius,height)};
                glBegin(GL_TRIANGLE_STRIP);
                VisitUltraFireMesh(quad,fireMotion,[](const auto& point,const auto& uv) {
                    glTexCoord2fv(uv.data());glVertex3f(point.x,point.y,point.z);
                });
                glEnd();continue;
            }
            if(flame&&gAeroEnabled) {
                glBegin(GL_TRIANGLE_STRIP);
                for(int row=0;row<=5;++row)for(int side=0;side<2;++side) {
                    const float rise=float(row)/5.0f;
                    const float edgeFractal=FlameFractalEdge(rise,
                        gAnimationTime,uint32_t(index*29u+particle.nativeFrame));
                    const float horizontal=(side?1.0f:-1.0f)*radius*(1.0f+edgeFractal);
                    const float vertical=(rise*2.0f-1.0f)*height;
                    const CVector vertex{
                        position.x+right.x*horizontal+up.x*vertical,
                        position.y+right.y*horizontal+up.y*vertical,
                        position.z+right.z*horizontal+up.z*vertical};
                    const auto curl=FireCurlOffset(vertex.x,vertex.y,vertex.z,
                        rise,gAnimationTime,index*29+size_t(particle.nativeFrame));
                    glTexCoord2f(side?1.0f:0.0f,1.0f-rise);
                    glVertex3f(vertex.x+curl.x*std::max(.3f,radius),
                        vertex.y+curl.y*std::max(.3f,radius),
                        vertex.z+curl.z*std::max(.3f,height));
                }
                glEnd();continue;
            }
            glBegin(GL_QUADS);
            for(const auto corner:std::array<std::array<float,2>,4>{{{-1,-1},{1,-1},{1,1},{-1,1}}}) {
                glTexCoord2f((corner[0]+1)*.5f,(1-corner[1])*.5f);
                const float horizontal=corner[0]*radius,vertical=corner[1]*height;
                if(particle.waterSurface) {
                    const auto vertex=SwimmingSurfaceVertex(particle,horizontal,vertical);
                    glVertex3f(vertex.x,vertex.y,vertex.z);
                } else if(particle.kind==eParticleKind::BloodPool) {
                    const auto vertex=BloodPoolVertex(particle,horizontal,vertical);
                    glVertex3f(vertex.x,vertex.y,vertex.z);
                } else if(particle.nativePhysics&&(particle.nativeType==76||particle.nativeType==77))
                    glVertex3f(position.x+horizontal,position.y+vertical,position.z);
                else glVertex3f(position.x+right.x*horizontal+up.x*vertical,
                    position.y+right.y*horizontal+up.y*vertical,position.z+right.z*horizontal+up.z*vertical);
            }
            glEnd();continue;
        }
        if(dollar) {
            glColor4f(.25f,.62f,.32f,alpha);glBegin(GL_QUADS);
            for(const auto corner:std::array<std::array<float,2>,4>{{{-1,-1},{1,-1},{1,1},{-1,1}}}) {
                const float horizontal=corner[0]*radius,vertical=corner[1]*height;
                glVertex3f(position.x+right.x*horizontal+up.x*vertical,
                    position.y+right.y*horizontal+up.y*vertical,position.z+right.z*horizontal+up.z*vertical);
            }
            glEnd();continue;
        }
        // # Missing, malformed or unavailable native sprites retain the previous procedural particles, including their size, lifetime and blend mode.
        const int segments=particle.kind==eParticleKind::Debris?3:12;
        glBegin(GL_TRIANGLE_FAN);glColor4f(red,green,blue,alpha);
        glVertex3f(position.x,position.y,position.z);
        glColor4f(red,green,blue,0);
        for(int segment=0;segment<=segments;++segment) {
            const float angle=float(segment)*6.28318530718f/segments;
            const float horizontal=std::cos(angle)*radius;
            const float vertical=std::sin(angle)*height;
            if(particle.waterSurface) {
                const auto vertex=SwimmingSurfaceVertex(particle,horizontal,vertical);
                glVertex3f(vertex.x,vertex.y,vertex.z);
            } else if(particle.kind==eParticleKind::BloodPool) {
                const float irregular=1.0f+0.15f*std::sin(angle*3.0f+float(index));
                const auto vertex=BloodPoolVertex(particle,horizontal*irregular,vertical*irregular);
                glVertex3f(vertex.x,vertex.y,vertex.z);
            } else glVertex3f(position.x+right.x*horizontal+up.x*vertical,
                position.y+right.y*horizontal+up.y*vertical,position.z+right.z*horizontal+up.z*vertical);
        }
        glEnd();
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    if(softParticleFrame)softParticles.end();
    if(dxSoftParticles)VcsDx::endSoftParticles();
    if(cannons) {
        const GLuint texture=textureFor("firehose");
        GLint wrapS=0x812F,wrapT=0x812F;
        if(texture) {
            glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
            if(!VcsDx::active()) {
                glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,&wrapS);
                glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,&wrapT);
            }
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
        } else glDisable(GL_TEXTURE_2D);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        const std::array<float,3> forward{-view[2],-view[6],-view[10]};
        const float phase=std::fmod(seconds*6.0f,1.0f);
        glBegin(GL_QUADS);
        for(const auto& cannon:*cannons)
            WaterCannonRibbons(cannon,forward,phase,[](const auto& vertices) {
                for(const auto& vertex:vertices) {
                    glColor4ub(255,255,255,vertex.alpha);
                    glTexCoord2fv(vertex.uv.data());
                    glVertex3fv(vertex.position.data());
                }
            });
        glEnd();
        if(texture) {
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wrapS);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wrapT);
        }
    }
    if(rubbish) {
        const bool fourthTexture=true;
        VcsDrawRubbish(*rubbish,textureFor,fourthTexture);
    }
    VcsEndTransparentPass(renderState,selectTexture);
}
