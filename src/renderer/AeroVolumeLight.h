// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <array>
#include <cmath>

struct CAeroLocalVolumeLight {
    std::array<float,3> position{},color{};
    float radius=0;
    std::array<float,3> direction{};
    float coneCosine=-1.0f;
    bool headlight=false,fixture=false;
    float scatteringStrength=1.0f;
    float traceLength=0;
    bool transient=false;

    // # Spheres use -1, cones use their cosine. The unused range below -1 carries trace length without changing the GPU constant layout.
    float packedCutoff(float scale) const {
        return traceLength>0?-1.0f-traceLength*scale:coneCosine;
    }
};

struct CAeroLocalVolumeSelection {
    static constexpr unsigned Maximum=8;
    std::array<CAeroLocalVolumeLight,Maximum> lights{};
    std::array<float,Maximum> scores{};
    unsigned count=0;

    void add(const std::array<float,3>& position,const std::array<float,3>& color,
        float radius,const std::array<float,3>& camera,bool fixture=false) {
        CAeroLocalVolumeLight light{position,color,radius};
        light.fixture=fixture;
        insert(light,camera);
    }

    void addCone(const std::array<float,3>& position,const std::array<float,3>& color,
        float radius,const std::array<float,3>& camera,const std::array<float,3>& direction,
        float halfAngleTan,bool headlight=false,bool fixture=false) {
        const float length=std::hypot(direction[0],direction[1],direction[2]);
        if(!std::isfinite(length)||length<=.00001f||!std::isfinite(halfAngleTan)||halfAngleTan<=0)return;
        CAeroLocalVolumeLight light{position,color,radius};
        for(unsigned axis=0;axis<3;++axis)light.direction[axis]=direction[axis]/length;
        light.coneCosine=1.0f/std::hypot(1.0f,halfAngleTan);
        light.headlight=headlight;light.fixture=fixture;
        insert(light,camera);
    }

    void addTransient(CAeroLocalVolumeLight light,const std::array<float,3>& camera) {
        light.transient=true;
        insert(light,camera);
    }

    void limitInterior(bool interior,bool cutscene) {
        if(!interior)return;
        const unsigned limit=cutscene?2u:3u;
        std::array<unsigned,Maximum> fixtures{};
        unsigned fixtureCount=0;
        for(unsigned index=0;index<count;++index)
            if(lights[index].fixture&&!lights[index].headlight)fixtures[fixtureCount++]=index;
        std::sort(fixtures.begin(),fixtures.begin()+fixtureCount,[&](unsigned left,unsigned right) {
            if(scores[left]!=scores[right])return scores[left]>scores[right];
            if(lights[left].position!=lights[right].position)return lights[left].position<lights[right].position;
            if(lights[left].color!=lights[right].color)return lights[left].color<lights[right].color;
            return lights[left].radius<lights[right].radius;
        });
        const float cutoff=fixtureCount>limit?scores[fixtures[limit]]:0.0f;
        std::array<bool,Maximum> keep{};
        for(unsigned index=0;index<std::min(fixtureCount,limit);++index) {
            const unsigned selected=fixtures[index];
            auto& light=lights[selected];
            float fade=std::clamp((scores[selected]-cutoff)/std::max(scores[selected]*.35f,.000001f),0.0f,1.0f);
            fade=fade*fade*(3.0f-2.0f*fade);
            light.scatteringStrength=(cutscene?.10f:.18f)*(.20f+.80f*fade);
            light.radius=std::min(light.radius,cutscene?6.0f:8.0f);
            keep[selected]=true;
        }
        unsigned destination=0;
        for(unsigned index=0;index<count;++index) {
            if(lights[index].fixture&&!lights[index].headlight&&!keep[index])continue;
            lights[destination]=lights[index];scores[destination]=scores[index];++destination;
        }
        count=destination;
    }

private:
    void insert(const CAeroLocalVolumeLight& light,const std::array<float,3>& camera) {
        if(!std::isfinite(light.radius)||light.radius<=0)return;
        for(unsigned axis=0;axis<3;++axis)
            if(!std::isfinite(light.position[axis])||!std::isfinite(light.color[axis])||
                !std::isfinite(camera[axis]))return;
        const auto& color=light.color;
        const float luminance=.299f*std::max(color[0],0.0f)+.587f*std::max(color[1],0.0f)+
            .114f*std::max(color[2],0.0f);
        if(luminance<=0)return;
        const float x=light.position[0]-camera[0],y=light.position[1]-camera[1],z=light.position[2]-camera[2];
        const float range=light.radius*light.radius;
        float score=luminance*range/std::max(range*.16f,x*x+y*y+z*z);
        if(light.transient) {
            // # Score along the entire visible segment, including a distant shot passing near the eye. Keep slots for normal lamps during bursts.
            const auto& axis=light.direction;
            const float t=std::clamp(-(x*axis[0]+y*axis[1]+z*axis[2]),0.0f,light.traceLength);
            const float distance=std::hypot(x+axis[0]*t,y+axis[1]*t,z+axis[2]*t);
            if(!std::isfinite(distance)||distance>=60.0f)return;
            score=luminance*160.0f/(1.0f+.18f*distance*distance);
            unsigned used=0,weakest=Maximum;
            for(unsigned i=0;i<count;++i) {
                if(!lights[i].transient||(lights[i].traceLength>0)!=(light.traceLength>0))continue;
                ++used;
                if(weakest==Maximum||scores[i]<scores[weakest])weakest=i;
            }
            if(used>=2) {
                if(score>scores[weakest]) {
                    lights[weakest]=light;
                    scores[weakest]=score;
                }
                return;
            }
        }
        if(!std::isfinite(score))return;
        unsigned index=count;
        if(count<Maximum)++count;
        else {
            const unsigned lamps=unsigned(std::count_if(lights.begin(),lights.end(),
                [](const auto& entry){return entry.headlight;}));
            const bool secureLamp=light.headlight&&lamps<2;
            for(unsigned i=0;i<Maximum;++i) {
                if(lights[i].headlight && (secureLamp||(!light.headlight&&lamps<=2)))continue;
                if(index==Maximum||scores[i]<scores[index])index=i;
            }
            if(index==Maximum||(!secureLamp&&score<=scores[index]))return;
        }
        lights[index]=light;scores[index]=score;
    }
};
