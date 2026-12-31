// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void updateVcsPoliceHeliAudio() {
    const auto* sample=gActive?
        VcsPoliceHeliDistantSample(gNativeAudio,gDtzArchive.isPsp()):nullptr;
    const bool paused=gRuntime.paused||gRuntime.pauseMenu||gDebugMenuOpen;
    std::set<int32_t> live;
    for(size_t slot=0;slot<gNativeVehicles.size()&&slot<gRuntime.vehicles.size();++slot) {
        const auto& vehicle=gRuntime.vehicles[slot];
        if((!sample||!sample->frequency||!gRuntime.sounds)||
            vehicle.nativeDefinition.modelId!=261||vehicle.nativeDefinition.nativeType!=4)continue;
        const float gain=VcsPoliceHeliDistantGain(vehicle.rotorSpeed,
            GameAudioDistance(gNativeVehicles[slot].position))*gSfxVolume;
        if(gain<=0)continue;
        const int32_t key=int32_t(slot);
        auto& voice=gPoliceHeliVoices[key];
        if(voice.ticket&&(voice.vehicleHandle!=vehicle.scriptHandle||voice.bankPath!=sample->bankPath||
            voice.sampleSlot!=sample->slot)) {voice.ticket->cancelled=true;voice.ticket.reset();}
        if(!voice.ticket||voice.ticket->finished) {
            voice.bankPath=sample->bankPath;voice.sampleSlot=sample->slot;voice.vehicleHandle=vehicle.scriptHandle;
            voice.ticket=gGameAudio.submit(sample->bankPath,sample->slot,true,gain,true,true);
        }
        if(voice.ticket) {voice.ticket->gain=gain;voice.ticket->paused=paused;}
        live.insert(key);
    }
    for(auto it=gPoliceHeliVoices.begin();it!=gPoliceHeliVoices.end();) {
        if(live.count(it->first)) {++it;continue;}
        if(it->second.ticket)it->second.ticket->cancelled=true;
        it=gPoliceHeliVoices.erase(it);
    }
}
