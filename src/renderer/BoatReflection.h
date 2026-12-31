// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ActorTextureNames.h"
#include "VehicleEnvironment.h"
#include "VehicleEnvironmentScene.h"
#include "src/vehicles/JetskiFrame.h"
#include "src/vehicles/VehiclePaint.h"
#include "src/core/CheatVisuals.h"
#include "src/peds/PlayerPed.h"
#include "Visibility.h"
#include "src/control/RunningScript.h"
#include "src/vehicles/ExtendedPaint.h"
#include "src/vehicles/VehicleOccupants.h"
#include "src/vehicles/VehicleWheels.h"
#include "src/core/Sky.h"
#include <set>

inline size_t VcsDrawReflectedBoats(const CGame& runtime,
    const CScriptWorld& environment,const CWorld& world,
    const std::vector<CTrafficActor>& actors,const std::vector<CGameModel>& assets,
    const std::vector<std::array<uint8_t,3>>& palette,const CSkyState& sky,
    const CViewFrustum& frustum,const std::array<float,3>& eye,float waterHeight,
    int mirrorOwner=-1) {
    const bool road=mirrorOwner>=0;
    using Vertex=CEnvironmentVertex;
    std::array<Vertex,1536> vertices;
    size_t count=0,triangles=0;
    const auto flush=[&]() {
        if(count)glDrawArrays(GL_TRIANGLES,0,GLsizei(count));
        count=0;
    };
    for(size_t slot=0;slot<std::min(actors.size(),runtime.vehicles.size());++slot) {
        const auto& actor=actors[slot];
        const auto& vehicle=runtime.vehicles[slot];
        const auto& definition=vehicle.nativeDefinition;
        const auto& p=actor.position;
        if(road?(int(slot)==mirrorOwner||actor.water||definition.domain!=eVehicleDomain::Road):
            (!actor.water||definition.domain!=eVehicleDomain::Water))continue;
        if(vehicle.model>=assets.size()||
            !vehicle.visible||!vehicle.clumpVisible||!vehicle.renderAlpha||vehicle.craneCarried||
            CheatHideVehicle(runtime,vehicle,slot)||
            (environment.carDensityMultiplier<=0&&CheatAmbientVehicle(runtime,vehicle,slot))||
            !VehicleEnvironmentInsideProbe(eye,p.x,p.y,p.z))continue;
        const auto script=environment.missionVehicles.find(vehicle.scriptHandle);
        if(script!=environment.missionVehicles.end()&&script->second.deleted)continue;
        float plane=0,surface=0;
        if(!road&&(!NativeWaterHeightNoWaves(world,p.x,p.y,plane)||std::abs(plane-waterHeight)>.5f||
            !NativeWaterHeight(world,p.x,p.y,surface)||
            std::abs(p.z-surface)>std::max(2.f,vehicle.bodyHeight)))continue;
        const auto& asset=assets[vehicle.model];
        const auto& model=asset.model;
        if(road&&std::hypot(p.x-eye[0],p.y-eye[1])>65.f)continue;
        const auto bounds=MeshBounds(model.previewPoints());
        const auto frame=VehicleRenderFrame(definition,{p.x,p.y,p.z},actor.yaw,
            road?float(bounds.minimum[2]):definition.previewMinimumZ,vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,
            vehicle.bodyPitch+vehicle.roadPitch,!road,nullptr,vehicle.bikeVisualLean);
        if(!bounds.valid||!frustum.visible(bounds,frame.data()))continue;
        std::vector<CModelPoint> chassis;
        if(definition.vcsJetSki()&&!VcsJetSkiChassisPose(definition.vcsJetSkiChassis,
            VcsJetSkiNativeAngularZ(vehicle),model.previewPoints(),chassis))continue;
        const auto& points=chassis.empty()?model.previewPoints():chassis;
        const auto& uvs=model.previewTexcoords();
        const auto& names=model.previewMaterialTextureNames();
        const auto paint=CheatTrafficPaint(runtime,vehicle,slot);
        const auto* finish=road?VcsExtendedPaint::select(runtime,vehicle):nullptr;
        const VcsActorTextureNames::ImageLookup lookup(asset.textureNames,asset.images.size(),names.size());
        std::set<std::string> damagedParts;
        for(const auto& part:model.previewTriangles())if(part.damagedPart)damagedParts.insert(part.vehiclePart);

        // # The capture is a small planar target. Sample the diffuse image at the vertices so no actor shader or reflection sampler can recurse into it.
        glPushMatrix();glMultMatrixf(frame.data());
        glDisable(GL_TEXTURE_2D);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_ALPHA_TEST);glAlphaFunc(GL_GREATER,.08f);
        glDepthMask(GL_TRUE);
        glEnableClientState(GL_VERTEX_ARRAY);glEnableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);glDisableClientState(GL_NORMAL_ARRAY);
        glVertexPointer(3,GL_FLOAT,sizeof(Vertex),&vertices.front().x);
        glColorPointer(4,GL_FLOAT,sizeof(Vertex),&vertices.front().r);
        uint32_t material=UINT32_MAX;
        std::array<uint8_t,3> rgb{255,255,255};
        float alpha=vehicle.renderAlpha/255.f;
        const RgbaImage* image=nullptr;
        for(const auto& part:model.previewTriangles()) {
            if(part.a>=points.size()||part.b>=points.size()||part.c>=points.size())continue;
            if(vehicle.explicitComponents&&!VehicleExtraVisible(part.vehicleExtraIndex,vehicle.components))continue;
            if(!VehiclePartVisible(part.vehiclePart,part.damagedPart,damagedParts.count(part.vehiclePart)!=0,
                vehicle.visiblyDamaged,vehicle.doorDamage,&vehicle.panelDamage))continue;
            if(part.materialIndex!=material) {
                material=part.materialIndex;
                const uint32_t color=material<asset.materialColors.size()?asset.materialColors[material]:0xffffffffu;
                alpha=float(color>>24)*vehicle.renderAlpha/(255.f*255.f);
                rgb={uint8_t(color),uint8_t(color>>8),uint8_t(color>>16)};
                const int channel=TrafficMaterialPaintSlot(definition,material,color);
                if(channel>=0) {
                    const int chosen=channel==0?vehicle.primaryColor:vehicle.secondaryColor;
                    if(paint!=eTrafficPaint::Original)
                        rgb=TrafficPaintColor(paint,environment.gameMilliseconds+(channel?1200u:0u),slot);
                    else if(finish&&channel<2)rgb=finish->channel(channel);
                    else if(definition.vcsModelLayout&&chosen>=240&&chosen<256)
                        rgb=definition.customPaintColors[size_t(chosen-240)];
                    else if(chosen>=0&&size_t(chosen)<palette.size())rgb=palette[size_t(chosen)];
                    else rgb=VcsVehiclePaint::defaultDarkColor;
                }
                if(vehicle.charred)rgb={48,48,48};
                const size_t index=material<names.size()&&!names[material].empty()?
                    lookup.find(VcsActorTextureNames::normalize(names[material])):SIZE_MAX;
                image=index<asset.images.size()?&asset.images[index]:nullptr;
                if(image&&(image->width<=0||image->height<=0||
                    image->rgba.size()<size_t(image->width)*image->height*4))image=nullptr;
            }
            if(alpha<.08f)continue;
            if(count+6>vertices.size())flush();
            int riderSurface=-1;
            if(vehicle.riderPaint.progress>0&&!vehicle.charred&&!part.vehicleWheel&&material<asset.materialColors.size()) {
                const auto color=asset.materialColors[material];
                if((color>>24)==255)riderSurface=CRiderPaint::surface(
                    TrafficMaterialPaintSlot(definition,material,color),
                    material<names.size()?std::string_view(names[material]):std::string_view{},part.vehiclePart);
            }
            std::array<Vertex,3> source{};
            size_t corner=0;
            for(uint32_t index:{part.a,part.b,part.c}) {
                const auto& point=points[index];
                const float up=frame[2]*point.nx+frame[6]*point.ny+frame[10]*point.nz;
                const float light=.35f+.45f*std::clamp(up,0.f,1.f);
                const auto& ambient=sky.objectAmbient;
                const auto& sun=sky.directional;
                std::array<float,3> tint{rgb[0]/255.f,rgb[1]/255.f,rgb[2]/255.f};
                if(riderSurface>=0)vehicle.riderPaint.apply(tint,riderSurface,point.y-definition.previewRoot[13],vehicle.halfLength);
                Vertex v{0,0,tint[0]*(ambient.r+sun.r*light),tint[1]*(ambient.g+sun.g*light),
                    tint[2]*(ambient.b+sun.b*light),alpha,point.x,point.y,point.z};
                if(image&&index<uvs.size()&&std::isfinite(uvs[index].u)&&std::isfinite(uvs[index].v)) {
                    const auto wrap=[](float uv,int extent) {
                        return std::min(int((uv-std::floor(uv))*extent),extent-1);
                    };
                    const auto* pixel=image->rgba.data()+4*(size_t(wrap(uvs[index].v,image->height))*image->width+
                        wrap(uvs[index].u,image->width));
                    v.r*=pixel[0]/255.f;v.g*=pixel[1]/255.f;v.b*=pixel[2]/255.f;v.a*=pixel[3]/255.f;
                }
                source[corner++]=v;
            }
            if(road) {
                for(const auto& v:source)vertices[count++]=v;
                ++triangles;
            } else AppendReflectedTriangle(source,frame.data(),waterHeight,vertices,count,triangles);
        }
        flush();glPopMatrix();
    }
    return triangles;
}
