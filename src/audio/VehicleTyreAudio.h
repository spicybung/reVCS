// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "NativeAudio.h"
#include "AudioRandom.h"

enum class eTyreAudioKind : uint8_t { Bump, Pop, FlatBump, Rolling };

inline const CNativeSoundSample* TyreAudioSample(
    const CNativeAudioCatalog& catalog,eTyreAudioKind kind,bool vcs,bool psp) {
    const unsigned index=unsigned(kind);
    {
        if(const auto* sample=catalog.vcsSample(0,(psp?335u:280u)+index,psp))return sample;
    }
    constexpr const char* names[]={"sfxtyrebump","sfxtyreburst","sfxtyreburstb","sfxtyreburstl"};
    const CNativeSoundSample* selected=nullptr;
    for(const auto& sample:catalog.samples) {
        if((sample.psp!=psp)||sample.key!=names[index])continue;
        if(selected)return nullptr;
        selected=&sample;
    }
    return selected;
}

struct CVehicleTyreAudio {
    const CNativeSoundSample* sample=nullptr;
    uint8_t volume=0;
    uint32_t frequency=0;
    float pitch=1,range=0;
};

inline bool IsTyreSound(const CSoundEvent& event) {
    return event.type==eSound::VehicleTyrePop||
        event.type==eSound::VehicleTyreBump;
}

inline CVehicleTyreAudio ResolveVehicleTyreAudio(
    const CNativeAudioCatalog& catalog,const CSoundEvent& event,
    bool vcs,bool psp,bool bike,CVcsAudioRandom& random) {
    CVehicleTyreAudio sound;
    if(!IsTyreSound(event))return sound;
    const bool pop=event.type==eSound::VehicleTyrePop;
    sound.sample=TyreAudioSample(catalog,pop?eTyreAudioKind::Pop:
        event.nativeTyreFlatBump?eTyreAudioKind::FlatBump:eTyreAudioKind::Bump,vcs,psp);
    if(!sound.sample)return sound;
    sound.range=(pop?45.0f:25.0f);
    if(pop) {
        sound.volume=uint8_t(117u+random.words[4]%10u);
        sound.frequency=uint32_t(std::max<int64_t>(0,
            int64_t(sound.sample->frequency)+random.displacement(2000)));
    } else {
        const float change=std::isfinite(event.nativeTyreSuspensionChange)?
            std::max(0.0f,event.nativeTyreSuspensionChange):0;
        {
            const float scaled=change*(event.nativeTyreFlatBump?60.0f:100.0f);
            const uint32_t converted=scaled>=2147483648.0f?0x7fffffffu:uint32_t(scaled);
            const uint8_t narrowed=uint8_t(converted*(event.nativeTyreFlatBump?2u:4u));
            sound.volume=std::min<uint8_t>(narrowed,event.nativeTyreFlatBump?50:40);
        }
        const auto* bump=TyreAudioSample(catalog,eTyreAudioKind::Bump,vcs,psp);
        if(!bump) {sound.sample=nullptr;return sound;}
        sound.frequency=uint32_t(std::max<int64_t>(0,
            int64_t(bump->frequency)+random.displacement(bump->frequency>>4)));
        if(bike)sound.frequency*=2;
    }
    if(sound.sample->frequency)sound.pitch=float(sound.frequency)/float(sound.sample->frequency);
    return sound;
}

inline float VehicleTyreSoundGain(const CVehicleTyreAudio& sound,float distance) {
    return float(RetailSoundVolume(sound.volume,sound.range,distance))/127.0f;
}

inline bool VehicleHasRollingFlatTyre(const CVehicle& vehicle) {
    const auto& definition=vehicle.nativeDefinition;
    if(!VcsVehicleTyres::supported(definition)||!vehicle.collisionEnabled||vehicle.water.immersion>0)return false;
    const unsigned count=definition.twoWheels()?2u:4u;
    for(unsigned index=0;index<count;++index)
        if(vehicle.tyreStatus[index]==VcsVehicleTyres::Burst&&vehicle.wheelContactTimers[index]>0)
            return true;
    return false;
}

inline CVehicleTyreAudio VehicleFlatTyreLoop(
    const CNativeAudioCatalog& catalog,const CVehicle& vehicle,bool psp) {
    CVehicleTyreAudio sound;
    if(!VehicleHasRollingFlatTyre(vehicle))return sound;
    const auto& definition=vehicle.nativeDefinition;
    const float maximum=definition.maximumTransmissionVelocity;
    if(!std::isfinite(maximum)||maximum<=0)return sound;
    const float pitch=(vehicle.bodyPitch+vehicle.roadPitch)*.017453292519943295f;
    const float vertical=definition.hasNativeSuspension&&vehicle.grounded?
        vehicle.suspensionVelocity:vehicle.verticalSpeed;
    const float speed=std::fabs(vehicle.speed*std::cos(pitch)+vertical*std::sin(pitch));
    if(!std::isfinite(speed))return sound;
    const float modifier=std::min(1.0f,(speed/50.0f)/(.3f*maximum));
    if(modifier<=.01f)return sound;
    sound.sample=TyreAudioSample(catalog,eTyreAudioKind::Rolling,
        definition.vcsModelLayout,psp);
    if(!sound.sample)return sound;
    sound.volume=uint8_t(100.0f*modifier);sound.frequency=uint32_t(8000.0f+5500.0f*modifier);
    sound.range=30.0f;
    if(sound.sample->frequency)sound.pitch=float(sound.frequency)/float(sound.sample->frequency);
    return sound;
}
