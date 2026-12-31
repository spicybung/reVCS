// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "PlayerRunBank.h"
#include <filesystem>
#include <fstream>
#include <cstdint>
#include <map>
#include <string_view>
#include <cctype>

namespace VcsRageIV {
using Clips=std::map<std::string,CPlayerRunClip,std::less<>>;

struct WeaponPose {
    const Clips* clips=nullptr;
    bool rifle=false,rocket=false,knife=false;
    unsigned strike=0;
    bool oneHanded=false,longGun=false,chainsaw=false;

    unsigned transitionGroup() const {
        return rifle?1u:rocket?2u:knife?3u:oneHanded?4u:longGun?5u:chainsaw?6u:0u;
    }

    float rifleSeconds(float time,float aimHold,float fireStart,float fireEnd) const {
        constexpr float ready=12.f/60.f, recovered=20.f/60.f;
        if(time<aimHold&&aimHold>0)return ready*std::clamp(time/aimHold,0.f,1.f);
        const float start=std::max(aimHold,fireStart);
        const float progress=std::clamp((time-start)/std::max(.001f,fireEnd-start),0.f,1.f);
        return ready+(recovered-ready)*progress;
    }

    const CPlayerRunClip* find(std::string_view id) const {
        if(!clips)return nullptr;
        const auto it=clips->find(id);
        return it==clips->end()?nullptr:&it->second;
    }

    const CPlayerRunClip* crouchIdle() const {
        if(rifle)if(auto* held=find("rifle_ready"))return held;
        return find("weapon_crouch");
    }

    const CPlayerRunClip* action(bool reload,bool crouched) const {
        if(knife&&!crouched&&!reload) {
            constexpr const char* swings[]{"knife_1","knife_2","knife_3"};
            return find(swings[strike%3]);
        }
        if(!rifle)return nullptr;
        if(crouched)return find(reload?"rifle_crouchload":"rifle_crouchfire");
        return find(reload?"rifle_load":"rifle_fire");
    }

    const CPlayerRunClip* carry(size_t gait) const {
        if(gait>3)return nullptr;
        if(gait==3)gait=2;
        if(knife&&gait==0)return find("weapon_knifeidle");
        if(knife||oneHanded)return gait==2?find("run_1armed"):nullptr;
        if(chainsaw)return find(gait==0?"idle_csaw":gait==1?"walk_csaw":"run_csaw");
        if(!rocket&&!rifle&&!longGun)return nullptr;
        if(gait==0)return find(rocket?"idle_rocket":"idle_armed");
        if(gait==1)return find(rocket?"walk_rocket":"walk_armed");
        if(gait==2)return find(rocket?"run_rocket":"run_armed");
        return nullptr;
    }
};

struct Bank {
    Clips weapons;

    WeaponPose pose(std::string_view name,unsigned sequence) const {
        std::string key;
        for(unsigned char c:name)if(std::isalnum(c))key+=char(std::tolower(c));
        const bool rifle=key=="ak47"||key=="ak"||key=="m4"||key=="m16"||key=="ruger"||
            key=="assaultrifle"||key=="carbine"||key=="m4a1";
        return {&weapons,rifle,key=="rocketlauncher"||key=="rpg"||key=="rocket"||key=="rocketla",
            key=="knife"||key=="combatknife"||key=="buttknife"||key=="knifecur",sequence};
    }

    WeaponPose playerPose(std::string_view name,unsigned sequence,int nativeId,bool vcs) const {
        // # Runtime melee sequences start at one, donor clip slots start at zero.
        auto result=pose(name,sequence?sequence-1:0);
        const int id=nativeId;
        if(nativeId==11)result.chainsaw=true;
        if(nativeId<0||result.knife||result.chainsaw||result.rifle||result.rocket)return result;
        result.oneHanded=id==19||id==20||(id>=24&&id<=27);
        result.longGun=(id>=21&&id<=23)||id==30||id==31;
        result.rifle=id==28||id==29;
        result.rocket=id==32;
        return result;
    }

    CPlayerRunBank motion;
    float runDistance=3.336f;
    float sprintDistance=4.173f;

    float cycle(float sprint) const {
        return runDistance+(sprintDistance-runDistance)*sprint;
    }
};

class Reader {
    const std::vector<uint8_t>& bytes;
    size_t cursor=0;

    uint32_t word() {
        uint32_t value=0;
        for(unsigned shift=0;shift<32;shift+=8)value|=uint32_t(bytes[cursor++])<<shift;
        return value;
    }

    int sample() {
        int value=bytes[cursor]+256*bytes[cursor+1];
        cursor+=2;
        return value>=32768?value-65536:value;
    }

    std::string name() {
        std::string text;
        for(size_t i=0;i<24 && bytes[cursor+i];++i) {
            char ch=char(bytes[cursor+i]);
            text+=char(ch>='A'&&ch<='Z'?ch+32:ch);
        }
        cursor+=24;
        return text;
    }

    bool readTrack(CPlayerRunClip* clip) {
        if(bytes.size()-cursor<36)return false;
        CAnimTrack track;
        track.name=name();
        const auto type=word(),count=word(),bone=word();
        if(type!=3 && type!=4)return false;
        const size_t stride=type==4?16:10;
        if(count>(bytes.size()-cursor)/stride)return false;
        // # Keep the game's own facial, finger and auxiliary channels.
        if(!clip || !(bone<=5 || (bone>=21&&bone<=25) || (bone>=31&&bone<=35) ||
                      (bone>=41&&bone<=43) || (bone>=51&&bone<=53))) {
            cursor+=count*stride;
            return true;
        }
        if(!count || count>4096 || clip->track(bone))return false;
        track.boneId=bone;
        track.hasNativeBoneTag=true;
        track.index=unsigned(clip->tracks.size());
        track.channelFlags=bone==0&&type==4?3u:1u;
        track.keys.reserve(count);
        for(unsigned i=0;i<count;++i) {
            CAnimKey key;
            const float x=float(sample()),y=float(sample()),z=float(sample()),w=float(sample());
            const float length=std::sqrt(x*x+y*y+z*z+w*w);
            if(length<2048.f||length>6144.f)return false;
            key.qx=x/length;key.qy=y/length;key.qz=z/length;key.qw=w/length;
            key.time=float(sample())/60.f;
            if(key.time<0||key.time>15.f||(!i&&key.time!=0))return false;
            if(i) {
                const auto& prev=track.keys.back();
                if(key.time<prev.time)return false;
                if(prev.qx*x+prev.qy*y+prev.qz*z+prev.qw*w<0) {
                    key.qx=-key.qx;key.qy=-key.qy;key.qz=-key.qz;key.qw=-key.qw;
                }
            }
            if(type==4) {
                key.tx=float(sample())/1024.f;
                key.ty=float(sample())/1024.f;
                key.tz=float(sample())/1024.f;
                if(!bone&&std::abs(key.tz)>1.5f)return false;
            }
            if(i&&key.time==track.keys.back().time)track.keys.back()=key;
            else track.keys.push_back(key);
        }
        clip->duration=std::max(clip->duration,track.keys.back().time);
        clip->tracks.push_back(std::move(track));
        clip->indices[bone]=unsigned(clip->tracks.size());
        return true;
    }

    static bool finish(CPlayerRunClip& clip,float& distance) {
        for(unsigned bone:{0u,1u,2u,41u,42u,43u,51u,52u,53u})
            if(!clip.track(bone))return false;
        if(clip.duration<.15f||clip.duration>3.f)return false;
        auto& root=clip.tracks[clip.indices[0]-1];
        if(root.keys.size()<2)return false;
        const auto& first=root.keys.front();
        const auto& last=root.keys.back();
        const float travel=std::hypot(last.tx-first.tx,last.ty-first.ty);
        if(travel>=.5f&&travel<=10.f)distance=clip.stride=travel;
        for(auto& key:root.keys)key.tx=key.ty=0;
        return true;
    }

public:
    explicit Reader(const std::vector<uint8_t>& input):bytes(input){}

    bool decodeSubset(std::string_view group,Clips& requested) {
        cursor=0;
        if(bytes.size()<36||word()!=0x33504e41u||word()!=bytes.size()-8||name()!=group||
            word()!=requested.size())return false;
        for(size_t i=0;i<requested.size();++i) {
            if(bytes.size()-cursor<36)return false;
            auto found=requested.find(name());
            if(found==requested.end()||!found->second.tracks.empty())return false;
            auto& clip=found->second;
            const auto tracks=word(),dataSize=word();
            cursor+=4;
            if(!tracks||tracks>256||dataSize>bytes.size()-cursor)return false;
            const size_t start=cursor;
            for(unsigned j=0;j<tracks;++j)if(!readTrack(&clip))return false;
            if(cursor-start!=size_t(dataSize)+36*tracks||clip.duration<=0)return false;
            if(clip.track(0)&&(!finish(clip,clip.stride)||clip.stride<=0))return false;
        }
        return cursor==bytes.size();
    }

    bool decode(Bank& result,const CPlayerRunBank& fallback,std::string_view group="ped") {
        cursor=0;
        if(bytes.size()<36||word()!=0x33504e41u)return false;
        const size_t end=size_t(word())+8;
        // # IMG exports can leave zero padding up to a sector boundary.
        if(end<36||end>bytes.size()||bytes.size()-end>=2048||!std::all_of(bytes.begin()+end,bytes.end(),[](uint8_t b){return b==0;}))return false;
        if(name()!=group)return false;
        const auto count=word();
        if(count>4096)return false;
        Bank candidate;
        for(unsigned i=0;i<count;++i) {
            if(bytes.size()-cursor<36)return false;
            const auto id=name();
            const auto tracks=word(),dataSize=word();
            cursor+=4;
            if(tracks>256||dataSize>bytes.size()-cursor)return false;
            const auto start=cursor;
            auto* clip=id=="walk_player"?&candidate.motion.forwardWalk:
                       id=="gunmove_bwd"?&candidate.motion.directionalWalk[0]:
                       id=="gunmove_l"?&candidate.motion.directionalWalk[1]:
                       id=="gunmove_r"?&candidate.motion.directionalWalk[2]:
                       id=="run_left"?&candidate.motion.clips[2]:
                       id=="run_right"?&candidate.motion.clips[3]:
                       id=="run_player"?&candidate.motion.clips[0]:
                       id=="sprint_civi"?&candidate.motion.clips[4]:nullptr;
            if(group!="ped")clip=nullptr;
            const bool wanted=group=="ped"?(id=="weapon_crouch"||id=="guncrouchfwd"||id=="guncrouchbwd"||id=="idle_armed"||id=="walk_armed"||id=="run_armed"||
                id=="idle_rocket"||id=="walk_rocket"||id=="run_rocket"||id=="run_1armed"||
                id=="idle_csaw"||id=="walk_csaw"||id=="run_csaw"):
                group=="rifle"?(id=="rifle_fire"||id=="rifle_load"||id=="rifle_crouchfire"||id=="rifle_crouchload"):
                group=="knife"&&(id=="knife_1"||id=="knife_2"||id=="knife_3"||id=="weapon_knifeidle");
            if(wanted)clip=&candidate.weapons[id];
            if(clip&&!clip->tracks.empty())return false;
            for(unsigned j=0;j<tracks;++j)if(!readTrack(clip))return false;
            if(cursor-start!=size_t(dataSize)+36*tracks)return false;
        }
        if(cursor>end||end-cursor>=2048||!std::all_of(bytes.begin()+cursor,bytes.begin()+end,[](uint8_t b){return b==0;}))return false;
        if(group=="rifle") {
            const auto held=candidate.weapons.find("rifle_crouchfire");
            if(held!=candidate.weapons.end())candidate.weapons.emplace("rifle_ready",held->second);
        }
        for(auto& entry:candidate.weapons) {
            auto& clip=entry.second;
            if(!clip.track(22)||!clip.track(32)||clip.duration<=0)return false;
            if(entry.first=="weapon_crouch"||entry.first=="guncrouchfwd"||
               entry.first=="guncrouchbwd"||entry.first=="rifle_ready") {
                if(!clip.track(0)||!clip.track(1)||!clip.track(42)||!clip.track(52))return false;
                continue;
            }
            for(unsigned i=0;i<clip.indices.size();++i)
                if(i<3||i>=41)clip.indices[i]=0;
        }
        if(group!="ped") {
            if(candidate.weapons.empty())return false;
            result.weapons.merge(candidate.weapons);
            return true;
        }
        if(!finish(candidate.motion.clips[0],candidate.runDistance)||
           !finish(candidate.motion.clips[4],candidate.sprintDistance))return false;
        float distance=0;
        auto& walk=candidate.motion.forwardWalk;
        if(!finish(walk,distance)||walk.stride<=0)walk={};
        candidate.motion.rageGait=true;
        // # Align knee flexion with run_player in the supplied PED bank.
        walk.phaseOffset=.05f;
        candidate.motion.clips[4].phaseOffset=.05f;
        constexpr float stepOffsets[]={.39f,.39f,.33f};
        for(size_t i=0;i<candidate.motion.directionalWalk.size();++i) {
            auto& step=candidate.motion.directionalWalk[i];
            if(!finish(step,distance)||step.stride<=0) {step={};continue;}
            step.phaseOffset=stepOffsets[i];
            // # Keep weapon and unarmed upper bodies independent of GunMove.
            for(unsigned bone=3;bone<41;++bone)step.indices[bone]=0;
        }
        for(size_t i=0;i<fallback.clips.size();++i) {
            if(i%4==0)continue;
            auto& clip=candidate.motion.clips[i];
            if((i==2||i==3)&&finish(clip,distance)&&clip.stride>0) {
                // # Match the rising knee to run_player before blending diagonals.
                clip.phaseOffset=i==2?.38f:.90f;
            } else if((i==6||i==7)&&candidate.motion.clips[i-4].stride>0) {
                clip=candidate.motion.clips[i-4];
            } else clip=fallback.clips[i];
        }
        result=std::move(candidate);
        return true;
    }
};

inline bool readFile(const std::filesystem::path& path,const CPlayerRunBank& fallback,Bank& target,std::string_view group) {
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file)return false;
    const std::streamoff length=file.tellg();
    if(length<36||length>32*1024*1024)return false;
    std::vector<uint8_t> bytes(static_cast<size_t>(length));
    file.seekg(0);
    return file.read(reinterpret_cast<char*>(bytes.data()),length)&&Reader(bytes).decode(target,fallback,group);
}

inline bool load(const std::filesystem::path& path,const CPlayerRunBank& fallback,Bank& target) {
    if(!readFile(path,fallback,target,"ped"))return false;
    for(const char* group:{"rifle","knife"})
        readFile(path.parent_path()/(std::string(group)+".ifp"),fallback,target,group);
    return true;
}
}
