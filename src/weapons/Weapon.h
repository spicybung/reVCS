// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/core/Game.h"
#include "src/control/RunningScript.h"

bool GiveWeapon(CGame& runtime,size_t weapon,int ammunition,bool equip=true);
void UpdateRiderWeapon(CGame& runtime,bool victor);
bool CyclePlayerWeapon(CGame& runtime,int direction=1);
bool PlayerAimingDriveBy(const CGame& runtime);
size_t PlayerDriveByWeapon(const CGame& runtime);
size_t BetaWeaponIndex(const CGame& runtime,eBetaWeapon feature,bool vcs);
void UpdateBetaWeaponGrants(CGame& runtime);
bool SetBetaWeaponEnabled(CGame& runtime,eBetaWeapon feature,
    bool enabled,bool vcs,std::string& error);
bool GiveBetaWeapon(CGame& runtime,eBetaWeapon feature,
    int ammunition,bool vcs,std::string& error);
bool SetHeadshotRampageEnabled(CGame& runtime,bool enabled,std::string& error);
bool StartKillFrenzy(CGame& runtime,const std::string& text,
    int32_t nativeWeapon,int32_t timeLimitMilliseconds,int32_t targetKills,
    const std::array<int32_t,4>& models,bool completedText,bool onlyHeadshots,
    bool custom,std::string& error);
void CancelKillFrenzy(CGame& runtime);
void UpdateKillFrenzy(CGame& runtime);
int32_t KillFrenzyRemainingMilliseconds(const CGame& runtime);
bool CreateScriptParticles(CGame& runtime,const std::vector<uint8_t>& game,
    const std::vector<CScriptWorld::ScriptParticle>& requests,std::string& error);
bool ScriptEmitterAvailable(const std::vector<uint8_t>& game,uint16_t subtype,bool vcs=false);
void UpdateScriptParticleEmitters(CGame& runtime);
void ResetDollarParticles(CGame& runtime);
bool CreateDollarParticles(CGame& runtime,uint8_t count,
    const CScriptWorld::ScriptParticle& request,std::string& error);
int32_t CountReturnableWeapons(const CGame& runtime);
bool ReturnPlayerWeapons(CGame& runtime);
// # The caller must first validate the session, entity generation and action ownership.
bool ApplyMissionCharacterDamage(CGame& runtime,
    const CMissionCharacterDamage& request, bool creditLocalPlayer = true);
bool ExplodeMissionCharacterHead(CGame& runtime, int32_t handle);
bool IgnitePowerPed(CGame& runtime,bool mission,int32_t target,
    const CVector& position);
bool DamagePowerPed(CGame& runtime,bool mission,int32_t target,
    float damage,const CVector& position,const CVector& source);
bool BurstPowerPed(CGame& runtime,bool mission,int32_t target,
    const CVector& position,const CVector& source);
bool IgnitePowerVehicle(CGame& runtime,size_t slot);
void revcsDamageVehicle(CGame& runtime,size_t slot,float damage,uint8_t damageKind,
    int32_t nativeWeapon,CScriptWorld::DamageSource source,
    const CVector* damagePoint=nullptr,bool pedSource=false);
void CaptureVehicleFireSource(CGame& runtime,size_t slot,
    CScriptWorld::DamageSource source,bool physicalCollision=false,float previousHealth=250.0f);
void ArmVehicleLethalExplosion(CGame& runtime,size_t slot,
    CScriptWorld::DamageSource source,bool delayed);
CScriptWorld::DamageSource ResolveVehicleFireSource(
    const CGame& runtime,const CVehicleFireSource& source);
void ReloadWeapon(CGame& runtime);
void SetGameWantedLevel(CGame& runtime,int wanted);
bool TakePhotograph(CGame& runtime,const CWorld& nativeWorld);
bool MissionVehicleAimPoint(const CGame& runtime,int32_t handle,
    CVector& point);
int32_t CrouchWeaponAnimation(const CGame& runtime,int32_t handle);
float CrouchWeaponPoseWeight(const CCrouchWeaponPose& pose,uint32_t now);
void AdvanceCrouchWeaponPose(CGame& runtime,int32_t handle,
    CCrouchWeaponPose& pose,const CWeaponDefinition& weapon,bool firing);
bool BeginCrouchReload(CGame& runtime,int32_t handle,
    CCrouchWeaponPose& pose,const CWeaponDefinition& weapon);
int PrepareCrouchShot(CGame& runtime,int32_t handle,
    CCrouchWeaponPose& pose,const CWeaponDefinition& weapon);
bool CanAimGameWeapon(const CGame& runtime);
bool revcsCanFreeAimWeapon(const CGame& runtime);
void PrepareGameFreeAim(CGame& runtime,
    const CWorld& world,const std::vector<CTrafficActor>& pedestrians,
    const CVector& player,float& heading,CCamera& camera,
    const CCameraInput& input,float seconds,bool firstPerson=false);
void RefreshGameFreeAim(CGame& runtime,
    const CWorld& world,const std::vector<CTrafficActor>& pedestrians,
    const CVector& player,float& heading,CCamera& camera);
bool revcsHasTarget(const CGame& runtime);
bool GameTargetNativeRoot(const CGame& runtime,
    CVector& result);
bool GameAimKeepsHeading(const CGame& runtime);
bool GameAimBlocksMovement(const CGame& runtime, bool fireHeld=false,
    bool aimHeld=false);
void ClearGameTarget(CGame& runtime);
void PrepareGameTarget(CGame& runtime,
    const CWorld& world, const std::vector<CTrafficActor>& pedestrians,
    const CVector& player, float& heading, bool targetHeld,
    int cycleDirection=0,const CVector* cameraPosition=nullptr);
void UpdateGameWeapons(CGame& runtime,const CWorld& world,
    std::vector<CTrafficActor>& pedestrians,CVector& player,
    float& heading,float cameraYaw,bool targetHeld,bool fire,bool reloadPressed,float seconds,
    const std::vector<CTrafficActor>* vehicles=nullptr,int driveBySide=0);
inline void UpdateGameWeapons(CGame& runtime,const CWorld& world,
    std::vector<CTrafficActor>& pedestrians,const CVector& position,
    float& heading,float cameraYaw,bool targetHeld,bool fire,bool reloadPressed,float seconds,
    const std::vector<CTrafficActor>* vehicles=nullptr,int driveBySide=0) {
    auto player=position;
    UpdateGameWeapons(runtime,world,pedestrians,player,heading,cameraYaw,targetHeld,
        fire,reloadPressed,seconds,vehicles,driveBySide);
}
void RestoreScriptProjectiles(CGame& runtime,float seconds);
void StoreScriptProjectiles(CGame& runtime);

void DamageGamePed(CGame& runtime,size_t index,float damage,
    const CVector& position,bool playerAttack,bool vehicleImpact=false,uint8_t hitDirection=0,
    const CVector* source=nullptr);
void DamageGamePedWithMelee(CGame& runtime,size_t index,float damage,
    const CVector& position,const CWeaponDefinition& weapon,
    const CVector& source,bool penance=false);
void DamageGamePedWithVehicle(CGame& runtime,size_t index,float damage,
    const CVector& position,bool playerAttack,int32_t nativeWeapon,uint8_t hitDirection,
    const CVector& source,uint8_t hitPiece=0);

void DropMissionCharacterPossessions(CGame& runtime,int32_t handle);
bool CreateGameExplosion(CGame& runtime,const CWorld& world,
    const std::vector<CTrafficActor>& vehicles,const std::vector<CTrafficActor>& pedestrians,
    const CVector& player,
    CScriptWorld::ScriptExplosion& explosion,std::string& error,
    size_t sourceVehicleSlot=SIZE_MAX);
bool FireHunterGun(CGame& runtime,const CWorld& world,
    const std::vector<CTrafficActor>& vehicles,
    const std::vector<CTrafficActor>& pedestrians,int32_t handle,std::string& error,
    const CWeaponDefinition* nativeWeapon=nullptr);

bool WreckMissionVehicleWithoutExplosion(CGame& runtime,
    const std::vector<CTrafficActor>& vehicles,int32_t handle);
bool WreckGameVehicle(CGame& runtime,
    const std::vector<CTrafficActor>& vehicles,size_t slot);
void DetonateGameVehicle(CGame& runtime,
    const CWorld* native,const std::vector<CTrafficActor>& vehicles,
    const std::vector<CTrafficActor>& pedestrians,const CVector& player,size_t slot);
bool BlowUpMissionVehicle(CGame& runtime,
    const std::vector<CTrafficActor>& vehicles,
    const std::vector<CTrafficActor>& pedestrians,int32_t handle);
