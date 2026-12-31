// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <cmath>

inline constexpr float RetailEngineRange = 37.0f;
inline constexpr float RetailDoorRange = 50.0f;

inline uint32_t VcsVehicleDoorSample(uint8_t type,bool opening) {
    // # SLUS-21590 0x1BBC90..0x1BBE74, SFX0_PS slots.
    static constexpr uint16_t samples[][2]={{219,218},{217,216},{279,278},{0,0}};
    return type<4?samples[type][opening?0:1]:UINT32_MAX;
}

inline uint32_t VcsPspVehicleDoorSample(uint8_t type,bool opening) {
    static constexpr uint16_t samples[][2]={{260,259},{257,256},{334,333},{0,0}};
    return type<4?samples[type][opening?0:1]:UINT32_MAX;
}

inline uint8_t RetailSoundVolume(uint8_t emittingVolume, float range, float distance) {
    if (!(range > 0 && distance < range)) return 0;
    const float nearDistance = .2f * range;
    if (distance < nearDistance) return std::min<uint8_t>(127, emittingVolume);
    const float interval = range - nearDistance;
    const float ratio = (interval - (distance - nearDistance)) / interval;
    return uint8_t(std::min(127.0f, ratio * ratio * emittingVolume));
}

inline float VcsAudioDistance(float x,float y,float z) {
    // # Original1B56C0 measures from the camera and compresses the vertical axis.
    z*=.65f;
    return std::sqrt((x*x+y*y)+z*z);
}

struct CVcsBoboAudioState {
    float accelerator=0;
    bool wheelsOnGround=false;
};

struct CVcsBoboMotorSound {
    uint8_t volume=0;
    uint32_t frequency=4270;
};

inline CVcsBoboMotorSound VcsBoboMotorSound(
    CVcsBoboAudioState& state,float forwardVelocity,float maximumVelocity,
    float throttle,bool wheelsOnGround,uint32_t entity,float distance) {
    // # Original1B9360 and model208 branch1B8C60..1B9330. Velocities are native units.
    const float accelerator=std::fabs(throttle);
    state.accelerator=state.accelerator<accelerator?
        std::min(accelerator,state.accelerator+.09f):std::max(accelerator,state.accelerator-.07f);
    if(distance<RetailEngineRange&&!wheelsOnGround&&state.wheelsOnGround)
        state.accelerator*=.4f;
    state.wheelsOnGround=wheelsOnGround;
    const float ratio=wheelsOnGround?(maximumVelocity>0?
        std::min(1.0f,std::fabs(forwardVelocity/maximumVelocity)):0):state.accelerator;
    CVcsBoboMotorSound sound;
    sound.volume=RetailSoundVolume(uint8_t(ratio*100.0f),RetailEngineRange,distance);
    sound.frequency=4270u+uint32_t(ratio*2130.0f)+(entity*20u)%100u;
    return sound;
}

inline constexpr float RetailSkidRange = 40.0f;

inline uint8_t RetailSkidVolume(float slip, float distance) {
    // # Wheel slip, 0x1BA7B8.
    const auto volume = uint8_t(std::clamp(slip, 0.0f, 1.0f) * 55.0f);
    return RetailSoundVolume(volume, RetailSkidRange, distance);
}

inline float RetailSkidFrequency(float slip) {
    // # Default road sample. Other surface/vehicle branches have separate rates.
    return 11000.0f + 5000.0f * std::clamp(slip, 0.0f, 1.0f);
}

inline bool VcsEngineSamples(uint8_t bank,uint32_t& idle,uint32_t& rev) {
    static constexpr uint16_t pairs[][2]={
        {58,81},{60,83},{61,84},{55,78},{64,87},{54,76},
        {51,73},{58,81},{55,78},{57,80},{55,78},{52,74},
        {52,74},{52,74},{52,74},{52,74},{66,89},{211,212},
        {53,75},{62,85},{65,77},{63,86},{65,88},{65,88}
    };
    if(bank<4||bank>=4+sizeof(pairs)/sizeof(pairs[0]))return false;
    idle=pairs[bank-4][0];rev=pairs[bank-4][1];return true;
}

inline size_t VcsBankSampleCount(unsigned bank) {
    // # CDSTREAM.IRX stores these material-bank boundaries at0x3E98..0x3ED0.
    static constexpr uint8_t materialCounts[]={4,5,5,5,4,4};
    if(bank>=61&&bank<=66)return materialCounts[bank-61];
    // # CDSTREAM bank boundaries, also used by the EE bank loader.
    static constexpr uint16_t first[]={
        0,292,293,5819,5827,5830,5833,5836,5839,5842,5845,5848,
        5851,5854,5857,5860,5863,5866,5869,5871,5872,5876,5880,
        5884,5888,5891,5895,5896,5897,5898,5899,5903,5904,5905,
        5906,5907,5912,5913,5914,5915,5916
    };
    return bank+1<sizeof(first)/sizeof(first[0])?first[bank+1]-first[bank]:0;
}
