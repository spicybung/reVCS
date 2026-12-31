// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/control/ScriptObject.h"
#include "src/world/RopeObject.h"
#include "src/core/MissionGarage.h"
#include "src/world/PayNSpray.h"
#include "src/world/ResprayBounds.h"

enum class eBetaVehicleBomb : uint8_t { Timed=1, Ignition=2 };

inline int32_t VehicleBombDriver(const CScriptWorld& world,
    int32_t handle,const CScriptWorld::VehicleScriptState& vehicle) {
    return world.inVehicle&&world.occupiedMissionVehicle==handle&&world.playerPassengerSeat<0?
        0:vehicle.driver;
}

inline void ClearVehicleBomb(CScriptWorld::VehicleScriptState& vehicle) {
    vehicle.bombType=0;vehicle.bombOwner=-1;vehicle.bombDeadline=0;
    vehicle.previousBombDriver=-1;vehicle.bombCountdownActive=false;vehicle.betaBombInstalled=false;
}

inline void InstallVehicleBomb(const CScriptWorld& world,int32_t handle,
    CScriptWorld::VehicleScriptState& vehicle,int32_t type) {
    ClearVehicleBomb(vehicle);
    vehicle.bombType=uint8_t(type)&7;
    if(vehicle.bombType) {
        vehicle.bombOwner=0;
        vehicle.previousBombDriver=VehicleBombDriver(world,handle,vehicle);
    }
}

inline bool ArmVehicleBomb(const CScriptWorld& world,int32_t handle,
    CScriptWorld::VehicleScriptState& vehicle) {
    if(vehicle.deleted||vehicle.wrecked||world.remoteVehicle>=0||
        VehicleBombDriver(world,handle,vehicle)!=0)return false;
    if(vehicle.bombType==1) {
        // # Retained timed-bomb arming establishes a seven-second game-clock fuse.
        vehicle.bombType=4;vehicle.bombDeadline=world.gameMilliseconds+7000;
        vehicle.bombCountdownActive=true;
    } else if(vehicle.bombType==2) {
        vehicle.bombType=5;vehicle.bombDeadline=0;vehicle.bombCountdownActive=false;
        vehicle.previousBombDriver=0;
    } else return false;
    return true;
}

inline bool AdvanceVehicleBomb(const CScriptWorld& world,int32_t handle,
    CScriptWorld::VehicleScriptState& vehicle,bool armPressed) {
    if(vehicle.deleted||vehicle.wrecked)return false;
    const int32_t driver=VehicleBombDriver(world,handle,vehicle);
    if(armPressed)ArmVehicleBomb(world,handle,vehicle);
    if(vehicle.bombType==4&&!vehicle.bombCountdownActive) {
        // # Scripts can install an already armed timed bomb directly.
        vehicle.bombDeadline=world.gameMilliseconds+7000;vehicle.bombCountdownActive=true;
    } else if(vehicle.bombType==5&&!vehicle.bombCountdownActive&&
        driver>=0&&vehicle.previousBombDriver<0) {
        // # Retained ignition behavior starts a one-second fuse when a driver enters. Once started, leaving or re-entering the vehicle cannot reset it.
        vehicle.bombDeadline=world.gameMilliseconds+1000;vehicle.bombCountdownActive=true;
    }
    vehicle.previousBombDriver=driver;
    return (vehicle.bombType==4||vehicle.bombType==5)&&vehicle.bombCountdownActive&&
        int32_t(world.gameMilliseconds-vehicle.bombDeadline)>=0;
}

inline uint32_t VehicleBombMillisecondsRemaining(const CScriptWorld& world,
    const CScriptWorld::VehicleScriptState& vehicle) {
    if(!vehicle.bombCountdownActive)return 0;
    const int32_t remaining=int32_t(vehicle.bombDeadline-world.gameMilliseconds);
    return remaining>0?uint32_t(remaining):0;
}

inline bool FitBetaVehicleBomb(CScriptWorld& world,int32_t handle,
    eBetaVehicleBomb mode,bool vcs,std::string& error) {
    error.clear();
    if(mode!=eBetaVehicleBomb::Timed&&mode!=eBetaVehicleBomb::Ignition) {
        error="Select a timed or ignition bomb.";return false;
    }
    const auto found=world.missionVehicles.find(handle);
    if(found==world.missionVehicles.end()||found->second.deleted||found->second.wrecked||
        !found->second.alive||found->second.health<=0) {
        error="Enter a working car before fitting a bomb.";return false;
    }
    auto& vehicle=found->second;
    if(!world.inVehicle||world.occupiedMissionVehicle!=handle||world.playerPassengerSeat>=0) {
        error="You must be driving the car.";return false;
    }
    if(!world.vehicleNativeType||world.vehicleNativeType(handle)!=0) {
        error="This service fits native automobiles only.";return false;
    }
    const auto contacts=world.vehicleContacts?world.vehicleContacts(handle):
        CScriptWorld::VehicleContacts{};
    if(vehicle.spawnedSlot<0||vehicle.model<0||!contacts.valid) {
        error="The car needs an active physics state before fitting a bomb.";return false;
    }
    if(!std::isfinite(vehicle.speed)||!std::isfinite(contacts.speed)||
        std::fabs(vehicle.speed)>.1f||std::fabs(contacts.speed)>.1f) {
        error="Stop the car before fitting a bomb.";return false;
    }
    if(vehicle.bombType) {error="This car already has a bomb fitted.";return false;}
    if(!world.freeBombs&&world.money<500) {error="Fitting a bomb costs $500.";return false;}
    InstallVehicleBomb(world,handle,vehicle,int32_t(mode));
    vehicle.betaBombInstalled=true;
    if(!world.freeBombs)world.money-=500;
    return true;
}

inline bool RemoveBetaVehicleBomb(CScriptWorld& world,int32_t handle) {
    const auto found=world.missionVehicles.find(handle);
    if(found==world.missionVehicles.end()||!found->second.betaBombInstalled)return false;
    ClearVehicleBomb(found->second);
    return true;
}

inline size_t RemoveBetaVehicleBombs(CScriptWorld& world) {
    size_t removed=0;
    for(auto& entry:world.missionVehicles)if(entry.second.betaBombInstalled) {
        ClearVehicleBomb(entry.second);++removed;
    }
    return removed;
}

inline bool GarageContainsPoint(const CScriptWorld::Garage& garage,
    const std::array<float,3>& point,float margin=0) {
    const auto& b=garage.bounds;
    const float ax=b[3]-b[0],ay=b[4]-b[1],bx=b[5]-b[0],by=b[6]-b[1];
    const float determinant=ax*by-ay*bx;
    if(std::fabs(determinant)<1e-6f)return false;
    const float x=point[0]-b[0],y=point[1]-b[1];
    const float u=(x*by-y*bx)/determinant,v=(ax*y-ay*x)/determinant;
    const float du=margin/std::max(.001f,std::hypot(ax,ay));
    const float dv=margin/std::max(.001f,std::hypot(bx,by));
    return u>=-du&&u<=1+du&&v>=-dv&&v<=1+dv&&
        point[2]>=std::min(b[2],b[7])-margin&&point[2]<=std::max(b[2],b[7])+margin;
}

inline bool GarageContainsVehicle(const CScriptWorld& world,
    const CScriptWorld::Garage& garage,int32_t handle) {
    const auto found=world.missionVehicles.find(handle);
    if(found==world.missionVehicles.end()||found->second.deleted||!world.vehicleWorldCorners)return false;
    std::array<std::array<float,3>,8> points{};
    return world.vehicleWorldCorners(handle,points)&&std::all_of(points.begin(),points.end(),
        [&](const auto& point){return GarageContainsPoint(garage,point);});
}

inline int ImportGarageIndex(int type,bool vcs=true) {
    return type==6?0:type==7?1:type==8?2:type==20?3:-1;
}

inline bool VcsHideoutGarage(int type) {
    return (type>=14&&type<=16)||(type>=22&&type<=30);
}

// # Read-only membership check for the world renderer. Avoid constructing a temporary std::set for every visible building in each rendering pass.
inline bool IsNativeGarageDoorModel(const std::vector<uint8_t>& game,
    int32_t model) {
    if (model < 0 || model >= int32_t(UINT16_MAX) || game.size() < 0x60u) return false;
    uint32_t models = 0;
    std::memcpy(&models, game.data() + 0x5Cu, sizeof(models));
    if (!models || uint64_t(models) + 0x12Cu > game.size()) return false;
    for (size_t offset = 0x54u; offset <= 0x80u; offset += 2u) {
        uint16_t candidate = 0;
        std::memcpy(&candidate, game.data() + models + offset, sizeof(candidate));
        if (candidate == uint16_t(model)) return true;
    }
    uint16_t last = 0;
    std::memcpy(&last, game.data() + models + 0x12Au, sizeof(last));
    return last == uint16_t(model);
}

inline std::set<int32_t> NativeGarageDoorModels(const std::vector<uint8_t>& game) {
    std::set<int32_t> result;
    if(game.size()<0x60)return result;
    uint32_t models=0;std::memcpy(&models,game.data()+0x5C,4);
    if(!models||uint64_t(models)+0x12C>game.size())return result;
    const auto insert=[&](size_t offset) {
        uint16_t model=0;std::memcpy(&model,game.data()+models+offset,2);
        if(model!=UINT16_MAX)result.insert(model);
    };
    for(size_t offset=0x54;offset<=0x80;offset+=2)insert(offset);
    insert(0x12A);return result;
}

inline std::array<float,16> GarageDoorMatrix(const CScriptWorld::Garage& garage,
    const std::array<float,16>& original,float height) {
    auto matrix=original;
    const float amount=std::clamp(garage.doorPosition,0.0f,1.0f);
    float doorHeight=std::max(0.0f,height-.1f);
    if(garage.swingDoor)doorHeight=std::max(0.0f,doorHeight*.5f-.1f);
    const float travel=doorHeight*amount;
    matrix[14]+=travel;
    if(garage.swingDoor) {
        // # CGarage::UpdateDoorsHeight0x423FE8 and rotation helper0x424270.
        matrix[12]+=original[5]*travel*(5.0f/6.0f);
        matrix[13]-=original[4]*travel*(5.0f/6.0f);
        const float angle=-amount*1.57079632679f;
        const std::array<float,3> up{-std::sin(angle)*original[5],std::sin(angle)*original[4],std::cos(angle)};
        matrix[0]=up[1]*original[6]-up[2]*original[5];
        matrix[1]=up[2]*original[4]-up[0]*original[6];
        matrix[2]=up[0]*original[5]-up[1]*original[4];
        matrix[8]=up[0];matrix[9]=up[1];matrix[10]=up[2];
    }
    return matrix;
}

inline bool NativeRopeDefinition(const std::vector<uint8_t>& game,int32_t type,
    float& length,int32_t& hook) {
    // # SLUS_215.90 0x486EA0; native rope has31 segments of tableLength/32.
    static constexpr float lengths[]={0,20,4,6,6};
    if(type<1||type>4)return false;
    length=lengths[type]*31.0f/32.0f;hook=-1;
    if(type==1)return true;
    if(game.size()<0x60)return false;
    uint32_t models=0;std::memcpy(&models,game.data()+0x5C,4);
    const size_t offset=type==2?0x90:type==3?0x8C:0x8E;
    if(!models||uint64_t(models)+offset+2>game.size())return false;
    uint16_t model=0;std::memcpy(&model,game.data()+models+offset,2);
    hook=model;return model!=UINT16_MAX;
}

inline int VehicleExplosionType(bool vcs, int nativeType, int handlingClass = -1) {
    {
        if (nativeType == 1 || nativeType == 2) return 5;
        if (nativeType == 4 || nativeType == 5) return 6;
    }
    return 3;
}

inline bool ExplodeScriptVehicle(CScriptWorld& world,int32_t handle,
    std::string& error,bool vcs) {
    auto found=world.missionVehicles.find(handle);
    if(found==world.missionVehicles.end()||found->second.deleted||found->second.wrecked||
        !found->second.canBeDamaged)return true;
    auto& vehicle=found->second;
    const int nativeType=world.vehicleNativeType?world.vehicleNativeType(handle):0;
    const int handlingClass=world.vehicleHandlingClass?world.vehicleHandlingClass(handle):-1;
    const int explosionType=VehicleExplosionType(vcs,nativeType,handlingClass);
    std::array<float,3> position{vehicle.x,vehicle.y,vehicle.z};
    std::array<float,16> frame{};
    if(world.vehicleWorldMatrix&&world.vehicleWorldMatrix(handle,frame)&&
        std::isfinite(frame[12])&&std::isfinite(frame[13])&&std::isfinite(frame[14]))
        position={frame[12],frame[13],frame[14]};
    bool emitted=false;
    if(!AddScriptExplosion(world,explosionType,position,error,
        {CScriptWorld::DamageSourceKind::Vehicle,handle},&emitted))return false;
    if(!emitted) {
        if(world.wreckMissionVehicleWithoutExplosion)
            world.wreckMissionVehicleWithoutExplosion(handle);
        for(auto& entry:world.missionCharacters) {
            auto& character=entry.second;
            if(character.vehicle==handle&&!character.attached) {
                character.health=0;character.alive=false;character.walkingToTarget=false;
            }
        }
    }
    vehicle.health=0;vehicle.healthChangedByScript=true;vehicle.alive=false;vehicle.wrecked=true;
    vehicle.scriptStatus=5;vehicle.engineOn=false;vehicle.drivingToTarget=false;
    vehicle.aiActive=false;vehicle.siren=false;vehicle.taxiLight=false;vehicle.alarmMilliseconds=0;
    ClearVehicleBomb(vehicle);
    if(world.remoteVehicle==handle)world.remoteVehicle=-1;
    return true;
}

inline void RemoveVehicleRope(CScriptWorld& world,int32_t owner) {
    const auto found=world.vehicleRopes.find(owner);
    if(found!=world.vehicleRopes.end()) {
        const auto rope=found->second;
        if(rope.hookObject>=0)DeleteScriptObject(world,rope.hookObject);
        if(rope.attachedObject>=0) {
            const auto object=std::find_if(world.objects.begin(),world.objects.end(),
                [&](const auto& item){return item.handle==rope.attachedObject;});
            if(object!=world.objects.end()) {object->dynamic=true;object->velocity=rope.velocity;}
        }
        if(rope.attachedVehicle>=0) {
            const auto car=world.missionVehicles.find(rope.attachedVehicle);
            if(car!=world.missionVehicles.end()) {
                car->second.velocity=rope.velocity;car->second.velocityChangedByScript=true;
            }
        }
        world.vehicleRopes.erase(found);
    }
    const auto car=world.missionVehicles.find(owner);
    if(car!=world.missionVehicles.end())car->second.ropeType=0;
}

inline bool CreateVehicleRope(CScriptWorld& world,int32_t owner,
    int32_t type,std::string& error) {
    auto vehicle=world.missionVehicles.find(owner);
    if(vehicle==world.missionVehicles.end()||vehicle->second.deleted)return false;
    if(type==0) {RemoveVehicleRope(world,owner);return true;}
    float length=0;int32_t model=-1;
    std::array<float,16> matrix{};
    if(!world.nativeRopeDefinition||!world.nativeRopeDefinition(type,length,model)||
        !world.vehicleWorldMatrix||!world.vehicleWorldMatrix(owner,matrix)) {
        error="Vehicle rope needs a native type1..4 and a live vehicle matrix.";return false;
    }
    const auto existing=world.vehicleRopes.find(owner);
    if(existing==world.vehicleRopes.end()&&world.vehicleRopes.size()>=8)return true; // Native pool full.
    CScriptWorld::VehicleRope rope;
    rope.owner=owner;rope.type=type;rope.length=length;
    const auto& offset=vehicle->second.ropeOffset;
    for(size_t axis=0;axis<3;++axis)
        rope.anchor[axis]=matrix[12+axis]+matrix[axis]*offset[0]+matrix[4+axis]*offset[1]+matrix[8+axis]*offset[2];
    rope.end=rope.anchor;rope.end[2]-=rope.length;
    CScriptWorld::Object hook;
    if(model>=0) {
        if(world.objects.size()>=4096||world.nextObjectHandle<=0||world.nextObjectHandle==INT32_MAX) {
            error="Vehicle rope needs a free object pool slot for its native hook.";return false;
        }
        hook.handle=world.nextObjectHandle;hook.model=model;
        hook.x=rope.end[0];hook.y=rope.end[1];hook.z=rope.end[2];
        if(!PrepareScriptObject(world,hook,false,error))return false;
        hook.creationSource=5;hook.collisionEnabled=false;hook.gravity=false;hook.persistent=true;
        rope.hookObject=hook.handle;
    }
    RemoveVehicleRope(world,owner);
    if(model>=0) {world.objects.push_back(hook);++world.nextObjectHandle;}
    vehicle->second.ropeType=type;world.vehicleRopes.emplace(owner,rope);
    return true;
}

inline void AdvanceVehicleRopes(CScriptWorld& world,float seconds,bool vcs) {
    if(!std::isfinite(seconds)||seconds<=0)return;
    const float dt=std::min(seconds,.1f);
    std::vector<int32_t> removed;
    for(auto& entry:world.vehicleRopes) {
        auto& rope=entry.second;
        const auto car=world.missionVehicles.find(rope.owner);
        std::array<float,16> matrix{};
        if(car==world.missionVehicles.end()||car->second.deleted||car->second.ropeType==0) {
            removed.push_back(entry.first);continue;
        }
        if(!world.vehicleWorldMatrix||!world.vehicleWorldMatrix(rope.owner,matrix))continue;
        const auto& offset=car->second.ropeOffset;
        for(size_t axis=0;axis<3;++axis)
            rope.anchor[axis]=matrix[12+axis]+matrix[axis]*offset[0]+matrix[4+axis]*offset[1]+matrix[8+axis]*offset[2];
        const auto previous=rope.end;
        rope.velocity[2]-=20*dt;
        for(size_t axis=0;axis<3;++axis)rope.end[axis]+=rope.velocity[axis]*dt;
        std::array<float,3> delta{};
        for(size_t axis=0;axis<3;++axis)delta[axis]=rope.end[axis]-rope.anchor[axis];
        const float distance=std::hypot(delta[0],delta[1],delta[2]);
        if(distance>rope.length&&distance>0)
            for(size_t axis=0;axis<3;++axis)rope.end[axis]=rope.anchor[axis]+delta[axis]*rope.length/distance;
        float ground=0;
        if(world.groundHeightAt&&world.groundHeightAt(rope.end,ground)&&rope.end[2]<ground)rope.end[2]=ground;
        for(size_t axis=0;axis<3;++axis)rope.velocity[axis]=(rope.end[axis]-previous[axis])/dt*.97f;
        bool vcsReleasedPayload=false;
        auto object=std::find_if(world.objects.begin(),world.objects.end(),
            [&](const auto& item){return item.handle==rope.attachedObject;});
        if(rope.attachedObject>=0&&(object==world.objects.end()||!object->ropeLiftable)) {
            if(object!=world.objects.end()) {object->dynamic=true;object->velocity=rope.velocity;}
            rope.attachedObject=-1;
            vcsReleasedPayload=vcs;
        }
        auto payload=world.missionVehicles.find(rope.attachedVehicle);
        if(rope.attachedVehicle>=0&&(payload==world.missionVehicles.end()||payload->second.deleted||
            !payload->second.ropeLiftable||(world.vehicleNativeType&&world.vehicleNativeType(payload->first)==6&&
            (payload->second.driver>=0||(world.inVehicle&&world.occupiedMissionVehicle==payload->first))))) {
            if(payload!=world.missionVehicles.end()) {
                payload->second.velocity=rope.velocity;payload->second.velocityChangedByScript=true;
            }
            rope.attachedVehicle=-1;
            vcsReleasedPayload=vcs;
        }
        // # The VCS release routine stores 60 at rope+0x42c. On each later unladen update the original decrements it and skips both scans.
        bool vcsMayAcquire=true;
        if(vcsReleasedPayload) {
            rope.vcsReacquireDelay=60;
            vcsMayAcquire=false;
        } else if((rope.attachedObject<0)&&rope.attachedVehicle<0&&rope.vcsReacquireDelay>0) {
            --rope.vcsReacquireDelay;
            vcsMayAcquire=false;
        }
        // # Native types2..4 have a hook which acquires eligible touching objects/cars.
        if(vcsMayAcquire&&rope.hookObject>=0&&rope.attachedObject<0&&rope.attachedVehicle<0) {
            float nearest=1.2f;
            for(auto& item:world.missionVehicles) {
                auto& candidate=item.second;
                if(item.first==rope.owner||candidate.deleted||!candidate.ropeLiftable)continue;
                if(std::any_of(world.vehicleRopes.begin(),world.vehicleRopes.end(),[&](const auto& other) {
                    return other.first!=entry.first&&other.second.attachedVehicle==item.first;
                }))continue;
                const int type=world.vehicleNativeType?world.vehicleNativeType(item.first):-1;
                if(type!=0&&type!=6)continue;
                if(type==6&&(candidate.driver>=0||(world.inVehicle&&world.occupiedMissionVehicle==item.first)))continue;
                std::array<std::array<float,3>,8> points{};
                if(!world.vehicleWorldCorners||!world.vehicleWorldCorners(item.first,points))continue;
                std::array<float,3> roof{};for(size_t i=4;i<8;++i)for(size_t a=0;a<3;++a)roof[a]+=points[i][a]*.25f;
                const float d=std::hypot(roof[0]-rope.end[0],roof[1]-rope.end[1],roof[2]-rope.end[2]);
                if(d<nearest) {nearest=d;rope.attachedVehicle=item.first;rope.attachedObject=-1;}
            }
            // # Native 0x226FD8 checks vehicles before the 0x227E80 object scan.
            if(rope.attachedVehicle<0)AcquireVcsRopeObject(world,rope);
        }
        if(rope.attachedObject>=0) {
            MoveVcsRopeObject(world,rope);
        } else for(auto& item:world.objects) {
            if(item.handle!=rope.hookObject&&item.handle!=rope.attachedObject)continue;
            item.x=rope.end[0];item.y=rope.end[1];item.z=rope.end[2];
            item.velocity=rope.velocity;item.dynamic=false;
        }
        payload=world.missionVehicles.find(rope.attachedVehicle);
        if(payload!=world.missionVehicles.end()) {
            auto& item=payload->second;
            float height=1.0f;
            std::array<std::array<float,3>,8> points{};
            if(world.vehicleWorldCorners&&world.vehicleWorldCorners(payload->first,points))
                height=std::max(.1f,(points[4][2]+points[5][2]+points[6][2]+points[7][2])*.25f-item.z);
            item.x=rope.end[0];item.y=rope.end[1];item.z=rope.end[2]-height;
            item.movedByScript=true;item.velocity=rope.velocity;item.velocityChangedByScript=true;
        }
    }
    for(int32_t owner:removed)RemoveVehicleRope(world,owner);
}

inline bool AdvancePayNSpray(CScriptWorld& world,
    CScriptWorld::Garage& garage, float seconds, std::string* error, bool vcs) {
    using namespace VcsPayNSpray;
    const bool servicing = garage.serviceVehicle >= 0;
    if (garage.state == 4 || (garage.state == 1 && servicing && !garage.serviceUntil)) {
        garage.state = 4;
        if (ResprayPlayerOutside(world, garage)) {
            garage.serviceVehicle = -1;
            garage.serviceUntil = 0;
            garage.state = 1;
        }
        return true;
    }

    // # Older checkpoints and SCM can explicitly close a waiting shop.
    if (garage.locked && garage.state == 1) garage.state = 2;
    if (!servicing && !garage.locked && garage.state == 0 &&
        GarageContainsPoint(garage, {world.x, world.y, world.z}, 10)) garage.state = 3;

    if (servicing && (garage.state == 2 || garage.state == 0)) {
        const auto it = world.missionVehicles.find(garage.serviceVehicle);
        if (it == world.missionVehicles.end() || it->second.deleted || it->second.wrecked ||
            it->second.health <= 0 || !world.inVehicle || world.occupiedMissionVehicle != garage.serviceVehicle ||
            world.health <= 0 || world.playerArrested) {
            garage.serviceVehicle = -1;
            garage.serviceUntil = 0;
            garage.state = 3;
        } else if (garage.state == 0) {
            if (int32_t(world.gameMilliseconds - garage.serviceUntil) > 0) {
                const int type = world.vehicleNativeType ? world.vehicleNativeType(garage.serviceVehicle) : 0;
                VcsResprayFrontend(world, 65);
                finish(world, garage, it->second, type, vcs);
                garage.serviceUntil = 0;
                garage.state = 3;
            }
            return true;
        }
    }
    if (garage.state == 2 || garage.state == 3) {
        if (!(garage.resprayDoorTravel > 0)) {
            CScriptWorld::GarageDoorState door;
            std::string detail;
            if (!world.prepareGarageDoors || !world.prepareGarageDoors(garage, door, detail) ||
                !std::isfinite(door.height) || door.height <= 0) {
                if (error) *error = "Pay 'n' Spray door " + std::to_string(garage.handle) + " has no valid collision travel. " + detail;
                return false;
            }
            garage.resprayDoorTravel = door.height;
        }
        const bool opening = garage.state == 3;
        const float height = garage.resprayDoorTravel;
        const float position = VcsMissionGarageDoorPosition(garage.doorPosition * height,
            height, seconds * 50.0f, garage.swingDoor, opening);
        garage.doorPosition = position / height;
        if (opening && position >= height) {
            garage.state = garage.serviceVehicle >= 0 ? 4 : 1;
            VcsResprayDoorSound(world, garage, 75);
        }
        if (!opening && position <= 0) {
            garage.state = 0;
            VcsResprayDoorSound(world, garage, 74);
            if (garage.serviceVehicle >= 0) garage.serviceUntil = world.gameMilliseconds + 2000u;
        }
        return true;
    }
    if (garage.state != 1 || garage.locked || !world.inVehicle || world.playerPassengerSeat >= 0 ||
        world.playerVehicleTransition || world.playerArrested || world.health <= 0 ||
        !GarageContainsPoint(garage, {world.x, world.y, world.z}, 2)) return true;
    if (world.occupiedMissionVehicle < 0 && world.acquireOccupiedVehicle)
        world.occupiedMissionVehicle = world.acquireOccupiedVehicle();
    const int handle = world.occupiedMissionVehicle;
    const auto it = world.missionVehicles.find(handle);
    if (it == world.missionVehicles.end()) return true;
    const auto& car = it->second;
    // # The native velocity magnitude limit is 0.01 world units per 50 Hz physics tick.
    const float speedSquared = car.velocity[0] * car.velocity[0] + car.velocity[1] * car.velocity[1] +
        car.velocity[2] * car.velocity[2];
    if (car.deleted || car.wrecked || car.health <= 0 || !(speedSquared <= 0.25f) ||
        !(std::abs(car.speed) <= 0.5f) || !ResprayContainsVehicle(world, garage, handle)) return true;
    const int type = world.vehicleNativeType ? world.vehicleNativeType(handle) : 0;
    {
        if (type != 0 && type != 4 && type != 5 && type != 6 && type != 8 && type != 9) return true;
    }
    if (!acceptsModel(car.model, type)) {
        message(world, "GA_1");
        VcsResprayFrontend(world, 64);
        garage.state = 4;
    } else if (!world.freeResprays && world.money < 100 && (chargeable(car, world.wanted))) {
        message(world, "GA_3");
        VcsResprayFrontend(world, 63);
        garage.state = 4;
    } else {
        garage.serviceVehicle = handle;
        garage.serviceUntil = 0;
        garage.state = 2;
    }
    return true;
}

inline bool AdvanceVcsPayNSpray(CScriptWorld& world,
    CScriptWorld::Garage& garage, float seconds, std::string* error) {
    return AdvancePayNSpray(world, garage, seconds, error, true);
}

inline bool AdvanceGarages(CScriptWorld& world,float seconds,bool vcs=true,
    std::string* error=nullptr) {
    if(error)error->clear();
    if(!std::isfinite(seconds)||seconds<=0)return true;
    const float dt=std::min(seconds,.1f);
    for(auto& garage:world.garages) {
        if(VcsHideoutGarage(garage.type))continue;
        if (garage.type == 5) {
            if (!AdvancePayNSpray(world, garage, dt, error, vcs)) return false;
            continue;
        }
        const int import=ImportGarageIndex(garage.type,vcs);
        const bool service=garage.type>=2&&garage.type<=4;
        const auto vcsStep = AdvanceVcsMissionGarage(world,garage,dt,error);
        if(vcsStep==eVcsMissionGarageStep::Error)return false;
        if(vcsStep==eVcsMissionGarageStep::Skip)continue;
        const bool nativeMissionMotion=vcsStep==eVcsMissionGarageStep::Continue;
        if(garage.locked&&garage.state==1)garage.state=2;
        if(service&&!garage.locked&&garage.serviceVehicle<0&&garage.state==0&&
            GarageContainsPoint(garage,{world.x,world.y,world.z},10))garage.state=3;
        if(!nativeMissionMotion&&garage.state==3) {
            garage.doorPosition=std::min(1.0f,garage.doorPosition+dt*.5f);
            if(garage.doorPosition>=1)garage.state=1;
        } else if(!nativeMissionMotion&&garage.state==2) {
            garage.doorPosition=std::max(0.0f,garage.doorPosition-dt*.5f);
            if(garage.doorPosition<=0) {
                garage.state=0;
                if(garage.serviceVehicle>=0&&garage.serviceUntil)
                    garage.serviceUntil=world.gameMilliseconds+2000;
            }
        }
        if(garage.targetVehicle>=0&&garage.state!=5&&!world.inVehicle&&
            GarageContainsVehicle(world,garage,garage.targetVehicle)&&
            !GarageContainsPoint(garage,{world.x,world.y,world.z},.5f)) {
            garage.state=2;
            if(garage.doorPosition<=0) {
                garage.state=5;
                auto& car=world.missionVehicles.at(garage.targetVehicle);
                {
                    car.deleted=true;car.alive=false;car.visible=false;car.collisionEnabled=false;
                    world.vcsVehicleFlag28.erase(garage.targetVehicle);
                    world.vcsGarageStorableMissionVehicles.erase(garage.targetVehicle);
                    world.releaseCharacterVehicleReferences(garage.targetVehicle);
                }
            }
        }
        if(import==0&&garage.state==1&&(world.garageImportModel)&&!world.inVehicle) {
            for(auto& entry:world.missionVehicles) {
                auto& car=entry.second;
                if(car.deleted||!GarageContainsVehicle(world,garage,entry.first))continue;
                for(int slot=0;slot<16;++slot) {
                    const int32_t model=world.garageImportModel(garage.type,slot);
                    if(model!=car.model)continue;
                    const uint32_t mask=uint32_t(1)<<slot;
                    if(!(world.importGarageMasks[0]&mask)) {
                        world.importGarageMasks[0]|=mask;garage.deliveredModelMask|=mask;
                        car.deleted=true;car.alive=false;car.visible=false;car.collisionEnabled=false;
                        world.vcsVehicleFlag28.erase(entry.first);
                        world.vcsGarageStorableMissionVehicles.erase(entry.first);
                        world.releaseCharacterVehicleReferences(entry.first);
                    }
                }
            }
        }
        if(!service) {continue;}
        auto current=world.missionVehicles.find(garage.serviceVehicle);
        if(garage.serviceVehicle>=0) {
            if(current==world.missionVehicles.end()||current->second.deleted||
                !GarageContainsVehicle(world,garage,garage.serviceVehicle)) {
                garage.serviceVehicle=-1;garage.serviceUntil=0;continue;
            }
            if(garage.state==0&&garage.serviceUntil&&int32_t(world.gameMilliseconds-garage.serviceUntil)>=0) {
                auto& car=current->second;
                if(!world.freeBombs)world.money=std::max(0,world.money-500);
                InstallVehicleBomb(world,current->first,car,garage.type-1);
                garage.serviceUntil=0;garage.state=3;
            }
        } else if(garage.state==1&&world.inVehicle&&world.playerPassengerSeat<0&&
            GarageContainsVehicle(world,garage,world.occupiedMissionVehicle)) {
            auto& car=world.missionVehicles.at(world.occupiedMissionVehicle);
            if(std::fabs(car.speed)>.1f||car.health<=0)continue;
            if(car.bombType!=0||(!world.freeBombs&&world.money<500)||
                !world.vehicleNativeType||world.vehicleNativeType(world.occupiedMissionVehicle)!=0)continue;
            garage.serviceVehicle=world.occupiedMissionVehicle;
            garage.serviceUntil=world.gameMilliseconds+4000; // Rebased to two seconds when the door closes.
            garage.state=2;
        }
    }
    if(world.updateVcsGarageDoors) {
        std::string detail;
        if(!world.updateVcsGarageDoors(detail)) {
            if(error)*error=std::move(detail);
            return false;
        }
    }
    return true;
}
