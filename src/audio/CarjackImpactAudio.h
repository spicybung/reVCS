// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "CharacterSoundEvents.h"
#include "NativeAudio.h"
#include "AudioRandom.h"

inline bool IsVehicleCarjackImpactSound(const CSoundEvent& event, bool vcs) {
    const int elbow = 0xBB;
    return event.type == eSound::Melee && event.nativeSpeech < 0 &&
        (event.nativePedAudioEvent == elbow || event.nativePedAudioEvent == elbow + 1);
}

inline bool QueueVehicleCarjackImpact(CGame& runtime,
    const CVector& position, bool kick, int32_t speaker = -1, uint64_t identity = 0) {
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) return false;
    if (runtime.missionEnvironment && (!runtime.missionEnvironment->audioSubsystemEnabled ||
        (runtime.missionEnvironment->vcsAudioServiceSuppressed))) return false;
    CSoundEvent event(eSound::Melee);
    event.position = position;
    event.positioned = true;
    event.speaker = speaker;
    event.nativePedAudioEvent = (0xBB) + (kick ? 1 : 0);
    StampCharacterSoundEvent(runtime, event);
    if (identity) event.speakerIdentity = identity;
    if (!event.speakerIdentity) return false;
    for (const auto& pending : runtime.soundEvents) {
        if (pending.type == event.type && pending.nativePedAudioEvent == event.nativePedAudioEvent &&
            pending.nativeSpeech < 0 && pending.speakerIdentity == event.speakerIdentity) return false;
    }
    runtime.soundEvents.push_back(event);
    return true;
}

struct CCarjackImpactAudio {
    const CNativeSoundSample* sample = nullptr;
    uint32_t frequency = 0;
    uint8_t volume = 0;
    float pitch = 1;
};

inline CCarjackImpactAudio ResolveVehicleCarjackImpactAudio(
    const CNativeAudioCatalog& catalog, const CSoundEvent& event,
    bool vcs, bool psp, const CVcsAudioRandom& random) {
    CCarjackImpactAudio sound;
    if (!IsVehicleCarjackImpactSound(event, vcs)) return sound;
    const bool kick = event.nativePedAudioEvent == (0xBC);
    sound.sample = catalog.vcsSharedSample(0, kick ? 151 : 149, psp);
    if (!sound.sample || !sound.sample->frequency) return {};
    sound.frequency = 18000;
    sound.volume = uint8_t(100u + random.words[3] % 26u);
    sound.pitch = float(sound.frequency) / float(sound.sample->frequency);
    return sound;
}

inline float VehicleCarjackImpactGain(const CCarjackImpactAudio& sound, float distance) {
    return sound.sample ? float(RetailSoundVolume(sound.volume, 30, distance)) / 127.0f : 0;
}
