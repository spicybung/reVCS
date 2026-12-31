// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "BloodState.h"
#include "src/weapons/WeaponTypes.h"

struct CGame;
struct CVehicle;

bool BloodDamageAllowed(bool vcs,uint8_t kind,int32_t weapon);
void MarkBloodRunover(CGame& runtime,
    const CVector& position,int32_t weapon,bool infected=false);
void EmitBloodImpact(CGame& runtime,
    const CVector& impact,float damage,
    const CVector* source=nullptr,bool heavy=false,bool infected=false);
void UpdateCorpseBlood(CGame& runtime,
    const CWorld& world,const std::vector<CTrafficActor>& actors,
    const CVector& player,float seconds);
void UpdateBloodParticle(CGame& runtime,CParticle& particle,
    const CWorld& world,const CVector& previous,int area);
void VcsUpdateBloodPool(CParticle& particle,float seconds);
void UpdateBloodyTyres(CGame& runtime,
    const CTrafficActor& actor,CVehicle& vehicle,
    const CWorld* world,float seconds);
