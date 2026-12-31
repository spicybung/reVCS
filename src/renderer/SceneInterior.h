// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/animation/CutsceneMgr.h"
#include "src/events/winter/ChristmasSnowBox.h"

inline bool VcsSceneInterior(const CWorld& world,int visibleArea,int sceneArea,
    const CVector& cameraEye,const CCutscene* cutscene=nullptr,
    const CVector& cutsceneOffset={}) {
    if(visibleArea!=0||sceneArea!=0)return true;
    if(!cutscene||!ChristmasSnowFinitePoint(cameraEye))return false;
    const CVector above{cameraEye.x,cameraEye.y,cameraEye.z+32.f};
    const float roof=TraceNativeBuildings(world,cameraEye,above);
    if(std::isfinite(roof)&&roof>.00001f&&roof<.9999f)return true;
    const CVector localEye{cameraEye.x-cutsceneOffset.x,
        cameraEye.y-cutsceneOffset.y,cameraEye.z-cutsceneOffset.z};
    for(const auto& actor:cutscene->actors()) {
        if(!actor.staticBindPose) {
            const auto& skin=actor.asset.model.previewSkinWeights();
            if(std::any_of(skin.begin(),skin.end(),[](const auto& vertex) {
                return vertex.valid&&vertex.influenceCount>0;
            }))continue;
        }
        const auto& points=actor.posed;
        for(const auto& face:actor.asset.model.previewTriangles()) {
            if(face.a>=points.size()||face.b>=points.size()||face.c>=points.size())continue;
            const auto& a=points[face.a];const auto& b=points[face.b];const auto& c=points[face.c];
            if(std::max({a.z,b.z,c.z})<=localEye.z+.05f||
                std::min({a.z,b.z,c.z})>localEye.z+32.f)continue;
            const CChristmasSnowTriangleProjection ceiling(
                {a.x,a.y,a.z},{b.x,b.y,b.z},{c.x,c.y,c.z},2);
            const double height=ceiling.offset(localEye.x,localEye.y,localEye.z);
            if(height>.05&&height<=32.0)return true;
        }
    }
    return false;
}
