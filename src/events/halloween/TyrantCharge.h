// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>

struct CTyrantCharge {
    static constexpr float windup=41.f/30.f;
    static constexpr float pause=.100f;
    static constexpr float acceleration=.160f;
    static constexpr float transition=.420f;
    static constexpr float speed=8.19f;
    static constexpr float footstepsPerSecond=3.36f;
    static constexpr float stride=2.f*speed/footstepsPerSecond;
    static constexpr float launch=windup+pause;

    float elapsed=0;
    float phase=0;
    float remaining=0;

    void tick(float dt) {
        if(remaining<=0)return;
        remaining-=dt;
        if(remaining<=0)*this={};
    }

    bool windingUp() const {return remaining>0&&elapsed<=launch;}

    float advance(float dt) {
        if(dt<=0)return 0;
        const float start=elapsed;
        if(remaining>0)elapsed=std::min(launch+transition,elapsed+dt);
        remaining=.60f;
        if(elapsed<=launch)return 0;
        if(start>=launch+acceleration)return speed;
        // # Integrate smoothstep over this tick, including a partial takeoff frame.
        const auto distance=[](float time) {
            const float t=std::clamp((time-launch)/acceleration,0.f,1.f);
            return speed*(acceleration*t*t*t*(1.f-.5f*t)+std::max(0.f,time-launch-acceleration));
        };
        return (distance(elapsed)-distance(start))/dt;
    }

    void travel(float distance) {
        if(distance>0&&!windingUp())phase=std::fmod(phase+distance/stride,1.f);
    }

    float blend() const {
        const float t=std::clamp((elapsed-launch)/transition,0.f,1.f);
        return t*t*(3.f-2.f*t);
    }
};
