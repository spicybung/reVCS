// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/audio/AudioMode.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "Radio.h"
#include "CutsceneAudioClock.h"
#include "src/audio/CharacterAudio.h"
#include "src/audio/ExteriorAmbience.h"
#include "src/audio/AudioRandom.h"

class CLinuxSession;
class CNativeAudioCatalog;

class CLinuxAudio {
public:
    CLinuxAudio();
    ~CLinuxAudio();
    void synchronize(CLinuxSession& session);
    bool playFrontendSound(const CLinuxSession& session,uint16_t event);
    void serviceNativeVcsAudio(CLinuxSession& session);
    void advanceSilently(float seconds);
    uint32_t advance(uint32_t wallMilliseconds, bool paused = false);
    void stop();
    void releaseOutput();
    void setEnabled(bool value);
    void setMode(eAudioMode value);
    eAudioMode mode() const;
    bool playGeneratedVoice(const std::vector<int16_t>& samples, uint32_t sampleRate, std::string& error);
    void stopGeneratedVoice();
    bool generatedVoicePlaying() const;
    void setFrontendVolumes(int music,int effects);
    bool hasFrontendUserTracks(const CLinuxSession& session);
    void selectFrontendStation(CLinuxSession& session,int station,bool customTracks);
    void cycleRadio(CLinuxSession& session, int direction);
    void setUserTracksRoot(const std::filesystem::path& documents);
    size_t rescanUserTracks(CLinuxSession& session);
    bool isEnabled() const { return enabled; }
    bool isPlaying() const;
    bool radioIsPlaying() const;
    bool musicStreamIsPlaying(int32_t stream) const;
    uint64_t scriptMusicPositionMilliseconds() const;
    bool playMissionTune(const CLinuxSession& session, int32_t stream, bool looping, std::string& error);
    void stopMissionTune();
    bool vehicleIsPlaying() const;
    bool vehicleHornIsPlaying() const;
    bool waterCannonSoundIsPlaying(size_t index) const;
    float waterCannonSoundGain(size_t index) const;
    float waterCannonSoundPitch(size_t index) const;
    bool policeHeliSoundIsPlaying(int32_t slot) const;
    float policeHeliSoundGain(int32_t slot) const;
    size_t continuousSoundCount() const;
    bool continuousSoundIsPlaying(int32_t handle) const;
    uint64_t continuousSoundPlaybackMilliseconds(int32_t handle) const;
    float continuousSoundGain(int32_t handle) const;
    bool characterSpeechIsPlaying(int speaker) const;
    int characterSpeechSample(int speaker) const;
    uint32_t characterSpeechStartCount(int speaker) const;
    void setVehicleHornHeld(bool value) { vehicleHornHeld = value; }
    int32_t currentRadioChannel(bool vcs = true, bool psp = false) const {
        if (psp && radioChannel == UserTracksChannel) return 111;
        return radioChannel >= 0 && radioChannel != UserTracksChannel ? radioChannel : (9);
    }
    int32_t savedRadioChannelPosition(int32_t channel, bool psp) const;
    uint64_t playbackMilliseconds() const;
    uint64_t radioPlaybackMilliseconds() const;
    uint32_t underrunCount() const;
    uint32_t maximumQueuedBytes() const;
    std::string status() const;
    const std::string& missionError() const { return missionDiagnostic; }

private:
    struct Stream;
    struct Output;
    struct VehicleVoice;
    struct ContinuousVoice;
    struct CharacterVoice;
    struct WeaponLoopVoice;
    std::unique_ptr<Stream> voice;
    std::unique_ptr<Stream> radio;
    std::unique_ptr<Stream> scriptMusic;
    std::unique_ptr<Stream> missionTune;
    std::unique_ptr<Stream> frontendVoice;
    std::unique_ptr<Stream> news;
    int32_t newsStream = -1;
    std::array<std::unique_ptr<Stream>,8> missionStreams;
    std::array<std::unique_ptr<VehicleVoice>,3> vehicleVoices;
    std::array<std::unique_ptr<Stream>,4> effectStreams;
    std::array<std::unique_ptr<WeaponLoopVoice>,4> weaponLoopVoices;
    std::map<int32_t, std::unique_ptr<ContinuousVoice>> continuousVoices;
    std::array<std::unique_ptr<ContinuousVoice>,3> waterCannonVoices;
    std::array<std::unique_ptr<ContinuousVoice>,2> ambienceVoices;
    std::unique_ptr<ContinuousVoice> rainAmbienceVoice;
    std::array<std::filesystem::path,2> ambiencePaths;
    std::array<float,2> ambienceGains{};
    CExteriorAmbience exteriorAmbience;
    float ambienceLastTime=-1.0f,ambienceNextProbe=0.0f;
    std::map<int32_t,std::unique_ptr<ContinuousVoice>> policeHeliVoices;
    std::map<int64_t,std::unique_ptr<CharacterVoice>> characterVoices;
    std::map<uint64_t,std::unique_ptr<ContinuousVoice>> severedVoices;
    CCharacterSpeechGlobal characterSpeechGlobal;
    CVcsAudioRandom vcsAudioRandom;
    CCharacterSpeechCamera characterSpeechCamera;
    std::unique_ptr<Output> output;
    std::shared_ptr<CNativeAudioCatalog> catalog;
    std::array<uint64_t,8> missionSerials{};
    std::filesystem::path catalogRoot;
    std::string missionDiagnostic;
    double silentSampleRemainder = 0;
    void synchronizeMission(CLinuxSession& session);
    void synchronizeScriptMusic(CLinuxSession& session);
    void synchronizeMissionTune(CLinuxSession& session);
    void synchronizeVehicles(CLinuxSession& session);
    void synchronizeEffects(CLinuxSession& session);
    void synchronizeContinuousSounds(CLinuxSession& session);
    void stopContinuousSounds();
    void stopPlayback(bool keepFrontend);
    void synchronizeWaterCannonSounds(CLinuxSession& session);
    void stopWaterCannonSounds();
    void synchronizeAmbience(CLinuxSession& session);
    void stopAmbience();
    void stopWeaponLoops();
    void serviceWeaponLoops(CLinuxSession& session);
    void synchronizePoliceHeliSounds(CLinuxSession& session);
    void stopPoliceHeliSounds();
    bool queueCharacterSpeech(CLinuxSession& session,int speaker,uint16_t event);
    void synchronizeCharacterSpeech(CLinuxSession& session);
    void stopCharacterSpeech();
    void loadCatalog(const CLinuxSession& session);
    void synchronizeRadio(CLinuxSession& session);
    bool synchronizeNews(CLinuxSession& session, bool eligible, bool paused, float volume);
    void startVehicleRadio(CLinuxSession& session, int selection, int sourceVehicle = -1);
    void stopRadio(uint32_t gameMilliseconds);
    void discoverRadio(const CLinuxSession& session);
    void startNextUserTrack();
    std::filesystem::path findVoice(const CLinuxSession& session) const;
    std::filesystem::path findStream(const CLinuxSession& session,
        const std::vector<std::string>& names, bool missionClip = false) const;

    bool enabled = true;
    bool vehicleHornHeld = false;
    bool sceneWasPlaying = false;
    uint32_t loadSeen = UINT32_MAX;
    uint32_t startSeen = UINT32_MAX;
    uint32_t clearSeen = UINT32_MAX;
    uint32_t radioClearSeen = UINT32_MAX;
    uint32_t radioStartSeen = UINT32_MAX;
    int32_t radioChannel = -1;
    int32_t scriptMusicStream = -1;
    int32_t missionTuneStream = -1;
    uint32_t missionTuneSerial = UINT32_MAX;
    int radioVehicle = -1;
    bool radioScripted = false;
    bool radioRestarted = false;
    bool stationHeldForNews = false;
    std::filesystem::path radioPath;
    static constexpr int32_t UserTracksChannel = 254;
    std::filesystem::path userTracksRoot;
    std::vector<std::filesystem::path> userTracks;
    std::filesystem::path lastUserTrack;
    size_t nextUserTrack = 0, userTrackFailures = 0;
    uint32_t userTrackShuffleSeed = 0;
    CRadioBroadcast radioBroadcast;
    std::filesystem::path radioRoot;
    std::filesystem::path policeRadioPath;
    std::vector<CLinuxRadioStation> radioStations;
    CCutsceneAudioClock cutsceneClock;
    std::filesystem::path currentPath;
};
