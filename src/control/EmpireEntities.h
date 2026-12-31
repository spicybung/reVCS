// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Empire.h"
#include <cstddef>
#include <cstdint>

struct CScriptWorld;
struct CWorld;

bool ValidAnimatedEmpireEntities(const CScriptWorld& world);
int32_t AllocateAnimatedEmpireEntity(CScriptWorld& world);
void ReleaseAnimatedEmpireEntity(CScriptWorld& world,std::size_t slot);
std::array<float,16> AnimatedEmpireMatrix(int32_t site);
void UpdateAnimatedEmpireEntities(CScriptWorld& world,float cameraX,float cameraY);
int32_t GetEmpireBuildingHandle(const CScriptWorld& world,int32_t site,
    float cameraX,float cameraY);
bool ResolveScriptEntityModelMatrix(const CScriptWorld& world,
    const CWorld& native,int32_t handle,int32_t& model,std::array<float,16>& matrix);
