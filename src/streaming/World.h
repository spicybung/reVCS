// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>
#include "WaterGrid.h"
#include "src/world/WaterSurface.h"
#include "src/control/RoadControl.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

struct CVector {
    float x = 0, y = 0, z = 0;
};
struct CVcsZonePopulationRecord {
    uint16_t carDensity=0;
    std::array<uint16_t,13> vehicleClassThresholds{};
    std::array<uint16_t,9> gangCarThresholds{};
    uint16_t policeCarThreshold=0;
    uint16_t pedestrianDensity=0;
    std::array<uint16_t,9> gangPedestrianThresholds{};
    uint16_t policePedestrianThreshold=0;
    uint16_t pedestrianGroup=0;
};
struct CZone {
    std::string name;
    CVector minimum, maximum;
    uint32_t type = 0, level = 0;
    int32_t child=-1,next=-1;
    uint16_t populationDay=0,populationNight=0;
    bool populationLoaded = false;
    std::array<CVcsZonePopulationRecord,2> populationRecords{};

    bool contains(const CVector& point) const;
};
struct CNativeZonePopulation {
    // # Native densities: total, nine individual gangs, police. Thresholds in CZoneInfo are expanded to independent weights for script overrides.
    std::array<int32_t,11> cars{},pedestrians{};
    std::array<int32_t,9> civilianCars{};
    std::array<int32_t,2> boats{};
    uint16_t pedestrianGroup=0;
};
struct CTheZones {
    std::vector<CZone> navigation, information;
    std::vector<CZone> map;
    std::vector<uint16_t> audio;
    std::vector<CNativeZonePopulation> populations;
    bool vcs=true;
    std::string status;

    const CZone* named(const std::string& name) const;
    const CZone* at(const CVector& point, bool informationZone) const;
    uint32_t levelAt(const CVector& point) const;
    uint32_t worldLevelAt(const CVector& point,uint32_t currentLevel=0) const;
};
bool DecodeNativeZones(const std::vector<uint8_t>& data, bool vcs,
    CTheZones& zones, std::string& error);
struct CNativePathLink {
    uint32_t target = 0;
    uint8_t distance = 0;
    bool trafficLight = false;
    bool crossesRoad = false;
    bool nativeLanes = false;
    uint8_t lanes = 1, oppositeLanes = 1;
    uint16_t carLink = UINT16_MAX;
    uint8_t signalGroup=0;
    bool signalApplies=false;
    float dividerWidth=0;
    bool nativeStopLine=false;
    CVector stopPosition,stopDirection;
};
struct CPathNode {
    CVector position;
    uint16_t flags = 0;
    uint8_t width = 0;
    uint8_t speedLimit = 0;
    uint8_t spawnRate = 0;
    bool vehicle = false;
    bool water = false;
    bool disabled = false;
    std::vector<CNativePathLink> links;
};
struct CPathFind {
    bool vcs=false;
    std::vector<CPathNode> nodes;
    std::vector<std::array<std::vector<uint16_t>,2>> vcsSearchGrid;
    uint32_t vehicleNodeCount = 0;
    uint32_t pedestrianNodeCount = 0;
    uint32_t connectionCount = 0;
    std::string status;
};
struct CColTriangle {
    std::array<uint32_t, 3> vertices{};
    uint8_t surface = 0;
};
struct CColBox {
    CVector minimum, maximum;
    uint8_t surface = 0, piece = 0;
};
struct CColSphere {
    CVector center;
    float radius = 0;
    uint8_t surface = 0, piece = 0;
};
// # Store the COL shapes in local space. Many world instances use the same model.
struct CColModel {
    CVector minimum, maximum;
    CVector boundingCenter;
    float boundingRadius=0;
    std::vector<CVector> vertices;
    std::vector<CColTriangle> triangles;
    std::vector<CColBox> boxes;
    std::vector<CColSphere> spheres;
};
struct CBuildingSwap {
    uint32_t buildingIndex=0,hash=0,state=0;
    uint32_t originalModel=0,replacementModel=0,group=0;
};
struct CNativeCollisionInstance {
    uint32_t poolHeader=0,poolIndex=0,originalModelId=0;
    uint32_t modelId = 0;
    uint16_t nativeSectorLists=0x3FFF;
    bool nativeUsesCollision=true;
    std::array<float, 16> matrix{};
    std::array<float, 16> originalMatrix{};
};
using NativeCollisionSector = std::array<std::vector<uint32_t>,14>;
struct CScriptWorld;
struct CNativePedAttractor {
    uint64_t identity=0;
    CVector position{};
    float heading=0;
    uint8_t area=0, type=0, subtype=0, probability=0;
    bool hasHeading=false, benchSeat=false;
};
struct CWorld {
    const CScriptWorld* scriptEnvironment = nullptr;
    // # The archive owns this transient source-platform property; it is not a mission/save value. Some native effects differ between PS2 and PSP.
    bool nativePsp = false;
    std::array<float,36> nativeSurfaceAdhesion{};
    bool nativeSurfaceAdhesionValid = false;
    CTheZones zones;
    std::vector<CNativeWater> water;
    CNativeWaterGrid waterGrid;
    CVcsPspWaterSurface pspWaterSurface;
    bool waterEnabled = true;

    CPathFind paths;
    std::map<uint32_t, CColModel> collisionModels;
    std::vector<CNativeCollisionInstance> instances;
    std::vector<NativeCollisionSector> nativeCollisionSectors;
    std::map<uint64_t,std::array<float,16>> originalScriptInstanceMatrices;
    std::map<uint8_t, uint64_t> surfaces;
    std::string collisionStatus;
    std::map<std::pair<int32_t,int32_t>,std::vector<uint32_t>> collisionCells;
    std::vector<uint32_t> collisionLargeInstances;
    const CNativeCollisionInstance* collisionIndexOwner=nullptr;
    size_t collisionIndexCount=0,collisionIndexModels=0;
    uint64_t collisionRevision=0;
    std::vector<CNativePedAttractor> pedAttractors;
    bool collisionModelEnabled(const CColModel& model) const {
        return !model.triangles.empty() || !model.spheres.empty() || !model.boxes.empty();
    }
};
inline constexpr float CollisionCellSize=64.0f;
void PrepareNativeCollisionIndex(CWorld& world);
bool SetNativeInstanceMatrix(CWorld& world,size_t index,
    const std::array<float,16>& matrix);
void ResetBuildingSwaps(CWorld& world);
bool ReplaceNativeBuildingModel(CWorld& world,uint64_t worldKey,uint32_t model);
bool SetNativeInstanceTransform(CWorld& world,uint64_t worldKey,const std::array<float,16>& matrix);
size_t ApplyBuildingSwaps(CWorld& world,
    const std::vector<CBuildingSwap>& swaps,const std::map<uint32_t,int32_t>& states,
    std::set<uint32_t>* changedModelIds=nullptr);
int32_t BuildingSwapHandle(const CWorld& world,
    const std::vector<CBuildingSwap>& swaps,uint32_t hash);
bool BuildingSwapBounds(const CWorld& world,
    const std::vector<CBuildingSwap>& swaps, uint32_t hash,
    std::array<float,3>& center, float& radius);
struct CTrafficActor {
    uint32_t node = 0, nextNode = 0, previousNode = UINT32_MAX;
    uint32_t routeSeed = 0;
    float distance = 0,groundOffset=0;
    float laneOffset=0;
    uint8_t lane=0;
    float blockedSeconds=0;
    bool crossingCommitted=false;
    bool vehicle = false;
    bool water = false;
    bool avoidLevelTransitions=false; // Derived from the mission vehicle's native autopilot flag.
    std::vector<uint32_t> destinationRoute;
    size_t destinationRouteCursor=0;
    uint64_t destinationRoadRevision=0;
    float destinationRetryAfter=0;
    CVector destinationRouteTarget;
    bool destinationRouteValid=false, destinationRouteFinished=false;
    bool destinationAvoidLevelTransitions=false;
    CVector position;
    float yaw = 0;
};

bool DecodeNativePaths(const std::vector<uint8_t>& data, bool vcs,
    CPathFind& paths, std::string& error);
bool DecodeNativeCollisionModel(const std::vector<uint8_t>& data, uint32_t offset,
    uint32_t limit, bool vcs, CColModel& model, std::string& error);
bool DecodeNativeCol2(const std::vector<uint8_t>& data, bool vcs,
    std::map<uint32_t, CColModel>& models, std::string& error);
void DecodeNativeInstances(const std::vector<uint8_t>& data, bool vcs,
    std::vector<CNativeCollisionInstance>& instances,
    std::vector<NativeCollisionSector>* collisionSectors=nullptr);
std::array<int,4> NativeSectorRectangle(bool vcs,float minX,float minY,float maxX,float maxY);
std::vector<uint32_t> OrderNativeSectorCandidates(const CWorld& world,
    float minX,float minY,float maxX,float maxY,const std::vector<uint32_t>& candidates);
std::array<float, 3> CollisionSurfaceColor(uint8_t surface);
std::vector<CTrafficActor> CreateNativeTraffic(
    const CPathFind& paths, const CVector& origin, bool vehicle, size_t maximum,
    float minimumDistance = 10.0f, float maximumDistance = 250.0f, bool water = false);
using TrafficPlacementFilter = std::function<bool(const CVector&)>;
std::vector<CTrafficActor> CreateNativeTraffic(
    const CPathFind& paths, const CVector& origin, bool vehicle, size_t maximum,
    float minimumDistance, float maximumDistance, bool water, const TrafficPlacementFilter& accept);
void AdvanceNativeTraffic(const CPathFind& paths,
    CTrafficActor& actor, float seconds,
    const CTheZones* zones=nullptr, bool avoidLevelTransitions=false,
    bool fastLane=false, bool ignoreDisabledRoads=false);
void AdvanceNativeTrafficRoute(const CPathFind& paths,
    CTrafficActor& actor, float distance,
    const CTheZones* zones=nullptr, bool avoidLevelTransitions=false,
    bool fastLane=false, bool ignoreDisabledRoads=false);
bool NativeTrafficRoutePosition(const CPathFind& paths,
    const CTrafficActor& actor, CVector& position,
    const CTheZones* zones=nullptr, bool avoidLevelTransitions=false,
    bool ignoreDisabledRoads=false);
bool JoinNativeVehicleRoute(const CPathFind& paths,
    CTrafficActor& actor, const CTheZones* zones=nullptr,
    bool avoidLevelTransitions=false);
bool NativeVehiclePathCoordinate(const CPathFind& paths,
    const CTrafficActor& actor, int32_t index, CVector& point,
    const CTheZones* zones=nullptr, bool avoidLevelTransitions=false);
bool FindGameDtz(const std::wstring& worldPath, std::wstring& dtzPath, std::string& error);
struct CEmbeddedCollision {
    uint32_t offset = 0;
    CColModel model;
};
std::vector<CEmbeddedCollision> DecodeEmbeddedMdlCollision(const std::vector<uint8_t>& bytes);

void PrepareNativeWater(const std::vector<uint8_t>& data,bool vcs,CWorld& world);
bool NativeWaterHeight(const CWorld& world,float x,float y,float& height);
bool NativeWaterHeightNoWaves(const CWorld& world,float x,float y,float& height);
std::array<float,3> NativeWaterNormal(const CWorld& world,float x,float y);
bool NativeWaterSegment(const CWorld& world,
    const CVector& from,const CVector& to);

float NativeTrafficTurn(const CPathFind& paths,const CTrafficActor& actor,
    float& remaining,bool ignoreDisabledRoads=false);

size_t ApplyNativeRoadChanges(CPathFind& paths,
    const std::vector<CRoadChange>& changes,size_t applied=0);
std::vector<uint8_t> NativeLevelTransitionNodes(const CPathFind& paths,
    const std::vector<CRoadChange>& changes);
std::vector<uint16_t> NativeRoadNodeFlags(const CPathFind& paths,
    const std::vector<CRoadChange>& changes);
