// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/vehicles/VehicleSystems.h"
#include "src/control/Garages.h"
#include "src/core/Game.h"
#include "src/vehicles/VehicleOccupants.h"
#include "src/control/ScriptObjectContact.h"

inline bool FindVcsGarageDoorInstances(const std::vector<uint8_t>& data,
    const CWorld& native,std::vector<const CNativeCollisionInstance*>& instances,
    std::string& error) {
    const auto models=NativeGarageDoorModels(data);
    if(models.empty()||native.instances.empty()) {
        error="Garage doors require the original VCS model-index table and placements.";
        return false;
    }
    instances.clear();
    for(const auto& instance:native.instances)
        if(models.count(int32_t(instance.originalModelId)))instances.push_back(&instance);
    return true;
}

inline bool PrepareVcsGarageDoors(const std::vector<const CNativeCollisionInstance*>& instances,
    const CWorld& native,const CScriptWorld::Garage& garage,
    CScriptWorld::GarageDoorState& state,std::string& error) {
    CScriptWorld::GarageDoorState decoded;
    for(const auto* candidate:instances) {
        const auto& instance=*candidate;
        const auto& original=instance.originalMatrix;
        if(original[15]!=1||
            !GarageContainsPoint(garage,{original[12],original[13],original[14]},1.5f))continue;
        const auto collision=native.collisionModels.find(instance.originalModelId);
        if(collision==native.collisionModels.end()) {
            error="Native garage door has no original collision bounds.";return false;
        }
        if(decoded.doors.empty())decoded.height=collision->second.maximum.z-collision->second.minimum.z-.1f;
        decoded.doors.push_back({uint64_t(instance.poolHeader)<<32|instance.poolIndex,
            instance.originalModelId,original});
    }
    if(garage.swingDoor)decoded.height=decoded.height*.5f-.1f;
    if(!std::isfinite(decoded.height)||decoded.height<=0||decoded.doors.size()>2) {
        error="Native garage door placement or travel is invalid.";return false;
    }
    decoded.state=garage.state;
    decoded.position=std::clamp(garage.doorPosition,0.0f,1.0f)*decoded.height;
    state=std::move(decoded);error.clear();return true;
}

inline bool PrepareVcsGarageDoors(const std::vector<uint8_t>& data,
    const CWorld& native,const CScriptWorld::Garage& garage,
    CScriptWorld::GarageDoorState& state,std::string& error) {
    std::vector<const CNativeCollisionInstance*> instances;
    return FindVcsGarageDoorInstances(data,native,instances,error)&&
        PrepareVcsGarageDoors(instances,native,garage,state,error);
}

inline bool UpdateVcsGarageDoors(CScriptWorld& world,
    const std::vector<uint8_t>& data,const CWorld& native,std::string& error) {
    if(world.garages.empty())return true;
    std::vector<const CNativeCollisionInstance*> instances;
    if(!FindVcsGarageDoorInstances(data,native,instances,error))return false;
    for(const auto& garage:world.garages) {
        CScriptWorld::GarageDoorState state;
        if(!PrepareVcsGarageDoors(instances,native,garage,state,error)||
            !ApplyGarageDoors(world,garage,state,error))return false;
    }
    return true;
}

inline std::array<float,4> VcsGarageOuterBounds(const CScriptWorld::Garage& garage) {
    const auto& b=garage.bounds;
    const float lastX=b[3]+b[5]-b[0],lastY=b[4]+b[6]-b[1];
    return {std::min({b[0],b[3],b[5],lastX}),std::min({b[1],b[4],b[6],lastY}),
        std::max({b[0],b[3],b[5],lastX}),std::max({b[1],b[4],b[6],lastY})};
}

inline float VcsGarageDistanceSquared(const CScriptWorld::Garage& garage,
    const CVector& point) {
    const auto b=VcsGarageOuterBounds(garage);
    const float x=std::max({b[0]-point.x,point.x-b[2],0.0f});
    const float y=std::max({b[1]-point.y,point.y-b[3],0.0f});
    return x*x+y*y;
}

inline VehicleMatrix VcsGarageVehicleMatrix(const CTrafficActor& actor,
    const CVehicle& vehicle) {
    const auto& definition=vehicle.nativeDefinition;
    return VehicleMatrixProduct(VehicleMeshFrame(definition,
        {actor.position.x,actor.position.y,actor.position.z},actor.yaw,definition.previewMinimumZ,
        vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
        actor.water),definition.previewRoot);
}

inline bool PlayerSafehouseGarage(bool vcs,int type) {
    return VcsHideoutGarage(type);
}

inline std::pair<bool,bool> RetailGarageVehicleSpheres(const CScriptWorld::Garage& garage,
    const CTrafficActor& actor,const CVehicle& vehicle,float margin=0) {
    bool any=false,all=true;
    const auto& collision=vehicle.nativeDefinition.collision;
    if(!collision)return {false,false};
    const auto matrix=VcsGarageVehicleMatrix(actor,vehicle);
    for(const auto& sphere:collision->spheres) {
        const auto center=VehicleTransformPoint(matrix,
            {sphere.center.x,sphere.center.y,sphere.center.z});
        const bool inside=GarageContainsPoint(garage,center,sphere.radius+margin);
        any=any||inside;all=all&&inside;
    }
    return {any,all};
}

// # Distances to the six faces of the garage, measured perpendicular to each face.
struct CSafehouseFit {
    std::array<float,3> origin{},axisA{},axisB{},extent{};
    bool complete=true,seen=false;
    unsigned outside=63;
    explicit CSafehouseFit(const CScriptWorld::Garage& garage) {
        const auto& b=garage.bounds;
        origin={b[0],b[1],std::min(b[2],b[7])};
        const float ax=b[3]-b[0],ay=b[4]-b[1],bx=b[5]-b[0],by=b[6]-b[1];
        const float lenA=std::hypot(ax,ay),lenB=std::hypot(bx,by),det=ax*by-ay*bx;
        if(!std::isfinite(det)||std::abs(det)<.0001f)return;
        const float sign=std::copysign(1.0f,det);
        axisA={sign*by/lenB,-sign*bx/lenB,0};
        axisB={-sign*ay/lenA,sign*ax/lenA,0};
        extent={std::abs(det)/lenB,std::abs(det)/lenA,std::abs(b[7]-b[2])};
    }
    void include(const std::array<float,3>& point,float radius,float margin) {
        const float x=point[0]-origin[0],y=point[1]-origin[1];
        const std::array<float,3> p{x*axisA[0]+y*axisA[1],x*axisB[0]+y*axisB[1],point[2]-origin[2]};
        unsigned rejected=0;
        for(unsigned i=0;i<3;++i) {
            if(!std::isfinite(p[i])||!std::isfinite(radius)){complete=false;return;}
            complete=complete&&p[i]-radius>=-margin&&p[i]+radius<=extent[i]+margin;
            if(p[i]+radius < -margin)rejected|=1u<<(i*2);
            if(p[i]-radius > extent[i]+margin)rejected|=2u<<(i*2);
        }
        outside&=rejected;seen=true;
    }
};

inline std::pair<bool,bool> VcsGarageVehicleSpheres(const CScriptWorld::Garage& garage,
    const CTrafficActor& actor,const CVehicle& vehicle,float margin=.01f) {
    CSafehouseFit fit(garage);
    if(fit.extent[0]<=0||fit.extent[1]<=0||fit.extent[2]<=0)return {false,false};
    const auto& collision=vehicle.nativeDefinition.collision;
    const auto includeBox=[&](const auto& low,const auto& high,const auto& transform) {
        for(unsigned i=0;i<8;++i)fit.include(transform(std::array<float,3>{
            (i&1)?high.x:low.x,(i&2)?high.y:low.y,(i&4)?high.z:low.z}),0,margin);
    };
    if(collision) {
        const auto matrix=VcsGarageVehicleMatrix(actor,vehicle);
        const auto transform=[&](const auto& point){return VehicleTransformPoint(matrix,point);};
        if(collision->boundingRadius>0) {
            const auto& center=collision->boundingCenter;
            const float scale=std::max({std::hypot(matrix[0],matrix[1],matrix[2]),
                std::hypot(matrix[4],matrix[5],matrix[6]),std::hypot(matrix[8],matrix[9],matrix[10])});
            auto broad=fit;
            broad.include(transform(std::array<float,3>{center.x,center.y,center.z}),collision->boundingRadius*scale,margin);
            if(broad.outside)return {false,false};
            if(broad.complete)return {true,true};
        }
        for(const auto& s:collision->spheres)
            fit.include(transform(std::array<float,3>{s.center.x,s.center.y,s.center.z}),s.radius,margin);
        for(const auto& box:collision->boxes)includeBox(box.minimum,box.maximum,transform);
        for(const auto& tri:collision->triangles)for(const auto vertex:tri.vertices) {
            if(vertex>=collision->vertices.size())return {false,false};
            const auto& p=collision->vertices[vertex];fit.include(transform(std::array<float,3>{p.x,p.y,p.z}),0,margin);
        }
        if(!fit.seen&&collision->maximum.x>collision->minimum.x&&collision->maximum.y>collision->minimum.y)
            includeBox(collision->minimum,collision->maximum,transform);
    }
    if(!fit.seen) {
        const float angle=actor.yaw*.017453292519943295f,c=std::cos(angle),s=std::sin(angle);
        includeBox(CVector{-vehicle.halfLength,-vehicle.halfWidth,0},
            CVector{vehicle.halfLength,vehicle.halfWidth,vehicle.bodyHeight},[&](const auto& p) {
                return std::array<float,3>{actor.position.x+p[0]*c-p[1]*s,
                    actor.position.y+p[0]*s+p[1]*c,actor.position.z+p[2]};
            });
    }
    return {fit.seen&&!fit.outside,fit.seen&&fit.complete};
}

inline bool ParkedInSafehouseVolume(const CGame& runtime,
    const CTrafficActor& actor,const CVehicle& car) {
    if(!runtime.extendedAndSaFeatures||!runtime.missionEnvironment||!car.visible||car.hasDriver||car.wrecked||car.health<=0||
        (!car.parked&&!car.playerExitAnchor))return false;
    for(const auto& garage:runtime.missionEnvironment->garages) {
        if(!garage.locked&&PlayerSafehouseGarage(runtime.crime.vcs,garage.type)&&
            VcsGarageVehicleSpheres(garage,actor,car).first)return true;
    }
    return false;
}

inline bool SafehouseVehicleCanPark(const CGame& runtime,size_t slot) {
    const auto& car=runtime.vehicles[slot];
    const uint8_t owner=runtime.coopConnected?runtime.coopPlayerIndex:0;
    if(!car.visible||car.wrecked||car.burning||car.health<=0||car.craneCarried||
        int(slot)==runtime.occupiedVehicle||int(slot)==runtime.transitionVehicle||car.hasDriver||
        car.missionDriver||car.coopControlled||car.coopSeatReserved||car.psychicControlled||
        (car.garageOwner!=255&&car.garageOwner!=owner)||car.pendingCrewModel>=0)return false;
    for(const auto& crew:car.pendingAdditionalCrew)if(crew.model>=0)return false;
    if(car.serviceCrewIdentity)for(const auto& ped:runtime.pedestrians)
        if(ped.serviceVehicleIdentity==car.serviceCrewIdentity)return false;
    if(car.scriptHandle<0)return true;
    const auto& world=*runtime.missionEnvironment;
    const auto script=world.missionVehicles.find(car.scriptHandle);
    if(script!=world.missionVehicles.end()&&script->second.persistent&&!script->second.ambientOrigin&&
        !world.vcsGarageStorableMissionVehicles.count(car.scriptHandle))return false;
    for(const auto& item:world.missionCharacters)if(item.second.alive&&!item.second.removeFromWorld&&
        item.second.vehicle==car.scriptHandle)return false;
    return true;
}

inline bool ParkedVehiclesOverlap(const CTrafficActor& a,const CVehicle& av,
    const CTrafficActor& b,const CVehicle& bv) {
    const auto& ac=av.nativeDefinition.collision;
    const auto& bc=bv.nativeDefinition.collision;
    if(ac&&bc&&(!ac->spheres.empty()||!bc->spheres.empty()))
        return CollisionModelsPenetrate(*ac,VcsGarageVehicleMatrix(a,av),
            *bc,VcsGarageVehicleMatrix(b,bv),.02f);
    // Physical fallback for models without authored collision spheres.
    if(a.position.z+av.bodyHeight<=b.position.z||b.position.z+bv.bodyHeight<=a.position.z)return false;
    const float ra=a.yaw*.017453292519943295f,rb=b.yaw*.017453292519943295f;
    const float ax=std::cos(ra),ay=std::sin(ra),bx=std::cos(rb),by=std::sin(rb);
    for(const auto& axis:{std::array<float,2>{ax,ay},{-ay,ax},{bx,by},{-by,bx}}) {
        const float u=axis[0],v=axis[1];
        const float radiusA=av.halfLength*std::abs(ax*u+ay*v)+av.halfWidth*std::abs(ax*v-ay*u);
        const float radiusB=bv.halfLength*std::abs(bx*u+by*v)+bv.halfWidth*std::abs(bx*v-by*u);
        if(std::abs((a.position.x-b.position.x)*u+(a.position.y-b.position.y)*v)>=radiusA+radiusB-.02f)
            return false;
    }
    return true;
}

inline std::vector<size_t> SafehouseParkingSlots(const CGame& runtime,
    const CScriptWorld::Garage& garage,const std::vector<CTrafficActor>& actors) {
    std::vector<size_t> inside,candidates;
    for(size_t slot=0;slot<actors.size()&&slot<runtime.vehicles.size();++slot) {
        const auto& car=runtime.vehicles[slot];
        if(!car.visible&&car.savedGarage!=garage.handle)continue;
        const auto fit=VcsGarageVehicleSpheres(garage,actors[slot],car);
        if(!fit.first)continue;
        inside.push_back(slot);
        if(fit.second&&SafehouseVehicleCanPark(runtime,slot))candidates.push_back(slot);
    }
    candidates.erase(std::remove_if(candidates.begin(),candidates.end(),[&](size_t slot) {
        return std::any_of(inside.begin(),inside.end(),[&](size_t other) {
            return other!=slot&&ParkedVehiclesOverlap(actors[slot],runtime.vehicles[slot],
                actors[other],runtime.vehicles[other]);
        });
    }),candidates.end());
    return candidates;
}

inline std::vector<int> SafehouseParkingHandles(const CGame& runtime,
    const std::vector<CTrafficActor>& actors) {
    std::vector<int> handles(actors.size(),-1);
    if(!runtime.extendedAndSaFeatures) {
        return handles;
    }
    if(runtime.missionEnvironment)for(const auto& garage:runtime.missionEnvironment->garages) {
        if(garage.locked||!PlayerSafehouseGarage(runtime.crime.vcs,garage.type))continue;
        for(const auto slot:SafehouseParkingSlots(runtime,garage,actors))handles[slot]=garage.handle;
    }
    return handles;
}

template<class SavedVehicle>
inline void CaptureSafehouseOwnership(const CGame& runtime,
    int physicalGarage,SavedVehicle& car) {
    const uint8_t owner=runtime.coopConnected?runtime.coopPlayerIndex:0;
    if(!runtime.extendedAndSaFeatures) {
        return;
    }
    if(!car.visible||(car.garageOwner!=255&&car.garageOwner!=owner))return;
    car.garage=physicalGarage;car.extendedGarageResident=physicalGarage>=0;
    if(car.extendedGarageResident)car.garageOwner=owner;
}

inline void RetireGarageVehicleReferences(CGame& runtime,size_t slot) {
    auto& vehicle=runtime.vehicles[slot];
    auto& world=*runtime.missionEnvironment;
    if(vehicle.scriptHandle>=0) {
        const int32_t handle=vehicle.scriptHandle;
        const auto script=world.missionVehicles.find(handle);
        if(script!=world.missionVehicles.end()) {
            script->second.deleted=true;script->second.alive=false;
            script->second.visible=false;script->second.collisionEnabled=false;
            script->second.spawnedSlot=-1;
        }
        world.missionCleanupVehicles.erase(handle);
        world.vcsVehicleFlag28.erase(handle);
        world.vcsGarageStorableMissionVehicles.erase(handle);
        world.releaseCharacterVehicleReferences(handle);
    }
    if(vehicle.generator>=0) {
        for(auto& generator:world.carGenerators)if(generator.handle==vehicle.generator)generator.spawnedSlot=-1;
        const auto generator=runtime.generatorStates.find(vehicle.generator);
        if(generator!=runtime.generatorStates.end()) {
            generator->second.spawned=false;generator->second.waitingForDeparture=true;
        }
    }
    vehicle.scriptHandle=-1;vehicle.generator=-1;
    vehicle.hasDriver=false;vehicle.missionDriver=false;vehicle.aiActive=false;
}

inline void StoreRetailGarageVehicles(CGame& runtime,
    const CScriptWorld::Garage& garage,std::vector<CTrafficActor>& actors) {
    auto& world=*runtime.missionEnvironment;
    const uint8_t owner = runtime.coopConnected ? runtime.coopPlayerIndex : 0;
    size_t stored=0;
    // # Give already-saved Extended cars their admitted slots before processing new arrivals.
    for(size_t slot=0;slot<actors.size()&&slot<runtime.vehicles.size();++slot) {
        auto& car=runtime.vehicles[slot];
        if(car.extendedGarageResident&&car.savedGarage==garage.handle&&car.garageOwner==owner&&
            car.visible&&int(slot)!=runtime.occupiedVehicle&&int(slot)!=runtime.transitionVehicle&&
            !car.coopControlled&&!car.hasDriver&&VcsGarageVehicleSpheres(garage,actors[slot],car).second) {
            RetireGarageVehicleReferences(runtime,slot);
            car.visible=false;car.collisionEnabled=false;car.positionFrozen=true;
            car.speed=car.lateralSpeed=car.verticalSpeed=car.yawVelocity=0;
        }
    }
    for(const auto& vehicle:runtime.vehicles)
        if(vehicle.savedGarage==garage.handle&&!vehicle.visible&&!vehicle.retailGarageOverflow&&vehicle.garageOwner==owner)++stored;
    for(size_t index=std::min(actors.size(),runtime.vehicles.size());index-->0;) {
        auto& vehicle=runtime.vehicles[index];
        if(!vehicle.visible||int32_t(index)==runtime.occupiedVehicle||vehicle.coopControlled||
            (vehicle.garageOwner!=255&&vehicle.garageOwner!=owner)||
            !GarageContainsPoint(garage,{actors[index].position.x,actors[index].position.y,
                actors[index].position.z}))continue;
        const auto script=world.missionVehicles.find(vehicle.scriptHandle);
        const bool garageStorable=world.vcsGarageStorableMissionVehicles.count(vehicle.scriptHandle)!=0;
        if(script!=world.missionVehicles.end()&&script->second.persistent&&!script->second.ambientOrigin&&!garageStorable)continue;
        if(script!=world.missionVehicles.end())vehicle.vcsGarageStorable=garageStorable;
        const bool keep=stored<size_t(std::clamp(garage.maximumCars,0,4))&&!vehicle.wrecked&&vehicle.health>0&&
            RetailGarageVehicleSpheres(garage,actors[index],vehicle,1).second;
        RetireGarageVehicleReferences(runtime,index);
        vehicle.savedGarage=keep?garage.handle:-1;
        vehicle.garageOwner=owner;
        vehicle.visible=false;vehicle.collisionEnabled=false;vehicle.positionFrozen=true;
        vehicle.speed=vehicle.lateralSpeed=vehicle.verticalSpeed=vehicle.yawVelocity=0;
        vehicle.burning=false;vehicle.engineFireSpent=true;
        for(auto& effect:runtime.effects)if(effect.vehicle==int32_t(index))effect.remaining=0;
        if(keep)++stored;
        else {vehicle.health=0;vehicle.extendedGarageResident=false;vehicle.retailGarageOverflow=false;}
    }
}

inline void ReconcileSafehouseGarageMode(CGame& runtime,
    std::vector<CTrafficActor>& actors);

inline void StoreVcsGarageVehicles(CGame& runtime,
    const CScriptWorld::Garage& garage,std::vector<CTrafficActor>& actors) {
    if(!runtime.missionEnvironment||!PlayerSafehouseGarage(runtime.crime.vcs,garage.type))return;
    ReconcileSafehouseGarageMode(runtime,actors);
    if(!runtime.extendedAndSaFeatures) {
        StoreRetailGarageVehicles(runtime,garage,actors);
        return;
    }
    auto& world=*runtime.missionEnvironment;
    const uint8_t owner=runtime.coopConnected?runtime.coopPlayerIndex:0;
    for(const auto slot:SafehouseParkingSlots(runtime,garage,actors)) {
        auto& vehicle=runtime.vehicles[slot];
        if(vehicle.scriptHandle>=0&&world.missionVehicles.count(vehicle.scriptHandle))
            vehicle.vcsGarageStorable=world.vcsGarageStorableMissionVehicles.count(vehicle.scriptHandle)!=0;
        RetireGarageVehicleReferences(runtime,slot);
        vehicle.savedGarage=garage.handle;vehicle.extendedGarageResident=true;vehicle.retailGarageOverflow=false;
        vehicle.garageOwner=owner;
        vehicle.visible=false;vehicle.collisionEnabled=false;vehicle.positionFrozen=true;
        vehicle.speed=vehicle.lateralSpeed=vehicle.verticalSpeed=vehicle.yawVelocity=0;
        vehicle.engineFireSpent=true;
        for(auto& effect:runtime.effects)if(effect.vehicle==int32_t(slot))effect.remaining=0;
    }
    runtime.reserveGarageVehicleSlots(actors.size());
}

inline void RestoreVcsGarageVehicles(CGame& runtime,
    const CScriptWorld::Garage& garage) {
    const uint8_t owner = runtime.coopConnected ? runtime.coopPlayerIndex : 0;
    for(auto& vehicle:runtime.vehicles) {
        if(vehicle.savedGarage!=garage.handle||vehicle.visible||vehicle.garageOwner!=owner||
            (vehicle.retailGarageOverflow&&!runtime.extendedAndSaFeatures))continue;
        // # Restore from the untouched definition, not a second copy of the current tune.
        UpdateDrivingProfile(vehicle,eDrivingProfile::Original);
        CVehicle restored;
        ApplyVehicleDefinition(restored,vehicle.nativeDefinition);
        restored.model=vehicle.model;restored.primaryColor=vehicle.primaryColor;
        restored.extendedGarageResident=vehicle.extendedGarageResident||runtime.extendedAndSaFeatures;
        if(restored.extendedGarageResident)restored.savedGarage=garage.handle;
        restored.garageOwner=vehicle.garageOwner;restored.coopIdentity=vehicle.coopIdentity;
        restored.vcsGarageStorable=vehicle.vcsGarageStorable;
        restored.secondaryColor=vehicle.secondaryColor;restored.colorSet=vehicle.colorSet;
        restored.scriptColorSet=vehicle.scriptColorSet;restored.radioStation=vehicle.radioStation;
        restored.components=vehicle.components;restored.explicitComponents=vehicle.explicitComponents;
        restored.damageProofs=vehicle.damageProofs;restored.tractionMultiplier=vehicle.tractionMultiplier;
        restored.canBurstTyres=vehicle.canBurstTyres;restored.strong=vehicle.strong;
        restored.heavy=vehicle.heavy;restored.massMultiplier=vehicle.massMultiplier;
        restored.turnMassMultiplier=vehicle.turnMassMultiplier;
        restored.mass=restored.nativeDefinition.mass*restored.massMultiplier*(restored.heavy?3.0f:1.0f);
        restored.bodyPitch=vehicle.bodyPitch;
        restored.parked=true;restored.hasDriver=false;restored.doorLock=1;
        restored.bodyHeight=vehicle.bodyHeight;restored.halfWidth=vehicle.halfWidth;
        restored.halfLength=vehicle.halfLength;restored.grounded=true;
        UpdateDrivingProfile(restored,runtime.cheats.drivingProfile);
        vehicle=std::move(restored);
    }
}

inline void ReconcileSafehouseGarageMode(CGame& runtime,
    std::vector<CTrafficActor>& actors) {
    if(!runtime.missionEnvironment||runtime.garageExtendedModeSeen==runtime.extendedAndSaFeatures)return;
    const bool leavingExtended=runtime.garageExtendedModeSeen.value_or(false)&&!runtime.extendedAndSaFeatures;
    runtime.garageExtendedModeSeen=runtime.extendedAndSaFeatures;
    const uint8_t owner=runtime.coopConnected?runtime.coopPlayerIndex:0;
    for(const auto& garage:runtime.missionEnvironment->garages) {
        if(!PlayerSafehouseGarage(runtime.crime.vcs,garage.type))continue;
        if(leavingExtended&&!garage.locked&&garage.state!=0)
            for(const auto slot:SafehouseParkingSlots(runtime,garage,actors)) {
                auto& car=runtime.vehicles[slot];
                car.savedGarage=garage.handle;car.garageOwner=owner;car.extendedGarageResident=true;
            }
        size_t retailResidents=0;
        bool reappearing=false;
        for(size_t slot=0;slot<actors.size()&&slot<runtime.vehicles.size();++slot) {
            auto& car=runtime.vehicles[slot];
            if(car.savedGarage!=garage.handle||car.garageOwner!=owner)continue;
            if(runtime.extendedAndSaFeatures) {
                reappearing|=car.retailGarageOverflow;
                car.retailGarageOverflow=false;
                continue;
            }
            if(car.retailGarageOverflow)continue;
            if(car.visible&&(car.hasDriver||int(slot)==runtime.occupiedVehicle||int(slot)==runtime.transitionVehicle||
                !VcsGarageVehicleSpheres(garage,actors[slot],car).second)) {
                car.savedGarage=-1;car.extendedGarageResident=false;continue;
            }
            if(++retailResidents<=size_t(std::clamp(garage.maximumCars,0,4)))continue;
            if(car.visible)RetireGarageVehicleReferences(runtime,slot);
            car.extendedGarageResident=true;car.retailGarageOverflow=true;
            car.visible=false;car.collisionEnabled=false;car.positionFrozen=true;
            car.speed=car.lateralSpeed=car.verticalSpeed=car.yawVelocity=0;
        }
        if(reappearing&&!garage.locked&&garage.state!=0)RestoreVcsGarageVehicles(runtime,garage);
    }
    runtime.reserveGarageVehicleSlots(actors.size());
}

inline bool AdvanceVcsSafehouseGarages(CGame& runtime,
    std::vector<CTrafficActor>& actors,float seconds,std::string& error) {
    if(!runtime.missionEnvironment)return true;
    ReconcileSafehouseGarageMode(runtime,actors);
    if(runtime.paused||runtime.pauseMenu||!std::isfinite(seconds)||seconds<=0)return true;
    auto& world=*runtime.missionEnvironment;
    const uint8_t owner = runtime.coopConnected ? runtime.coopPlayerIndex : 0;
    for(size_t slot=0;slot<actors.size()&&slot<runtime.vehicles.size();++slot) {
        auto& car=runtime.vehicles[slot];
        if(!car.visible||car.savedGarage<0||car.garageOwner!=owner)continue;
        if(!runtime.extendedAndSaFeatures&&!car.extendedGarageResident){car.savedGarage=-1;continue;}
        const auto garage=std::find_if(world.garages.begin(),world.garages.end(),[&](const auto& g) {
            return g.handle==car.savedGarage&&PlayerSafehouseGarage(runtime.crime.vcs,g.type);
        });
        if(car.hasDriver||car.wrecked||int(slot)==runtime.occupiedVehicle||garage==world.garages.end()||
            !VcsGarageVehicleSpheres(*garage,actors[slot],car).second) {
            car.savedGarage=-1;car.extendedGarageResident=false;car.retailGarageOverflow=false;
        }
    }
    const float step=std::min(seconds,.1f)*50;
    for(auto& garage:world.garages) {
        const bool hideout=PlayerSafehouseGarage(runtime.crime.vcs,garage.type);
        if(!hideout||garage.locked)continue;
        const float distance=VcsGarageDistanceSquared(garage,{world.x,world.y,world.z});
        const bool inVehicle=runtime.occupiedVehicle>=0;
        if(garage.state==0&&distance>=(inVehicle?100.0f:7.84f))continue;
        if(!world.prepareGarageDoors) {
            error="VCS safehouse garages require their native door placement binding.";return false;
        }
        CScriptWorld::GarageDoorState doors;
        if(!world.prepareGarageDoors(garage,doors,error))return false;
        bool straddling=false,playerIntersects=false;
        unsigned inside=0,stored=0;
        for(size_t index=0;index<actors.size()&&index<runtime.vehicles.size();++index) {
            const auto& vehicle=runtime.vehicles[index];
            if(!runtime.extendedAndSaFeatures) {
                if(vehicle.savedGarage==garage.handle&&!vehicle.visible&&!vehicle.retailGarageOverflow&&vehicle.garageOwner==owner)++stored;
                if(vehicle.coopControlled||(vehicle.garageOwner!=255&&vehicle.garageOwner!=owner))continue;
            }
            if(!vehicle.visible||(garage.state!=1&&garage.state!=2))continue;
            const auto spheres=runtime.extendedAndSaFeatures?VcsGarageVehicleSpheres(garage,actors[index],vehicle):
                RetailGarageVehicleSpheres(garage,actors[index],vehicle);
            straddling=straddling||(spheres.first&&!spheres.second);
            if(int32_t(index)==runtime.occupiedVehicle)playerIntersects=spheres.first;
            else if(!runtime.extendedAndSaFeatures&&GarageContainsPoint(garage,{actors[index].position.x,
                actors[index].position.y,actors[index].position.z}))++inside;
        }
        if(garage.state==2&&!inVehicle) {
            const auto bounds=VcsGarageOuterBounds(garage);
            playerIntersects=world.x>bounds[0]&&world.x<bounds[2]&&world.y>bounds[1]&&world.y<bounds[3];
            if(!playerIntersects&&world.characterHitSpheres) {
                std::vector<CScriptWorld::CharacterHitSphere> spheres;
                if(world.characterHitSpheres(0,spheres))for(const auto& sphere:spheres)
                    playerIntersects=playerIntersects||GarageContainsPoint(garage,sphere.center,sphere.radius);
            }
        }
        const unsigned capacity=unsigned(std::clamp(garage.maximumCars,0,4));
        if(garage.state==0) {
            if((distance<7.84f||(distance<100&&inVehicle))&&(runtime.extendedAndSaFeatures||!inVehicle||stored<capacity)) {
                RestoreVcsGarageVehicles(runtime,garage);
                garage.state=3;
            }
        } else if(garage.state==1) {
            if(((distance>225||(distance>10.2400007f&&!inVehicle))&&!straddling)||
                (!runtime.extendedAndSaFeatures&&((inVehicle&&inside>=capacity)||distance>4900)))garage.state=2;
        } else if(garage.state==2) {
            const float travel=doors.position-step*(garage.swingDoor?.034f:.068f);
            garage.doorPosition=std::max(0.0f,travel)/doors.height;
            if(playerIntersects||(runtime.extendedAndSaFeatures&&straddling))garage.state=3;
            else if(garage.doorPosition==0) {
                garage.state=0;
                StoreVcsGarageVehicles(runtime,garage,actors);
            }
        } else if(garage.state==3) {
            const float travel=doors.position+step*(garage.swingDoor?.0255f:.0595f);
            garage.doorPosition=std::min(doors.height,travel)/doors.height;
            if(garage.doorPosition>=1)garage.state=1;
        }
    }
    error.clear();return true;
}
