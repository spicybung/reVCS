// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void bindVcsMissionState(CScriptWorld& environment) {
    for(auto& entry:environment.missionVehicles) {
        auto& scripted=entry.second;const int32_t slot=scripted.spawnedSlot;
        if(scripted.deleted||slot<0||size_t(slot)>=gNativeVehicles.size()||size_t(slot)>=gRuntime.vehicles.size())continue;
        const auto& vehicle=gRuntime.vehicles[size_t(slot)];
        if(vehicle.scriptHandle!=entry.first)continue;
        CaptureMissionVehicleOverrides(vehicle, gNativeVehicles[size_t(slot)], environment, entry.first);
        const auto& actor=gNativeVehicles[size_t(slot)];
        if(!scripted.movedByScript) {scripted.x=actor.position.x;scripted.y=actor.position.y;scripted.z=actor.position.z;}
        if(!scripted.headingChangedByScript)scripted.heading=actor.yaw-90.0f;
        if(!scripted.velocityChangedByScript) {
            const float angle=actor.yaw*.0174532925199433f,c=std::cos(angle),s=std::sin(angle);
            scripted.speed=vehicle.speed;
            scripted.velocity={c*vehicle.speed-s*vehicle.lateralSpeed,s*vehicle.speed+c*vehicle.lateralSpeed,vehicle.verticalSpeed};
        }
        if(!scripted.healthChangedByScript) {scripted.health=vehicle.health;scripted.alive=vehicle.health>0;}
        if(slot==gRuntime.occupiedVehicle&&gRuntime.playerVehicleSeat<0)scripted.driver=0;
        else if(scripted.driver==0)scripted.driver=-1;
    }
    environment.x=gPlayerWorldX;environment.y=gPlayerWorldY;environment.z=gPlayerWorldZ;
    environment.modelsKilledByPlayer=gRuntime.modelsKilledByPlayer;
    environment.heading=gPlayerHeading-90.0f;environment.health=gRuntime.health;
    environment.armour=gRuntime.armour;environment.hour=gRuntime.clockHour;
    environment.playerArrested=gRuntime.busted;
    environment.money=gRuntime.money;environment.wanted=gRuntime.wanted;
    environment.maxWanted=gRuntime.maxWanted;
    if(!environment.playerPositionFrozen)environment.control=gRuntime.playerControl;
    CaptureMissionWeapons(gRuntime,environment);
    if(!environment.radioChannelChanged) {
        const bool vcs=gMissionVm.vcs;
        environment.radioChannel=9;
        if(gRuntime.radioEnabled&&gRadioStation<gRadioStations.size()&&
            (gScriptRadio||gRuntime.occupiedVehicle>=0)) {
            const auto& key=gRadioStations[gRadioStation].key;
            for(int channel=0;channel<(9);++channel)
                if(key==RadioChannelKey(channel,vcs)) {
                    environment.radioChannel=channel;break;
                }
        }
    }
    environment.area=gRuntime.visibleArea;
    if(!environment.playerWarped) {
        environment.inVehicle=gRuntime.occupiedVehicle>=0;
        environment.playerPassengerSeat=gRuntime.playerVehicleSeat;
        environment.playerVehicleTransition=gRuntime.vehicleAction!=eVehicleAction::None;
        environment.occupiedVehicleModel=-1;environment.occupiedMissionVehicle=-1;
    }
    if(!environment.playerWarped&&environment.inVehicle&&
        size_t(gRuntime.occupiedVehicle)<gRuntime.vehicles.size()) {
        environment.occupiedMissionVehicle=gRuntime.vehicles[size_t(gRuntime.occupiedVehicle)].scriptHandle;
        const auto model=gRuntime.vehicles[size_t(gRuntime.occupiedVehicle)].model;
        if(model<gRuntime.modelDefinitions.size())
            environment.occupiedVehicleModel=int32_t(gRuntime.modelDefinitions[model].modelId);
    }
    gMissionVm.environment=&environment;
    // # Queries must observe this frame's collision/weapon damage. Do not overwrite a script write awaiting its runtime binding.
    for(auto& entry:environment.missionVehicles) {
        auto& scripted=entry.second;
        if(scripted.spawnedSlot<0)continue;
        const size_t slot=size_t(scripted.spawnedSlot);
        if(slot<gRuntime.vehicles.size()&&gRuntime.vehicles[slot].scriptHandle==entry.first) {
            if(!scripted.healthChangedByScript) {
                scripted.health=gRuntime.vehicles[slot].health;
                scripted.alive=!scripted.deleted&&scripted.health>0;
            }
            if(!scripted.movedByScript)scripted.speed=gRuntime.vehicles[slot].speed;
        }
    }
    environment.audioSubsystemEnabled=true;
    environment.currentRadioChannel=[] {
        const bool vcs = gDtzArchive.gameVariant() == eDtzGameVariant::Vcs;
        const auto occupied=gRuntime.occupiedVehicle;
        if(!gScriptRadio&&occupied>=0&&size_t(occupied)<gRuntime.vehicles.size()&&
            (!gRuntime.radioEnabled||!gMissionEnvironment.radioEnabled||
            gRuntime.health<=0||gRuntime.busted||!VcsRadio::vehicleHasRadio(
                int32_t(gRuntime.vehicles[size_t(occupied)].nativeDefinition.modelId))))return 9;
        if (OccupiedVehicleUsesPoliceRadio(gRuntime))
            return PoliceRadioChannel(vcs);
        if((!gScriptRadio&&gRuntime.occupiedVehicle<0)||
            gRadioStation>=gRadioStations.size())return 9;
        const auto& key=gRadioStations[gRadioStation].key;
        if(gDtzArchive.isPsp()&&key=="usertracks"&&!gUserTracks.empty())return 111;
        return RadioStationOrder(key,vcs);
    };
    environment.currentRadioChannelPosition=[](int32_t channel) {
        return gRadioBroadcast.savedPosition(channel,gDtzArchive.isPsp());
    };
    environment.speed = environment.inVehicle && gRuntime.occupiedVehicle >= 0 &&
        size_t(gRuntime.occupiedVehicle) < gRuntime.vehicles.size() ?
        gRuntime.vehicles[size_t(gRuntime.occupiedVehicle)].speed : gRuntime.movementSpeed;
    // # Preserve fractional frame time for native +=@/-=@ and aim smoothing before the first foreground/MAIN script executes.
    UpdateAdrenaline(gRuntime);
    environment.nativeTimeScaleSource=[] {
        return AdrenalineTimeScale(gRuntime,gMissionEnvironment.nativeTimeScale);
    };
    environment.missionFlagSet=[] {
        const auto& globals=gMissionProgram.active()?gMissionProgram.persistentSaveGlobals():
            gMissionVm.globals;
        const int32_t flag=gMissionEnvironment.declaredMissionFlag;
        return flag>=0&&size_t(flag)<globals.size()&&globals[size_t(flag)]==1;
    };
}
