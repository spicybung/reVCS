// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/audio/FrontendAmbience.h"
#include "src/audio/AudioPreviewRange.h"

#include <cstddef>
#include <atomic>
#include <cstdint>
#include <string>
#include <map>
#include <memory>

class CRadioStream;
struct CSceneSpeech;
struct CExteriorRadioMix;
#include <vector>
#include <optional>

struct CMediaClip {
    uint32_t sourceIndex=UINT32_MAX;
    int64_t loopStartFrame=-1, loopEndFrame=-1;
    std::string name;
    uint64_t sourceOffset = 0;
    uint64_t sourceSize = 0;
    uint32_t sampleRate = 0;
    uint16_t channels = 1;
    double durationSeconds = 0.0;
    std::vector<int16_t> pcm;
};

struct CSeveredVoicePlayback {
    bool hasVoice=false, highVoice=false;
    float boxGain=1.0f;
    uint32_t boxRate=0;
    std::wstring boxBank;
    size_t boxSlot=0;
};

struct CVideoFrame {
    uint32_t width = 0;
    uint32_t height = 0;
    int64_t timestamp100ns = 0;
    std::vector<uint8_t> bgra;
};

enum class eMediaKind {
    None,
    Audio,
    AudioArchive,
    Video
};

class CMediaFile {
public:
    CMediaFile();
    ~CMediaFile();

    CMediaFile(const CMediaFile&) = delete;
    CMediaFile& operator=(const CMediaFile&) = delete;

    static std::unique_ptr<CMediaFile> gameAudioPlayer();
    bool loadFromFile(const std::wstring& filePath, std::string& errorMessage);
    bool prepareVideoPlayback(const std::wstring& filePath, std::string& errorMessage,
        const std::shared_ptr<std::atomic<bool>>& cancelled);
    bool loadRadioStream(const std::wstring& filePath, std::string& errorMessage, double startSeconds=0,
        const std::shared_ptr<std::atomic<bool>>& cancelled={});
    std::string radioPlaybackError() const;
    bool loadSdtClip(const std::wstring& filePath, size_t clipIndex, std::string& errorMessage,
        uint64_t maximumBytes=4u*1024u*1024u, uint16_t nativeFrontendEvent=0,
        std::optional<CSeveredVoicePlayback> severedVoice=std::nullopt);
    bool loadAudioTrackFromVideo(const std::wstring& filePath, std::string& errorMessage);
    void close();

    eMediaKind kind() const;
    const std::wstring& sourcePath() const;
    const std::vector<CMediaClip>& clips() const;
    int selectedClip() const;
    bool selectClip(size_t index, std::string& errorMessage);
    bool replaceSelectedAudioClip(const CMediaClip& replacement, std::string& errorMessage);

    bool configureAudioPreviewRange(CAudioPreviewRange range, std::string& errorMessage);
    bool play(std::string& errorMessage);
    void setPlaybackGain(float gain);
    void setPlaybackBalance(float balance);
    void setPlaybackWorldReverb(bool enabled);
    void setExteriorRadioMix(const CExteriorRadioMix& mix);
    void setFrontendAmbience(eFrontendAmbience effect);
    void setPlaybackLooping(bool looping);
    void setPlaybackPitch(float pitch);
    void setHighSpeech(bool enabled);
    void setRiderVoice(bool enabled);
    void setSceneSpeech(const std::shared_ptr<CSceneSpeech>& settings) { sceneSpeech=settings; }
    void setPlaybackPaused(bool paused);
    void stop();
    bool isPlaying() const;
    void setZeroToHero(bool passed);
    bool stationBreak();
    bool playbackPositionMilliseconds(uint32_t& position) const;

    bool tickVideo(std::string& errorMessage);
    bool stepVideoFrame(int direction, std::string& errorMessage);
    bool seekVideoFrame(uint64_t frameIndex, std::string& errorMessage);
    uint64_t videoFrameCountEstimate() const;
    bool setExactVideoFrameCount(uint64_t frames, std::string& errorMessage);
    bool replaceCurrentVideoFrame(const CVideoFrame& replacement, std::string& errorMessage);
    bool clearVideoFrameOverrides(uint64_t first, uint64_t lastExclusive, std::string& errorMessage);
    bool currentVideoFrameIsOverridden() const;
    const CVideoFrame& videoFrame() const;
    uint32_t videoWidth() const;
    uint32_t videoHeight() const;
    double videoDurationSeconds() const;
    double videoPositionSeconds() const;
    double videoFrameRate() const;
    uint64_t videoFrameIndex() const;
    bool videoDecoderReady() const;

    std::string summary() const;

private:
    bool gameAudio=false;
    bool useEnhancedAudio() const;
    std::shared_ptr<CRadioStream> radioStream;
    std::shared_ptr<CSceneSpeech> sceneSpeech;
    std::shared_ptr<CMediaFile> videoAudio;
    std::shared_ptr<std::atomic<bool>> videoPreparationCancelled;
    std::string videoAudioError;
    std::wstring sdtSourcePath;
    bool loadSdt(const std::wstring& filePath, std::string& errorMessage);
    bool loadRaw(const std::wstring& filePath, std::string& errorMessage);
    bool loadVb(const std::wstring& filePath, std::string& errorMessage);
    bool loadWav(const std::wstring& filePath, std::string& errorMessage);
    bool loadCompressedAudio(const std::wstring& filePath, std::string& errorMessage);
    bool loadVideo(const std::wstring& filePath, std::string& errorMessage);
    bool decodeVag(const std::vector<uint8_t>& bytes, size_t offset, size_t size,
                   uint32_t sampleRateHint, CMediaClip& clip, std::string& errorMessage) const;
    bool startPcmOutput(const CMediaClip& clip, std::string& errorMessage);
    void stopPcmOutput();
    void closeVideoDecoder();

    std::wstring path;
    eMediaKind mediaKind = eMediaKind::None;
    std::vector<CMediaClip> audioClips;
    int selectedAudioClip = -1;
    bool audioPlaying = false;
    std::optional<CAudioPreviewRange> audioPreviewRange;

    CVideoFrame frame;
    uint32_t decodedVideoWidth = 0;
    uint32_t decodedVideoHeight = 0;
    int32_t decodedVideoStride = 0;
    double decodedVideoDuration = 0.0;
    double decodedVideoPosition = 0.0;
    double decodedVideoFrameRate = 30.0;
    uint64_t exactVideoFrameCount = 0;
    uint64_t nextVideoDecodeTickMs = 0;
    uint64_t videoPlaybackStartTickMs = 0;
    double videoPlaybackStartPosition = 0.0;
    double decodedVideoPresentationStart = -1.0;
    double videoAudioLeadSeconds = 0.0;
    bool videoWaitingForPresentation = false;
    bool videoPlaying = false;
    bool videoReady = false;
    std::map<uint64_t, CVideoFrame> videoFrameOverrides;
    std::wstring videoDecodePath;

    float playbackGain=1.0f, playbackPitch=1.0f, playbackBalance=0.0f;
    bool playbackWorldReverb=false, highSpeech=false, riderVoice=false;
    eFrontendAmbience frontendAmbience=eFrontendAmbience::None;
    bool playbackLooping=false;
    bool playbackPaused=false;
#ifdef _WIN32
    void* pcmOutput = nullptr;
    std::vector<uint8_t> pcmBytes;
    void* sourceReader = nullptr;
    void* gameVideoDecoder = nullptr;
#endif
};
