// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Clock.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

struct CTyrantLeap {
    static constexpr float launchDuration=18.f/30.f;
    static constexpr float duration=28.f/30.f;
    static constexpr float compressionDuration=4.f/30.f;
    static constexpr float kneelDuration=7.f/30.f;
    static constexpr float riseDuration=10.f/30.f;
    static constexpr float riseStart=compressionDuration+kneelDuration;
    static constexpr float landingDuration=riseStart+riseDuration;
    static constexpr float touchdown=launchDuration+duration;
    static constexpr float totalDuration=touchdown+landingDuration;
    static constexpr float height=2.15f;
    static constexpr float distance=5.7f;
    static constexpr float speed=distance/duration;
    static constexpr float impactRadius=3.f;
    static constexpr float damage=24.f;
    static constexpr float downTime=1.40f;

    static bool withinImpact(float horizontal,float vertical) {
        return std::fabs(vertical)<=.75f&&std::hypot(horizontal,vertical)<=impactRadius;
    }

    static bool canCloseGap(float range,float vertical,float headingError) {
        return range>=10.f && range<=18.f && std::fabs(vertical)<=.6f &&
            std::fabs(headingError)<12.f;
    }

    bool closingGap=false;
    float elapsed=-1.f;
    float approach=0;
    float cooldown=0;
    float groundZ=0;
    float velocityX=0,velocityY=0;

    bool active() const {return elapsed>=0.f;}
    bool launching() const {return active()&&elapsed<launchDuration;}
    bool airborne() const {return elapsed>=launchDuration&&elapsed<touchdown;}
    bool landing() const {return elapsed>=touchdown;}
    float launchSeconds() const {return std::clamp(elapsed,0.f,launchDuration);}
    float flightSeconds() const {return std::clamp(elapsed-launchDuration,0.f,duration);}
    float landingSeconds() const {return std::clamp(elapsed-touchdown,0.f,landingDuration);}
    float riseSeconds() const {return std::clamp(elapsed-(touchdown+riseStart),0.f,riseDuration);}

    void advanceClock(float dt) {
        elapsed=std::min(totalDuration,elapsed+dt);
        // # Land exactly on a clip boundary when fixed-step accumulation is a few ulps short.
        for(float boundary:{launchDuration,touchdown,touchdown+compressionDuration,touchdown+riseStart,totalDuration})
            if(std::fabs(elapsed-boundary)<.00001f)elapsed=boundary;
    }

    static float lift(float seconds) {
        const float t=std::clamp(seconds/duration,0.f,1.f);
        return 4.f*height*t*(1.f-t);
    }

    void tick(float dt) {
        cooldown=std::max(0.f,cooldown-dt);
    }

    bool ready(float dt,float hour,bool pursuing,bool runner,float range,float vertical,
        float headingError) {
        if(active()||cooldown>0||!pursuing||!std::isfinite(hour)||
            !VcsNightPedestrianGroup(hour)||!(range>=distance+1.05f)||
            !withinImpact(range-distance,vertical)||!(std::fabs(headingError)<15.f)) {
            approach=0;
            return false;
        }
        approach+=dt;
        if(approach<(runner?.16f:.65f))return false;
        approach=0;
        cooldown=.5f;
        return true;
    }

    void launch(float floor,float dx,float dy,uint64_t identity) {
        elapsed=0;
        groundZ=floor;
        velocityX=dx*speed;
        velocityY=dy*speed;
        cooldown=8.f+float(identity%5u);
    }

    void block() {velocityX=velocityY=0;}

    void finish() {
        closingGap=false;
        elapsed=-1.f;
        approach=0;
        block();
    }
};
