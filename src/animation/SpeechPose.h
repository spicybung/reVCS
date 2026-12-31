// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/modelinfo/ModelInfo.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

struct CSpeechPose {
    float opening=0, rounding=0;
};

inline CSpeechPose SpeechWindow(const std::vector<int16_t>& samples,
    unsigned channels,unsigned rate,uint32_t milliseconds) {
    if(!channels||!rate)return {};
    const size_t frames=samples.size()/channels;
    const uint64_t cursor=uint64_t(milliseconds)*rate/1000;
    if(cursor>=frames)return {};
    const size_t first=cursor>rate/40?cursor-rate/40:0;
    const size_t end=std::min<size_t>(frames,cursor+rate/80+1);
    double energy=0,edges=0;
    for(size_t i=first*channels;i<end*channels;++i) {
        const double value=samples[i];
        energy+=value*value;
        if(i>=(first+1)*channels) {
            const double delta=value-samples[i-channels];
            edges+=delta*delta;
        }
    }
    const float level=float(std::sqrt(energy/((end-first)*channels)))/32768.f;
    if(level<=.006f)return {};
    const float opening=std::clamp(1.f-std::exp(-10.f*(level-.006f)),0.f,1.f);
    const float brightness=float(std::sqrt(edges/energy))*float(rate)/16000.f;
    return {opening,opening*std::clamp(1.f-1.6f*brightness,0.f,1.f)};
}

// # The VCS detail atlas reserves the left half for both eyeballs.
inline bool HdEye(const std::vector<CModelTexcoord>& uv,size_t a,size_t b,size_t c) {
    return a<uv.size()&&b<uv.size()&&c<uv.size()&&uv[a].u<.5f&&uv[b].u<.5f&&uv[c].u<.5f;
}

inline bool PoseHdSpeech(const CModelFile& model,const std::vector<CModelPoint>& posed,
    CSpeechPose speech,std::vector<CModelPoint>& result) {
    if(speech.opening<=.001f)return false;
    const auto& names=model.previewMaterialTextureNames();
    const auto material=std::find_if(names.begin(),names.end(),[](const auto& name){return name.compare(0,7,"eyehand")==0;});
    if(material==names.end())return false;
    const auto& bind=model.previewPoints();
    const auto& uv=model.previewTexcoords();
    const auto& weights=model.previewSkinWeights();
    const auto& bones=model.armatureBones();
    if(bind.size()!=posed.size()||weights.size()!=posed.size())return false;
    using Point=CModelPoint;
    Point eyes{},center{};
    size_t count=0;
    std::vector<unsigned char> detail(bind.size());
    for(const auto& face:model.previewTriangles()) {
        if(face.materialIndex!=size_t(material-names.begin()))continue;
        const bool eye=HdEye(uv,face.a,face.b,face.c);
        for(size_t i:{size_t(face.a),size_t(face.b),size_t(face.c)}) {
            if(i>=bind.size())return false;
            if(detail[i])continue;
            detail[i]=eye?2:1;
            if(!eye)continue;
            eyes.x+=bind[i].x;eyes.y+=bind[i].y;eyes.z+=bind[i].z;
            center.x+=posed[i].x;center.y+=posed[i].y;center.z+=posed[i].z;
            ++count;
        }
    }
    if(count<6)return false;
    for(auto p:{&eyes,&center}) {p->x/=count;p->y/=count;p->z/=count;}
    // # Derive the moving head axes from the rigid eyes, including seated and tilted poses.
    Point side{},up{};
    for(size_t i=0;i<bind.size();++i)if(detail[i]==2) {
        const float x=bind[i].x-eyes.x,z=bind[i].z-eyes.z;
        const Point d{posed[i].x-center.x,posed[i].y-center.y,posed[i].z-center.z};
        side.x+=x*d.x;side.y+=x*d.y;side.z+=x*d.z;
        up.x+=z*d.x;up.y+=z*d.y;up.z+=z*d.z;
    }
    const auto normalize=[](Point& p) {
        const float length=std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);
        if(!(length>1.e-7f))return false;
        p.x/=length;p.y/=length;p.z/=length;
        return true;
    };
    if(!normalize(side))return false;
    const float projection=side.x*up.x+side.y*up.y+side.z*up.z;
    up.x-=projection*side.x;up.y-=projection*side.y;up.z-=projection*side.z;
    if(!normalize(up))return false;
    const Point front{up.y*side.z-up.z*side.y,up.z*side.x-up.x*side.z,up.x*side.y-up.y*side.x};
    result=posed;
    const auto ramp=[](float t){t=std::clamp(t,0.f,1.f);return t*t*(3.f-2.f*t);};
    bool moved=false;
    for(size_t i=0;i<bind.size();++i) {
        if(detail[i])continue;
        const float drop=eyes.z-bind[i].z,x=bind[i].x-eyes.x;
        if(drop<.036f||drop>.16f||std::abs(x)>.078f)continue;
        float head=0,jaw=0;
        for(unsigned j=0;j<weights[i].influenceCount;++j) {
            const auto& influence=weights[i].influences[j];
            if(influence.boneIndex>=bones.size())continue;
            const auto id=bones[influence.boneIndex].boneId;
            if(id==5)head+=influence.weight;
            if(id==8)jaw+=influence.weight;
        }
        const float lower=ramp((drop-.048f)/.025f)*ramp((.16f-drop)/.047f);
        const float face=ramp((bind[i].y-eyes.y+.055f)/.045f);
        const float lips=face*ramp((.050f-std::abs(x))/.028f)*ramp((.046f-std::abs(drop-.073f))/.024f);
        const float pull=speech.opening*lower*(jaw*(.003f+.009f*face)+head*.009f*lips);
        const float round=speech.rounding*lips*(head+jaw);
        if(pull==0&&round==0)continue;
        auto& p=result[i];
        p.x+=round*(.004f*front.x-.16f*x*side.x)-pull*up.x;
        p.y+=round*(.004f*front.y-.16f*x*side.y)-pull*up.y;
        p.z+=round*(.004f*front.z-.16f*x*side.z)-pull*up.z;
        moved=true;
    }
    return moved;
}
