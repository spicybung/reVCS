// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>
#include "src/psp/PSPVfpuLogexp.h"
#include "src/psp/PSPVfpuDot.h"

namespace VcsPspCameraMath {
inline std::uint32_t bits(float value) {
    std::uint32_t raw;
    std::memcpy(&raw,&value,sizeof(raw));
    return raw;
}
inline float scalar(std::uint32_t raw) {
    float value;
    std::memcpy(&value,&raw,sizeof(raw));
    return value;
}
using Vector=std::array<std::uint32_t,4>;
inline Vector vector(float x,float y,float z) {
    return {bits(x),bits(y),bits(z),0};
}
inline float magnitude(const Vector& v) {
    return scalar(PspVfpuSqrt::evaluate(PspVfpuDot::evaluate(v,v)));
}
inline float dot(const Vector& a,const Vector& b) {
    return scalar(PspVfpuDot::evaluate(a,b));
}
// # The original filter uses vlog2 / vmul / vexp2.
inline float retention(float base,float step) {
    const float exponent=scalar(PspVfpuLogExp::log2(bits(base)))*step;
    return scalar(PspVfpuLogExp::exp2(bits(exponent)));
}
}

// # Original VCS CCam mode 18, 0x29FF6C..0x2A00F4. The velocity is projected onto the vehicle's forward matrix axis in native units/frame.
inline float VcsFollowVehicleFov(float current, int nativeType,
    float forwardVelocity, float nativeStep, bool psp=false) {
    if(!std::isfinite(current))current=70.0f;
    if(!std::isfinite(nativeStep)||nativeStep<=0)return std::clamp(current,70.0f,100.0f);
    if(!std::isfinite(forwardVelocity))forwardVelocity=0;
    float increase=0;
    if (nativeType == 0 || nativeType == 6) {
        if (forwardVelocity > 0.4f)
            increase=forwardVelocity-0.4f;
    } else if (nativeType == 2 && forwardVelocity > 0.1f) {
        increase=forwardVelocity*1.1f-0.1f;
    }
    if(psp) {
        // # ULUS-10160 mode 18, 0x19BE54..0x19BFEC.
        current+=increase*nativeStep;
        if(current>70.0f)
            current=70.0f+(current-70.0f)*VcsPspCameraMath::retention(.98f,nativeStep);
        return std::clamp(current,70.0f,100.0f);
    }
    // # At a native step of one this is the original add-then-decay rule. Its closed form preserves the same response at other render rates.
    const float retention=std::pow(0.98f,nativeStep);
    const float equilibrium=49.0f*increase;
    current=70.0f+equilibrium+(current-70.0f-equilibrium)*retention;
    return std::clamp(current, 70.0f, 100.0f);
}
