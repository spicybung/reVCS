// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static bool revcsGarageMatrix(int32_t model,const float* original,
    std::array<float,16>& output) {
    if (!IsNativeGarageDoorModel(gDtzArchive.unpackedBytes(), model)) return false;
    for(const auto& instance:gDtzArchive.nativeWorld().instances) {
        if(instance.originalModelId!=uint32_t(model))continue;
        bool source=true,current=true;
        for(size_t index=0;index<16;++index) {
            source=source&&std::fabs(original[index]-instance.originalMatrix[index])<.001f;
            current=current&&std::fabs(original[index]-instance.matrix[index])<.001f;
        }
        if(source||current) {output=instance.matrix;return true;}
    }
    return false;
}

static void drawVcsVehicleLights(const CGameModel& asset,
    const CTrafficActor& actor,const CVehicle& vehicle,size_t slot) {
    if(actor.water||vehicle.health<=0||vehicle.charred||!vehicle.visible||!vehicle.clumpVisible||
        vehicle.renderAlpha==0)return;
    const auto& definition=vehicle.nativeDefinition;
    const auto meshFrame=VehicleRenderFrame(definition,
        {actor.position.x,actor.position.y,actor.position.z},actor.yaw,definition.previewMinimumZ,
        vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,false,
        vehicle.craneCarried?&vehicle.craneFrame:nullptr,vehicle.bikeVisualLean);
    const auto nativeFrame=VehicleMatrixProduct(meshFrame,definition.previewRoot);
    const auto eye=WorldCameraEye();
    const auto& world=gMissionEnvironment;
    auto lamps=VehicleLampState(gRuntime,vehicle,slot,float(world.gameMilliseconds)*.001f);
    if(world.introMissionProtected&&vehicle.scriptHandle>=0&&
       !world.cutscene.playing&&VehicleLampOperational(vehicle)) {
        const auto it=world.missionVehicles.find(vehicle.scriptHandle);
        if(it!=world.missionVehicles.end()&&it->second.alive&&!it->second.deleted&&
           (it->second.convoy||it->second.drivingToTarget||it->second.aiActive)) {
            lamps.engine=true;
            lamps.headlights=true;
        }
    }
    const auto lights=VcsVehicleLights(definition,nativeFrame,lamps,{eye.x,eye.y,eye.z});
    stopStoriesShaderProgram();
    const bool psp=gDtzArchive.isPsp();
    VcsDrawTaillightTrails(gTaillightTrails,gRuntime,slot,vehicle,actor,lights,psp);
    if(psp) {
        CVehicleLightFrame front;
        front.tailPosition=lights.headPosition;
        front.tailVisibility=lights.headVisibility;
        front.redTails=lights.whiteHeads;
        front.tailTrailStrength=.8f;
        VcsDrawTaillightTrails(gHeadlightTrails,gRuntime,slot,vehicle,actor,front,true,true);
    }
    VcsDrawVehicleLights(lights,gDtzArchive.nativeWorld(),{eye.x,eye.y,eye.z},
        [](const char* name){return LightingSprite(name);},
        gStoriesSky.state().spriteSize,gStoriesSky.previousNativeWeather()==3u?1.0f:0.0f,
        gAeroEnabled&&gAeroQuality>=2,
        gAeroEnabled&&gAeroQuality>=3&&!VcsDx::directGameplayRendering(),
        AeroUltraLowWorldGlow(gAeroEnabled,gAeroQuality,false),
        AeroUltraLowWorldGlow(gAeroEnabled,gAeroQuality,false),gStoriesSky.improvedCoronaMask());
    if(vehicle.taxiLight&&!AeroUltraLowWorldGlow(gAeroEnabled,gAeroQuality,false)&&
        !asset.model.previewPoints().empty()) {
        auto sign=asset.model.previewPoints().front();
        for(const auto& point:asset.model.previewPoints())sign.z=std::max(sign.z,point.z);
        sign.x=definition.previewRoot[12];sign.y=definition.previewRoot[13];sign.z+=.015f;
        const auto position=VehicleTransformPoint(meshFrame,{sign.x,sign.y,sign.z});
        drawVcsParticleSprites({{{position[0],position[1],position[2]}, {},
            eParticleKind::Headlight,1,1,.16f}});
    }
}

static void drawVcsRoadSkids(GLuint texture) {
    if(gRuntime.roadSkids.empty()&&gRuntime.roadSkidTrails.empty()&&gRuntime.riderTrails.empty())return;
    const auto& sky=gStoriesSky.state();
    const std::array<float,3> lighting{sky.objectAmbient.r+.5f*sky.ambient.r,
        sky.objectAmbient.g+.5f*sky.ambient.g,sky.objectAmbient.b+.5f*sky.ambient.b};
    stopStoriesShaderProgram();
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_TEXTURE_BIT);
    glDisable(GL_TEXTURE_2D);glDisable(GL_LIGHTING);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
    if(texture) {
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    }
    glBegin(GL_QUADS);
    for(const auto& skid:gRuntime.roadSkids) {
        VisitRoadSkid(skid,gRuntime.visibleArea,[](const auto& point,const auto& color,const auto& uv) {
            glColor4fv(color.data());glTexCoord2fv(uv.data());glVertex3f(point.x,point.y,point.z);
        },texture!=0);
    }
    for(const auto& trail:gRuntime.roadSkidTrails) {
        if(trail.playerSkid&&gRuntime.skidFlameHeightCm>0)continue;
        VisitRoadSkidTrail(trail,gRuntime.visibleArea,
            gRuntime.trafficClockMilliseconds,[](const auto& point,const auto& color,const auto& uv) {
                glColor4fv(color.data());glTexCoord2fv(uv.data());glVertex3f(point.x,point.y,point.z);
            },lighting);
    }
    glEnd();
    if(gRuntime.skidFlameHeightCm>0) {
        glDisable(GL_TEXTURE_2D);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        glBegin(GL_QUADS);
        const auto emitFlame=[](const auto& point,const auto& color) {
            glColor4fv(color.data());
            glVertex3f(point.x,point.y,point.z);
        };
        const bool blue=BlueRiderFlames(gRuntime);
        for(const auto& trail:gRuntime.roadSkidTrails)
            VisitSkidFlames(trail,gRuntime.visibleArea,gRuntime.trafficClockMilliseconds,
                gRuntime.skidFlameHeightCm,emitFlame,blue);
        VisitRiderTrails(gRuntime.riderTrails,gRuntime.visibleArea,
            gRuntime.trafficClockMilliseconds,gRuntime.skidFlameHeightCm,emitFlame,blue);
        glEnd();
    }
    glPopAttrib();
}

static void drawVcsEntryMarkers() {
    if(gMissionEnvironment.cutscene.playing||gMissionEnvironment.widescreen)return;
    stopStoriesShaderProgram();
    const auto selectTexture=[](GLenum unit){if(pglActiveTexture)pglActiveTexture(unit);};
    const auto renderState=VcsBeginNativeMarkers(pglActiveTexture&&!VcsDx::active(),selectTexture);
    const auto nativeMarkerTexture=[](const char* name) {
        return LightingSprite(name);
    };
    const auto renderFocus=WorldRenderFocus();
    const auto markerIsNearby=[&](CVector point) {
        return std::hypot(point.x-renderFocus.x,point.y-renderFocus.y)<90;
    };
    const auto arrow=[&](CVector point,std::array<uint8_t,4> color={255,209,15,255}) {
        if(!markerIsNearby(point))return;
        const auto model=gNativeMarkerModels.find(1);
        if(model!=gNativeMarkerModels.end()) {
            VcsDrawNativeMarker(model->second,1,[&](const auto& drawVertex) {
                VisitNativeDoorArrow(model->second,{point.x,point.y,point.z},
                    gMissionEnvironment.gameMilliseconds,{renderFocus.x,renderFocus.y,renderFocus.z},
                    color,drawVertex);
            },nativeMarkerTexture);
        }
    };
    for(const auto& entry:gRuntime.entryExits) {
        if(gRuntime.visibleArea==entry.sourceArea&&
           EntryExitOpen(entry,gRuntime.clockHour))arrow(entry.entrance);
        if(gRuntime.visibleArea==entry.destinationArea&&
           EntryExitOpen(entry,gRuntime.clockHour,true))arrow(entry.exit);
    }
    VisitMissionWorldMarkers(gMissionEnvironment,gRuntime,gDtzArchive.nativeWorld(),
        gNativeVehicles,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gMissionVm.vcs,
        [&](const CMissionWorldMarker& marker) {
            if(!markerIsNearby({marker.position[0],marker.position[1],marker.position[2]}))return;
            const auto model=gNativeMarkerModels.find(marker.type);
            if(model==gNativeMarkerModels.end())return;
            VcsDrawNativeMarker(model->second,marker.type,[&](const auto& drawVertex) {
                if(marker.type==1u)
                    VisitNativeWorldArrow(model->second,marker.position,marker.size,marker.color,
                        marker.createdAt,gMissionEnvironment.gameMilliseconds,
                        {renderFocus.x,renderFocus.y,renderFocus.z},drawVertex);
                else
                    VisitNativeWorldCylinderSet(model->second,marker.type,marker.position,
                        marker.size,marker.color,marker.createdAt,gMissionEnvironment.gameMilliseconds,
                        {renderFocus.x,renderFocus.y,renderFocus.z},gMissionEnvironment.groundHeightAt,
                        drawVertex,0.2f);
            },nativeMarkerTexture);
        });
    for(const auto& marker:gMissionEnvironment.markers) {
        if(!MissionMarkerVisibleInArea(marker,gRuntime.visibleArea,gMissionVm.vcs)||
            !markerIsNearby({marker.x,marker.y,marker.z}))continue;
        if(!std::isfinite(marker.radius)||marker.radius<=0)continue;
        if(marker.type==5u||marker.type==6u||marker.type==7u) {
            const auto model=gNativeMarkerModels.find(marker.type);
            if(model==gNativeMarkerModels.end())continue;
            VcsDrawNativeMarker(model->second,marker.type,[&](const auto& drawVertex) {
                VisitNativePersistentMarker(model->second,marker,gMissionEnvironment,
                    {renderFocus.x,renderFocus.y,renderFocus.z},drawVertex);
            },nativeMarkerTexture);
            continue;
        }
    }
    VcsEndNativeMarkers(renderState,selectTexture);
}
