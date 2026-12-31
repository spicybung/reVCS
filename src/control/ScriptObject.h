// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/debug/FrameTrace.h"
#include "src/weapons/MeleeData.h"
#include "ScriptCorona.h"
#include "src/streaming/World.h"
#include "RunningScript.h"
#include "src/entities/Physical.h"
#include "src/vehicles/VehicleContact.h"
#include "src/world/ObjectWater.h"
#include "src/world/ObjectRotation.h"
#include "src/world/ObjectVisibility.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

inline std::array<float,16> ScriptObjectMatrix(float x,float y,float z,
    float rotationX,float rotationY,float heading) {
    constexpr float radians=0.017453292519943295f;
    const float cx=std::cos(rotationX*radians),sx=std::sin(rotationX*radians);
    const float cy=std::cos(rotationY*radians),sy=std::sin(rotationY*radians);
    const float cz=std::cos(heading*radians),sz=std::sin(heading*radians);
    return {cz*cy-sz*sx*sy,cz*sx*sy+sz*cy,-cx*sy,0,
        -sz*cx,cz*cx,sx,0,sz*sx*cy+cz*sy,sz*sy-cz*sx*cy,cx*cy,0,x,y,z,1};
}
#include "ScriptDynamicPairs.h"
struct CScriptObjectBox {
    CVector minimum,maximum,position;
    float heading=0,rotationX=0,rotationY=0;
};

inline bool ScriptObjectBoxFromFrame(const CVector& minimum,
    const CVector& maximum,const std::array<float,16>& matrix,CScriptObjectBox& box) {
    if(!std::all_of(matrix.begin(),matrix.end(),[](float value){return std::isfinite(value);}))return false;
    const float pitch=std::asin(std::clamp(matrix[6],-1.0f,1.0f));
    const bool regular=std::fabs(std::cos(pitch))>1e-5f;
    constexpr float degrees=57.295779513f;
    box.minimum=minimum;box.maximum=maximum;
    box.position={matrix[12],matrix[13],matrix[14]};
    box.rotationX=pitch*degrees;
    box.rotationY=regular?std::atan2(-matrix[2],matrix[10])*degrees:0.0f;
    box.heading=(regular?std::atan2(-matrix[4],matrix[5]):std::atan2(matrix[1],matrix[0]))*degrees;
    return std::isfinite(box.rotationX)&&std::isfinite(box.rotationY)&&std::isfinite(box.heading);
}

inline bool IgnoreSeparatingImpactVehicle(CScriptWorld::Object& object,
    int32_t slot,uint64_t identity,bool overlapping) {
    if(object.nativeImpactVehicleSlot!=slot)return false;
    if(identity&&object.nativeImpactVehicleIdentity==identity&&overlapping)return true;
    object.nativeImpactVehicleSlot=-1;
    object.nativeImpactVehicleIdentity=0;
    return false;
}

inline bool ScriptObjectInCollisionArea(const CScriptWorld& environment, int objectArea) {
    if (environment.objectWorld)
        return VcsScriptObjectAreaVisible(objectArea, environment.area);
    return objectArea == environment.area;
}

// Kinematic script props (including the MAIN.SCM gates) use the same authored
// matrix for collision and drawing. Read live state so sliding, deletion,
// collision disabling and area changes take effect without a second transform.
inline bool ScriptKinematicCollision(const CScriptWorld& world,
    const CScriptWorld::Object& object,CNativeCollisionInstance& instance) {
    if(!object.collisionEnabled||object.dynamic||!ScriptObjectInCollisionArea(world,object.area)||object.model<0||
        object.attachedCharacter>=0||object.attachedVehicle>=0)return false;
    instance.modelId=uint32_t(object.model);
    instance.poolHeader=0x2C;
    instance.matrix=ScriptObjectMatrix(object.x,object.y,object.z,
        object.rotationX,object.rotationY,object.heading);
    return true;
}
inline float ScriptBoxReach(CVector low, CVector high) {
    return std::max(std::fabs(low.x), std::fabs(high.x)) +
        std::max(std::fabs(low.y), std::fabs(high.y)) +
        std::max(std::fabs(low.z), std::fabs(high.z));
}

inline bool ScriptBoundsSeparated(float first, float second, float reach) {
    const float rounding = 16.0f * std::numeric_limits<float>::epsilon() *
        (std::fabs(first) + std::fabs(second) + reach);
    return std::fabs(first - second) > reach + rounding + .001f;
}

inline bool ScriptBoxesOverlap(const CScriptObjectBox& first,
    const CScriptObjectBox& second) {
    // # A rotation cannot carry any corner farther from the origin than its L1 distance.
    const float reach = ScriptBoxReach(first.minimum, first.maximum) +
        ScriptBoxReach(second.minimum, second.maximum);
    if (ScriptBoundsSeparated(first.position.x, second.position.x, reach) ||
        ScriptBoundsSeparated(first.position.y, second.position.y, reach) ||
        ScriptBoundsSeparated(first.position.z, second.position.z, reach)) return false;
    using Vector=std::array<float,3>;
    const auto basis=[](const CScriptObjectBox& box) {
        const auto matrix=ScriptObjectMatrix(0,0,0,box.rotationX,box.rotationY,box.heading);
        return std::array<Vector,3>{{{matrix[0],matrix[1],matrix[2]},
            {matrix[4],matrix[5],matrix[6]},{matrix[8],matrix[9],matrix[10]}}};
    };
    const auto a=basis(first),b=basis(second);
    const auto corners=[](const CScriptObjectBox& box,const std::array<Vector,3>& axes) {
        std::array<Vector,8> points{};
        for(size_t i=0;i<8;++i) {
            const Vector p{i&1?box.maximum.x:box.minimum.x,i&2?box.maximum.y:box.minimum.y,i&4?box.maximum.z:box.minimum.z};
            for(size_t j=0;j<3;++j)points[i][j]=axes[0][j]*p[0]+axes[1][j]*p[1]+axes[2][j]*p[2];
            points[i][0]+=box.position.x;points[i][1]+=box.position.y;points[i][2]+=box.position.z;
        }
        return points;
    };
    const auto firstCorners=corners(first,a),secondCorners=corners(second,b);
    const auto separated=[&](const Vector& axis) {
        if(axis[0]*axis[0]+axis[1]*axis[1]+axis[2]*axis[2]<1e-12f)return false;
        float lowA=INFINITY,highA=-INFINITY,lowB=INFINITY,highB=-INFINITY;
        for(size_t i=0;i<8;++i) {
            float pa=0,pb=0;
            for(size_t j=0;j<3;++j) {pa+=firstCorners[i][j]*axis[j];pb+=secondCorners[i][j]*axis[j];}
            lowA=std::min(lowA,pa);highA=std::max(highA,pa);lowB=std::min(lowB,pb);highB=std::max(highB,pb);
        }
        return highA<=lowB||highB<=lowA;
    };
    for(const auto& axis:a)if(separated(axis))return false;
    for(const auto& axis:b)if(separated(axis))return false;
    for(const auto& x:a)for(const auto& y:b)
        if(separated({x[1]*y[2]-x[2]*y[1],x[2]*y[0]-x[0]*y[2],x[0]*y[1]-x[1]*y[0]}))return false;
    return true;
}

inline bool ScriptBoxesSeparating(const CScriptObjectBox& from,
    const CScriptObjectBox& to,const CScriptObjectBox& obstacle) {
    if(!ScriptBoxesOverlap(from,obstacle))return false;
    using Vector=std::array<float,3>;
    const auto basis=[](const CScriptObjectBox& box) {
        const auto matrix=ScriptObjectMatrix(0,0,0,box.rotationX,box.rotationY,box.heading);
        return std::array<Vector,3>{{{matrix[0],matrix[1],matrix[2]},
            {matrix[4],matrix[5],matrix[6]},{matrix[8],matrix[9],matrix[10]}}};
    };
    const auto a=basis(from),b=basis(obstacle),end=basis(to);
    const auto center=[](const CScriptObjectBox& box,const std::array<Vector,3>& axes) {
        const Vector local{(box.minimum.x+box.maximum.x)*.5f,(box.minimum.y+box.maximum.y)*.5f,
            (box.minimum.z+box.maximum.z)*.5f};
        Vector result{box.position.x,box.position.y,box.position.z};
        for(size_t axis=0;axis<3;++axis)for(size_t cell=0;cell<3;++cell)
            result[cell]+=axes[axis][cell]*local[axis];
        return result;
    };
    const auto first=center(from,a),second=center(obstacle,b);
    const Vector translation{to.position.x-from.position.x,to.position.y-from.position.y,
        to.position.z-from.position.z};
    const Vector extentA{(from.maximum.x-from.minimum.x)*.5f,(from.maximum.y-from.minimum.y)*.5f,
        (from.maximum.z-from.minimum.z)*.5f};
    const Vector extentB{(obstacle.maximum.x-obstacle.minimum.x)*.5f,
        (obstacle.maximum.y-obstacle.minimum.y)*.5f,(obstacle.maximum.z-obstacle.minimum.z)*.5f};
    const auto dot=[](const Vector& left,const Vector& right) {
        return left[0]*right[0]+left[1]*right[1]+left[2]*right[2];
    };
    float trace=0;
    for(size_t index=0;index<3;++index)trace+=dot(a[index],end[index]);
    if(!std::isfinite(trace))return false;
    const float angle=from.heading==to.heading&&from.rotationX==to.rotationX&&from.rotationY==to.rotationY?
        0.0f:std::acos(std::clamp((trace-1.0f)*.5f,-1.0f,1.0f));
    const float radius=std::hypot(std::max(std::fabs(from.minimum.x),std::fabs(from.maximum.x)),
        std::max(std::fabs(from.minimum.y),std::fabs(from.maximum.y)),
        std::max(std::fabs(from.minimum.z),std::fabs(from.maximum.z)));
    const float angularTravel=angle*radius;
    if(!std::isfinite(angularTravel)||angle>=3.1415f)return false;
    float previousGap=-std::numeric_limits<float>::infinity();
    std::array<std::array<float,2>,15> separatingAxes{};
    size_t separatingAxisCount=0;
    const auto measure=[&](const Vector& axis) {
        const float length=std::sqrt(dot(axis,axis));
        if(!std::isfinite(length)||length<1e-6f)return;
        const float separation=dot(Vector{first[0]-second[0],first[1]-second[1],first[2]-second[2]},axis);
        float radius=0;
        for(size_t index=0;index<3;++index)
            radius+=extentA[index]*std::fabs(dot(a[index],axis))+extentB[index]*std::fabs(dot(b[index],axis));
        const float gap=(std::fabs(separation)-radius)/length;
        previousGap=std::max(previousGap,gap);
        const float shift=dot(translation,axis);
        if(separation*shift>=0&&std::fabs(shift)/length>angularTravel+1e-5f&&
            separatingAxisCount<separatingAxes.size())
            separatingAxes[separatingAxisCount++]={gap,
                (std::fabs(separation+shift)-radius)/length-angularTravel};
    };
    for(const auto& axis:a)measure(axis);
    for(const auto& axis:b)measure(axis);
    for(const auto& x:a)for(const auto& y:b)
        measure({x[1]*y[2]-x[2]*y[1],x[2]*y[0]-x[0]*y[2],x[0]*y[1]-x[1]*y[0]});
    if(!std::isfinite(previousGap))return false;
    for(size_t index=0;index<separatingAxisCount;++index)
        if(separatingAxes[index][0]>=previousGap-1e-5f&&
            separatingAxes[index][1]>previousGap+1e-5f)return true;
    return false;
}

inline void BindExplosionModels(CScriptWorld& world,const std::vector<uint8_t>& bytes,bool vcs) {
    uint32_t count=0,table=0;
    if(bytes.size()>=0x60) {
        std::memcpy(&count,bytes.data()+0x38,4);
        std::memcpy(&table,bytes.data()+0x5c,4);
    }
    const auto model=[&](size_t offset)->int32_t {
        if(!table||uint64_t(table)+offset+2>bytes.size())return -1;
        uint16_t id=0;
        std::memcpy(&id,bytes.data()+table+offset,2);
        return id>0&&id!=0xffff&&id<count?int32_t(id):-1;
    };
    // # The two VCS barriers uproot in a blast. Only barrel4 and the pumps ignite.
    world.nativeBlastBarriers={model(0xba),model(0xbc)};
    world.nativeExplosiveProps={model(0x8a),model(0xbe),model(0xc0)};
}

inline bool ReadObjectProperties(const std::vector<uint8_t>& bytes,int32_t model,
    CScriptWorld::Object::DamageState& result,bool vcs=true) {
    const auto word=[&](size_t offset) {
        uint32_t value=0;if(offset<=bytes.size()&&bytes.size()-offset>=4)std::memcpy(&value,bytes.data()+offset,4);
        return value;
    };
    if(bytes.size()<0x78||model<0||uint32_t(model)>=word(0x38))return false;
    const uint32_t table=word(0x3C),info=word(size_t(table)+size_t(model)*4),rows=word(0x74);
    if(!table||!info||uint64_t(info)+0x1C>bytes.size()||!rows)return false;
    int16_t index=-1;std::memcpy(&index,bytes.data()+info+0x1A,2);
    const size_t stride=36;
    if(index<0||uint64_t(rows)+uint64_t(index)*stride+stride>bytes.size())return false;
    const size_t row=size_t(rows)+size_t(index)*stride;
    auto candidate=result;
    const auto real=[&](size_t at) {float f=0;std::memcpy(&f,bytes.data()+row+at,4);return f;};
    candidate.mass=real(0);candidate.turnMass=real(4);candidate.airResistance=real(8);
    candidate.elasticity=real(12);candidate.buoyancy=real(16);candidate.uprootLimit=real(20);
    candidate.multiplier=real(24);candidate.damageEffect=bytes[row+28];candidate.collisionResponse=bytes[row+29];
    candidate.cameraAvoid=(bytes[row+30]&1)!=0;
    candidate.effect1=bytes[row+31];candidate.effect2=bytes[row+32];
    for(float value:{candidate.mass,candidate.turnMass,candidate.airResistance,candidate.elasticity,
        candidate.buoyancy,candidate.uprootLimit,candidate.multiplier})if(!std::isfinite(value))return false;
    if(candidate.mass<=0||candidate.turnMass<=0||candidate.airResistance<0||candidate.airResistance>1)return false;
    candidate.disableMoveForce=candidate.mass>=(99999.0f);
    candidate.disableTurnForce=candidate.disableMoveForce;candidate.propertiesLoaded=true;
    result=candidate;return true;
}

inline bool BreakVcsVehicleGlass(CScriptWorld& environment,
    const CWorld& world,uint32_t instanceIndex,float nativeImpulse,bool apply=true) {
    if(instanceIndex>=world.instances.size()||!std::isfinite(nativeImpulse)||
        nativeImpulse<=0||!environment.nativeObjectBreakableGlass||!environment.nativeObjectProperties)
        return false;
    const auto& instance=world.instances[instanceIndex];
    if(instance.poolHeader!=0x2c||!instance.nativeUsesCollision||
        !environment.nativeObjectBreakableGlass(int32_t(instance.modelId)))return false;
    CScriptWorld::Object::DamageState properties;
    if(!environment.nativeObjectProperties(int32_t(instance.modelId),properties)||
        !properties.propertiesLoaded||!(properties.uprootLimit>0&&nativeImpulse>properties.uprootLimit))
        return false;
    const uint64_t key=(uint64_t(instance.poolHeader)<<32)|instance.poolIndex;
    if(!apply)return !environment.scriptState.deletedNativeObjects.count(key);
    if(!environment.scriptState.deletedNativeObjects.insert(key).second)return false;
    environment.invisibleNativeObjects.insert(key);
    environment.nativeObjectVisibilityChanged=true;
    const auto collision=world.collisionModels.find(instance.modelId);
    if(collision!=world.collisionModels.end()&&collision->second.triangles.size()==2&&
        environment.audioSubsystemEnabled&&environment.scriptSounds.size()<4096u) {
        const uint16_t event=nativeImpulse>300.0f?77:78;
        const auto& matrix=instance.matrix;
        environment.scriptSounds.push_back({event,{matrix[12],matrix[13],matrix[14]}});
    }
    return true;
}

inline bool CanUprootNativeObject(const CScriptWorld& environment,
    const CWorld& world,uint32_t instanceIndex,float nativeImpulse,
    CScriptWorld::Object::DamageState& properties) {
    if(instanceIndex>=world.instances.size()||!std::isfinite(nativeImpulse)||nativeImpulse<=0||
        !environment.nativeObjectProperties||environment.objects.size()>=4096||
        environment.nextObjectHandle<=0||environment.nextObjectHandle==INT32_MAX)return false;
    const auto& instance=world.instances[instanceIndex];
    if(instance.poolHeader!=0x2c||!instance.nativeUsesCollision||
        world.collisionModels.find(instance.modelId)==world.collisionModels.end())return false;
    // # Native breakable panes use the glass system, not rigid-body uprooting.
    if(environment.nativeObjectBreakableGlass&&
        environment.nativeObjectBreakableGlass(int32_t(instance.modelId)))return false;
    const uint64_t key=(uint64_t(instance.poolHeader)<<32)|instance.poolIndex;
    if(environment.nativeObjectCollisionRemoved(key)||
        environment.invisibleNativeObjects.count(key))return false;
    if(!environment.nativeObjectProperties(int32_t(instance.modelId),properties)||
        !properties.propertiesLoaded||properties.disableMoveForce||
        !(properties.mass>0&&std::isfinite(properties.mass))||
        !(properties.turnMass>0&&std::isfinite(properties.turnMass))||!std::isfinite(properties.elasticity)||
        (properties.uprootLimit<=0)||
        !(nativeImpulse>properties.uprootLimit))return false;
    const auto& m=instance.matrix;
    for(float value:m)if(!std::isfinite(value))return false;
    // # Script object transforms are rigid; don't silently discard scale or shear.
    for(int column=0;column<3;++column)for(int other=column;other<3;++other) {
        float dot=0;for(int axis=0;axis<3;++axis)dot+=m[column*4+axis]*m[other*4+axis];
        if(std::fabs(dot-(column==other?1.0f:0.0f))>0.001f)return false;
    }
    return true;
}

// A native dummy becomes a physical object only when its authored object.dat
// uproot threshold is exceeded. Keep its original matrix and collision model.
inline CScriptWorld::Object* UprootNativeObject(
    CScriptWorld& environment,const CWorld& world,
    uint32_t instanceIndex,float nativeImpulse,int32_t impactVehicleSlot) {
    CScriptWorld::Object object;
    if(!CanUprootNativeObject(environment,world,instanceIndex,nativeImpulse,object.damage))return nullptr;
    const auto& instance=world.instances[instanceIndex];
    const uint64_t key=(uint64_t(instance.poolHeader)<<32)|instance.poolIndex;
    const auto& m=instance.matrix;
    const float pitch=std::asin(std::clamp(m[6],-1.0f,1.0f));
    const bool regular=std::fabs(std::cos(pitch))>1e-5f;
    constexpr float degrees=57.295779513f;
    object.rotationX=pitch*degrees;
    object.rotationY=regular?std::atan2(-m[2],m[10])*degrees:0;
    object.heading=(regular?std::atan2(-m[4],m[5]):std::atan2(m[1],m[0]))*degrees;
    object.x=m[12];object.y=m[13];object.z=m[14];
    object.handle=environment.nextObjectHandle++;
    object.model=int32_t(instance.modelId);object.area=environment.area;
    object.nativeSourceInstance=instanceIndex;
    object.dynamic=true;object.nativeImpactVehicleSlot=impactVehicleSlot;
    if(nativeImpulse>20.0f&&nativeImpulse*object.damage.multiplier>150.0f&&
        (object.damage.damageEffect==1))
        object.damage.renderDamaged=true;
    environment.objects.push_back(std::move(object));
    environment.scriptState.deletedNativeObjects.insert(key);
    environment.invisibleNativeObjects.insert(key);
    environment.nativeObjectVisibilityChanged=true;
    const bool hydrant=environment.modelIdByName&&
        environment.modelIdByName("fire_hydrant")==int32_t(instance.modelId);
    if(hydrant) {
        const auto addEmitter=[&](uint16_t type) {
            if(environment.scriptParticleEmitters.size()>=(70u))return;
            if(environment.scriptEmitterAvailable&&!environment.scriptEmitterAvailable(type))return;
            CScriptWorld::ScriptParticle particle;
            particle.type=type;particle.position={m[12],m[13],m[14]-.5f};particle.size=0;
            environment.scriptParticleEmitters.push_back({particle,environment.gameMilliseconds+5000u,true});
            environment.scriptParticleEmitters.back().removeOnDistance=true;
        };
        addEmitter(5);
        addEmitter(6);
    }
    return &environment.objects.back();
}
inline bool ObjectIsBreakableGlass(const std::vector<uint8_t>& bytes,int32_t model) {
    const auto word=[&](size_t o){uint32_t v=0;if(o<=bytes.size()&&bytes.size()-o>=4)std::memcpy(&v,bytes.data()+o,4);return v;};
    if(bytes.size()<0x40||model<0||uint32_t(model)>=word(0x38))return false;
    const uint32_t table=word(0x3C),info=word(size_t(table)+size_t(model)*4);
    if(!info||uint64_t(info)+0x3C>bytes.size()||(bytes[info+0x10]!=1&&bytes[info+0x10]!=3))return false;
    uint16_t flags=0;std::memcpy(&flags,bytes.data()+info+0x3A,2);return (flags&0x6000)!=0;
}
inline void HydrateScriptObject(CScriptWorld& world,CScriptWorld::Object& object) {
    if(object.model<0&&world.resolveObjectModel) {
        const int32_t native=world.resolveObjectModel(object.model);if(native>=0)object.model=native;
    }
    if(object.damage.propertiesLoaded||!world.nativeObjectProperties)return;
    auto properties=object.damage;
    if(world.nativeObjectProperties(object.model,properties)) {
        object.damage=properties;object.gravity=!properties.disableMoveForce;
    }
}
inline int32_t PrepareObjectPoolIndices(CScriptWorld& world) {
    std::set<int32_t> used;
    for (const auto& object : world.objects) {
        if (object.nativePoolIndex >= 0) {
            used.insert(object.nativePoolIndex);
        }
    }
    int32_t free = 0;
    for (auto& object : world.objects) {
        if (object.nativePoolIndex >= 0) {
            continue;
        }
        while (used.count(free)) {
            ++free;
        }
        object.nativePoolIndex = free;
        used.insert(free);
    }
    free = 0;
    while (used.count(free)) {
        ++free;
    }
    return free;
}

inline bool PrepareScriptObject(CScriptWorld& world,
    CScriptWorld::Object& object,bool baseOffset,std::string& error) {
    for(float coordinate:{object.x,object.y,object.z})if(!std::isfinite(coordinate)) {
        error="Object creation requires finite coordinates.";return false;
    }
    HydrateScriptObject(world,object);
    if(object.z==-100.0f||object.z<=-250.0f) {
        float ground=0;
        if(!world.groundHeightAt||!world.groundHeightAt({object.x,object.y,1000},ground)||!std::isfinite(ground)) {
            error="Object ground sentinel requires the native collision world.";return false;
        }
        object.z=ground;
    }
    if(baseOffset) {
        if(!world.objectWorld) {error="CREATE_OBJECT requires its native COL base offset.";return false;}
        const auto model=world.objectWorld->collisionModels.find(uint32_t(object.model));
        if(model==world.objectWorld->collisionModels.end()||!std::isfinite(model->second.minimum.z)) {
            error="CREATE_OBJECT has no decoded native COL model.";return false;
        }
        object.z-=model->second.minimum.z;
        if(!std::isfinite(object.z)) {error="Object position exceeds the finite world range.";return false;}
    }
    if (object.nativePoolIndex < 0) {
        object.nativePoolIndex = PrepareObjectPoolIndices(world);
    }
    return true;
}
inline void DeleteScriptObject(CScriptWorld& world,int32_t handle) {
    world.releaseVcsObjectAttachments(handle);
    world.scriptState.brokenGlassObjects.erase(handle);
    world.scriptState.crackedGlassObjects.erase(handle);
    world.missionCleanupObjects.erase(handle);
    world.objects.erase(std::remove_if(world.objects.begin(),world.objects.end(),
        [&](const auto& object){return object.handle==handle;}),world.objects.end());
    using Kind=CScriptWorld::TargetKind;
    if(world.playerTarget.kind==Kind::Object&&world.playerTarget.handle==handle)world.playerTarget={};
    for(auto& entry:world.characterTargets)
        if(entry.second.kind==Kind::Object&&entry.second.handle==handle)entry.second={};
    const auto clearSource=[&](CScriptWorld::DamageSource& source) {
        if(source.kind==CScriptWorld::DamageSourceKind::Object&&source.handle==handle)source={};
    };
    clearSource(world.playerDamageSource);
    for(auto& entry:world.missionCharacters)clearSource(entry.second.lastDamageSource);
    for(auto& entry:world.missionVehicles)clearSource(entry.second.lastDamageSource);
    for(auto& explosion:world.scriptExplosions)clearSource(explosion.source);
    for(auto& entry:world.scriptFires)clearSource(entry.second.source);
    // # The four raw native target registration handles intentionally survive deletion.
    world.radarBlips.erase(std::remove_if(world.radarBlips.begin(),world.radarBlips.end(),
        [&](const auto& blip){return blip.entity==CScriptWorld::BlipEntity::Object&&blip.entityHandle==handle;}),world.radarBlips.end());
}
inline bool ObjectWeaponMatches(int32_t last,int32_t requested) {
    if(last<0)return false;
    if(requested==49)return last<=11;
    if(requested==50)return last<=39||last==44||last==45;
    return last==requested;
}
inline float ObjectEeProduct(float first,float second) {
    if(std::fpclassify(first)==FP_SUBNORMAL)first=std::copysign(0.0f,first);
    if(std::fpclassify(second)==FP_SUBNORMAL)second=std::copysign(0.0f,second);
    const double product=double(first)*double(second);
    const double maximum=std::numeric_limits<float>::max();
    if(product>=maximum)return std::numeric_limits<float>::max();
    if(product<=-maximum)return -std::numeric_limits<float>::max();
    float value=float(product);
    if(std::fabs(double(value))>std::fabs(product))value=std::nextafter(value,0.0f);
    return std::fpclassify(value)==FP_SUBNORMAL?std::copysign(0.0f,value):value;
}
inline void HideDamagedObject(CScriptWorld::Object& object) {
    object.damage.visible=false;object.collisionEnabled=false;object.dynamic=false;
    object.damage.proofs|=4;object.velocity={};object.rotationVelocity={};
}
enum class eObjectDamageResult { None, Changed, Delete };
inline eObjectDamageResult DamageScriptObject(CScriptWorld::Object& object,float damage) {
    if(!std::isfinite(damage)||!std::isfinite(object.damage.multiplier))return eObjectDamageResult::None;
    auto& state=object.damage;
    const float scaled=ObjectEeProduct(damage,state.multiplier);
    if(state.health>0) {
        const float capped=std::min(127.0f,scaled);
        const int32_t integer=capped<float(INT32_MIN)||capped>=2147483648.0f?INT32_MIN:int32_t(capped);
        const int8_t amount=int8_t(uint8_t(integer));
        state.health=int8_t(uint8_t(int32_t(state.health)-int32_t(amount)));
        if(state.health<=0) {
            if(state.damageEffect==1||state.damageEffect==4) {
                state.renderDamaged=true;state.health=0;object.collisionEnabled=false;
            }
            else {HideDamagedObject(object);return eObjectDamageResult::Delete;}
        }
        return eObjectDamageResult::Changed;
    }
    if(!state.damageEffect||!object.collisionEnabled||!(scaled>150.0f))return eObjectDamageResult::None;
    switch(state.damageEffect) {
    case 1:state.renderDamaged=true;break;
    case 3:HideDamagedObject(object);break;
    case 4:if(state.renderDamaged)HideDamagedObject(object);else state.renderDamaged=true;break;
    default:return eObjectDamageResult::None;
    }
    return eObjectDamageResult::Changed;
}

// Test the decoded COL primitives in a rigid native world frame. Bounds
// reject distant rays; they must not fill holes between authored triangles.
inline bool TraceCollisionModel(const CColModel& col,
    const std::array<float,16>& matrix,const CVector& start,
    const CVector& end,float& fraction,CVector& normal) {
    if(!std::isfinite(fraction)||fraction<=0)return false;
    for(float value:{start.x,start.y,start.z,end.x,end.y,end.z})if(!std::isfinite(value))return false;
    if(!std::all_of(matrix.begin(),matrix.end(),[](float value){return std::isfinite(value);}))return false;
    const auto local=[&](const CVector& point) {
        const std::array<float,3> delta{point.x-matrix[12],point.y-matrix[13],point.z-matrix[14]};
        std::array<float,3> result{};
        for(size_t axis=0;axis<3;++axis)for(size_t k=0;k<3;++k)result[axis]+=matrix[axis*4+k]*delta[k];
        return result;
    };
    using V=std::array<double,3>;
    const auto startLocal=local(start),endLocal=local(end);
    const V a{startLocal[0],startLocal[1],startLocal[2]},b{endLocal[0],endLocal[1],endLocal[2]};
    const auto sub=[](const V& x,const V& y)->V {return {x[0]-y[0],x[1]-y[1],x[2]-y[2]};};
    const auto dot=[](const V& x,const V& y) {return x[0]*y[0]+x[1]*y[1]+x[2]*y[2];};
    const auto cross=[](const V& x,const V& y)->V {return {x[1]*y[2]-x[2]*y[1],x[2]*y[0]-x[0]*y[2],x[0]*y[1]-x[1]*y[0]};};
    const auto point=[](const CVector& p)->V {return {p.x,p.y,p.z};};
    const V direction=sub(b,a);const double lengthSquared=dot(direction,direction);
    if(lengthSquared<1e-20)return false;
    double nearest=std::min(1.0,double(fraction));V hitNormal{};bool hit=false;
    const auto box=[&](const CVector& minimum,const CVector& maximum,
        double& entry,V& n) {
        const V lo=point(minimum),hi=point(maximum);
        double enter=0,leave=1;n={-direction[0],-direction[1],-direction[2]};
        for(size_t axis=0;axis<3;++axis) {
            if(std::fabs(direction[axis])<1e-12) {if(a[axis]<lo[axis]||a[axis]>hi[axis])return false;continue;}
            double nearDistance=(lo[axis]-a[axis])/direction[axis];
            double farDistance=(hi[axis]-a[axis])/direction[axis];
            const double sign=direction[axis]>0?-1.0:1.0;
            if(nearDistance>farDistance)std::swap(nearDistance,farDistance);
            if(nearDistance>enter) {enter=nearDistance;n={};n[axis]=sign;}
            leave=std::min(leave,farDistance);if(enter>leave)return false;
        }
        entry=enter;return enter>=0&&enter<=1;
    };
    double boundsEntry=0;V boundsNormal{};
    if(!box(col.minimum,col.maximum,boundsEntry,boundsNormal)||boundsEntry>=nearest)return false;
    const auto record=[&](double entry,V n) {
        if(entry<0||entry>=nearest||!std::isfinite(entry))return;
        const double length=std::sqrt(dot(n,n));if(!(length>1e-12))return;
        for(auto& component:n)component/=length;
        if(dot(n,direction)>0)for(auto& component:n)component=-component;
        nearest=entry;hitNormal=n;hit=true;
    };
    for(const auto& primitive:col.boxes) {
        double entry=0;V n{};if(box(primitive.minimum,primitive.maximum,entry,n))record(entry,n);
    }
    for(const auto& sphere:col.spheres) {
        if(!(sphere.radius>0))continue;
        const V offset=sub(a,point(sphere.center));const double projection=dot(offset,direction);
        const double c=dot(offset,offset)-double(sphere.radius)*sphere.radius;
        const double discriminant=projection*projection-lengthSquared*c;if(discriminant<0)continue;
        const double entry=c<=0?0:(-projection-std::sqrt(discriminant))/lengthSquared;
        V n{offset[0]+entry*direction[0],offset[1]+entry*direction[1],offset[2]+entry*direction[2]};
        if(dot(n,n)<1e-20)n={-direction[0],-direction[1],-direction[2]};
        record(entry,n);
    }
    for(const auto& triangle:col.triangles) {
        if(triangle.vertices[0]>=col.vertices.size()||triangle.vertices[1]>=col.vertices.size()||triangle.vertices[2]>=col.vertices.size())continue;
        const V v0=point(col.vertices[triangle.vertices[0]]),edge1=sub(point(col.vertices[triangle.vertices[1]]),v0),
            edge2=sub(point(col.vertices[triangle.vertices[2]]),v0),p=cross(direction,edge2);
        const double determinant=dot(edge1,p);if(std::fabs(determinant)<1e-12)continue;
        const V offset=sub(a,v0);const double u=dot(offset,p)/determinant;if(u<0||u>1)continue;
        const V q=cross(offset,edge1);const double v=dot(direction,q)/determinant;if(v<0||u+v>1)continue;
        record(dot(edge2,q)/determinant,cross(edge1,edge2));
    }
    if(!hit)return false;
    fraction=float(nearest);
    normal={float(matrix[0]*hitNormal[0]+matrix[4]*hitNormal[1]+matrix[8]*hitNormal[2]),
        float(matrix[1]*hitNormal[0]+matrix[5]*hitNormal[1]+matrix[9]*hitNormal[2]),
        float(matrix[2]*hitNormal[0]+matrix[6]*hitNormal[1]+matrix[10]*hitNormal[2])};
    return true;
}
inline bool TraceScriptObject(const CWorld& world,
    const CScriptWorld::Object& object,const CVector& start,
    const CVector& end,float& fraction,CVector& normal) {
    if(!object.collisionEnabled||!object.damage.visible)return false;
    if(world.scriptEnvironment&&
        !VcsScriptObjectAreaVisible(object.area,world.scriptEnvironment->area))return false;
    const auto found=world.collisionModels.find(uint32_t(object.model));
    if(found==world.collisionModels.end())return false;
    return TraceCollisionModel(found->second,ScriptObjectMatrix(
        object.x,object.y,object.z,object.rotationX,object.rotationY,object.heading),
        start,end,fraction,normal);
}
inline bool ApplyScriptObjectAttachment(CScriptWorld::Object& object,
    const std::array<float,16>& parent,const std::array<float,3>& offset,const std::array<float,3>& rotation) {
    if(!std::all_of(parent.begin(),parent.end(),[](float v){return std::isfinite(v);}))return false;
    const auto local=ScriptObjectMatrix(0,0,0,rotation[0],rotation[1],rotation[2]);
    std::array<float,16> matrix{};matrix[15]=1;
    for(size_t column=0;column<3;++column)for(size_t row=0;row<3;++row)
        for(size_t k=0;k<3;++k)matrix[column*4+row]+=parent[k*4+row]*local[column*4+k];
    for(size_t row=0;row<3;++row) {
        matrix[12+row]=parent[12+row];
        for(size_t k=0;k<3;++k)matrix[12+row]+=parent[k*4+row]*offset[k];
    }
    if(!std::all_of(matrix.begin(),matrix.end(),[](float v){return std::isfinite(v);}))return false;
    constexpr float degrees=57.29577951308232f;
    const float pitch=std::asin(std::clamp(matrix[6],-1.0f,1.0f));
    // # Invert the same Z-X-Y basis used by rendering and native object rotation.
    const bool regular=std::fabs(std::cos(pitch))>1e-5f;
    object.rotationX=pitch*degrees;
    object.rotationY=regular?std::atan2(-matrix[2],matrix[10])*degrees:0;
    object.heading=(regular?std::atan2(-matrix[4],matrix[5]):std::atan2(matrix[1],matrix[0]))*degrees;
    object.x=matrix[12];object.y=matrix[13];object.z=matrix[14];return true;
}
struct CExplosionProfile {
    float radius=0,force=0;
    uint32_t lifetime=750;
    int32_t weapon=44;
};
inline bool ExplosionProfile(int32_t type,CExplosionProfile& result) {
    // # CExplosion::AddExplosion jump table0x4B4180, data paths0x2E1394..2E21D8.
    static constexpr CExplosionProfile profiles[]={
        {9,300,750,12},{6,0,3000,17},{10,300,750,32},
        {9,300,4250,44},{9,300,4250,44},{9,300,4250,44},
        {6,300,750,44},{12,500,750,44},{10,150,750,15},
        {7,150,750,44},{10,150,750,44},{8,50,750,44}};
    if(type<0||size_t(type)>=std::size(profiles))return false;
    result=profiles[type];return true;
}
inline bool AddScriptExplosion(CScriptWorld& world,int32_t type,
    const std::array<float,3>& position,std::string& error,CScriptWorld::DamageSource source={},
    bool* emitted=nullptr) {
    if(emitted)*emitted=false;
    CExplosionProfile profile;
    if(!ExplosionProfile(type,profile)||
        !std::all_of(position.begin(),position.end(),[](float v){return std::isfinite(v);})) {
        error="ADD_EXPLOSION requires a native type0..11 and finite coordinates.";return false;
    }
    auto slot=std::find_if(world.scriptExplosions.begin(),world.scriptExplosions.end(),
        [&](const auto& e){return !e.active||uint32_t(world.gameMilliseconds-e.startedAt)>=e.lifetime;});
    if(slot==world.scriptExplosions.end())return true; // Retail ignores allocation failure.
    if(!world.createScriptExplosion) {error="ADD_EXPLOSION requires the live world-effect consumer.";return false;}
    CScriptWorld::ScriptExplosion candidate{position,type,world.gameMilliseconds,profile.lifetime,true,source};
    // # A callback can enqueue nearby props. Reserve this slot before dispatch.
    const auto previous=*slot;
    *slot=candidate;
    if(!world.createScriptExplosion(candidate,error)) {*slot=previous;return false;}
    if(emitted)*emitted=true;
    *slot=candidate;return true;
}
inline bool ExplosiveProp(const CScriptWorld& world,int32_t model) {
    const auto& ids=world.nativeExplosiveProps;
    return model>=0&&(model==ids[0]||model==ids[1]||model==ids[2]);
}

inline bool TriggerExplosiveProp(CScriptWorld& world,
    CScriptWorld::Object& object) {
    if(!ExplosiveProp(world,object.model)||object.damage.explosionTriggered||
        !object.damage.visible||!std::isfinite(object.x)||!std::isfinite(object.y)||!std::isfinite(object.z))return false;
    object.damage.explosionTriggered=true;
    // # The slot is visible to IS_EXPLOSION_IN_AREA before its damage pulse.
    auto slot=std::find_if(world.scriptExplosions.begin(),world.scriptExplosions.end(),[&](const auto& event) {
        return !event.active||uint32_t(world.gameMilliseconds-event.startedAt)>=event.lifetime;
    });
    if(slot!=world.scriptExplosions.end()&&world.createScriptExplosion) {
        CExplosionProfile profile;
        ExplosionProfile(9,profile);
        const int player=0;
        *slot={{object.x,object.y,object.z+.5f},9,world.gameMilliseconds,profile.lifetime+100u,true,
            {CScriptWorld::DamageSourceKind::Character,player},true,true};
        std::string error;
        if(!world.createScriptExplosion(*slot,error))slot->active=false;
    }
    const auto scatter=[&] {return (int(world.nextNativeRandom()&255u)-128)*.0002f*50.f;};
    object.dynamic=true;
    object.velocity[0]+=scatter();
    object.velocity[1]+=scatter();
    object.velocity[2]+=(object.model==world.nativeExplosiveProps[0]?.55f:.45f)*50.f;
    return true;
}

inline void TriggerNativeExplosive(CScriptWorld& world,
    const CWorld& native,uint32_t index) {
    if(index>=native.instances.size()||!ExplosiveProp(world,int32_t(native.instances[index].modelId)))return;
    // # The native dummy becomes one live object, retaining its transform and COL.
    CExplosionProfile profile;
    ExplosionProfile(9,profile);
    auto* object=UprootNativeObject(world,native,index,profile.force,-1);
    if(object)TriggerExplosiveProp(world,*object);
}

inline void TriggerNearbyProps(CScriptWorld& world,const CVector& point,float radius) {
    if(!world.objectWorld||!std::isfinite(point.x)||!std::isfinite(point.y)||!std::isfinite(point.z)||
        std::none_of(world.nativeExplosiveProps.begin(),world.nativeExplosiveProps.end(),[](int id){return id>=0;}))return;
    const auto& native=*world.objectWorld;
    const auto visit=[&](uint32_t index) {
        if(index>=native.instances.size())return;
        const auto& instance=native.instances[index];
        if(instance.poolHeader!=0x2c||!ExplosiveProp(world,int32_t(instance.modelId)))return;
        const auto& m=instance.matrix;
        if(std::hypot(m[12]-point.x,m[13]-point.y,m[14]-point.z)>=radius)return;
        const auto col=native.collisionModels.find(instance.modelId);
        if(col==native.collisionModels.end()||!native.collisionModelEnabled(col->second))return;
        TriggerNativeExplosive(world,native,index);
    };
    if(native.collisionIndexOwner==native.instances.data()&&native.collisionIndexCount==native.instances.size()&&
       native.collisionIndexModels==native.collisionModels.size()&&radius<256.f&&
       std::fabs(point.x)<1.e7f&&std::fabs(point.y)<1.e7f) {
        const auto cell=[](float v){return int32_t(std::floor(v/CollisionCellSize));};
        for(int x=cell(point.x-radius);x<=cell(point.x+radius);++x)
            for(int y=cell(point.y-radius);y<=cell(point.y+radius);++y) {
                const auto found=native.collisionCells.find({x,y});
                if(found!=native.collisionCells.end())for(auto index:found->second)visit(index);
            }
        for(auto index:native.collisionLargeInstances)visit(index);
    } else for(uint32_t index=0;index<native.instances.size();++index)visit(index);
}

inline bool AdvancePhysicalObjectContact(CScriptWorld& world,
    CScriptWorld::Object& object,float seconds,CPropTraceSample* trace=nullptr) {
    CFrameTraceScope timer(VcsSubsystem(eSubsystem::PropWorld));
    if(!world.objectWorld||!object.collisionEnabled)return false;
    const auto& nativeWorld=*world.objectWorld;
    const auto found=nativeWorld.collisionModels.find(uint32_t(object.model));
    if(found==nativeWorld.collisionModels.end()||found->second.spheres.empty())return false;
    const auto& model=found->second;
    float reach=0;
    for(const auto& sphere:model.spheres)
        reach=std::max(reach,std::hypot(sphere.center.x,sphere.center.y,sphere.center.z)+sphere.radius);
    if(!(reach>0&&std::isfinite(reach)))return false;
    CNativeBody body;
    body.halfLength=body.halfWidth=reach;body.lower=-reach;body.height=2*reach;
    body.collision=&model;body.ignoredScriptObject=object.handle;body.physicalObject=true;
    using namespace VcsVehicleContact;
    auto pose=ScriptObjectMatrix(object.x,object.y,object.z,
        object.rotationX,object.rotationY,object.heading);
    const float speed=std::hypot(object.velocity[0],object.velocity[1],object.velocity[2]);
    const float spin=std::hypot(object.rotationVelocity[0],object.rotationVelocity[1],object.rotationVelocity[2]);
    const int steps=std::clamp(int(std::ceil((speed+spin*reach)*seconds/.08f)),1,256);
    const float dt=seconds/float(steps);
    CNativeSphereRegion staticGeometry;
    unsigned clearanceSamples=0;
    const auto clear=[&](const std::array<float,16>& frame,CNativeContact& contact) {
        const CVector center{frame[12],frame[13],frame[14]};
        const float r=reach+.01f;
        const CVector low{center.x-r,center.y-r,center.z-r};
        const CVector high{center.x+r,center.y+r,center.z+r};
        // # Select once for repeated probes. Single-probe updates take the ordinary path.
        if(++clearanceSamples>1 && r<50.01f && !staticGeometry.contains(nativeWorld,low,high)) {
            const float margin=std::min(63.9f-r,1.0f+speed*seconds);
            PrepareNativeSphereRegion(staticGeometry,nativeWorld,
                {low.x-margin,low.y-margin,low.z-margin},
                {high.x+margin,high.y+margin,high.z+margin},true,
                std::sqrt(body.halfLength*body.halfLength+body.halfWidth*body.halfWidth+
                    body.height*body.height));
        }
        body.collisionTransform=frame;
        body.collisionTransform[12]=body.collisionTransform[13]=body.collisionTransform[14]=0;
        return NativeBodyClear(nativeWorld,center,body,&contact,&staticGeometry);
    };
    for(int step=0;step<steps;++step) {
        float remaining=dt;
        float frictionSpent=0.0f;
        for(int impact=0;impact<8&&remaining>1e-7f;++impact) {
            auto candidate=pose;
            if(!object.damage.disableTurnForce) {
                const std::array<float,3> angular{object.rotationVelocity[0]/50.0f,
                    object.rotationVelocity[1]/50.0f,object.rotationVelocity[2]/50.0f};
                VcsAdvanceObjectFrame(pose,angular,remaining*50.0f,candidate);
            }
            for(int axis=0;axis<3;++axis)candidate[12+axis]=pose[12+axis]+object.velocity[axis]*remaining;
            if(ResolveScriptDynamicPair(world,object,candidate))continue;
            const int entityCollision=world.objectPhysicalCollision?
                world.objectPhysicalCollision(object.handle,pose,candidate):
                world.objectSlideCollision?world.objectSlideCollision(object.handle,
                    {candidate[12],candidate[13],candidate[14]}):0;
            if(entityCollision>0) {
                if(object.recordsCollisions)object.collided=true;
                for(float& value:object.velocity)value*=-std::clamp(object.damage.elasticity,0.0f,1.0f);
                break;
            }
            CNativeContact contact;
            if(clear(candidate,contact)) {pose=candidate;break;}
            if(object.recordsCollisions)object.collided=true;
            if(!contact.valid)break;
            CNativeContact initial;
            if(clear(pose,initial)) {
                float low=0,high=1;
                auto lastClear=pose;
                for(int iteration=0;iteration<10;++iteration) {
                    const float fraction=(low+high)*.5f;
                    auto sample=pose;
                    if(!object.damage.disableTurnForce) {
                        const std::array<float,3> angular{object.rotationVelocity[0]/50.0f,
                            object.rotationVelocity[1]/50.0f,object.rotationVelocity[2]/50.0f};
                        VcsAdvanceObjectFrame(pose,angular,remaining*50.0f*fraction,sample);
                    }
                    for(int axis=0;axis<3;++axis)sample[12+axis]=pose[12+axis]+object.velocity[axis]*remaining*fraction;
                    CNativeContact sampleContact;
                    if(clear(sample,sampleContact)) {low=fraction;lastClear=sample;}
                    else {high=fraction;if(sampleContact.valid)contact=sampleContact;}
                }
                pose=lastClear;
                remaining*=1.0f-low;
            } else if(initial.valid) {
                contact=initial;
                for(int axis=0;axis<3;++axis) {
                    const float normal=axis==0?contact.normal.x:axis==1?contact.normal.y:contact.normal.z;
                    pose[12+axis]+=normal*contact.penetration;
                }
            }
            const Point arm{contact.point.x-pose[12],contact.point.y-pose[13],contact.point.z-pose[14]};
            const Point normal=unit(contact.normal);
            Point linear{object.velocity[0],object.velocity[1],object.velocity[2]};
            Point angular{object.rotationVelocity[0],object.rotationVelocity[1],object.rotationVelocity[2]};
            const float inverseMass=1.0f/object.damage.mass;
            const float inverseTurnMass=object.damage.disableTurnForce?0.0f:1.0f/object.damage.turnMass;
            const auto apply=[&](Point impulse) {
                linear=add(linear,scale(impulse,inverseMass));
                angular=add(angular,scale(cross(arm,impulse),inverseTurnMass));
            };
            const float normalSpeed=dot(add(linear,cross(angular,arm)),normal);
            const Point lever=cross(arm,normal);
            const float inverseContactMass=inverseMass+dot(lever,lever)*inverseTurnMass;
            if(normalSpeed<0&&inverseContactMass>0)
                apply(scale(normal,-(1.0f+object.damage.elasticity)*normalSpeed/inverseContactMass));
            if(nativeWorld.nativeSurfaceAdhesionValid) {
                const Point pointVelocity=add(linear,cross(angular,arm));
                const Point tangent=subtract(pointVelocity,scale(normal,dot(pointVelocity,normal)));
                const float tangentSpeed=std::sqrt(dot(tangent,tangent));
                if(tangentSpeed>1e-6f) {
                    const unsigned groupA=adhesionGroup(contact.surfaceA),groupB=adhesionGroup(contact.surfaceB);
                    const float adhesion=nativeWorld.nativeSurfaceAdhesion[groupB*6+groupA];
                    const float limit=std::max(0.0f,adhesion*dt*50.0f*1.5f*50.0f-frictionSpent);
                    const float impulse=std::min(tangentSpeed*object.damage.mass,limit);
                    apply(scale(tangent,-impulse/tangentSpeed));
                    frictionSpent+=impulse;
                }
            }
            object.velocity={linear.x,linear.y,linear.z};
            object.rotationVelocity={angular.x,angular.y,angular.z};
        }
    }
    if(trace) {
        trace->substeps=unsigned(steps);
        trace->worldClearanceProbes=clearanceSamples;
    }
    object.x=pose[12];object.y=pose[13];object.z=pose[14];
    const float pitch=std::asin(std::clamp(pose[6],-1.0f,1.0f));
    const bool regular=std::fabs(std::cos(pitch))>1e-5f;
    constexpr float degrees=57.295779513f;
    object.rotationX=pitch*degrees;
    object.rotationY=regular?std::atan2(-pose[2],pose[10])*degrees:0;
    object.heading=(regular?std::atan2(-pose[4],pose[5]):std::atan2(pose[1],pose[0]))*degrees;
    return true;
}

inline void AdvanceScriptObjects(CScriptWorld& world,uint32_t elapsed,bool vcs=true) {
    world.frameScriptCoronas.clear();
    const float nativeStep=std::isfinite(world.nativeScriptTimeStep)?std::max(0.0f,world.nativeScriptTimeStep):0;
    for(auto& explosion:world.scriptExplosions) {
        if(!explosion.active)continue;
        const uint32_t age=world.gameMilliseconds-explosion.startedAt;
        if(explosion.pendingBlast&&age>100u) {
            explosion.pendingBlast=false;
            std::string error;
            if(world.createScriptExplosion)world.createScriptExplosion(explosion,error);
        }
        if(age>=explosion.lifetime)explosion.active=false;
    }
    for(auto& object:world.objects)if(object.recordsCollisions) {
        object.collided=false;
        object.collidedVehicles.clear();
    }
    for(auto& object:world.objects) {
        HydrateScriptObject(world,object);
        if(object.damage.explosionTriggered&&object.damage.visible&&nativeStep>0&&
           (world.nextNativeRandom()&31u)==10u) {
            HideDamagedObject(object);
            object.gravity=false;
            continue;
        }
        if(object.recordsCollisions) {
            if(object.collisionEnabled&&world.objectSlideCollision&&
                world.objectSlideCollision(object.handle,{object.x,object.y,object.z})>0)object.collided=true;
        }
        if(object.attachedCharacter>=0) {
            if(object.attachedCharacter==(0)||world.missionCharacters.count(object.attachedCharacter)) {
                std::array<float,16> matrix;
                if(world.characterBoneMatrix&&world.characterBoneMatrix(object.attachedCharacter,object.attachedBone,matrix))
                    ApplyScriptObjectAttachment(object,matrix,object.attachmentOffset,object.attachmentRotation);
                continue;
            }
            object.attachedCharacter=-1;
        }
        if(object.attachedVehicle>=0) {
            const auto car=world.missionVehicles.find(object.attachedVehicle);
            if(car!=world.missionVehicles.end()&&!car->second.deleted) {
                std::array<float,16> matrix;
                if(world.vehicleWorldMatrix&&world.vehicleWorldMatrix(object.attachedVehicle,matrix)) {
                    ApplyScriptObjectAttachment(object,matrix,object.attachmentOffset,object.attachmentRotation);
                }
                continue;
            }
            object.attachedVehicle=-1;
        }
        if(!object.dynamic||object.positionFrozen||object.damage.disableMoveForce)continue;
        const float seconds=object.damage.propertiesLoaded?nativeStep/50.0f:std::min(.1f,float(elapsed)*.001f);
        if(seconds<=0)continue;
        CPropTraceScope propTimer(TracedSimulation,object.model,object.handle,
            object.x,object.y,object.z);
        CPropTraceSample* trace=propTimer.sample();
        if(object.gravity)object.velocity[2]-=20.0f*seconds;
        if(object.damage.propertiesLoaded) {
            const float resistance=object.damage.airResistance;
            const float speed=std::hypot(object.velocity[0],object.velocity[1],object.velocity[2])/50.0f;
            const float linear=std::pow(resistance>.1f?resistance:std::max(0.0f,1.0f-resistance*speed),nativeStep);
            const float angular=resistance>.1f?linear:.99f;
            for(auto& value:object.velocity)value*=linear;
            for(auto& value:object.rotationVelocity)value*=angular;
        }
        const bool nativeContact=AdvancePhysicalObjectContact(world,object,seconds,trace);
        const float distance=std::hypot(object.velocity[0],object.velocity[1],object.velocity[2])*seconds;
        const int steps=std::clamp(int(std::ceil(std::min(distance,64.0f)/.25f)),1,256);
        const float dt=seconds/float(steps);
        for(int index=0;!nativeContact&&index<steps;++index) {
            if(trace) ++trace->substeps;
            std::array<float,3> next{object.x+object.velocity[0]*dt,object.y+object.velocity[1]*dt,object.z+object.velocity[2]*dt};
            if(object.collisionEnabled&&ResolveScriptDynamicPair(world,object,
                ScriptObjectMatrix(next[0],next[1],next[2],object.rotationX,object.rotationY,object.heading)))continue;
            bool blocked=object.collisionEnabled&&world.objectSlideCollision&&world.objectSlideCollision(object.handle,next)>0;
            if(object.collisionEnabled&&world.objectSegmentCollision) {
                if(trace) ++trace->worldClearanceProbes;
                if(world.objectSegmentCollision({object.x,object.y,object.z},next)<1)blocked=true;
            }
            if(blocked) {if(object.recordsCollisions)object.collided=true;for(auto& value:object.velocity)value*= -std::clamp(object.damage.elasticity,0.0f,1.0f);break;}
            object.x=next[0];object.y=next[1];object.z=next[2];
        }
        if(!nativeContact&&!object.damage.disableTurnForce&&
            std::any_of(object.rotationVelocity.begin(),object.rotationVelocity.end(),[](float value){return value!=0;})) {
            const auto matrix=ScriptObjectMatrix(object.x,object.y,object.z,
                object.rotationX,object.rotationY,object.heading);
            std::array<float,16> advanced;
            const std::array<float,3> angular{object.rotationVelocity[0]/50.0f,
                object.rotationVelocity[1]/50.0f,object.rotationVelocity[2]/50.0f};
            if(VcsAdvanceObjectFrame(matrix,angular,nativeStep,advanced)) {
                const float pitch=std::asin(std::clamp(advanced[6],-1.0f,1.0f));
                const bool regular=std::fabs(std::cos(pitch))>1e-5f;
                object.rotationX=pitch*57.295779513f;
                object.rotationY=regular?std::atan2(-advanced[2],advanced[10])*57.295779513f:0;
                object.heading=(regular?std::atan2(-advanced[4],advanced[5]):
                    std::atan2(advanced[1],advanced[0]))*57.295779513f;
            }
        } else {}
        if(object.damage.propertiesLoaded&&world.objectWorld&&world.waterHeightAt) {
            const auto collision=world.objectWorld->collisionModels.find(uint32_t(object.model));
            const auto sampleWater=[&](float x,float y,float referenceZ) {
                VcsHovercraft::WaterSample sample;
                sample.available=world.waterHeightAt({x,y,referenceZ},sample.height)&&
                    VcsWaterDepthAllowsContact(referenceZ,sample.height);
                return sample;
            };
            if(collision==world.objectWorld->collisionModels.end()||
                !ApplyVcsObjectWater(object,collision->second,
                    ScriptObjectMatrix(object.x,object.y,object.z,
                        object.rotationX,object.rotationY,object.heading),nativeStep,sampleWater))
                object.inWater=false;
        } else if(world.objectInWater)object.inWater=world.objectInWater(object);
    }
    for(auto& entry:world.scriptFires) {
        auto& fire=entry.second;if(!fire.active)continue;
        if(!fire.scriptOwned&&int32_t(world.gameMilliseconds-fire.endsAt)>=0) {fire.active=false;continue;}
        fire.strength=std::min(1.0f,fire.strength+.002f*nativeStep);
        if(!fire.attachedKind)continue;
        if(fire.attachedKind==1) {
            if(fire.attachedHandle==(0)) {fire.position={world.x,world.y,world.z};if(world.health<=0)fire.active=false;}
            else {
                const auto ped=world.missionCharacters.find(fire.attachedHandle);
                if(ped==world.missionCharacters.end()||!ped->second.alive)fire.active=false;
                else fire.position={ped->second.x,ped->second.y,ped->second.z};
            }
        } else {
            const auto car=world.missionVehicles.find(fire.attachedHandle);
            if(car==world.missionVehicles.end()||car->second.deleted)fire.active=false;
            else fire.position={car->second.x,car->second.y,car->second.z};
        }
    }
    for(auto entry=world.scriptFires.begin();entry!=world.scriptFires.end();)
        if(!entry->second.active&&!entry->second.scriptOwned)entry=world.scriptFires.erase(entry);else ++entry;
}

// # VCS 132C50 selects object effect 8, whose 291ED0 producer emits a twelve-particle BALLOON_EXP ring and positional native one-shot event 0x27.
inline void EmitVcsBalloonBurst(CScriptWorld& world,
    const CScriptWorld::Object& object) {
    std::array<float,3> eye{world.x,world.y,world.z};
    if(world.particleCameraPosition) {
        const auto camera=world.particleCameraPosition();
        if(std::all_of(camera.begin(),camera.end(),[](float value){return std::isfinite(value);}))eye=camera;
    }
    float dx=eye[0]-object.x,dy=eye[1]-object.y;
    if(dx*dx+dy*dy<.01f)dx=1.0f;
    const float length=std::hypot(dx,dy);
    if(length>0&&std::isfinite(length)) {dx/=length;dy/=length;}
    else {dx=1;dy=0;}
    std::vector<CScriptWorld::ScriptParticle> particles;
    particles.reserve(12);
    constexpr float pi=3.14159265358979323846f;
    for(unsigned index=0;index<12;++index) {
        // # Native truncates its floating-point index on a 1024-position turn.
        const unsigned angleIndex=unsigned(float(index)*(256.0f/3.0f))&1023u;
        const float angle=float(angleIndex)*(2.0f*pi/1024.0f);
        const float horizontal=.1f*std::sin(angle),vertical=.1f*std::cos(angle);
        CScriptWorld::ScriptParticle particle;
        particle.type=79;particle.position={object.x,object.y,object.z};
        particle.velocity={-dy*horizontal,dx*horizontal,vertical};
        const float random=float(world.nextNativeRandom())*(1.0f/2147483648.0f);
        particle.size=1.5f+.5f*random;particle.lifetimeMilliseconds=1000;
        particles.push_back(particle);
    }
    if(world.createScriptParticles) {
        std::string error;
        world.createScriptParticles(particles,error);
    }
    if(world.audioSubsystemEnabled&&world.scriptSounds.size()<4096) {
        CScriptWorld::ScriptSound sound;
        sound.id=39;sound.position={object.x,object.y,object.z};
        world.scriptSounds.push_back(sound);
    }
}

inline void HitScriptObject(CScriptWorld& world,int32_t handle,
    int32_t weapon,float damage,bool melee,bool shotgun,const CVector& normal) {
    const auto found=std::find_if(world.objects.begin(),world.objects.end(),[&](const auto& o){return o.handle==handle;});
    if(found==world.objects.end())return;
    auto& object=*found;HydrateScriptObject(world,object);
    if(!melee&&damage>0&&object.collisionEnabled&&TriggerExplosiveProp(world,object))return;
    const bool damageBranch=object.damage.mass>=99999.0f||object.damage.multiplier>=99.9f;
    if(melee||shotgun)object.damage.lastWeapon=int8_t(uint8_t(weapon));
    if(damageBranch) {
        if(object.damage.proofs&(melee?16u:1u))return;
        object.damage.lastWeapon=int8_t(uint8_t(weapon));
        if(DamageScriptObject(object,damage)==eObjectDamageResult::Delete) {
            if(world.objectWorld&&object.damage.effect2==8)
                EmitVcsBalloonBurst(world,object);
            DeleteScriptObject(world,handle);
        }
    } else if(!object.damage.disableMoveForce&&object.damage.mass>0&&std::isfinite(object.damage.mass)) {
        // # Native hit impulse is applied in native velocity units then limited to +/-4 per component; the host stores world units per second.
        const float force=melee?-5.0f:-4.0f;
        const std::array<float,3> direction{normal.x,normal.y,normal.z};
        for(size_t axis=0;axis<3;++axis)
            object.velocity[axis]=std::clamp(object.velocity[axis]/50.0f+force*direction[axis]/object.damage.mass,-4.0f,4.0f)*50.0f;
        object.dynamic=true;
    }
}
inline void ExplodeScriptObjects(CScriptWorld& world,
    const CVector& position,float radius,int32_t /*weapon*/,float force=300.0f) {
    if(!std::isfinite(radius)||radius<=0||!std::isfinite(force)||force<=0)return;
    TriggerNearbyProps(world,position,radius);
    std::vector<int32_t> removed;
    for(auto& object:world.objects) {
        HydrateScriptObject(world,object);
        if(!object.damage.visible)continue;
        if(world.objectWorld&&
            !VcsScriptObjectAreaVisible(object.area,world.area))continue;
        const float distance=std::hypot(object.x-position.x,object.y-position.y,object.z-position.z);
        if(distance>=radius)continue;
        if(ScriptObjectInCollisionArea(world,object.area))TriggerExplosiveProp(world,object);
        if(object.damage.proofs&4u)continue;
        const float falloff=std::min(1.0f,2.0f*(1-distance/radius));
        // # CWorld::TriggerExplosion (0x1929A8) does not overwrite CEntity+0x5B for objects. Preserve a preceding bullet/melee damage query record.
        const bool glass=world.nativeObjectBreakableGlass&&world.nativeObjectBreakableGlass(object.model);
        if(glass&&distance<10) {
            object.damage.visible=false;object.collisionEnabled=false;
            world.scriptState.brokenGlassObjects.insert(object.handle);
        }
        const bool special=object.model>=0&&(object.model==world.nativeBlastBarriers[0]||
            object.model==world.nativeBlastBarriers[1]);
        if(!glass&&!object.dynamic&&((object.damage.uprootLimit>0&&object.damage.uprootLimit<force)||special))object.dynamic=true;
        const float damage=(object.dynamic?300.0f:3000.0f)*falloff;
        if(object.dynamic&&!object.positionFrozen&&!object.damage.disableMoveForce) {
            const float impulse=force*falloff*0.0007142857066355646f/std::max(distance,.01f)*50.0f;
            object.velocity[0]+=(object.x-position.x)*impulse;
            object.velocity[1]+=(object.y-position.y)*impulse;
            object.velocity[2]+=std::max(0.0f,object.z-position.z)*impulse;
        }
        if(DamageScriptObject(object,damage)==eObjectDamageResult::Delete) {
            if(world.objectWorld&&object.damage.effect2==8)
                EmitVcsBalloonBurst(world,object);
            removed.push_back(object.handle);
        }
    }
    for(int32_t handle:removed)DeleteScriptObject(world,handle);
}

inline float NativeObjectMeleeDamage(const std::vector<uint8_t>& bytes,int32_t weapon,
    uint32_t sequence,bool moving) {
    const auto move=VcsFightMove(bytes,weapon,sequence,moving);
    return move.valid?float(move.damage):0.0f;
}

