// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace VcsLawTask {
enum class Phase : uint8_t { None, Seek, Aim, Fire, Arrest };

struct Task {
    Phase phase=Phase::None;
    uint32_t shootUntil=0,attackUntil=0;
    size_t weapon=SIZE_MAX;
};
struct Input {
    uint32_t now=0;
    float distance=0,range=0;
    bool visible=false,targetGettingUp=false,targetEntering=false,arrest=false;
};
inline float seekRange(const Input& input) {
    return input.targetEntering&&input.distance<3.0f?2.0f:input.range*(1.0f/3.0f);
}
inline float arrestDistance(bool vcs) {return 2.0f;}
inline bool releaseVehiclePursuit(float distance,float nativeSpeed) {
    return distance*nativeSpeed>4.0f;
}
template<class Random> void update(Task& task,const Input& input,Random randomRange) {
    if(input.arrest) {task.phase=Phase::Arrest;task.shootUntil=0;return;}
    if(!input.visible||input.targetGettingUp||(input.targetEntering&&input.distance<3.0f)) {
        task.phase=Phase::Seek;return;
    }
    if(task.phase==Phase::Fire&&input.now<=task.shootUntil&&input.distance<input.range)return;
    if(input.distance>input.range) {task.phase=Phase::Seek;return;}
    if(task.attackUntil<input.now&&task.shootUntil<input.now&&input.distance<input.range) {
        task.shootUntil=input.now+600u+randomRange(900u);
        const uint32_t delay=input.distance<=seekRange(input)?100u+randomRange(400u):1500u+randomRange(1500u);
        task.attackUntil=std::max(input.now,task.shootUntil)+delay;
        task.phase=Phase::Fire;
        return;
    }
    // # After a firing window, an expired shoot timer does not erase the attack timer. The ordinary seek/aim branch uses one third weapon range.
    if(input.distance<=seekRange(input)) {
        if(task.phase==Phase::Seek)task.attackUntil=input.now;
        task.phase=Phase::Aim;
    } else task.phase=Phase::Seek;
}
} // namespace VcsLawTask
