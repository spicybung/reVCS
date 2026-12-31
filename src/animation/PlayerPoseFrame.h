// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Attachment.h"
#include "src/vehicles/VehicleOccupants.h"
#include "src/weapons/WeaponAttachment.h"

inline bool PlayerPoseWorldFrame(bool vcs, const CScriptWorld& world,
    const CModelFile& model, const CVector& position, float heading,
    float height, std::array<float,16>& result) {
    if (!world.activeVcsCharacterAttachment(0))
        return StandingPedWorldFrame(model, position, heading, height, result);
    std::array<float,16> root{};
    if (!VcsCharacterEntityFrame(world, 0, root)) return false;
    const auto orientation = ScriptObjectMatrix(
        0, 0, 0, 0, 0, 90 - PedModelForwardAngle(model));
    result = VehicleMatrixProduct(root, orientation);
    return std::all_of(result.begin(), result.end(), [](float value) { return std::isfinite(value); });
}

inline bool AimModelTarget(const std::array<float,16>& frame,
    const CVector& target,std::array<float,3>& local) {
    const std::array<float,3> delta{target.x-frame[12],target.y-frame[13],target.z-frame[14]};
    for(size_t axis=0;axis<3;++axis) {
        const float* column=frame.data()+axis*4;
        const float lengthSquared=column[0]*column[0]+column[1]*column[1]+column[2]*column[2];
        if(!(lengthSquared>1e-10f))return false;
        local[axis]=(column[0]*delta[0]+column[1]*delta[1]+column[2]*delta[2])/lengthSquared;
        if(!std::isfinite(local[axis]))return false;
    }
    return true;
}

inline bool PlayerAimModelTarget(const CScriptWorld& world,
    const CModelFile& model,const CVector& position,float heading,
    const CVector& target,std::array<float,3>& local) {
    std::array<float,16> frame;
    if(!PlayerPoseWorldFrame(true,world,model,position,heading,1.8f,frame))return false;
    return AimModelTarget(frame,target,local);
}
