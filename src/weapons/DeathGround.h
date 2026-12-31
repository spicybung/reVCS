// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

class CModelFile;
class CDtzArchive;
struct CVector;
struct CWorld;

// # In the actor's model frame a point is above the supporting surface when z >= slopeX*x + slopeY*y + height.
struct CDeathGround {
    float slopeX=0,slopeY=0,height=0;
    bool valid=false;
};

CDeathGround FindPedGround(const CWorld& world,
    const CModelFile& model,const CVector& feet,float heading,
    float height,float width=1.0f);

CDeathGround FindDeathGround(const CDtzArchive& archive,
    bool onFoot,const CModelFile& model,const CVector& feet,
    float heading,float height,float width=1.0f);
