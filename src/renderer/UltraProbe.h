// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "VehicleEnvironment.h"
#include "src/core/Camera.h"
#include <cstddef>

inline void VcsUpdateUltraProbeBounds(CVehicleEnvironmentState& state,
    const CWorld& world) {
    constexpr float radius=104.f;
    const CVector start{state.position[0],state.position[1],state.position[2]};
    for(unsigned axis=0;axis<3;++axis)for(unsigned side=0;side<2;++side) {
        auto endpoint=state.position;
        endpoint[axis]+=(side?1.f:-1.f)*radius;
        const float hit=TraceNativeSegment(world,start,{endpoint[0],endpoint[1],endpoint[2]});
        const float distance=std::isfinite(hit)?std::clamp(hit*radius,.25f,radius):radius;
        if(side)state.probeMaximum[axis]=state.position[axis]+distance+.05f;
        else state.probeMinimum[axis]=state.position[axis]-distance-.05f;
    }
}

inline bool ProjectUltraProbeFace(CVehicleEnvironmentState& state,
    unsigned face,const uint8_t* pixels,size_t bytes,unsigned size) {
    if(face>=6||!pixels||!size||size>256||bytes<size_t(size)*size*4)return false;
    auto& coefficients=state.faceIrradiance[face];
    coefficients={};
    const auto& forward=EnvironmentDirections[face];
    const auto& up=EnvironmentUp[face];
    const std::array<float,3> right{forward[1]*up[2]-forward[2]*up[1],
        forward[2]*up[0]-forward[0]*up[2],forward[0]*up[1]-forward[1]*up[0]};
    constexpr double pi=3.14159265358979323846;
    std::array<std::array<double,3>,4> sum{};
    for(unsigned y=0;y<size;++y)for(unsigned x=0;x<size;++x) {
        const double u=(double(x)+.5)*2.0/size-1.0,v=(double(y)+.5)*2.0/size-1.0;
        const double squared=1+u*u+v*v,inverse=1/std::sqrt(squared);
        const double solidAngle=4.0/(double(size)*size*squared*std::sqrt(squared));
        std::array<double,3> direction{};
        for(unsigned axis=0;axis<3;++axis)direction[axis]=(forward[axis]+u*right[axis]+v*up[axis])*inverse;
        const size_t index=(size_t(y)*size+x)*4;
        for(unsigned channel=0;channel<3;++channel) {
            const double radiance=double(pixels[index+channel])/255.0;
            sum[0][channel]+=radiance*solidAngle/(4*pi);
            for(unsigned axis=0;axis<3;++axis)sum[axis+1][channel]+=radiance*direction[axis]*solidAngle/(2*pi);
        }
    }
    for(unsigned coefficient=0;coefficient<4;++coefficient)
        for(unsigned channel=0;channel<3;++channel)coefficients[coefficient][channel]=float(sum[coefficient][channel]);
    state.irradianceFaces|=1u<<face;
    if(state.irradianceFaces==63u) {
        state.diffuseIrradiance={};
        for(const auto& contribution:state.faceIrradiance)
            for(unsigned coefficient=0;coefficient<4;++coefficient)
                for(unsigned channel=0;channel<3;++channel)
                    state.diffuseIrradiance[coefficient][channel]+=contribution[coefficient][channel];
    }
    return true;
}

struct CUltraDiffuseProbe {
    CVehicleEnvironmentState capture;
    std::array<int,3> cell{};
    std::array<std::array<float,3>,4> irradiance{};
    std::array<std::array<float,2>,6> visibility{},pendingVisibility{};
    std::array<unsigned,6> nearHits{};
    uint64_t lastUpdate=0;
    bool occupied=false,valid=false;
};

struct CUltraProbeVolume {
    static constexpr unsigned Width=3,Height=3,Depth=2,Count=Width*Height*Depth;
    static constexpr unsigned TextureWidth=8,TextureHeight=Count;
    static constexpr float HorizontalSpacing=12,VerticalSpacing=6,VisibilityDistance=48;
    std::array<CUltraDiffuseProbe,Count> probes{};
    std::array<float,3> origin{};
    std::array<int,3> firstCell{};
    std::array<float,TextureWidth*TextureHeight*4> texels{};
    const void* sceneIdentity=nullptr;
    uint64_t generation=1,updates=0;
    unsigned activeProbe=Count,activeFace=0;
    bool initialized=false;

    void reset() {
        probes={};texels={};sceneIdentity=nullptr;initialized=false;
        activeProbe=Count;activeFace=0;updates=0;++generation;
    }
    bool locate(const std::array<float,3>& eye,const void* scene) {
        if(!scene)return false;
        for(float value:eye)if(!std::isfinite(value)||std::abs(value)>1.e7f)return false;
        if(sceneIdentity!=scene) {reset();sceneIdentity=scene;}
        const std::array<int,3> cell{int(std::floor(eye[0]/HorizontalSpacing))-1,
            int(std::floor(eye[1]/HorizontalSpacing))-1,int(std::floor(eye[2]/VerticalSpacing))};
        if(initialized&&cell==firstCell)return true;
        const auto previous=std::move(probes);
        probes={};firstCell=cell;
        origin={float(cell[0])*HorizontalSpacing,float(cell[1])*HorizontalSpacing,float(cell[2])*VerticalSpacing+.75f};
        for(unsigned z=0;z<Depth;++z)for(unsigned y=0;y<Height;++y)for(unsigned x=0;x<Width;++x) {
            auto& probe=probes[x+Width*y+Width*Height*z];
            probe.cell={cell[0]+int(x),cell[1]+int(y),cell[2]+int(z)};
            const auto found=std::find_if(previous.begin(),previous.end(),[&](const CUltraDiffuseProbe& old) {
                return old.occupied&&old.cell==probe.cell;
            });
            if(found!=previous.end())probe=*found;
            else {
                probe.capture.position={origin[0]+HorizontalSpacing*float(x),origin[1]+HorizontalSpacing*float(y),
                    origin[2]+VerticalSpacing*float(z)};
                probe.capture.faceSize=32;probe.occupied=true;
            }
        }
        initialized=true;activeProbe=Count;activeFace=0;publish();
        return true;
    }
    CUltraDiffuseProbe* next(const std::array<float,3>& eye) {
        if(!initialized)return nullptr;
        if(activeProbe<Count)return &probes[activeProbe];
        double best=1.e100;
        for(unsigned index=0;index<Count;++index) {
            const auto& probe=probes[index];
            double distance=0;
            for(unsigned axis=0;axis<3;++axis) {
                const double delta=double(eye[axis])-probe.capture.position[axis];distance+=delta*delta;
            }
            const double score=probe.lastUpdate==0?distance-1.e12:double(probe.lastUpdate)*1.e6+distance;
            if(score<best){best=score;activeProbe=index;}
        }
        activeFace=0;
        return activeProbe<Count?&probes[activeProbe]:nullptr;
    }
    void captureVisibility(const CWorld& world) {
        if(activeProbe>=Count||activeFace>=6)return;
        auto& probe=probes[activeProbe];
        const auto& forward=EnvironmentDirections[activeFace];
        const auto& up=EnvironmentUp[activeFace];
        const std::array<float,3> right{forward[1]*up[2]-forward[2]*up[1],
            forward[2]*up[0]-forward[0]*up[2],forward[0]*up[1]-forward[1]*up[0]};
        const auto& position=probe.capture.position;
        const CVector start{position[0],position[1],position[2]};
        double sum=0,squared=0;unsigned nearHitsCount=0;
        for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x) {
            std::array<float,3> direction{};float lengthSquared=0;
            for(unsigned axis=0;axis<3;++axis) {
                direction[axis]=forward[axis]+.45f*float(x)*right[axis]+.45f*float(y)*up[axis];
                lengthSquared+=direction[axis]*direction[axis];
            }
            const float scale=VisibilityDistance/std::sqrt(lengthSquared);
            const CVector end{position[0]+direction[0]*scale,position[1]+direction[1]*scale,
                position[2]+direction[2]*scale};
            const float hit=TraceNativeSegment(world,start,end);
            const float distance=std::isfinite(hit)?std::clamp(hit,0.f,1.f)*VisibilityDistance:VisibilityDistance;
            sum+=distance;squared+=double(distance)*distance;if(distance<.35f)++nearHitsCount;
        }
        probe.pendingVisibility[activeFace]={float(sum/9),float(squared/9)};
        probe.nearHits[activeFace]=nearHitsCount;
    }
    bool finishFace(bool captured) {
        if(activeProbe>=Count||activeFace>=6||!captured)return false;
        auto& probe=probes[activeProbe];
        if(++activeFace<6)return false;
        if(probe.capture.irradianceFaces==63u) {
            float change=0,oldEnergy=0;
            for(unsigned channel=0;channel<3;++channel) {
                change+=std::abs(probe.capture.diffuseIrradiance[0][channel]-probe.irradiance[0][channel]);
                oldEnergy+=std::abs(probe.irradiance[0][channel]);
            }
            const float history=probe.valid?std::clamp(.86f-change/std::max(oldEnergy,.02f)*.65f,.10f,.86f):0;
            for(unsigned coefficient=0;coefficient<4;++coefficient)for(unsigned channel=0;channel<3;++channel)
                probe.irradiance[coefficient][channel]=probe.irradiance[coefficient][channel]*history+
                    probe.capture.diffuseIrradiance[coefficient][channel]*(1-history);
            for(unsigned face=0;face<6;++face)for(unsigned moment=0;moment<2;++moment)
                probe.visibility[face][moment]=probe.visibility[face][moment]*history+
                    probe.pendingVisibility[face][moment]*(1-history);
            unsigned nearby=0;for(unsigned count:probe.nearHits)nearby+=count;
            probe.valid=nearby<36;
            probe.lastUpdate=++updates;
            publish();
        }
        activeProbe=Count;activeFace=0;
        return true;
    }
    void publish() {
        texels={};
        for(unsigned index=0;index<Count;++index) {
            const auto& probe=probes[index];
            float* row=texels.data()+index*TextureWidth*4;
            for(unsigned axis=0;axis<3;++axis)row[axis]=probe.capture.position[axis];
            row[3]=probe.valid?1.f:0.f;
            for(unsigned coefficient=0;coefficient<4;++coefficient)for(unsigned channel=0;channel<3;++channel)
                row[(coefficient+1)*4+channel]=probe.irradiance[coefficient][channel];
            for(unsigned axis=0;axis<3;++axis)for(unsigned side=0;side<2;++side)for(unsigned moment=0;moment<2;++moment)
                row[(axis+5)*4+side*2+moment]=probe.visibility[axis*2+side][moment];
        }
        ++generation;
    }
    std::array<float,4> shaderOrigin() const {return {origin[0],origin[1],origin[2],HorizontalSpacing};}
    std::array<float,4> shaderParameters() const {
        return {VerticalSpacing,1.f/TextureWidth,1.f/TextureHeight,initialized?1.f:0.f};
    }
};

inline CUltraProbeVolume UltraProbeVolume;
