// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

// # This is included after traceMissionVehicles and the script-object trace helper.
void UpdateVcsVehicleSeaMines(CGame& runtime,
    const CWorld& nativeWorld) {
    if(!runtime.missionEnvironment||runtime.coopGuest)return;
    auto& world=*runtime.missionEnvironment;
    if(!VcsPadState(world,15)||!world.vehicleWorldMatrix)return;
    const auto weapon=std::find_if(runtime.weapons.begin(),runtime.weapons.end(),
        [](const auto& definition){return definition.nativeId==15;});
    if(weapon==runtime.weapons.end())return;
    for(const auto& entry:world.missionVehicles) {
        const int32_t handle=entry.first;
        const auto& scripted=entry.second;
        if(!scripted.vcsSeaMineLauncher||scripted.deleted)continue;
        if(scripted.spawnedSlot<0||size_t(scripted.spawnedSlot)>=runtime.vehicles.size())continue;
        const int slot=scripted.spawnedSlot;
        const auto& vehicle=runtime.vehicles[size_t(slot)];
        if(vehicle.scriptHandle!=handle||vehicle.nativeDefinition.domain!=eVehicleDomain::Water)continue;
        const bool playerDriving=runtime.occupiedVehicle==slot&&runtime.playerVehicleSeat<0;
        const bool playerStatus=scripted.scriptStatus>=0?scripted.scriptStatus==0:playerDriving;
        if(!playerStatus||(!playerDriving&&!vehicle.hasDriver&&!vehicle.missionDriver&&scripted.driver<0))continue;
        std::array<float,16> matrix{};
        CVcsVehicleSeaMineLaunch launch;
        if(!world.vehicleWorldMatrix(handle,matrix)||matrix[10]<-.6f||
            !VcsVehicleSeaMineLaunch(matrix,launch))continue;
        float fraction=TraceNativeSegmentCategories(nativeWorld,launch.lineStart,launch.lineEnd,true,false);
        CVector normal{};
        for(const auto& object:world.objects)
            TraceScriptObject(nativeWorld,object,launch.lineStart,launch.lineEnd,fraction,normal);
        traceMissionVehicles(runtime,launch.lineStart,launch.lineEnd,fraction,normal,slot);
        if(fraction<1.0f)continue;
        const auto empty=std::find_if(world.scriptProjectiles.begin(),world.scriptProjectiles.end(),
            [](const auto& projectile){return !projectile.active;});
        if(empty==world.scriptProjectiles.end())continue;
        CScriptWorld::ScriptProjectile projectile;
        projectile.active=true;projectile.weaponType=15;
        projectile.position={launch.position.x,launch.position.y,launch.position.z};
        projectile.velocity={launch.velocity.x,launch.velocity.y,launch.velocity.z};
        projectile.source={CScriptWorld::DamageSourceKind::Vehicle,handle};
        projectile.yaw=launch.yaw;
        *empty=projectile;
    }
}
