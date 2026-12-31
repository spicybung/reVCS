// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <string_view>
#include <vector>

inline constexpr char MartyMissionKey[]="LOU_A03"; // D.I.V.O.R.C.E.
inline constexpr char LouiseMissionKey[]="LAN_C10"; // Light My Pyre
inline constexpr char ZeroToHeroMissionKey[]="LAN_B06"; // From Zero to Hero

struct CRadioProgress {
    bool marty=false;
    bool louise=false;
    bool zeroToHero=false;

    template<class Missions>
    static CRadioProgress from(const Missions& passed) {
        return {passed.count(MartyMissionKey)!=0,passed.count(LouiseMissionKey)!=0,
            passed.count(ZeroToHeroMissionKey)!=0};
    }
};

class CRadioExtensions {
    using Path=std::filesystem::path;
    struct Rotation {
        std::vector<Path> catalog,bag;
        Path last;
    };
public:
    static constexpr size_t maximumTrackBytes = 40u * 1024u * 1024u;
    double resumeSeconds=-1;

    Path onVehicleEntry(bool vcs,bool extended,bool eligible,std::string_view station,
        const Path& userRoot,const Path& executableRoot,CRadioProgress progress={}) {
        if(!extended||!eligible||active)return {};
        const unsigned chance=progress.zeroToHero?41u:35u;
        if(std::uniform_int_distribution<unsigned>(0,99)(random)>=chance)return {};
        return atStationBreak(vcs,extended,true,station,userRoot,executableRoot,progress);
    }

    Path atStationBreak(bool vcs,bool extended,bool quiet,std::string_view station,
        const Path& userRoot,const Path& executableRoot,CRadioProgress progress={}) {
        interrupt();
        if(!extended||!quiet)return {};
        constexpr std::array<std::string_view,8> keys{
            "wave","emotion","fresh","flash","vrock","paradise","vcfl","espantoso"};
        const auto key=std::find(keys.begin(),keys.end(),station);
        if(key==keys.end())return {};
        auto& rotation=rotations[size_t(key-keys.begin())];
        std::map<std::string,Path> songs;
        Path payolas,straightToHell;
        const auto append=[&](const Path& directory,bool story) {
            for(const auto& path:tracks(directory)) {
                const auto name=trackKey(path);
                if(name=="straighttohell") {
                    if(station=="wave"&&straightToHell.empty())straightToHell=path;
                    continue;
                }
                if(name=="neversaidiloveyou") {
                    if(station=="emotion"&&progress.marty&&payolas.empty())payolas=path;
                    continue;
                }
                if(name=="whatkindofloveisthis") {
                    if(station!="emotion"||!progress.zeroToHero)continue;
                } else if(name=="nightmares"||name=="bizarrelovetriangle"||name=="thereisalight") {
                    if(station!="wave"||!progress.zeroToHero)continue;
                } else if(name=="louisememorial"||name=="takeitontherun"||story) {
                    if(station!="emotion"||!progress.louise)continue;
                }
                songs.emplace(name,path);
            }
        };
        const auto addStation=[&](const Path& root) {
            append(root/station,false);
            if(station=="emotion"||station=="wave")append(root/station/"story",true);
        };
        // # A personal copy takes precedence even when the shipped version is a different format.
        if(!userRoot.empty())addStation(userRoot/"Extended Radio");
        if(!executableRoot.empty())addStation(executableRoot/"assets"/"vcs-extended-radio");

        if(station=="emotion") {
            if(payolasCooldown) --payolasCooldown;
            else if(!payolas.empty()&&std::uniform_int_distribution<unsigned>(1,8)(random)==1) {
                payolasCooldown=3;
                active=true;
                return payolas;
            }
        }
        if(station=="wave") {
            if(clashCooldown)--clashCooldown;
            else if(!straightToHell.empty()&&std::uniform_int_distribution<unsigned>(1,16)(random)==1) {
                clashCooldown=5;
                active=true;
                return straightToHell;
            }
        }
        if(songs.empty())return {};
        std::vector<Path> catalog;
        for(const auto& entry:songs)catalog.push_back(entry.second);
        if(rotation.catalog!=catalog||rotation.bag.empty()) {
            rotation.catalog=catalog;
            rotation.bag=std::move(catalog);
            std::shuffle(rotation.bag.begin(),rotation.bag.end(),random);
            if(rotation.bag.size()>1&&rotation.bag.back()==rotation.last)
                std::swap(rotation.bag.back(),rotation.bag.front());
        }
        rotation.last=rotation.bag.back();
        rotation.bag.pop_back();
        active=true;
        return rotation.last;
    }

    bool playingAddition() const { return active; }
    void interrupt() { active=false;resumeSeconds=-1; }

private:
    static std::string trackKey(const Path& path) {
        auto key=path.stem().u8string();
        key.erase(std::remove_if(key.begin(),key.end(),[](unsigned char c){
            return c<128&&!std::isalnum(c);
        }),key.end());
        std::transform(key.begin(),key.end(),key.begin(),
            [](unsigned char c){return char(std::tolower(c));});
        const auto titleStart=key.find_first_not_of("0123456789");
        if(titleStart!=std::string::npos) {
            const auto title=std::string_view(key).substr(titleStart);
            if(title=="nightmares"||title=="aflockofseagullsnightmares")return "nightmares";
            if(title=="intimacy"||title=="linvanhekintimacy")return "intimacy";
            if(title=="youcanthurrylove"||title=="philcollinsyoucanthurrylove"||
                title=="philcollinsyoucanthurryloveaudiohqhd")return "philcollinsyoucanthurrylove";
        }
        // # The original user bank has numbered WAVs. Enforce the same unlocks for those files and for filenames containing artist or track prefixes.
        for(const auto* title:{"straighttohell","babybemine","dayathinkimsexy","neversaidiloveyou","whatkindofloveisthis","justbetweenyouandme",
            "louisememorial","takeitontherun","bizarrelovetriangle","thereisalight"})
            if(key.find(title)!=std::string::npos)return title;
        return key;
    }
    static bool validHeader(const Path& path,const std::string& extension) {
        std::ifstream file(path,std::ios::binary);
        char header[12]{};
        if(!file.read(header,sizeof(header)))return false;
        if(extension==".mp3")
            return std::string_view(header,3)=="ID3"||
                (uint8_t(header[0])==0xff&&(uint8_t(header[1])&0xe0)==0xe0);
        return std::string_view(header,4)=="RIFF"&&std::string_view(header+8,4)=="WAVE";
    }
    static std::vector<Path> tracks(const Path& directory) {
        std::vector<Path> result;
        std::error_code error;
        for(std::filesystem::directory_iterator item(directory,error),end;
            !error&&item!=end;item.increment(error)) {
            std::error_code fileError;
            const auto type=item->symlink_status(fileError);
            if(fileError||!std::filesystem::is_regular_file(type))continue;
            auto extension=item->path().extension().u8string();
            std::transform(extension.begin(),extension.end(),extension.begin(),
                [](unsigned char c){return char(std::tolower(c));});
            if(extension!=".wav"&&extension!=".mp3")continue;
            const auto bytes=item->file_size(fileError);
            if(!fileError&&bytes>44&&bytes<=maximumTrackBytes&&validHeader(item->path(),extension))
                result.push_back(item->path());
        }
        std::sort(result.begin(),result.end());
        return result;
    }
    std::array<Rotation,8> rotations{};
    std::mt19937 random{uint32_t(std::chrono::steady_clock::now().time_since_epoch().count())};
    unsigned payolasCooldown=0,clashCooldown=0;
    bool active=false;
};
