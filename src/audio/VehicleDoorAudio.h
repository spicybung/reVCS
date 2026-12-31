// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "NativeAudio.h"
#include "AudioRandom.h"

struct CVehicleDoorAudio {
    const CNativeSoundSample* sample=nullptr;
    uint8_t volume=0;
    uint32_t frequency=0;
    float pitch=1;
};

inline bool IsVehicleEntrySound(eSound type) {
    return type == eSound::VehicleDoorOpen ||
        type == eSound::VehicleDoorClose || type == eSound::VehicleStarter;
}

inline int EffectSoundPriority(eSound type) {
    if (type == eSound::PenanceVoice) return 5;
    if (type == eSound::DismembermentScream || type == eSound::GrappleScream ||
        type == eSound::GrappleDeathGroan) return 4;
    if (IsVehicleEntrySound(type) || type == eSound::WeaponShot ||
        type == eSound::Explosion) return 3;
    return type == eSound::Footstep ? 1 : 2;
}

inline float VehicleStarterSoundGain(bool vcs, bool psp, float distance) {
    // # VCS PSP 0xCCCBC..0xCCD40: emitting volume 60, maximum distance 30.
    return psp ? float(RetailSoundVolume(60, 30, distance)) / 127.0f : 1;
}

inline CVehicleDoorAudio ResolveVehicleDoorAudio(
    const CNativeAudioCatalog& catalog,const CVehicleDefinition& vehicle,
    bool opening,bool psp,CVcsAudioRandom& random) {
    CVehicleDoorAudio sound;
    sound.sample=catalog.vehicleDoorSound(vehicle,opening,psp);
    if(!sound.sample)return sound;
    sound.volume=uint8_t(opening?117u+random.words[1]%10u:122u+random.words[2]%5u);
    const bool helicopter=vehicle.nativeType==(4);
    sound.frequency=helicopter?(opening?23459u:28062u):sound.sample->frequency;
    if(sound.frequency) {
        sound.frequency=uint32_t(int64_t(sound.frequency)+random.displacement(sound.frequency/32u));
        if(sound.sample->frequency)sound.pitch=float(sound.frequency)/float(sound.sample->frequency);
    }
    return sound;
}

inline float VehicleDoorSoundGain(const CVehicleDoorAudio& sound,float distance) {
    return float(RetailSoundVolume(sound.volume,RetailDoorRange,distance))/127.0f;
}
