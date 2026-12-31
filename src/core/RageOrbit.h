// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <cmath>

namespace VcsMovement {
inline float orbitStick(float axis) {
    const float magnitude=std::clamp(std::abs(axis),0.f,1.f);
    return axis*(.35f+.65f*magnitude*magnitude);
}

struct Orbit {
    float yawTail=0,pitchTail=0,quiet=0;

    void reset() { yawTail=pitchTail=quiet=0; }

    static float consume(float& remaining,float delta,float seconds) {
        remaining+=delta;
        const float output=remaining*(-std::expm1(-32.f*seconds));
        remaining-=output;
        if(std::abs(remaining)<.001f) {
            const float total=output+remaining;
            remaining=0;
            return total;
        }
        return output;
    }

    template<class Camera,class Point,class Input>
    void update(Camera& camera,const Point& focus,Input& input,float heading,float speed,
                float seconds,bool followForward) {
        if(!camera.initialized||camera.aimLocked||input.freeAim||input.refocus||
           camera.refocusing||seconds<=0||seconds>.2f) {reset();return;}
        const float dx=focus.x-camera.target.x,dy=focus.y-camera.target.y;
        if(dx*dx+dy*dy>9.f) {reset();return;}
        // # Translate the orbit with the actor before the collision solver traces the boom.
        camera.stringEye.x+=dx;
        camera.stringEye.y+=dy;
        const bool manual=input.yawDelta!=0||input.pitchDelta!=0||input.left||input.right||input.up||input.down;
        quiet=manual?0.f:std::min(2.f,quiet+seconds);
        input.yawDelta=consume(yawTail,input.yawDelta,seconds);
        input.pitchDelta=consume(pitchTail,input.pitchDelta,seconds);
        if(quiet>.8f&&followForward&&speed>1.1f) {
            const float weight=std::clamp((quiet-.8f)*2.f,0.f,1.f)*std::clamp(speed/5.5f,0.f,1.f);
            const float error=std::remainder(heading-camera.yaw,360.f);
            input.yawDelta+=std::clamp(error*(-std::expm1(-2.3f*seconds)),
                -95.f*seconds,95.f*seconds)*weight;
            input.pitchDelta+=(10.f-camera.pitch)*(-std::expm1(-.85f*seconds))*weight;
        }
    }
};
}
