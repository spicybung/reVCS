// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>

// # Lamps follow a visible envelope, not individual physics solver pulses.
struct CVehicleLampSignal {
    float seconds=0,brake=0,reverse=0;
    bool initialized=false;

    void update(float now,bool powered,float brakeRequest,float reverseRequest) {
        if(!powered||!std::isfinite(now)) {
            *this={};
            return;
        }
        brakeRequest=std::clamp(brakeRequest,0.f,1.f);
        reverseRequest=std::clamp(reverseRequest,0.f,1.f);
        const float dt=now-seconds;
        if(!initialized||dt<0||dt>.5f) {
            brake=brakeRequest;
            reverse=reverseRequest;
            initialized=true;
        } else if(dt>0) {
            const auto approachLamp=[&](float current,float target) {
                const float response=target>current?28.f:12.f;
                const float value=target+(current-target)*std::exp(-response*dt);
                return std::fabs(target-value)<.005f?target:value;
            };
            brake=approachLamp(brake,brakeRequest);
            reverse=approachLamp(reverse,reverseRequest);
        }
        seconds=now;
    }
};

// # Native road followers continuously correct their speed with tiny pedal requests. Only deliberate deceleration should illuminate the brake lamps.
inline float VehicleBrakeLampRequest(bool braking,float pressure) {
    if(!braking)return 0.f;
    if(!std::isfinite(pressure)||pressure<0)return 1.f;
    return std::clamp((pressure-.035f)/.115f,0.f,1.f);
}
