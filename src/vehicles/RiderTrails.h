// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "VehicleContact.h"
#include "src/core/Camera.h"
#include <array>
#include <cstdint>
#include <deque>

class CRiderTrails {
    using Point = CVector;

public:
    struct Segment {
        Point start, end, normal;
        float halfWidth;
        uint32_t started, ended, phase;
    };

    static constexpr uint32_t Lifetime = 1800;
    static constexpr uint32_t Fade = 700;

private:
    struct Contact {
        Point point, normal;
        uint64_t identity = 0;
        uint32_t frame = 0, time = 0;
    };
    std::array<Contact,4> contacts{};
    std::deque<Segment> strips;
    uint32_t frame = 0;
    int area = 0;

public:
    void clear() {
        contacts = {};
        strips.clear();
    }

    void advance(int currentArea, uint32_t now, bool enabled) {
        ++frame;
        if (!enabled || area != currentArea) {
            clear();
            area = currentArea;
        }
        while (!strips.empty() && now - strips.front().ended >= Lifetime)
            strips.pop_front();
    }

    const auto& segments() const { return strips; }
    bool empty() const { return strips.empty(); }
    int visibleArea() const { return area; }

    // # VCS - Plant each boot on its own patch of grass or sand.
    void footprint(const CWorld& world,Point position,float heading,unsigned foot,uint32_t now) {
        using namespace VcsVehicleContact;
        if((area!=0)||(foot!=1&&foot!=2)||!std::isfinite(heading)||
            !std::isfinite(position.x)||!std::isfinite(position.y)||!std::isfinite(position.z))return;
        const float angle=heading*.0174532925199433f;
        const Point facing{std::cos(angle),std::sin(angle),0};
        const float side=foot==1?.105f:-.105f;
        Point boot=add(position,scale(facing,.105f));
        boot.x-=facing.y*side;
        boot.y+=facing.x*side;
        const Point top{boot.x,boot.y,boot.z+.32f},bottom{boot.x,boot.y,boot.z-.38f};
        uint8_t surface=0;
        Point normal{};
        const float hit=TraceNativeGround(world,top,bottom,surface,&normal);
        if(!(hit>=0&&hit<1)||(surface!=2&&surface!=18&&surface!=33))return;
        normal=unit(normal);
        if(normal.z<.7f)return;
        boot.z=top.z+(bottom.z-top.z)*hit;
        float water=0;
        if(NativeWaterHeight(world,boot.x,boot.y,water)&&water>boot.z+.02f)return;

        const auto forward=unit(subtract(facing,scale(normal,dot(facing,normal))));
        const auto outward=scale(cross(normal,forward),foot==1?1.f:-1.f);
        const auto patch=[&](float from,float to,float width,float offset,uint32_t phase) {
            const auto centre=add(boot,scale(outward,offset));
            strips.push_back({add(centre,scale(forward,from)),add(centre,scale(forward,to)),
                normal,width,now,now,now+foot*137u+phase});
        };
        while(strips.size()>1021)strips.pop_front();
        patch(-.145f,-.055f,.048f,0,0);
        patch(-.022f, .100f,.064f,.006f,71);
        patch( .100f, .164f,.047f,-.006f,157);
    }

    void sample(size_t wheel, uint64_t identity, Point point, Point normal, float speed,
        float dt, bool motorcycle, uint32_t now) {
        using namespace VcsVehicleContact;
        if (wheel >= contacts.size() || !identity || !std::isfinite(point.x) ||
            !std::isfinite(point.y) || !std::isfinite(point.z) || !std::isfinite(speed) ||
            !std::isfinite(dt) || dt <= 0) return;
        normal = unit(normal);
        if (dot(normal,normal) < .5f) return;
        auto& current = contacts[wheel];
        const Contact last = current;
        current = {point, normal, identity, frame, now};
        if (last.identity != identity || frame - last.frame != 1 || now - last.time > 200 ||
            dot(last.normal,normal) < .65f) return;

        const Point displacement = subtract(point,last.point);
        const float squared = dot(displacement,displacement);
        const float maxStep = std::max(.8f, std::abs(speed) * std::min(dt,.1f) * 3 + .4f);
        if (!std::isfinite(squared) || squared > maxStep * maxStep) return;
        // # Accumulate slow rolling motion, but don't pile up flames over a parked tyre.
        if (squared < .025f * .025f) {
            current.point = last.point;
            return;
        }
        const Point up = unit(add(last.normal,normal));
        if (std::abs(dot(displacement,up)) > .6f * std::sqrt(squared)) return;

        // # Bound memory even with unusually high refresh rates or a stalled game clock.
        if (strips.size() >= 1024) strips.pop_front();
        strips.push_back({last.point,point,up,motorcycle ? .065f : .125f,
            last.time,now,uint32_t(identity * 4 + wheel) * 137u + now});
    }
};

template<class Runtime>
inline void RiderFootstep(Runtime& runtime,const CWorld& world,
    CVector position,float heading,unsigned foot) {
    if(!foot||!runtime.riderVicActive()||runtime.skidFlameHeightCm<=0||runtime.visibleArea!=0||
        runtime.health<=0||!runtime.grounded||runtime.playerWater.active||runtime.occupiedVehicle>=0||
        runtime.paused||runtime.pauseMenu||runtime.playerRagdoll.active||runtime.jumpLaunching)return;
    const auto* scene=runtime.missionEnvironment;
    if(scene&&(!scene->playerVisible||scene->cutscene.playing||scene->playerPositionFrozen||
        scene->playerAttachedVehicle>=0||scene->inVehicle))return;
    runtime.riderTrails.footprint(world,position,heading,foot,runtime.trafficClockMilliseconds);
}
