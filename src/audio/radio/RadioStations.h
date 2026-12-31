// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/audio/Radio.h"
#include "src/audio/AudioRandom.h"
#include <algorithm>
#include <chrono>
#include <random>
#include <optional>
#include <array>
#include <filesystem>
#include <fstream>
#include <cctype>
#include <string>
#include <iterator>
#include <cstdint>

inline int PoliceRadioChannel(bool vcs) {
    return 31;
}

inline bool PoliceRadioStream(const std::string& stem) {
    std::string name;
    for (unsigned char character : stem)
        if (std::isalnum(character)) name.push_back(char(std::tolower(character)));
    return name == "police";
}

inline double RadioScriptPositionSeconds(int32_t position, bool vcs, bool psp = false,
    uint32_t sampleRate = VcsRadio::PspSampleRate) {
    if (position < 0) return 0.0;
    const uint64_t native = VcsRadio::scriptPosition(position, psp);
    const uint64_t milliseconds = VcsRadio::nativeToMilliseconds(native, psp, sampleRate);
    return double(milliseconds) / 1000.0;
}

struct CRadioSourceInfo {
    uint64_t length = 0;
    uint32_t sampleRate = VcsRadio::PspSampleRate;
};

inline CRadioSourceInfo RadioSourceInfo(const std::filesystem::path& path, bool psp) {
    CRadioSourceInfo result;
    auto extension = path.extension().u8string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char character) { return char(std::tolower(character)); });
    if (extension == ".vb") {
        std::error_code error;
        const uint64_t bytes = std::filesystem::file_size(path, error);
        if (!error) result.length = psp ? bytes * 7u * result.sampleRate / 256000u : bytes;
        return result;
    }
    if (!psp) return result;
    std::ifstream source(path, std::ios::binary);
    std::array<unsigned char, 12> riff{};
    if (!source.read(reinterpret_cast<char*>(riff.data()), riff.size()) ||
        std::string(reinterpret_cast<const char*>(riff.data()), 4) != "RIFF" ||
        std::string(reinterpret_cast<const char*>(riff.data() + 8), 4) != "WAVE") return result;
    const auto word = [](const unsigned char* bytes) {
        return uint32_t(bytes[0]) | uint32_t(bytes[1]) << 8 |
            uint32_t(bytes[2]) << 16 | uint32_t(bytes[3]) << 24;
    };
    uint64_t offset = 12;
    while (source && offset < 65536) {
        std::array<unsigned char, 8> chunk{};
        if (!source.read(reinterpret_cast<char*>(chunk.data()), chunk.size())) break;
        const uint32_t size = word(chunk.data() + 4);
        const std::string name(reinterpret_cast<const char*>(chunk.data()), 4);
        offset += 8;
        if (name == "fmt " && size >= 8) {
            std::array<unsigned char, 8> format{};
            if (!source.read(reinterpret_cast<char*>(format.data()), format.size())) break;
            const uint32_t rate = word(format.data() + 4);
            if (rate >= 8000 && rate <= 192000) result.sampleRate = rate;
        } else if (name == "fact" && size >= 4) {
            std::array<unsigned char, 4> samples{};
            if (!source.read(reinterpret_cast<char*>(samples.data()), samples.size())) break;
            result.length = word(samples.data());
        }
        if (name == "data") break;
        offset += uint64_t(size) + (size & 1u);
        if (offset >= 65536) break;
        source.seekg(std::streamoff(offset));
    }
    return result;
}

inline int RadioSourcePriority(const std::filesystem::path& path, bool psp) {
    auto extension = path.extension().u8string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char character) { return char(std::tolower(character)); });
    if (extension == ".vb") return psp ? 1 : 3;
    if (extension == ".at3" || extension == ".aa3" || extension == ".oma") return psp ? 3 : 1;
    return 2;
}

inline bool PreferRadioSource(const std::filesystem::path& candidate,
    const std::filesystem::path& current, bool psp) {
    return current.empty() || RadioSourcePriority(candidate, psp) >
        RadioSourcePriority(current, psp);
}

inline bool CompressedStreamAvailable(const std::filesystem::path& path,
    bool compressedAudioAvailable) {
    auto extension = path.extension().u8string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char character) { return char(std::tolower(character)); });
    const bool compressed = extension == ".at3" || extension == ".aa3" || extension == ".oma" ||
        extension == ".mp3" || extension == ".ogg" || extension == ".flac";
    return !compressed || compressedAudioAvailable;
}

// SLUS_215.90 0x21C868, 0x408028. The host monotonic clock supplies the timer word.
inline uint32_t Ps2VcsStartupSeed(uint32_t timer) {
    return std::mt19937(timer)();
}

struct CRadioBroadcast {
    struct Station {
        uint64_t milliseconds = 0;
        uint64_t savedTick = 0;
        uint32_t nativePosition = 0;
        bool hasNativePosition = false;
        bool psp = false;
    };
    std::array<Station, 113> stations{};

    struct Retune {
        int channel = -1;
        int vehicle = -1;
        uint32_t elapsed = 0;
        uint32_t length = 0;
        bool stopRequired = false;
        bool sameChannel = false;
        bool explicitPosition = false;
    } retune;
    uint32_t serviceCounter = 0;
    bool initializedPs2 = false;

    template<class Draw, class Length>
    void initializePs2(Draw draw, Length lengthForChannel) {
        if (initializedPs2) return;
        initializedPs2 = true;
        CVcsAudioRandom audio;
        audio.initialize();
        // 0x188CFC..0x188DF0 advances the RNG for the full stream table.
        draw();
        for (unsigned channel = 0; channel < 112; ++channel) {
            const uint32_t scale = uint32_t((uint64_t(draw()) * 65535u) >> 31) << 10;
            if (channel >= 9) continue;
            const uint64_t length = lengthForChannel(channel);
            if (!length) continue;
            const uint32_t product = audio.words[channel % audio.words.size()] * scale;
            const uint32_t cursor = uint32_t(product % length);
            stations[channel] = {VcsRadio::nativeToMilliseconds(cursor, false), 0, cursor, true, false};
        }
    }

    void cancelRetune() { retune = {}; }

    std::optional<double> serviceRetune(int vehicle, bool suspended, uint32_t gameMilliseconds) {
        if (retune.channel >= 0 && (vehicle != retune.vehicle || vehicle < 0)) cancelRetune();
        if (suspended) return {};
        ++serviceCounter;
        if (retune.channel < 0) return {};
        ++retune.elapsed;
        // 0x18ABE4 gates channel changes on even service passes. The stopped
        // current-channel path at 0x18AD88 bypasses that gate.
        if (retune.stopRequired) {
            if (!(serviceCounter & 1u)) retune.stopRequired = false;
            return {};
        }
        if (retune.sameChannel) {
            remember(retune.channel, 0, gameMilliseconds);
            cancelRetune();
            return 0.0;
        }
        if (serviceCounter & 1u) return {};
        const auto& station = stations[size_t(retune.channel)];
        const uint32_t elapsed = retune.explicitPosition ?
            retune.elapsed : uint32_t(tick(gameMilliseconds) - std::min(tick(gameMilliseconds), station.savedTick));
        const auto cursor = VcsRadio::resumePosition(unsigned(retune.channel),
            uint32_t(savedPosition(retune.channel, false)), elapsed, false, retune.length);
        cancelRetune();
        return double(VcsRadio::nativeToMilliseconds(cursor, false)) / 1000.0;
    }

    static uint64_t tick(uint32_t gameMilliseconds) {
        return uint64_t(gameMilliseconds) * 30u / 1000u;
    }

    void remember(int channel, uint64_t playbackMilliseconds, uint32_t gameMilliseconds) {
        if (channel >= 0 && size_t(channel) < stations.size())
            stations[size_t(channel)] = {playbackMilliseconds, tick(gameMilliseconds)};
    }

    void rememberScript(int channel, int32_t position, uint32_t gameMilliseconds, bool psp,
        uint32_t sampleRate = VcsRadio::PspSampleRate, uint64_t length = 0) {
        if (channel < 0 || size_t(channel) >= stations.size() || position == -1 || (psp && position < 0)) return;
        uint32_t native = VcsRadio::scriptPosition(position, psp);
        if (!psp) {
            // 0x188F58 stages the remainder. 0x189EDC / 0x18A134 apply it and clear the age.
            if (native == UINT32_MAX) return;
            if (length) native = uint32_t(native % length);
        }
        stations[size_t(channel)] = {VcsRadio::nativeToMilliseconds(native, psp, sampleRate),
            tick(gameMilliseconds), native, true, psp};
    }

    bool tuneScript(int channel, int32_t position, uint32_t gameMilliseconds, bool psp,
        const std::filesystem::path& path, int playingChannel, int vehicle) {
        cancelRetune();
        const auto source = RadioSourceInfo(path, psp);
        rememberScript(channel, position, gameMilliseconds, psp, source.sampleRate, source.length);
        if (psp || vehicle < 0 || channel < 0 || channel >= 9) return true;
        const bool live = playingChannel >= 0;
        const bool odd = (serviceCounter & 1u) != 0;
        if (!live && !odd) return true;
        // 0x18ABB0..0x18AC84 stops a live retune without changing the selected channel.
        retune.channel = channel;
        retune.vehicle = vehicle;
        retune.length = uint32_t(std::min(source.length, uint64_t(UINT32_MAX)));
        retune.stopRequired = live && odd;
        retune.sameChannel = channel == playingChannel;
        retune.explicitPosition = position != -1;
        return false;
    }

    int32_t savedPosition(int channel, bool psp,
        uint32_t sampleRate = VcsRadio::PspSampleRate) const {
        if (channel < 0 || size_t(channel) >= stations.size()) return 0;
        const auto& station = stations[size_t(channel)];
        return int32_t(station.hasNativePosition && station.psp == psp ? station.nativePosition :
            VcsRadio::millisecondsToNative(station.milliseconds, psp, sampleRate));
    }

    double position(int channel, bool vcs, uint32_t gameMilliseconds, uint64_t nativeLength,
        bool psp = false, uint32_t sampleRate = VcsRadio::PspSampleRate) const {
        if (channel < 0 || size_t(channel) >= stations.size()) return 0.0;
        const auto& station = stations[size_t(channel)];
        const uint64_t now = tick(gameMilliseconds);
        const uint64_t elapsed = now >= station.savedTick ? now - station.savedTick : now;
        {
            uint64_t native = VcsRadio::resumePosition(unsigned(channel),
                uint32_t(savedPosition(channel, psp, sampleRate)), uint32_t(elapsed), psp,
                uint32_t(std::min(nativeLength, uint64_t(UINT32_MAX))));
            if (psp && nativeLength) native %= nativeLength;
            return double(VcsRadio::nativeToMilliseconds(native, psp, sampleRate)) / 1000.0;
        }
    }

    double position(int channel, bool vcs, uint32_t gameMilliseconds,
        const std::filesystem::path& path, bool psp = false) const {
        const auto source = RadioSourceInfo(path, psp);
        return position(channel, vcs, gameMilliseconds, source.length, psp, source.sampleRate);
    }
};

inline bool IsRadioStation(const std::string& stem) {
    std::string name;
    for(unsigned char character:stem)
        if(std::isalnum(character))name.push_back(char(std::tolower(character)));
    static const char* stations[]={
        "wave", "wave103", "waveam", "flash", "flashfm", "vrock", "vcfl",
        "paradise", "paradisefm", "espant", "espantoso", "radioespantoso",
        "emotion", "emotion983", "fresh", "fresh105", "freshfm", "vcpr"
    };
    return std::any_of(std::begin(stations),std::end(stations),[&](const char* station){return name==station;});
}

struct CRadioStationInfo {
    std::string key, label;
};
inline const char* RadioChannelKey(int channel,bool vcs) {
    // VCS retail debug station list, SLUS_215.90 strings at file offset 0x3C3FD8.
    static const char* vice[]={"flash","vrock","paradise","vcpr","vcfl","wave","fresh","espantoso","emotion"};
    const int count=9;
    if(channel<0||channel>=count)return nullptr;
    return vice[channel];
}
inline int RadioStationOrder(const std::string& key, bool vcs) {
    const int count = 9;
    for (int channel = 0; channel < count; ++channel) {
        const char* nativeKey = RadioChannelKey(channel, vcs);
        if (nativeKey && key == nativeKey) return channel;
    }
    return count;
}
inline CRadioStationInfo RadioStationInfo(const std::string& stem, bool vcs) {
    std::string name;
    for(unsigned char character:stem)
        if(std::isalnum(character))name.push_back(char(std::tolower(character)));
    struct Station {const char* key;const char* label;const char* aliases;};
    const Station vice[]={
        {"wave","Wave 103","|wave|wave103|waveam|"},
        {"flash","Flash FM","|flash|flashfm|"},
        {"vrock","V-Rock","|vrock|"},
        {"vcfl","VCFL","|vcfl|"},
        {"paradise","Paradise FM","|paradise|paradisefm|"},
        {"espantoso","Radio Espantoso","|espant|espantoso|radioespantoso|"},
        {"emotion","Emotion 98.3","|emotion|emotion983|"},
        {"fresh","Fresh 105","|fresh|fresh105|freshfm|"},
        {"vcpr","VCPR","|vcpr|"}
    };
    const std::string alias="|"+name+"|";
    const Station* first=std::begin(vice);
    const Station* last=std::end(vice);
    for(auto station=first;station!=last;++station)
        if(std::string(station->aliases).find(alias)!=std::string::npos)return {station->key,station->label};
    return {};
}
inline bool RadioNonStation(const std::string& stem) {
    std::string name;
    for(unsigned char character:stem)
        if(std::isalnum(character))name.push_back(char(std::tolower(character)));
    return name=="city"||name=="water"||name=="ambience"||name=="ambient"||
        name=="frontend"||name=="intro"||name=="credits"||name=="loading"||
        name=="police"||name=="taxi";
}
