// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void updateVcsWaterCannonAudio() {
    static std::array<std::wstring,3> selectedBanks{};
    static std::array<size_t,3> selectedSlots{};
    const auto* sample=gActive?
        VcsWaterCannonSample(gNativeAudio,gDtzArchive.isPsp()):nullptr;
    const bool paused=gRuntime.paused||gRuntime.pauseMenu||gDebugMenuOpen;
    for(size_t index=0;index<gWaterCannonTickets.size();++index) {
        const auto& cannon=gRuntime.waterCannons[index];
        const auto& position=cannon.samples[cannon.current].position;
        const float gain=cannon.ownerSlot<0||!sample||!sample->frequency||!gRuntime.sounds?0.0f:
            VcsWaterCannonGain(GameAudioDistance({position[0],position[1],position[2]}))*gSfxVolume;
        auto& ticket=gWaterCannonTickets[index];
        if(ticket&&sample&&(selectedBanks[index]!=sample->bankPath||selectedSlots[index]!=sample->slot)) {
            ticket->cancelled=true;ticket.reset();
        }
        if(gain<=0) {
            if(ticket)ticket->cancelled=true;
            ticket.reset();
            continue;
        }
        if(!ticket||ticket->finished) {
            ticket=gGameAudio.submit(sample->bankPath,sample->slot,true,gain,true,true);
            if(ticket) {
                selectedBanks[index]=sample->bankPath;selectedSlots[index]=sample->slot;
                ticket->pitch=VcsWaterCannonPitch(sample->frequency);
            }
        }
        if(ticket) {ticket->gain=gain;ticket->paused=paused;}
    }
}

