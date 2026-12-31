// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/World.h"

struct CNativeBody {
    float halfLength=.3f,halfWidth=.3f,lower=.05f,height=1.7f,yaw=0,pitch=0,roll=0;
    bool character=false;
    const CColModel* collision=nullptr;
    std::array<float,16> collisionTransform{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    uint16_t sectorLists=0xFFFF;
    int32_t ignoredScriptObject=-1;
    uint64_t impactVehicleIdentity=0;
    bool physicalObject=false;
    bool collectRoadContacts=false;
    bool reportBoxContact=false;
    bool vcsCollision=false;
    bool pspCollision=false;
    // # Transient, geometry-verified wheel support for a low road edge.
    const CColModel* wheelStepModel=nullptr;
    uint32_t wheelStepInstance=UINT32_MAX;
    float wheelStepTop=0,wheelStepTolerance=0,wheelStepMaximumLift=0;
    CVector wheelStepNormal{};
};
struct CNativeContactPoint {
    CVector point{},normal{};
    float penetration=0;
    uint8_t surfaceA=0,surfaceB=0;
    uint8_t pieceA=0,pieceB=0;
};
struct CNativeContact {
    CVector point;
    CVector normal;
    bool valid = false;
    float penetration = 0.0f;
    // Index into the immutable native-world instance list, if the hit came
    // from an authored world instance rather than a scripted entity.
    uint32_t nativeInstance = UINT32_MAX;
    // # Live script object responsible for this contact, when it was not a native world instance. This identifies movable props after uprooting.
    int32_t scriptObjectHandle = -1;
    uint8_t surfaceA=0,surfaceB=0;
    uint8_t pieceA=0,pieceB=0;
    CVector bodyPosition;
    bool bodyPositionValid=false;
    float bodyYaw=0;
    bool bodyYawValid=false;
    bool staticBuildingOrInfinite=true;
    bool approximate=false;
    std::vector<CNativeContactPoint> roadContacts;
};
struct CNativeMoveResult {
    CVector position;
    bool clear=false,blocked=false,recovered=false;
    CNativeContact contact;
};
// # Static native geometry selected for one solver advance.
struct CNativeSphereRegion {
    struct Triangle {
        CColTriangle source;
        CVector a,b,c;
    };
    struct Instance {
        CVector minimum{},maximum{};
        uint32_t index=0;
        bool overlaps=false;
        bool filteredTriangles=false;
        std::vector<Triangle> triangles;
    };
    const CWorld* world=nullptr;
    CVector minimum{},maximum{};
    std::vector<Instance> instances;
    bool liveScriptObjects=false;
    uint64_t collisionRevision=0;
    std::vector<uint32_t> overlappingInstances;
    std::array<int,4> sectorRectangle{-1,-1,-1,-1};
    std::vector<uint32_t> sectorOrder;

    bool contains(const CWorld& scene,CVector low,CVector high) const {
        return world==&scene && collisionRevision==scene.collisionRevision &&
            low.x>=minimum.x && low.y>=minimum.y && low.z>=minimum.z &&
            high.x<=maximum.x && high.y<=maximum.y && high.z<=maximum.z;
    }
    struct Bounds {
        CVector minimum,maximum;
    };
    std::vector<Bounds> obstacles;
    std::vector<size_t> scriptObjects;
    CColModel probeSphere;

    bool clearBounds(const CWorld& scene,CVector low,CVector high) const {
        if(liveScriptObjects||!contains(scene,low,high))return false;
        for(const auto& obstacle:obstacles) {
            if(high.x>=obstacle.minimum.x&&low.x<=obstacle.maximum.x&&
                high.y>=obstacle.minimum.y&&low.y<=obstacle.maximum.y&&
                high.z>=obstacle.minimum.z&&low.z<=obstacle.maximum.z)return false;
        }
        return true;
    }
};
void PrepareNativeSphereRegion(CNativeSphereRegion& region,const CWorld& world,
    CVector minimum,CVector maximum,bool liveScriptObjects=false,float sectorRadius=0);
CNativeMoveResult MoveNativeBody(const CWorld& world,
    const CVector& from,const CVector& desired,const CNativeBody& body,
    CNativeSphereRegion* region);
struct CNativeBodySample {
    CVector position;
    CNativeBody body;
};
bool NativeBuildingSphereContact(const CWorld& world,
    const CVector& position,float radius,bool& hit);
bool NativeWorldSphereContact(const CWorld& world,
    const CVector& position,float radius,uint16_t sectorLists,bool scriptObjects,bool& hit,
    int32_t ignoredVehicle=-1);
bool NativeSphereModelContact(const CVector& position,float radius,
    const CColModel& model,const std::array<float,16>& matrix,bool& hit,
    CNativeContact* contact=nullptr);
bool NativeBodyClear(const CWorld& world,const CVector& position,
    const CNativeBody& body,CNativeContact* contact=nullptr);
bool NativeBodyClear(const CWorld& world,const CVector& position,
    const CNativeBody& body,CNativeContact* contact,CNativeSphereRegion* region);
bool NativeBodySweepClear(const CWorld& world,
    const std::vector<CNativeBodySample>& samples,
    CNativeContact* contact=nullptr,size_t* blockedSample=nullptr);
bool NativeCharacterPropContact(const CWorld& world,
    const CVector& from,const CVector& to,
    const CNativeBody& body,CNativeContact& contact);
CNativeMoveResult MoveNativeBody(const CWorld& world,
    const CVector& from,const CVector& desired,const CNativeBody& body);
CNativeBody NativeCharacterBody();
CNativeBody NativeCharacterBody(float heightScale,float widthScale);
bool NativeCharacterModelClear(const CVector& position,
    const CColModel& model,const std::array<float,16>& matrix);
bool NativeCharacterModelClear(const CVector& position,
    const CColModel& model,const std::array<float,16>& matrix,float heightScale,float widthScale);
CNativeMoveResult MoveNativeCharacter(const CWorld& world,
    const CVector& from,const CVector& desired,
    const CNativeBody& body);
CNativeMoveResult MoveNativeCharacter(const CWorld& world,
    const CVector& from,const CVector& desired);
bool NativeVehicleBodiesOverlap(const CVector& first,const CNativeBody& firstBody,
    const CVector& second,const CNativeBody& secondBody,
    CNativeContact* contact=nullptr);
