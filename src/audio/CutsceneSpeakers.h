// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/animation/CutsceneMgr.h"
#include "CutsceneCueEdits.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

namespace VcsCutsceneSpeakers {
struct Face {
    bool victor=false;
    std::array<const CAnimTrack*,3> channels{};
};

inline bool playerClip(std::string name) {
    for(char& c:name)c=char(std::tolower(static_cast<unsigned char>(c)));
    if(name=="csplr")return true;
    if(name.size()==6&&name.compare(0,5,"csplr")==0)return name[5]>='2'&&name[5]<='9';
    return name.size()==7&&name.compare(0,6,"csplr1")==0&&name[6]>='0'&&name[6]<='4';
}

struct Motion {
    double jaw=0,lips=0;
    std::array<double,2> half{};
    unsigned changes=0;

    double travel() const {return jaw+lips;}
};

inline double rotation(const CAnimKey& a,const CAnimKey& b) {
    const auto dot=[](const CAnimKey& x,const CAnimKey& y) {
        return double(x.qx)*y.qx+double(x.qy)*y.qy+double(x.qz)*y.qz+double(x.qw)*y.qw;
    };
    // # A quaternion and its negative describe the same mouth pose.
    const double norm=std::sqrt(dot(a,a)*dot(b,b));
    if(!std::isfinite(norm)||norm<1.e-6)return 0;
    return 2*std::acos(std::min(1.,std::abs(dot(a,b))/norm));
}

inline Motion measure(const Face& face,float start,float end) {
    Motion result;
    const float middle=(start+end)*.5f;
    for(const auto* channel:face.channels) {
        const auto& keys=channel->keys;
        auto key=NextAnimKey(*channel,start);
        if(key==keys.begin())++key;
        for(;key!=keys.end()&&(key-1)->time<end;++key) {
            const auto& previous=*(key-1);
            const float duration=key->time-previous.time;
            // # Long holds between expressions are not syllables.
            if(!(duration>0&&duration<=.35f))continue;
            const float from=std::max(start,previous.time),to=std::min(end,key->time);
            if(to<=from)continue;
            const double angle=rotation(previous,*key)*(to-from)/duration;
            if(angle<.001)continue;
            if(channel->boneId==8)result.jaw+=angle;
            else result.lips+=angle;
            const double first=angle*(std::clamp(middle,from,to)-from)/(to-from);
            result.half[0]+=first;
            result.half[1]+=angle-first;
            ++result.changes;
        }
    }
    return result;
}
}

inline Dialogue FindCutsceneSpeakers(const std::vector<CCutscene::Actor>& actors,
    const std::vector<CCutscene::Subtitle>& subtitles) {
    using namespace VcsCutsceneSpeakers;
    std::vector<Face> faces;
    for(const auto& actor:actors) {
        if(actor.staticBindPose||!actor.animation.usesVcsNativeSequenceIds())continue;
        Face face;
        face.victor=playerClip(actor.clipName);
        // # Native VCS jawajnt, l_lipupajnt and r_lipupajnt from the actor's own ANIM clip.
        for(const auto& track:actor.animation.tracks()) {
            if(!(track.channelFlags&1u)||track.keys.size()<2)continue;
            if(track.boneId==8)face.channels[0]=&track;
            if(track.boneId==50)face.channels[1]=&track;
            if(track.boneId==60)face.channels[2]=&track;
        }
        if(face.channels[0]&&face.channels[1]&&face.channels[2])faces.push_back(face);
    }
    if(faces.empty())return {};
    struct Candidate {
        uint32_t start,end;
        std::string_view key;
    };
    std::vector<Candidate> ordered;
    Dialogue spoken;
    for(const auto& cue:subtitles)
        if(cue.end>cue.start)ordered.push_back({cue.start,cue.end,cue.key});
    std::sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& b){return a.start<b.start;});
    std::vector<Motion> motion(faces.size());
    uint32_t previousEnd=0;
    for(size_t i=0;i<ordered.size();++i) {
        const auto& source=ordered[i];
        CDialogueCue cue{source.start,source.end,false};
        const bool overlap=cue.start<previousEnd||(i+1<ordered.size()&&cue.end>ordered[i+1].start);
        previousEnd=std::max(previousEnd,cue.end);
        if(overlap)continue;
        if(appendEditedCue(source.key,source.start,source.end,spoken))continue;
        size_t leader=0;
        for(size_t f=0;f<faces.size();++f) {
            motion[f]=measure(faces[f],cue.start*.001f,cue.end*.001f);
            if(motion[f].travel()>motion[leader].travel())leader=f;
        }
        const auto& voice=motion[leader];
        if(voice.changes<10||voice.travel()<.4||voice.jaw<.01||voice.lips<.2)continue;
        // # Leave shared or ambiguous lines dry, including turns within one subtitle.
        bool clear=true;
        for(size_t f=0;f<faces.size();++f) {
            if(f==leader)continue;
            if(voice.travel()<=1.8*motion[f].travel())clear=false;
            for(size_t h=0;h<2;++h)
                if(motion[f].half[h]>.4&&motion[f].half[h]>1.8*voice.half[h])clear=false;
        }
        if(!clear)continue;
        cue.victor=faces[leader].victor;
        spoken.push_back(cue);
    }
    return spoken;
}

inline Dialogue FindCutsceneSpeakers(const CCutscene& scene) {
    return FindCutsceneSpeakers(scene.actors(),scene.subtitles());
}
