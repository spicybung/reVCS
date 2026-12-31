// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void bindVcsVehicleCamera(CScriptWorld& environment) {
    environment.activeVehicleCameraClass = [] {
        const auto slot = gRuntime.occupiedVehicle;
        if (slot < 0 || size_t(slot) >= gRuntime.vehicles.size()) {
            return -1;
        }
        const uint32_t flags = gRuntime.vehicles[size_t(slot)].nativeDefinition.modelFlags;
        if (flags & 0x01000000u) {
            return 2;
        }
        if (flags & 0x02000000u) {
            return 3;
        }
        if (flags & 0x04000000u) {
            return 5;
        }
        return flags & 0x08000000u ? 4 : 1;
    };
}

static void bindVcsVehicleQueries(CScriptWorld& environment) {
    environment.vehicleNativeType=[](int32_t handle) {
        const auto found=gMissionEnvironment.missionVehicles.find(handle);
        if(found==gMissionEnvironment.missionVehicles.end())return int32_t(-1);
        return int32_t(DecodeVehicleDefinition(gDtzArchive.unpackedBytes(),
            uint32_t(found->second.model),gMissionVm.vcs).nativeType);
    };
    environment.vehicleHandlingClass=[](int32_t handle) {
        const auto found=gMissionEnvironment.missionVehicles.find(handle);
        if(found==gMissionEnvironment.missionVehicles.end())return int32_t(-1);
        const auto definition=DecodeVehicleDefinition(gDtzArchive.unpackedBytes(),
            uint32_t(found->second.model),gMissionVm.vcs);
        if(!definition.hasNativeHandling)return int32_t(-1);
        const uint32_t flags=definition.modelFlags;
        return flags&0x01000000u?2:flags&0x02000000u?3:flags&0x04000000u?5:flags&0x08000000u?4:1;
    };
    environment.vehicleFlightAvailable=[](int32_t handle) {
        const auto found=gMissionEnvironment.missionVehicles.find(handle);
        if(found==gMissionEnvironment.missionVehicles.end())return false;
        return DecodeVehicleDefinition(gDtzArchive.unpackedBytes(),
            uint32_t(found->second.model),gMissionVm.vcs).hasNativeFlyingHandling;
    };
    environment.vehicleBoundingSphere=[](int32_t handle, std::array<float,3>& center, float& radius) {
        const auto& world=gMissionEnvironment;
        const auto found=world.missionVehicles.find(handle);
        if(found==world.missionVehicles.end())return false;
        CVector local;
        std::array<float,16> matrix{};
        if(!NativeModelSphere(found->second.model,local,radius)||
            !world.vehicleWorldMatrix||!world.vehicleWorldMatrix(handle,matrix))return false;
        center={matrix[12]+matrix[0]*local.x+matrix[4]*local.y+matrix[8]*local.z,
            matrix[13]+matrix[1]*local.x+matrix[5]*local.y+matrix[9]*local.z,
            matrix[14]+matrix[2]*local.x+matrix[6]*local.y+matrix[10]*local.z};
        return std::isfinite(radius)&&radius>=0;
    };
    environment.vehicleWaterHeight=[](float x, float y, float& height) {
        return NativeWaterHeight(gDtzArchive.nativeWorld(), x, y, height);
    };
    environment.vehicleOnScreen=[](int32_t handle)->int32_t {
        const auto& world=gMissionEnvironment;
        const auto found=world.missionVehicles.find(handle);
        if(found==world.missionVehicles.end()||!world.sphereOnScreen)return -1;
        CVector local{};float radius=0;std::array<float,16> matrix{};
        if(!NativeModelSphere(found->second.model,local,radius)||
            !world.vehicleWorldMatrix||!world.vehicleWorldMatrix(handle,matrix))return -1;
        return world.sphereOnScreen({matrix[12]+matrix[0]*local.x+matrix[4]*local.y+matrix[8]*local.z,
            matrix[13]+matrix[1]*local.x+matrix[5]*local.y+matrix[9]*local.z,
            matrix[14]+matrix[2]*local.x+matrix[6]*local.y+matrix[10]*local.z},radius)?1:0;
    };
}

static void bindVcsVehicleTasks(CScriptWorld& environment) {
    environment.vehicleOnFire=[](int32_t handle) {
        const auto found=gMissionEnvironment.missionVehicles.find(handle);
        if(found==gMissionEnvironment.missionVehicles.end())return false;
        const int32_t slot=found->second.spawnedSlot;
        return slot>=0&&size_t(slot)<gRuntime.vehicles.size()&&
            gRuntime.vehicles[size_t(slot)].scriptHandle==handle&&gRuntime.vehicles[size_t(slot)].burning;
    };
    environment.setAllVehicleDamageEnabled=[](bool enabled) {
        for(auto& vehicle:gRuntime.vehicles) {
            vehicle.canBeDamaged=enabled;
            if(!enabled) {vehicle.health=std::max(vehicle.health,301.0f);vehicle.burning=false;vehicle.engineFireSpent=true;}
        }
    };
    environment.acquireVehicleDriver=[](int32_t handle)->int32_t {
        auto& world=gMissionEnvironment;
        const auto found=world.missionVehicles.find(handle);
        if(found==world.missionVehicles.end())return -2;
        auto& car=found->second;
        if(car.driver>=0)return car.driver;
        if(world.inVehicle&&world.occupiedMissionVehicle==handle&&world.playerPassengerSeat<0)
            return 0;
        const int32_t slot=car.spawnedSlot;
        if(slot<0||size_t(slot)>=gRuntime.vehicles.size()||size_t(slot)>=gNativeVehicles.size())return -1;
        auto& vehicle=gRuntime.vehicles[size_t(slot)];
        if(vehicle.scriptHandle!=handle)return -2;
        if(!vehicle.hasDriver)return -1;
        const int32_t driver=PromoteCarjackDriver(gRuntime,size_t(slot),
            gNativeVehicles[size_t(slot)],{car.x,car.y,car.z});
        return driver<0?-2:driver;
    };
    environment.vehicleOrientationAndSpeed=[](int32_t handle) {
        const auto found=gMissionEnvironment.missionVehicles.find(handle);
        if(found==gMissionEnvironment.missionVehicles.end())return std::array<float,3>{1,0,0};
        const int32_t slot=found->second.spawnedSlot;
        if(slot<0||size_t(slot)>=gRuntime.vehicles.size())return std::array<float,3>{1,0,0};
        const auto& vehicle=gRuntime.vehicles[size_t(slot)];
        if(vehicle.scriptHandle!=handle)return std::array<float,3>{1,0,0};
        const float radians=0.0174532925199433f;
        const float up=std::cos((vehicle.bodyRoll-vehicle.roadRoll)*radians)*
            std::cos((vehicle.bodyPitch+vehicle.roadPitch)*radians);
        const float speed=std::sqrt(vehicle.speed*vehicle.speed+vehicle.lateralSpeed*vehicle.lateralSpeed+
            vehicle.verticalSpeed*vehicle.verticalSpeed)/50.0f;
        const float turn=std::sqrt(vehicle.yawVelocity*vehicle.yawVelocity+
            vehicle.springRollVelocity*vehicle.springRollVelocity+
            vehicle.springPitchVelocity*vehicle.springPitchVelocity)/50.0f;
        return std::array<float,3>{up,speed,turn};
    };
    environment.acquireAmbientVehicle=[](const std::array<float,4>& bounds,int32_t model) -> int32_t {
        auto& world=gMissionEnvironment;
        for(size_t count=std::min(gNativeVehicles.size(),gRuntime.vehicles.size());count>0;--count) {
            const size_t slot=count-1;
            auto& vehicle=gRuntime.vehicles[slot];const auto& actor=gNativeVehicles[slot];
            if(vehicle.scriptHandle>=0||vehicle.health<=0||int(slot)==gRuntime.occupiedVehicle||actor.water||
                vehicle.nativeDefinition.domain!=eVehicleDomain::Road)continue;
            const int32_t id=int32_t(vehicle.nativeDefinition.modelId);
            if(model>=0&&model!=id)continue;
            if(actor.position.x<bounds[0]||actor.position.x>bounds[2]||
                actor.position.y<bounds[1]||actor.position.y>bounds[3])continue;
            if(world.nextMissionVehicleHandle==INT32_MAX)return -1;
            const int32_t handle=world.nextMissionVehicleHandle++;
            CScriptWorld::VehicleScriptState state;
            state.model=id;state.spawnedSlot=int32_t(slot);state.x=actor.position.x;
            state.y=actor.position.y;state.z=actor.position.z;state.heading=actor.yaw-90.0f;
            state.health=vehicle.health;state.speed=vehicle.speed;state.ambientOrigin=true;
            state.canBeDamaged=vehicle.canBeDamaged;state.onlyDamagedByPlayer=vehicle.onlyDamagedByPlayer;state.damageProofs=vehicle.damageProofs;state.heavy=vehicle.heavy;
            if(!vehicle.nativeDefinition.vcsModelLayout&&vehicle.nativeDefinition.nativeType==1) {
                state.engineOn=vehicle.engineOn;state.autoPilotMission=vehicle.parked?0:1;
                state.cruiseSpeed=vehicle.parked?20.0f*50.0f/60.0f:5.0f;
                state.scriptStatus=int32_t(slot)==gRuntime.occupiedVehicle?0:vehicle.parked?4:2;
                state.boatAnchored=vehicle.boatAnchored;state.boatAnchorHeading=vehicle.boatAnchorHeading;
            }
            world.missionVehicles.emplace(handle,state);vehicle.scriptHandle=handle;
            CaptureMissionVehicleOverrides(vehicle, actor, world, handle);
            return handle;
        }
        return -1;
    };
    environment.findScriptVehiclesInArea=[](const std::array<float,4>& bounds,int32_t model,uint32_t flags) {
        using World=CScriptWorld;
        auto& world=gMissionEnvironment;
        std::vector<int32_t> result;
        const auto inside=[&](float x,float y) {
            return x>=bounds[0]&&x<=bounds[2]&&y>=bounds[1]&&y<=bounds[3];
        };
        // # Script-created vehicles already exist before their renderer slot is allocated later in this frame.
        for(auto entry=world.missionVehicles.rbegin();entry!=world.missionVehicles.rend();++entry) {
            const auto& vehicle=entry->second;
            if(vehicle.spawnedSlot>=0||vehicle.deleted||!inside(vehicle.x,vehicle.y)||
                (model>=0&&vehicle.model!=model)||
                ((flags&World::VehicleAreaAmbient)&&vehicle.persistent)||
                ((flags&World::VehicleAreaAlive)&&vehicle.health<=0))continue;
            if(flags&World::VehicleAreaRoad) {
                bool road=false;
                if(ensureVcsPlayTestVehicleModel(uint32_t(vehicle.model)))
                    for(const auto& asset:gVehicleAssets)
                        if(int32_t(asset.vehicleDefinition.modelId)==vehicle.model) {
                            road=asset.vehicleDefinition.domain==eVehicleDomain::Road;break;
                        }
                if(!road)continue;
            }
            result.push_back(entry->first);
        }
        for(size_t count=std::min(gNativeVehicles.size(),gRuntime.vehicles.size());count>0;--count) {
            const size_t slot=count-1;
            auto& vehicle=gRuntime.vehicles[slot];const auto& actor=gNativeVehicles[slot];
            const auto scripted=world.missionVehicles.find(vehicle.scriptHandle);
            if(scripted!=world.missionVehicles.end()&&scripted->second.deleted)continue;
            if((flags&World::VehicleAreaAmbient)&&(vehicle.generator>=0||vehicle.savedGarage>=0||
                (vehicle.scriptHandle>=0&&(scripted==world.missionVehicles.end()||scripted->second.persistent))))continue;
            if((flags&World::VehicleAreaRoad)&&vehicle.nativeDefinition.domain!=eVehicleDomain::Road)continue;
            if((flags&World::VehicleAreaAlive)&&vehicle.health<=0)continue;
            const int32_t id=int32_t(vehicle.nativeDefinition.modelId);
            if(model>=0&&model!=id)continue;
            const bool moved=scripted!=world.missionVehicles.end()&&scripted->second.movedByScript;
            const float x=moved?scripted->second.x:actor.position.x,y=moved?scripted->second.y:actor.position.y;
            if(!inside(x,y))continue;
            if(scripted!=world.missionVehicles.end()) {result.push_back(scripted->first);continue;}
            if(world.nextMissionVehicleHandle==INT32_MAX)break;
            const int32_t handle=world.nextMissionVehicleHandle++;
            World::VehicleScriptState state;
            state.model=id;state.spawnedSlot=int32_t(slot);state.x=actor.position.x;
            state.y=actor.position.y;state.z=actor.position.z;state.heading=actor.yaw-90;
            state.health=vehicle.health;state.alive=vehicle.health>0;state.speed=vehicle.speed;
            state.persistent=false;
            state.canBeDamaged=vehicle.canBeDamaged;state.onlyDamagedByPlayer=vehicle.onlyDamagedByPlayer;state.damageProofs=vehicle.damageProofs;state.heavy=vehicle.heavy;
            if(!vehicle.nativeDefinition.vcsModelLayout&&vehicle.nativeDefinition.nativeType==1) {
                state.engineOn=vehicle.engineOn;state.autoPilotMission=vehicle.parked?0:1;
                state.cruiseSpeed=vehicle.parked?20.0f*50.0f/60.0f:5.0f;
                state.scriptStatus=int32_t(slot)==gRuntime.occupiedVehicle?0:vehicle.parked?4:2;
                state.boatAnchored=vehicle.boatAnchored;state.boatAnchorHeading=vehicle.boatAnchorHeading;
            }
            world.missionVehicles.emplace(handle,state);vehicle.scriptHandle=handle;
            result.push_back(handle);
        }
        return result;
    };
    environment.setAllCarsDamageable=[](bool enabled) {
        for(size_t slot=0;slot<gNativeVehicles.size()&&slot<gRuntime.vehicles.size();++slot) {
            gRuntime.vehicles[slot].canBeDamaged=enabled;
            const auto& position=gNativeVehicles[slot].position;
            if(!enabled&&std::hypot(position.x-gPlayerWorldX,position.y-gPlayerWorldY,position.z-gPlayerWorldZ)<4000)
                ExtinguishGameVehicle(gRuntime,slot);
        }
    };
    environment.prepareCharacterVehicleTask=[](int32_t handle,
        CScriptWorld::CharacterVehicleTask& task,std::string& error) {
        const auto car=gMissionEnvironment.missionVehicles.find(task.vehicle);
        if(car==gMissionEnvironment.missionVehicles.end()||
            !ensureVcsPlayTestVehicleModel(uint32_t(car->second.model))) {
            error="Load the vehicle model before assigning the character to it.";return false;
        }
        if(!PrepareVehicleTask(gMissionEnvironment,gRuntime,
            gDtzArchive.nativeWorld(),gNativeVehicles,handle,task,
            [](const std::string& action,const CVehicleDefinition& definition,bool right,int32_t seat) {
                auto options=gPedestrianAnimation.vehicleAnimationOptions(definition);
                options.rightHandSide=right;options.passenger=seat>=0;options.rearDoor=seat>=1;
                return gPedestrianAnimation.vehicleActionDuration(action,options,true);
            },error,[](const CVehicleDefinition& definition,std::array<float,3>& root) {
                const auto options=gPedestrianAnimation.vehicleAnimationOptions(definition);
                return ReadVcsVehicleEntryRoot(gDtzArchive.unpackedBytes(),options.animationGroup,root);
            }))return false;
        const auto ped=gMissionEnvironment.missionCharacters.find(handle);
        if(ped==gMissionEnvironment.missionCharacters.end()) {
            error="Vehicle transition character is unavailable.";return false;
        }
        auto actor=gMissionCharacterAssets.find(ped->second.model);
        if(actor==gMissionCharacterAssets.end()) {
            std::string name;
            if(!MissionModelAssetName(ped->second.model,name)) {
                error="Vehicle transition pedestrian model name is unavailable.";return false;
            }
            std::vector<CGameModel> loaded;
            if(!LoadWindowsGameplayModels(gDtzArchive,{name},loaded,error)||loaded.empty()) {
                if(error.empty())error="Vehicle transition pedestrian model is unavailable.";
                return false;
            }
            actor=gMissionCharacterAssets.emplace(ped->second.model,std::move(loaded.front())).first;
        }
        const auto definition=std::find_if(gRuntime.modelDefinitions.begin(),
            gRuntime.modelDefinitions.end(),[&](const auto& vehicle) {
                return vehicle.modelId==uint32_t(car->second.model);
            });
        if(definition==gRuntime.modelDefinitions.end()) {
            error="Vehicle transition definition is unavailable.";return false;
        }
        return VerifyScriptVehicleTaskAnimations(gPedestrianAnimation,
            actor->second.model,task,*definition,error);
    };
    environment.prepareRemoteVehicle=[](int32_t model,std::string& error) {
        if(!ensureVcsPlayTestVehicleModel(uint32_t(model))) {
            error="Remote vehicle model is unavailable.";return false;
        }
        for(const auto& definition:gRuntime.modelDefinitions)
            if(definition.modelId==uint32_t(model)) {
                if(definition.nativeType==0&&definition.domain==eVehicleDomain::Road)return true;
                error="Remote control currently supports cars only. Aircraft are not supported yet.";return false;
            }
        error="Remote vehicle definition is unavailable.";return false;
    };
    environment.vehicleAttachmentFrame=[](int32_t handle,std::array<float,16>& frame) {
        const auto found=gMissionEnvironment.missionVehicles.find(handle);
        if(found==gMissionEnvironment.missionVehicles.end()||found->second.deleted||
            !ensureVcsPlayTestVehicleModel(uint32_t(found->second.model)))return false;
        const auto& car=found->second;
        const auto definition=std::find_if(gRuntime.modelDefinitions.begin(),
            gRuntime.modelDefinitions.end(),[&](const auto& value){return value.modelId==uint32_t(car.model);});
        if(definition==gRuntime.modelDefinitions.end())return false;
        std::array<float,3> position{car.x,car.y,car.z};float yaw=car.heading+90;
        float suspension=0,roll=0,pitch=0;
        {roll=car.rotation[0];pitch=car.rotation[1];}
        if(car.spawnedSlot>=0&&size_t(car.spawnedSlot)<gNativeVehicles.size()&&
            size_t(car.spawnedSlot)<gRuntime.vehicles.size()&&
            gRuntime.vehicles[size_t(car.spawnedSlot)].scriptHandle==handle) {
            const auto& vehicle=gRuntime.vehicles[size_t(car.spawnedSlot)];
            const auto& actor=gNativeVehicles[size_t(car.spawnedSlot)];
            if(vehicle.craneCarried) {frame=vehicle.craneFrame;return true;}
            if(!car.movedByScript)position={actor.position.x,actor.position.y,actor.position.z};
            suspension=vehicle.suspension;
            {
                if(!car.headingChangedByScript)yaw=actor.yaw;
                if(!car.rotationChangedByScript) {
                    roll=vehicle.bodyRoll-vehicle.roadRoll;
                    pitch=vehicle.bodyPitch+vehicle.roadPitch;
                }
            }
        }
        frame=VehicleMatrixProduct(VehicleMeshFrame(*definition,position,yaw,
            definition->previewMinimumZ,suspension,roll,pitch,definition->domain==eVehicleDomain::Water),
            definition->previewRoot);
        return true;
    };
}

static void bindVcsVehicleTraffic(CScriptWorld& environment) {
    environment.vehicleIsBoat=[](int32_t handle) {
        const auto car=gMissionEnvironment.missionVehicles.find(handle);
        if(car==gMissionEnvironment.missionVehicles.end()||
            !ensureVcsPlayTestVehicleModel(uint32_t(car->second.model)))return false;
        for(const auto& definition:gRuntime.modelDefinitions)
            if(definition.modelId==uint32_t(car->second.model))return definition.nativeType==1;
        return false;
    };
    environment.configureCarMission=[](int32_t handle,int32_t mission,std::string& error) {
        const auto car=gMissionEnvironment.missionVehicles.find(handle);
        if(car==gMissionEnvironment.missionVehicles.end()||
            !ensureVcsPlayTestVehicleModel(uint32_t(car->second.model))) {
            error="Load the vehicle before starting its driving task.";return false;
        }
        bool road=false;
        for(const auto& definition:gRuntime.modelDefinitions)
            if(definition.modelId==uint32_t(car->second.model)) {
                if(mission==14) {
                    if(definition.nativeType==1&&definition.hasNativeHandling&&definition.hasNativeBoatHandling&&
                        definition.collision)return true;
                    error="The boat's engine, handling and collision data must be loaded before it can move.";return false;
                }
                if(definition.domain!=eVehicleDomain::Road&&definition.domain!=eVehicleDomain::Water) {
                    error="Car mission requires implemented ground or boat physics.";return false;
                }
                road=definition.domain==eVehicleDomain::Road;break;
            }
        if(mission!=1)return true;
        CTrafficActor route;route.vehicle=true;route.water=!road;
        route.position={car->second.x,car->second.y,car->second.z};route.yaw=car->second.heading+90;
        if(JoinMissionCarWithRoad(gDtzArchive.nativeWorld().paths,route))return true;
        error="There is no connected road route for this driving task.";return false;
    };
    environment.constructMissionVehicle=[](int32_t handle,std::string& error) {
        return constructVcsMissionVehicle(handle,error);
    };
    environment.clearVehicleSpawnSpace=[](int32_t handle) {
        const size_t previousCars=gNativeVehicles.size();
        ClearMissionVehicleSpace(gRuntime,gNativeVehicles,
            gMissionEnvironment,gDtzArchive.nativeWorld(),handle);
        refreshVcsClearedActorPresentation(previousCars,gNativePedestrians.size());
    };
    environment.explodeMissionVehicle=[](int32_t handle) {
        BlowUpMissionVehicle(gRuntime,gNativeVehicles,gNativePedestrians,handle);
    };
    environment.removeVehicleDriver=[](int32_t handle,const std::array<float,3>& door) {
        CVector player{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
        if(RemoveScriptCarjackDriver(gRuntime,gNativeVehicles,
            handle,door,player,gPlayerHeading)) {
            gPlayerWorldX=player.x;gPlayerWorldY=player.y;gPlayerWorldZ=player.z;
        }
    };
    environment.updateVehicleTaskDoor=[](int32_t handle,int32_t seat,unsigned phase,float seconds) {
        const auto car=gMissionEnvironment.missionVehicles.find(handle);
        if(car==gMissionEnvironment.missionVehicles.end()||car->second.spawnedSlot<0)return;
        const size_t slot=size_t(car->second.spawnedSlot);
        if(slot>=gRuntime.vehicles.size()||gRuntime.vehicles[slot].scriptHandle!=handle)return;
        bool right=seat>=0&&seat%2==0;
        bool quick=false;
        for(const auto& task:gMissionEnvironment.characterVehicleTasks)
            if(task.second.vehicle==handle&&task.second.seat==seat&&task.second.animating) {
                right=task.second.rightHandSide;quick=task.second.quickJack;break;
            }
        if(slot<gNativeVehicles.size())
            UpdateGameVehicleDoor(gRuntime,slot,gNativeVehicles[slot].position,
                seat<0?0u:unsigned(seat+1),right,eVehiclePhase(phase),seconds,quick);
    };
    environment.queueVehicleCarjackSpeech=[](int32_t speaker,const std::array<float,3>& position,bool victim) {
        const int runtimeSpeaker=speaker==(0)?-1:
            int(gRuntime.pedestrians.size())+speaker;
        QueueCarjackSpeech(gRuntime,runtimeSpeaker,
            {position[0],position[1],position[2]},victim);
    };
    environment.queueVehicleCarjackImpact=[](int32_t speaker,const std::array<float,3>& position,bool kick) {
        const int runtimeSpeaker=speaker==(0)?-1:
            int(gRuntime.pedestrians.size())+speaker;
        QueueVehicleCarjackImpact(gRuntime,
            {position[0],position[1],position[2]},kick,runtimeSpeaker);
    };
    environment.findVehicleToSteal=[](const std::array<float,3>& origin,float radius)->int32_t {
        auto& world=gMissionEnvironment;
        size_t selected=SIZE_MAX;
        for(size_t slot=0;slot<gRuntime.vehicles.size()&&slot<gNativeVehicles.size();++slot) {
            const auto& vehicle=gRuntime.vehicles[slot];
            const auto& actor=gNativeVehicles[slot];
            if(vehicle.scriptHandle>=0||vehicle.health<=0||std::fabs(vehicle.speed)>.1f||
                vehicle.nativeDefinition.domain!=eVehicleDomain::Road||
                (vehicle.doorLock!=0&&vehicle.doorLock!=1))continue;
            const float distance=std::hypot(actor.position.x-origin[0],actor.position.y-origin[1],actor.position.z-origin[2]);
            if(distance<radius) {radius=distance;selected=slot;}
        }
        if(selected==SIZE_MAX||world.nextMissionVehicleHandle==INT32_MAX)return -1;
        auto& vehicle=gRuntime.vehicles[selected];
        const auto& actor=gNativeVehicles[selected];
        CScriptWorld::VehicleScriptState state;
        state.model=int32_t(vehicle.nativeDefinition.modelId);state.spawnedSlot=int32_t(selected);
        state.x=actor.position.x;state.y=actor.position.y;state.z=actor.position.z;state.heading=actor.yaw-90;
        state.health=vehicle.health;state.speed=vehicle.speed;state.ambientOrigin=true;state.persistent=false;
        const int32_t handle=world.nextMissionVehicleHandle++;
        world.missionVehicles.emplace(handle,state);vehicle.scriptHandle=handle;
        CaptureMissionVehicleOverrides(vehicle,actor,world,handle);
        return handle;
    };
}
