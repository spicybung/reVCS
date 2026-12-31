// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void bindVcsMissionAudio(CScriptWorld& environment) {
    environment.pagerText=[](const std::string& key) {
        std::u16string text;
        if(!gMissionGxt.lookup(key,gMissionEnvironment.missionText,text)) {
            return VcsTutorial::fallbackText(key, gMissionGxt.sourcePath());
        }
        return text;
    };
    environment.scriptGlobalValue=[](int32_t slot) {
        const auto& globals=gMissionVm.globals;
        return slot>=0&&size_t(slot)<globals.size()?globals[size_t(slot)]:0;
    };
    environment.playMissionPassedTune=playVcsMissionPassedTune;
    environment.stopMissionPassedTune=[]() {stopVcsMissionPassedTune(false);};
    environment.musicStreamPlaying=[](int32_t stream) {
        if(gMissionPassedTune&&gMissionTuneStream==stream&&
            gMissionPassedTune->started&&!gMissionPassedTune->finished)return true;
        if(gScriptMusicStream==stream&&gScriptMusicVoice.player->isPlaying())return true;
        if(!gRadioPlayer->isPlaying())return false;
        if(gRadioBulletinStream>=0)return gRadioBulletinStream==stream;
        if(gRadioStation>=gRadioStations.size())return false;
        const auto* stem=VcsMusicStreamStem(stream);
        return stem&&gRadioStations[gRadioStation].key==stem;
    };
    environment.musicStreamPositionMilliseconds=[]() -> uint64_t {
        uint32_t position=0;
        return gScriptMusicStream>=0&&
            gScriptMusicVoice.player->playbackPositionMilliseconds(position)?position:0;
    };
}
