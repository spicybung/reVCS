// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Underwater.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

using TemporalMatrix = std::array<float,16>;
inline constexpr TemporalMatrix TemporalIdentity{
    1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};

inline TemporalMatrix TemporalMultiply(const TemporalMatrix& left,
    const TemporalMatrix& right) {
    TemporalMatrix result{};
    for(unsigned column=0;column<4;++column)for(unsigned row=0;row<4;++row)
        for(unsigned element=0;element<4;++element)
            result[column*4+row]+=left[element*4+row]*right[column*4+element];
    return result;
}

inline float TemporalHalton(unsigned index,unsigned base) {
    float result=0,weight=1;
    while(index) {weight/=float(base);result+=weight*float(index%base);index/=base;}
    return result;
}

struct CUltraFrame {
    std::array<float,3> camera{},sunDirection{0,0,1},moonDirection{0,0,-1};
    std::array<float,3> sunColor{1,1,1},moonColor{},horizon{},zenith{};
    std::array<float,4> weather{};
    std::array<float,2> fog{100,1000};
    float worldPerEye=1,focusDistance=10,seconds=0,elapsed=1.f/60.f;
    bool outdoors=true,underwater=false,cutscene=false;
};

// # Explicit scene changes are discontinuities even when the two view matrices are similar enough to pass the camera's normal motion heuristics.
struct CTemporalCutsceneHistory {
    bool known=false,native=false,owned=false,scripted=false;
    uint32_t load=0,start=0,elapsed=0,shot=0;

    bool update(bool enabled,bool nativeScene,bool cutsceneOwned,bool scriptedScene,
        uint32_t loadRequest,uint32_t startRequest,uint32_t sceneMilliseconds,uint32_t shotMarker=0) {
        if(!enabled) { *this={};return false; }
        const bool cut=!known||native!=nativeScene||owned!=cutsceneOwned||scripted!=scriptedScene||
            (nativeScene&&(load!=loadRequest||start!=startRequest||sceneMilliseconds<elapsed||shot!=shotMarker));
        *this={true,nativeScene,cutsceneOwned,scriptedScene,loadRequest,startRequest,sceneMilliseconds,shotMarker};
        return cut;
    }
};

struct CTemporalCamera {
    TemporalMatrix view=TemporalIdentity,projection=TemporalIdentity;
    TemporalMatrix inverseProjection=TemporalIdentity,inverseView=TemporalIdentity;
    TemporalMatrix inverseViewProjection=TemporalIdentity;
    TemporalMatrix previousView=TemporalIdentity,previousProjection=TemporalIdentity;
    TemporalMatrix previousViewProjection=TemporalIdentity;
    std::array<float,2> jitter{},jitterUv{},jitterDelta{};
    std::array<float,3> previousPosition{};
    uint64_t frame=0;
    unsigned jitterPhaseCount=16,jitterSequence=0;
    int inputWidth=0,inputHeight=0;
    double previousTime=0;
    const void* scene=nullptr;
    bool valid=false,history=false,jitterActive=true;

    void reset() {
        valid=false;history=false;jitterActive=true;frame=0;
        jitterPhaseCount=16;jitterSequence=0;inputWidth=0;inputHeight=0;
        jitter={};jitterUv={};jitterDelta={};
    }
    void setJitterPhaseCount(unsigned count) {
        count=std::clamp(count,1u,256u);
        if(jitterPhaseCount==count)return;
        jitterPhaseCount=count;jitterSequence=0;valid=false;history=false;
    }
    bool advance(const float* nextView,const float* nextProjection,int width,int height,
        double time,const void* sceneIdentity,bool enableJitter=true) {
        if(!nextView||!nextProjection||width<=0||height<=0||!std::isfinite(time))return false;
        TemporalMatrix incomingView{},incomingProjection{},incomingInverse{};
        std::copy_n(nextView,16,incomingView.begin());
        std::copy_n(nextProjection,16,incomingProjection.begin());
        for(float value:incomingView)if(!std::isfinite(value))return false;
        for(float value:incomingProjection)if(!std::isfinite(value))return false;
        if(!UnderwaterInverseViewProjection(TemporalIdentity.data(),nextView,incomingInverse))return false;
        const std::array<float,3> position{incomingInverse[12],incomingInverse[13],incomingInverse[14]};
        float displacement=0,facing=0;
        for(unsigned axis=0;axis<3;++axis) {
            const float delta=position[axis]-previousPosition[axis];displacement+=delta*delta;
            facing+=incomingInverse[8+axis]*inverseView[8+axis];
        }
        const float scale=std::hypot(incomingInverse[8],incomingInverse[9],incomingInverse[10]);
        const float previousScale=std::hypot(inverseView[8],inverseView[9],inverseView[10]);
        facing/=std::max(scale*previousScale,.000001f);
        const bool cut=!valid||jitterActive!=enableJitter||scene!=sceneIdentity||width!=inputWidth||height!=inputHeight||
            time<previousTime||time-previousTime>1.0||
            displacement>225||facing<.7f||std::abs(incomingProjection[0]-projection[0])>
                .12f*std::max(std::abs(projection[0]),.00001f);
        history=!cut;
        previousView=view;previousProjection=projection;
        previousViewProjection=TemporalMultiply(projection,view);
        view=incomingView;projection=incomingProjection;inverseView=incomingInverse;
        const auto previousJitterUv=jitterUv;
        const unsigned sample=cut?1u:jitterSequence+1u;
        jitter=enableJitter?std::array<float,2>{TemporalHalton(sample,2)-.5f,TemporalHalton(sample,3)-.5f}:
            std::array<float,2>{0.f,0.f};
        jitterUv={jitter[0]/float(width),jitter[1]/float(height)};
        for(unsigned axis=0;axis<2;++axis)jitterDelta[axis]=cut?0.0f:previousJitterUv[axis]-jitterUv[axis];
        projection[8]-=2*jitterUv[0];
        projection[9]-=2*jitterUv[1];
        if(!UnderwaterInverseViewProjection(projection.data(),TemporalIdentity.data(),inverseProjection)||
            !UnderwaterInverseViewProjection(projection.data(),view.data(),inverseViewProjection))return false;
        if(cut) {previousView=view;previousProjection=projection;
            previousViewProjection=TemporalMultiply(projection,view);}
        inputWidth=width;inputHeight=height;jitterSequence=sample%jitterPhaseCount;
        previousPosition=position;previousTime=time;scene=sceneIdentity;jitterActive=enableJitter;valid=true;++frame;
        return true;
    }
};

struct CTemporalVertex {
    std::array<float,3> current{},previous{};
    std::array<float,2> uv{};
    float alpha=1,previousValid=0;
};

struct CTemporalBatch {
    unsigned texture=0;
    int material=0;
    size_t first=0,count=0;
    float alphaReference=.5f;
};

struct CTemporalObject {
    TemporalMatrix currentClip=TemporalIdentity,previousClip=TemporalIdentity;
    TemporalMatrix modelView=TemporalIdentity,previousModelView=TemporalIdentity;
    std::vector<CTemporalVertex> vertices;
    std::vector<CTemporalBatch> batches;
};

class CTemporalObjects {
public:
    void begin(uint64_t frame,bool history) {
        frameNumber=frame;objects.clear();active=nullptr;previous=nullptr;
        if(!history)poses.clear();
        for(auto entry=poses.begin();entry!=poses.end();) {
            if(entry->second.frame+1<frame)entry=poses.erase(entry);else ++entry;
        }
    }
    void start(uint64_t identity,const void* geometry,const float* modelView,
        const TemporalMatrix& projection,size_t corners) {
        active=nullptr;previous=nullptr;
        if(!modelView||corners==0||corners>3000000)return;
        auto& pose=poses[identity];
        if(pose.frame==frameNumber)return;
        const bool valid=pose.frame+1==frameNumber&&pose.geometry==geometry&&pose.points.size()==corners;
        objects.emplace_back();active=&objects.back();
        std::copy_n(modelView,16,active->modelView.begin());
        active->currentClip=TemporalMultiply(projection,active->modelView);
        active->previousClip=valid?pose.clip:active->currentClip;
        active->previousModelView=valid?pose.modelView:active->modelView;
        previousPoints=valid?std::move(pose.points):std::vector<std::array<float,4>>{};
        pose.points.assign(corners,{0,0,0,0});
        pose.frame=frameNumber;pose.geometry=geometry;
        pose.clip=active->currentClip;pose.modelView=active->modelView;
        previous=&pose;
    }
    void vertex(size_t corner,const std::array<float,3>& point,const std::array<float,2>& uv,
        float alpha,unsigned texture,int material,float alphaReference=.5f,bool allowTranslucent=false) {
        if(!active||!previous||corner>=previous->points.size())return;
        for(float value:point)if(!std::isfinite(value))return;
        previous->points[corner]={point[0],point[1],point[2],1};
        if(!std::isfinite(alpha)||(!allowTranslucent&&alpha<.98f))return;
        CTemporalVertex output;
        output.current=point;output.previous=point;output.uv=uv;output.alpha=alpha;
        if(corner<previousPoints.size()&&previousPoints[corner][3]>.5f) {
            std::copy_n(previousPoints[corner].begin(),3,output.previous.begin());output.previousValid=1;
        }
        if(active->batches.empty()||active->batches.back().texture!=texture||
                active->batches.back().material!=material||active->batches.back().alphaReference!=alphaReference)
            active->batches.push_back({texture,material,active->vertices.size(),0,alphaReference});
        ++active->batches.back().count;active->vertices.push_back(output);
    }
    void finish() {active=nullptr;previous=nullptr;previousPoints.clear();}
    void reset() {objects.clear();poses.clear();finish();}
    const std::vector<CTemporalObject>& draws() const {return objects;}
private:
    struct Pose {
        uint64_t frame=0;
        const void* geometry=nullptr;
        TemporalMatrix clip=TemporalIdentity,modelView=TemporalIdentity;
        std::vector<std::array<float,4>> points;
    };
    uint64_t frameNumber=0;
    std::unordered_map<uint64_t,Pose> poses;
    std::vector<std::array<float,4>> previousPoints;
    std::vector<CTemporalObject> objects;
    CTemporalObject* active=nullptr;
    Pose* previous=nullptr;
};

inline uint64_t TemporalObjectIdentity(const void* model,const void* vehicle,
    uint32_t identity,bool player,uint64_t variation=0) {
    uint64_t key=uint64_t(reinterpret_cast<uintptr_t>(model));
    const uint64_t actor=vehicle?uint64_t(reinterpret_cast<uintptr_t>(vehicle)):
        player?UINT64_C(0xf5ad0423b87e9d61):(uint64_t(identity)<<32)^variation;
    key^=actor+UINT64_C(0x9e3779b97f4a7c15)+(key<<6)+(key>>2);
    return key;
}

inline CTemporalCamera UltraTemporalCamera;
inline CTemporalObjects UltraTemporalObjects;
inline CUltraFrame UltraFrame;
inline bool UltraTemporalRecording=false;

template<class Sky>
inline CUltraFrame MakeUltraFrame(const Sky& sky,double seconds,float elapsed,
    bool outdoors,bool underwater,bool cutscene,float focusDistance) {
    CUltraFrame result;
    const auto& inverse=UltraTemporalCamera.inverseView;
    result.camera={inverse[12],inverse[13],inverse[14]};
    result.worldPerEye=std::hypot(inverse[0],inverse[1],inverse[2]);
    result.sunDirection={sky.sunDirectionX,sky.sunDirectionY,sky.sunDirectionZ};
    result.moonDirection={sky.moonDirectionX,sky.moonDirectionY,sky.moonDirectionZ};
    const auto normalize=[](auto& vector) {
        const float length=std::hypot(vector[0],vector[1],vector[2]);
        if(length>.000001f)for(auto& component:vector)component/=length;
    };
    normalize(result.sunDirection);normalize(result.moonDirection);
    result.sunColor={sky.sunCore.r,sky.sunCore.g,sky.sunCore.b};
    result.moonColor={sky.moon.r*sky.moon.a,sky.moon.g*sky.moon.a,sky.moon.b*sky.moon.a};
    result.horizon={sky.horizon.r,sky.horizon.g,sky.horizon.b};
    result.zenith={sky.zenith.r,sky.zenith.g,sky.zenith.b};
    result.weather={float(seconds),sky.windStrength,sky.rainIntensity,sky.cloudOpacity};
    result.fog={sky.worldFogStart,sky.worldFarClip};
    result.seconds=float(seconds);result.elapsed=std::clamp(elapsed,0.f,.25f);
    result.focusDistance=std::max(focusDistance,.1f);result.outdoors=outdoors;
    result.underwater=underwater;result.cutscene=cutscene;
    return result;
}
