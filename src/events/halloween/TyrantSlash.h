// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/weapons/WeaponAttachment.h"
#include "InfectedEncounter.h"
#include <vector>

struct CTyrantSlash {
    enum class Attack { Swipe, Impale, Sprint };
    static constexpr float sprintFrame=-2.f;
    // # A little over two metres of actual claw travel at full speed.
    static constexpr float sprintLifetime=.26f;
    struct Stroke {
        unsigned arm;
        float begin,end;
    };
    static constexpr std::array<Stroke,2> strokes(Attack attack) {
        if (attack==Attack::Impale) return {{{0,8,16},{1,44,50}}};
        return {{{0,2,13},{1,14,18}}};
    }
    struct Blade {
        CVector inner,tip;
    };
    struct Segment {
        Blade from,to;
        float start,end;
    };
    static constexpr float lifetime=.15f;
    std::vector<Segment> segments;
    std::array<Blade,2> previous{};
    float lastFrame=-1,lastTime=0;

    static CVector between(CVector a,CVector b,float t) {
        return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t};
    }

    static Blade between(const Blade& a,const Blade& b,float t) {
        return {between(a.inner,b.inner,t),between(a.tip,b.tip,t)};
    }

    void sample(const CModelFile& model,const std::vector<std::array<float,16>>& bones,
        const std::array<float,16>& world,float frame,float now,Attack attack=Attack::Swipe) {
        const bool sprint=attack==Attack::Sprint;
        if(sprint!=(lastFrame==sprintFrame)||now<lastTime) {
            segments.clear();
            lastFrame=-1;
        }
        segments.erase(std::remove_if(segments.begin(),segments.end(),[&](const Segment& s) {
            return now-s.end>=(sprint?sprintLifetime:lifetime)||now<s.start;
        }),segments.end());
        if(sprint)frame=sprintFrame;
        if((!sprint&&!(frame>=0&&frame<=(attack==Attack::Impale?77.f:36.f)))||!std::isfinite(now)) {
            lastFrame=-1;
            return;
        }
        if(frame<lastFrame)segments.clear();
        if(now==lastTime && frame==lastFrame)return;
        // # Both claw blades belong to the forearms of the supplied Tyrant DFF.
        static constexpr std::array<std::array<float,3>,2> inner{{
            { .27114f,.04210f,.44900f},{.088886f,.024317f,-.403879f}}};
        static constexpr std::array<std::array<float,3>,2> tip{{
            {.345466f,.133360f,.671033f},{.165756f,.044196f,-.505660f}}};
        std::array<Blade,2> current{};
        const auto& rig=model.armatureBones();
        if(rig.size()!=bones.size()) {lastFrame=-1;return;}
        for(unsigned arm=0;arm<(sprint?1u:2u);++arm) {
            const auto tag=arm==0?23u:33u;
            const auto joint=std::find_if(rig.begin(),rig.end(),[&](const auto& bone){return bone.boneId==tag;});
            if(joint==rig.end()) {lastFrame=-1;return;}
            const auto point=[&](const std::array<float,3>& local,CVector& result) {
                CVector posed;
                return WeaponFirePoint(bones[size_t(joint-rig.begin())],local,posed)&&
                    WeaponFirePoint(world,{posed.x,posed.y,posed.z},result);
            };
            if(!point(inner[arm],current[arm].inner)||!point(tip[arm],current[arm].tip)) {lastFrame=-1;return;}
        }
        if(sprint&&lastFrame==sprintFrame&&now>lastTime) {
            const auto& a=previous[0].tip;
            const auto& b=current[0].tip;
            const float travel=std::hypot(b.x-a.x,b.y-a.y,b.z-a.z);
            if(now-lastTime>=.20f||travel>1.85f)segments.clear();
            else if(travel>.0001f)segments.push_back({previous[0],current[0],lastTime,now});
        } else if(lastFrame>=0&&frame>lastFrame&&now>lastTime&&now-lastTime<.20f) {
            for(const auto& stroke:strokes(attack)) {
                const auto arm=stroke.arm;
                const float begin=std::max(lastFrame,stroke.begin),end=std::min(frame,stroke.end);
                if(begin>=end)continue;
                if(lastFrame<=stroke.begin)segments.clear();
                const float t0=(begin-lastFrame)/(frame-lastFrame),t1=(end-lastFrame)/(frame-lastFrame);
                const auto a=between(previous[arm],current[arm],t0),b=between(previous[arm],current[arm],t1);
                const float travel=std::hypot(b.tip.x-a.tip.x,b.tip.y-a.tip.y,b.tip.z-a.tip.z);
                if(travel<.002f||travel>1.85f)continue;
                segments.push_back({a,b,lastTime+(now-lastTime)*t0,lastTime+(now-lastTime)*t1});
            }
        }
        previous=current;lastFrame=frame;lastTime=now;
    }
};

template<class Ped>
inline void CaptureTyrantSlash(Ped& ped,const CModelFile& model,
    const std::vector<std::array<float,16>>& bones,const std::array<float,16>& world,float now) {
    if(!ped.zombie.tyrant)return;
    float frame=-1.f;
    auto attack=CTyrantSlash::Attack::Swipe;
    if(ped.infectedEncounter.role==eInfectedRole::TyrantImpale) {
        attack=CTyrantSlash::Attack::Impale;
        frame=ped.infectedEncounter.time*30.f;
    } else if(!ped.infectedEncounter.active()) {
        if(ped.zombie.street.swing>0)frame=36.f*ped.zombie.street.swing/.85f;
        else if(ped.melee.active)frame=36.f*ped.melee.elapsed/std::max(.001f,ped.melee.duration);
        else if(ped.health>0 && ped.zombie.sprinting && ped.zombie.charge.blend()>0 &&
                !ped.ragdoll.active && !ped.water.active && !ped.bulletReaction.knockdown)
            attack=CTyrantSlash::Attack::Sprint;
    }
    ped.zombie.slash.sample(model,bones,world,frame,now,attack);
}
