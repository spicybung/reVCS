// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/control/CutsceneShot.h"
#include "src/debug/FrameTrace.h"
#include "CutsceneMgr.h"
#include "src/modelinfo/CutsceneDat.h"
#include "MobileAnim.h"
#include "src/control/RunningScript.h"
#include "src/frontend/IntroActorPolicy.h"
#include "src/control/CutsceneRigidProp.h"
#include <cmath>
#include <cstring>
#include <sstream>

namespace {
std::string cutsceneLower(std::string value) {
    for(char& character:value)character=char(std::tolower(static_cast<unsigned char>(character)));
    return value;
}
std::string cutsceneTrim(const std::string& value) {
    const auto first=value.find_first_not_of(" \t\r\n");
    if(first==std::string::npos)return {};
    return value.substr(first,value.find_last_not_of(" \t\r\n")-first+1);
}
}

void CCutscene::clear() {
    loaded=false;nativePsp=false;pspCameraSpline=false;duration=0;actorVerticalOffset=0;offset={};actorRows.clear();subtitleRows.clear();cameraShotMarkers.clear();
    for(auto& spline:splines)spline.clear();
}

// # .CUT - Models & timing
bool CCutscene::loadDefinition(const std::vector<uint8_t>& bytes,std::vector<std::string>& models,
    std::vector<std::string>& clips,std::vector<int>& declarationTypes,
    std::vector<bool>& rootMotion,std::string& error) {
    if(bytes.empty()||bytes.size()>4u*1024u*1024u) {
        error="Cutscene definition length is invalid.";
        return false;
    }
    std::string text;
    if(bytes.size()>=32&&std::memcmp(bytes.data(),"tuc",3)==0) {
        uint32_t size=0;
        std::memcpy(&size,bytes.data()+8,4);
        if(size<32||size>bytes.size()||size>1024u*1024u) {
            error="Cutscene native CUT header length is invalid.";
            return false;
        }
        text.assign(reinterpret_cast<const char*>(bytes.data()+32),size-32);
    } else {
        text.assign(reinterpret_cast<const char*>(bytes.data()),bytes.size());
    }
    const auto terminator=text.find('\0');if(terminator!=std::string::npos)text.resize(terminator);
    std::istringstream lines(text);
    std::string line,section;
    std::map<std::string,bool> motion;
    bool hasOffset=false;
    while(std::getline(lines,line)) {
        line=cutsceneTrim(line);
        if(line.empty())continue;
        const auto lower=cutsceneLower(line);
        if(lower=="end") {section.clear();continue;}
        if(section.empty()) {section=lower;continue;}
        if(section=="info") {
            std::istringstream fields(line);std::string key;fields>>key;
            if(cutsceneLower(key)=="offset") {
                if(!(fields>>offset.x>>offset.y>>offset.z)||!std::isfinite(offset.x)||
                    !std::isfinite(offset.y)||!std::isfinite(offset.z)) {error="Cutscene offset is invalid.";return false;}
                hasOffset=true;
            }
        } else if(section=="model") {
            std::replace(line.begin(),line.end(),',',' ');
            std::istringstream fields(line);int type=0;std::string model,clip;
            if(!(fields>>type>>model>>clip)||models.size()>=128||model.size()>64||clip.size()>64) {
                error="Cutscene model declaration is invalid.";return false;
            }
            models.push_back(model);clips.push_back(clip);declarationTypes.push_back(type);
        } else if(section=="text") {
            std::istringstream fields(line);Subtitle subtitle;
            int64_t start=0,endOrDuration=0;
            if(!(fields>>start>>endOrDuration>>subtitle.key)||start<0||endOrDuration<0||
                start>3600000||endOrDuration>3600000||subtitle.key.size()>64||
                subtitleRows.size()>=4096) {error="Cutscene subtitle timing is invalid.";return false;}
            const int64_t end=endOrDuration;
            if(end<start||end>3600000) {error="Cutscene subtitle timing is invalid.";return false;}
            subtitle.start=uint32_t(start);subtitle.end=uint32_t(end);
            std::getline(fields,subtitle.text);subtitle.text=cutsceneTrim(subtitle.text);
            const auto opening=subtitle.text.find('{'),closing=subtitle.text.find_last_of('}');
            if(opening!=std::string::npos&&closing>opening)subtitle.text=subtitle.text.substr(opening+1,closing-opening-1);
            const auto voice=subtitle.text.find(']');
            const auto voiceStart=subtitle.text.find(':');
            if(voice!=std::string::npos&&voiceStart<voice) {
                subtitle.audioStream=cutsceneTrim(subtitle.text.substr(voiceStart+1,voice-voiceStart-1));
                subtitle.text.erase(0,voice+1);
            }
            subtitle.text=cutsceneTrim(subtitle.text);subtitleRows.push_back(std::move(subtitle));
        } else if(section=="motion") {
            const auto colon=line.find(':');
            if(colon!=std::string::npos) {
                const auto comma=line.find(',',colon);
                if(comma!=std::string::npos)motion[cutsceneLower(line.substr(0,colon))]=cutsceneTrim(line.substr(comma+1))=="1";
            }
        }
    }
    if(!hasOffset||models.empty()) {error="Cutscene has no valid origin or actor declarations.";return false;}
    for(const auto& clip:clips)rootMotion.push_back(motion[cutsceneLower(clip)]);
    return true;
}

// # .CAM - Camera shots
bool CCutscene::loadCamera(const std::vector<uint8_t>& bytes,std::string& error) {
    if(bytes.empty()) {error="Native cutscene has no camera resource.";return false;}
    if(bytes.size()<48||std::memcmp(bytes.data(),"MAC",3)!=0) {
        std::array<std::vector<CCutsceneDatKey>,4> decoded;
        if(!DecodeCutsceneDat(bytes,decoded,error))return false;
        pspCameraSpline=false;
        duration=0;
        for(size_t index=0;index<4;++index) {
            splines[index].clear();
            for(const auto& source:decoded[index]) {
                SplineKey key;
                key.time=source.time;
                key.value=source.value;
                key.incoming=source.incoming;
                key.outgoing=source.outgoing;
                splines[index].push_back(key);
            }
            duration=std::max(duration,splines[index].back().time);
        }
        if(duration<=0) {error="Native cutscene DAT has no timed camera movement.";return false;}
        error.clear();
        return true;
    }
    const auto word=[&](size_t index) {uint32_t value=0;std::memcpy(&value,bytes.data()+index,4);return value;};
    const auto real=[&](size_t index) {float value=0;std::memcpy(&value,bytes.data()+index,4);return value;};
    const uint32_t size=word(8);
    if(size>bytes.size()||size<48) {error="Cutscene camera resource is truncated.";return false;}
    for(size_t spline=0;spline<4;++spline) {
        const uint32_t start=word(32+spline*4);
        if(start<48||start>size-4) {error="Cutscene spline pointer is outside its resource.";return false;}
        const float countValue=real(start);
        if(!std::isfinite(countValue)||countValue<1||countValue>4096||std::floor(countValue)!=countValue) {
            error="Cutscene spline key count is invalid.";return false;
        }
        const size_t count=size_t(countValue),dimensions=spline<2?1:3,stride=4*(1+dimensions*3);
        if(count>(size-start-4)/stride) {error="Cutscene spline keys exceed their resource.";return false;}
        for(size_t index=0;index<count;++index) {
            const size_t position=size_t(start)+4+index*stride;
            SplineKey key;key.time=real(position);
            if(!std::isfinite(key.time)||key.time<0||key.time>3600||
                (!splines[spline].empty()&&key.time<splines[spline].back().time)) {
                error="Cutscene spline key times are invalid.";return false;
            }
            const size_t valueOffset=pspCameraSpline?0:dimensions;
            const size_t incomingOffset=pspCameraSpline?dimensions:0;
            for(size_t axis=0;axis<dimensions;++axis) {
                key.value[axis]=real(position+4+(valueOffset+axis)*4);
                key.incoming[axis]=real(position+4+(incomingOffset+axis)*4);
                key.outgoing[axis]=real(position+4+(dimensions*2+axis)*4);
                if(!std::isfinite(key.incoming[axis])||!std::isfinite(key.value[axis])||!std::isfinite(key.outgoing[axis])) {
                    error="Cutscene spline contains a non-finite control point.";return false;
                }
            }
            splines[spline].push_back(key);
        }
        duration=std::max(duration,splines[spline].back().time);
    }
    if(pspCameraSpline)duration=splines[2].back().time;
    return duration>0;
}

// # PSP - Camera splines
std::array<float,3> CCutscene::samplePspCameraSpline(size_t spline,float seconds) const {
    const auto& keys=splines[spline];
    if(keys.empty())return {};
    if(keys.size()==1||!std::isfinite(seconds))return keys.front().value;
    if(seconds>=keys.back().time)return keys.back().value;
    const uint32_t time=uint32_t(std::max(0.0f,seconds)*1000.0f);
    // # CCam::Process_FlyBy (PSP 0x19ED38) advances each marker in integer milliseconds.
    const float startTime=keys.front().time;
    auto right=std::upper_bound(keys.begin()+1,keys.end(),float(time),
        [startTime](float elapsed,const SplineKey& key){return elapsed<(key.time-startTime)*1000.0f;});
    if(right==keys.end())return keys.back().value;
    // # Both native samplers bypass cut intervals whose truncated duration is <=75 ms.
    uint32_t span=PspCameraMarkerSpan((right-1)->time,right->time);
    while(PspCameraSkipsMarker(span,right+1!=keys.end())) {
        ++right;
        span=PspCameraMarkerSpan((right-1)->time,right->time);
    }
    const auto& left=*(right-1);
    const float t=span?std::clamp((float(time)-float(uint32_t(left.time*1000.0f)))/float(span),
        0.0f,1.0f):1.0f;
    const float u=1.0f-t;
    // # PSP 0x197718 compares all three outgoing coordinates before choosing linear motion.
    const bool linear=left.outgoing==left.value;
    std::array<float,3> result{};
    for(size_t axis=0;axis<(spline<2?1u:3u);++axis) {
        if(linear)result[axis]=left.value[axis]+(right->value[axis]-left.value[axis])*t;
        else result[axis]=u*u*u*left.value[axis]+3.0f*t*u*u*left.outgoing[axis]+
            3.0f*t*t*u*right->incoming[axis]+t*t*t*right->value[axis];
    }
    return result;
}

std::array<float,3> CCutscene::sampleSpline(size_t spline,float seconds) const {
    if(pspCameraSpline)return samplePspCameraSpline(spline,seconds);
    const auto& keys=splines[spline];
    if(keys.empty())return {};
    if(seconds<keys.front().time)return keys.front().value;
    const auto next=std::upper_bound(keys.begin(),keys.end(),seconds,[](float time,const auto& key){return time<key.time;});
    if(next==keys.end())return keys.back().value;
    const auto& first=*(next-1);const auto& last=*next;
    const float span=last.time-first.time;
    const float t=span>0?std::clamp((seconds-first.time)/span,0.0f,1.0f):1.0f,u=1.0f-t;
    std::array<float,3> result{};
    for(size_t axis=0;axis<3;++axis) {
        const float outgoing=first.outgoing[axis],incoming=last.incoming[axis];
        if(CameraSnapsAxis(span,outgoing,incoming))
            result[axis]=seconds>first.time?last.value[axis]:first.value[axis];
        else if(std::abs(outgoing-first.value[axis])<0.0001f)
            result[axis]=u*first.value[axis]+t*last.value[axis];
        else
            result[axis]=u*u*u*first.value[axis]+3*u*u*t*outgoing+
                3*u*t*t*incoming+t*t*t*last.value[axis];
    }
    return result;
}

CCutsceneCamera CCutscene::cameraAt(float seconds) const {
    CCutsceneCamera camera;
    const auto eye=sampleSpline(2,seconds),target=sampleSpline(3,seconds);
    camera.eye={offset.x+eye[0],offset.y+eye[1],offset.z+eye[2]};
    camera.target={offset.x+target[0],offset.y+target[1],offset.z+target[2]};
    camera.fieldOfView=std::clamp(sampleSpline(0,seconds)[0],1.0f,179.0f);
    camera.roll=sampleSpline(1,seconds)[0];return camera;
}

uint32_t CCutscene::cameraShotAt(float seconds) const {
    return CameraShotAt(cameraShotMarkers,pspCameraSpline,seconds);
}

// # The camera takes seconds. The subtitle times here are in milliseconds.
const CCutscene::Subtitle* CCutscene::subtitleAt(uint32_t milliseconds) const {
    for(const auto& subtitle:subtitleRows)if(milliseconds>=subtitle.start&&milliseconds<subtitle.end)return &subtitle;
    return nullptr;
}

std::string CCutscene::audioStreamName() const {
    std::string result;
    for(const auto& subtitle:subtitleRows) {
        if(subtitle.audioStream.empty())continue;
        if(result.empty())result=subtitle.audioStream;
        else if(cutsceneLower(result)!=cutsceneLower(subtitle.audioStream))return {};
    }
    return result;
}

bool CCutscene::load(const CMocapArchive& mocap,const CDtzArchive& archive,
    const std::string& name,std::string& error) {
    clear();
    CCutscene candidate;
    candidate.nativePsp=archive.isPsp();
    // # Lift cutscene actors by one metre. Leave the camera at the CUT offset.
    candidate.actorVerticalOffset=CutsceneActorOriginLift(archive.gameVariant(),archive.isPsp());
    std::vector<uint8_t> definition,camera,animationBytes;
    const bool nativeScene=mocap.contains(name+".CUT")&&
        mocap.contains(name+".CAM")&&mocap.contains(name+".ANIM");
    const bool classicScene=mocap.contains(name+".CUT")&&
        mocap.contains(name+".DAT")&&mocap.contains(name+".IFP");
    const bool useNative=nativeScene&&
        (archive.gameVariant()==eDtzGameVariant::Vcs||!classicScene);
    if(!nativeScene&&!classicScene) {
        error="Native cutscene '"+name+"' has no complete CUT/CAM/ANIM or CUT/DAT/IFP resource set.";
        return false;
    }
    candidate.pspCameraSpline=useNative&&archive.gameVariant()==eDtzGameVariant::Vcs&&archive.isPsp();
    const std::string cameraExtension=useNative?".CAM":".DAT";
    const std::string animationExtension=useNative?".ANIM":".IFP";
    if(!mocap.extract(name+".CUT",definition,error)||
        !mocap.extract(name+cameraExtension,camera,error)||
        !mocap.extract(name+animationExtension,animationBytes,error))return false;
    std::vector<std::string> models,clips;std::vector<bool> rootMotion;
    std::vector<int> declarationTypes;
    if(!candidate.loadDefinition(definition,models,clips,declarationTypes,rootMotion,
        error)||!candidate.loadCamera(camera,error))return false;
    std::vector<size_t> entries;
    std::vector<uint32_t> ids(models.size(),UINT32_MAX);
    if(candidate.nativePsp) {
        entries.assign(models.size(),SIZE_MAX);
        for(size_t i=0;i<models.size();++i) {
            uint32_t id=UINT32_MAX;
            std::string resolvedName;
            if(archive.findModelIdByName(CutsceneTrackName(models[i]),id)&&
                archive.findModelDirEntryByModelId(id,entries[i],resolvedName))ids[i]=id;
        }
    }
    std::vector<CGameModel> assets;
    if(!revcsLoadModels(archive,models,assets,error,entries))return false;
    CAnimFile bank;
    candidate.cameraShotMarkers=BuildCameraShotMarkers(candidate.splines,candidate.pspCameraSpline);
    const std::wstring animationPath=std::wstring(name.begin(),name.end())+
        std::wstring(animationExtension.begin(),animationExtension.end());
    const bool loadedBank=useNative
        ? bank.loadNativeBank(animationBytes,animationPath,true,error)
            : bank.loadFromMemory(animationBytes,animationPath,error);
    if(!loadedBank||bank.clips().empty())return false;
    for(size_t index=0;index<models.size();++index) {
        const auto clip=std::find_if(bank.clips().begin(),bank.clips().end(),[&](const auto& value) {
            return cutsceneLower(value.name)==cutsceneLower(clips[index]);
        });
        if(clip==bank.clips().end()) {error="Cutscene actor has no matching animation clip: "+clips[index];return false;}
        Actor actor;actor.asset=std::move(assets[index]);actor.animation=bank;actor.clipName=clip->name;
        actor.rootMotion=rootMotion[index];
        actor.authoredDeclarationType=declarationTypes[index];
        actor.nativeModelId=ids[index];
        if(actor.nativeModelId!=UINT32_MAX)actor.modelInfoType=archive.nativeModelInfoType(actor.nativeModelId);
        if(!actor.animation.setActiveClipIndex(clip->index)||!actor.animation.hasDecodedMotion()) {
            error="Cutscene actor animation did not decode: "+clips[index];return false;
        }
        actor.posed=actor.asset.model.previewPoints();candidate.actorRows.push_back(std::move(actor));
    }
    candidate.loaded=true;
    if(!candidate.sample(0,error))return false;
    *this=std::move(candidate);error.clear();return true;
}

static bool CutsceneNativePlayerName(const std::string& name,bool vcs) {
    auto base=name.substr(name.find_last_of("/\\")+1);
    const auto dot=base.find_last_of('.');
    if(dot!=std::string::npos)base.resize(dot);
    base=cutsceneLower(base);

    const auto wardrobe=[&](const std::string& prefix,unsigned last) {
        if(base.compare(0,prefix.size(),prefix)!=0)return false;
        const auto tail=base.substr(prefix.size());
        if(tail.empty())return true;
        if(tail.size()>2||tail.front()=='0')return false;
        unsigned id=0;
        for(char c:tail) {if(c<'0'||c>'9')return false;id=id*10+unsigned(c-'0');}
        return id>=2&&id<=last;
    };
    return wardrobe("csplr",14);
}

void CCutscene::applyPlayerAppearance(const CGameModel* replacement,bool vcs) {
    for(auto& actor:actorRows) {
        const auto restore=[&] {
            if(actor.originalPlayerVisual) {
                actor.asset=std::move(*actor.originalPlayerVisual);actor.originalPlayerVisual.reset();
            }
        };
        if(!replacement||actor.staticBindPose||actor.clipName.empty()||
            !CutsceneNativePlayerName(actor.asset.name,vcs)) {
            restore();actor.replacementTestedClip.clear();continue;
        }
        if(actor.replacementTestedClip==actor.clipName)continue;
        restore();actor.replacementTestedClip=actor.clipName;
        const auto& model=replacement->model;
        std::vector<CModelPoint> points,bones;std::string error;
        if(!SampleCutsceneModelAnimation(model,actor.animation,0,model.previewPoints(),
                points,bones,error,nullptr,false,false)||points.empty())continue;
        actor.originalPlayerVisual.emplace(std::move(actor.asset));
        actor.asset=*replacement;
        actor.asset.name=actor.originalPlayerVisual->name;
    }
}

bool CCutscene::sample(float seconds,std::string& error) {
    if(!loaded||!std::isfinite(seconds)) {error="Cutscene is not loaded or its sample time is invalid.";return false;}
    for(auto& actor:actorRows) {
        std::vector<CModelPoint> bones;
        const float time=std::clamp(seconds,0.0f,std::max(0.0f,actor.animation.durationSeconds()-.001f));
        const CAnimFile staticAnimation;
        const auto sampleActor=[&] {
            return SampleCutsceneModelAnimation(actor.asset.model,
                actor.staticBindPose?staticAnimation:actor.animation,time,
                actor.asset.model.previewPoints(),actor.posed,bones,error,&actor.frames,actor.staticBindPose,false);
        };
        bool sampled=sampleActor();
        if(!sampled&&actor.originalPlayerVisual) {
            // # A replacement must not stop the original mission or camera.
            actor.asset=std::move(*actor.originalPlayerVisual);
            actor.originalPlayerVisual.reset();
            sampled=sampleActor();
        }
        if(!sampled) {
            const auto& skin=actor.asset.model.previewSkinWeights();
            const bool skinned=std::any_of(skin.begin(),skin.end(),[](const auto& vertex) {
                return vertex.valid&&vertex.influenceCount>0;
            });
            if(CutsceneRigidPropMayHoldBindPose(error,skinned,
                actor.asset.model.armatureBones().size(),actor.asset.name)) {
                const auto name=CutsceneTrackName(actor.asset.name);
                const auto* track=nativePsp?
                    FindNamedPspCutscenePropTrack(actor.animation.tracks(),name):
                    FindRigidPropTrack(actor.animation.tracks(),name);
                if(nativePsp&&!PspCutscenePropAllowsFallback(
                    actor.modelInfoType,actor.asset.model.modelKind())) {
                    error=actor.asset.name+": "+error;return false;
                }
                if(!track||!SampleAuthoredRigidCutsceneProp(*track,time,
                    actor.asset.model.previewPoints(),actor.posed,actor.rootMotion)) {
                    if(nativePsp&&true) {
                        error=actor.asset.name+": "+error;return false;
                    }
                    actor.posed=actor.asset.model.previewPoints();
                }
                error.clear();
            } else {
                error=actor.asset.name+": "+error;return false;
            }
        }
        for(auto& point:actor.posed)point.z+=actorVerticalOffset;
        actor.entityMatrix={1,0,0,0,0,1,0,0,0,0,1,0,0,0,actorVerticalOffset,1};
        if(!actor.staticBindPose&&!actor.animation.tracks().empty()) {
            const auto& root=actor.animation.tracks().front();
            if((root.channelFlags&2u)&&!root.keys.empty()) {
                const auto key=SampleRigidTrack(root,time);
                actor.entityMatrix[12]=key.tx;actor.entityMatrix[13]=key.ty;actor.entityMatrix[14]+=key.tz;
            }
        }
        for(auto& frame:actor.frames)frame.matrix[14]+=actorVerticalOffset;
    }
    error.clear();return true;
}

bool CCutscene::replaceEditorAnimationBank(const CAnimFile& decoded,
    float seconds,std::string& error) {
    if(!loaded||!std::isfinite(seconds)) {error="Open a cutscene before replacing its animation bank.";return false;}
    struct Change {size_t actor;CAnimFile animation;};
    std::vector<Change> changes;
    changes.reserve(actorRows.size());
    for(size_t index=0;index<actorRows.size();++index) {
        const auto& actor=actorRows[index];
        if(actor.staticBindPose)continue;
        const auto wanted=cutsceneLower(actor.clipName);
        const auto match=std::find_if(decoded.clips().begin(),decoded.clips().end(),
            [&](const auto& row){return cutsceneLower(row.name)==wanted;});
        if(match==decoded.clips().end()) {
            error="The animation bank is missing the '"+actor.clipName+"' clip.";return false;
        }
        CAnimFile candidate=decoded;
        if(!candidate.setActiveClipIndex(match->index)||!candidate.hasDecodedMotion()) {
            error="The animation bank could not decode the '"+actor.clipName+"' clip.";return false;
        }
        changes.push_back({index,std::move(candidate)});
    }
    // # Only publish after every animated actor has a matching readable clip.
    for(auto& change:changes)std::swap(actorRows[change.actor].animation,change.animation);
    if(sample(seconds,error))return true;
    for(auto& change:changes)std::swap(actorRows[change.actor].animation,change.animation);
    std::string recovery;sample(seconds,recovery);
    return false;
}

bool CCutscene::replaceEditorActorAnimation(size_t index,const CAnimFile& decoded,
    const std::string& clip,float seconds,std::string& error) {
    if(!loaded||index>=actorRows.size()) {error="Select a cutscene actor first.";return false;}
    auto& actor=actorRows[index];
    const std::string wanted=cutsceneLower(clip.empty()?actor.clipName:clip);
    CAnimFile candidate=decoded;
    const auto selected=std::find_if(candidate.clips().begin(),candidate.clips().end(),
        [&](const auto& row){return cutsceneLower(row.name)==wanted;});
    if(selected==candidate.clips().end()||
        !candidate.setActiveClipIndex(selected->index)||!candidate.hasDecodedMotion()) {
        error="The animation file has no readable '"+wanted+"' clip.";return false;
    }
    const std::string originalName=actor.clipName;
    const std::string newName=selected->name;
    auto previous=std::move(actor.animation);
    actor.animation=std::move(candidate);
    actor.clipName=newName;
    if(!sample(seconds,error)) {
        actor.animation=std::move(previous);
        actor.clipName=originalName;
        std::string recovery;sample(seconds,recovery);
        return false;
    }
    return true;
}

bool CCutscene::actorAttachmentMatrix(int32_t handle,int32_t bone,const std::string& component,
    std::array<float,16>& matrix) const {
    const auto actor=std::find_if(actorRows.begin(),actorRows.end(),
        [&](const auto& item){return item.scriptHandle==handle;});
    if(actor==actorRows.end())return false;
    if(bone<0&&component.empty()) {matrix=actor->entityMatrix;return true;}
    const auto frame=std::find_if(actor->frames.begin(),actor->frames.end(),[&](const auto& item) {
        return bone>=0?item.boneId==uint32_t(bone):cutsceneLower(item.name)==cutsceneLower(component);
    });
    if(frame==actor->frames.end())return false;
    matrix=frame->matrix;return true;
}

namespace {
std::array<float,16> cutsceneMultiply(const std::array<float,16>& first,const std::array<float,16>& second) {
    std::array<float,16> result{};
    for(size_t column=0;column<4;++column)for(size_t row=0;row<4;++row)
        for(size_t axis=0;axis<4;++axis)result[column*4+row]+=first[axis*4+row]*second[column*4+axis];
    return result;
}
}
bool CCutscene::applyAttachments(const CScriptWorld& world,std::string& error) {
    const std::array<float,3> offset{world.cutscene.offsetX,world.cutscene.offsetY,world.cutscene.offsetZ};
    const std::array<float,16> sceneMatrix{1,0,0,0,0,1,0,0,0,0,1,0,offset[0],offset[1],offset[2],1};
        for(auto& actor:actorRows)actor.entityMatrix=cutsceneMultiply(sceneMatrix,actor.entityMatrix);
        return true;
}

void CCutsceneMgr::clear() {
    loadedScene.clear();loadSeen=startSeen=clearSeen=0;
    completionFadeStarted=false;
    completionFadeRevision=skipFadeRevision=0;
    skipTransition={};skipCameraValid=false;
}

void CCutsceneMgr::discard(CScriptWorld& world) {
    clear();
    auto& state=world.cutscene;
    state.playing=state.loaded=state.finished=false;
    state.actors.clear();
    state.subtitleKey.clear();state.subtitleText.clear();
    ++state.clearRequest;
    loadSeen=state.loadRequest;
    startSeen=state.startRequest;
    clearSeen=state.clearRequest;
}

bool CCutsceneMgr::advanceSkip(CScriptWorld& world) {
    if(!skipTransition.active)return false;
    auto& state=world.cutscene;
    // # VCS 0x428980, 0x428998
    if(skipCameraValid&&!loadedScene.ready()) {
        auto& camera=world.camera;
        camera.x=skipCamera.eye.x;camera.y=skipCamera.eye.y;camera.z=skipCamera.eye.z;
        camera.targetX=skipCamera.target.x;camera.targetY=skipCamera.target.y;camera.targetZ=skipCamera.target.z;
        camera.upX=skipCameraUp[0];camera.upY=skipCameraUp[1];camera.upZ=skipCameraUp[2];
        camera.fieldOfView=skipCamera.fieldOfView;camera.roll=skipCamera.roll;
        camera.active=camera.positionSet=camera.targetSet=camera.cutsceneOwned=true;
        camera.restoreRequested=false;camera.transitioning=false;
    }
    const float alpha=skipTransition.alphaAt(world.gameMilliseconds);
    const bool ownsFade=world.screenFadeRevision==skipFadeRevision;
    if(ownsFade) {
        world.fadeAlpha=std::max(world.fadeAlpha,alpha);
        world.fadeTargetAlpha=1;world.fadeDirection=0;
    }
    if(skipTransition.durationMilliseconds&&
        uint32_t(world.gameMilliseconds-skipTransition.startedAt)<=skipTransition.durationMilliseconds)return true;
    skipTransition.active=false;
    if(ownsFade) {world.fadeAlpha=1;world.fadeDuration=0;world.fading=false;}
    if(loadedScene.ready())state.elapsedMilliseconds=uint32_t(std::ceil(loadedScene.durationSeconds()*1000));
    state.playing=false;state.finished=true;
    state.subtitleKey.clear();state.subtitleText.clear();
    world.restorePlayerAfterCutscene();
    return true;
}

bool CCutsceneMgr::update(uint32_t elapsedMilliseconds,const CMocapArchive& mocap,
    const CDtzArchive& archive,CScriptWorld& world,std::string& error,bool sampleActors,
    const CGameModel* playerReplacement) {
    CFrameTraceScope timer(VcsSubsystem(eSubsystem::Cutscene));
    auto& state=world.cutscene;
    if(state.clearRequest!=clearSeen) {
        clearSeen=state.clearRequest;loadedScene.clear();
        skipTransition={};skipCameraValid=false;
        completionFadeStarted=false;
        state.subtitleKey.clear();state.subtitleText.clear();
        if(world.camera.cutsceneOwned) {
            world.camera.active=false;world.camera.restoreRequested=true;
            world.camera.fieldOfView=70;world.camera.roll=0;world.camera.cutsceneOwned=false;
        }
    }
    if(skipTransition.active&&!loadedScene.ready()) {advanceSkip(world);error.clear();return true;}
    if(skipTransition.active) {state.playing=true;state.finished=false;}
    const auto failed=[&]() {
        ReleaseFailedMissionPresentation(world);
        clear();
        loadSeen=state.loadRequest;startSeen=state.startRequest;clearSeen=state.clearRequest;
        return false;
    };
    if(!skipTransition.active&&state.loadRequest!=loadSeen) {
        loadSeen=state.loadRequest;state.loaded=false;
        completionFadeStarted=false;
        world.cutsceneSkipped=false;
        if(!loadedScene.load(mocap,archive,state.name,error))return failed();
        if(!state.offsetSet) {
            state.offsetX=loadedScene.origin().x;state.offsetY=loadedScene.origin().y;state.offsetZ=loadedScene.origin().z;
            state.offsetSet=true;
        }
        state.loaded=true;
    }
    if(!skipTransition.active&&state.startRequest!=startSeen) {
        startSeen=state.startRequest;
        if(!loadedScene.ready()||!state.loaded) {error="Requested cutscene has no decoded actor and camera resources.";return failed();}
        completionFadeStarted=false;
        state.elapsedMilliseconds=0;state.finished=false;state.playing=true;
    }
    if(loadedScene.ready())loadedScene.applyPlayerAppearance(playerReplacement,archive.gameVariant()==eDtzGameVariant::Vcs);
    if(!state.playing||!loadedScene.ready()) {
        state.subtitleKey.clear();state.subtitleText.clear();
        return true;
    }
    const uint32_t duration=uint32_t(std::ceil(loadedScene.durationSeconds()*1000.0f));
    state.elapsedMilliseconds=uint32_t(std::min(uint64_t(duration),uint64_t(state.elapsedMilliseconds)+elapsedMilliseconds));
    const float seconds=float(state.elapsedMilliseconds)/1000.0f;
    if(sampleActors&&(!loadedScene.sample(seconds,error)||!loadedScene.applyAttachments(world,error)))return failed();
    const auto camera=loadedScene.cameraAt(seconds);
    auto& target=world.camera;
    const float dx=state.offsetX-loadedScene.origin().x,dy=state.offsetY-loadedScene.origin().y,dz=state.offsetZ-loadedScene.origin().z;
    target.x=camera.eye.x+dx;target.y=camera.eye.y+dy;target.z=camera.eye.z+dz;
    target.targetX=camera.target.x+dx;target.targetY=camera.target.y+dy;target.targetZ=camera.target.z+dz;
    target.active=target.positionSet=target.targetSet=true;target.cutsceneOwned=true;target.restoreRequested=false;
    target.upX=target.upY=target.upZ=0;target.fieldOfView=camera.fieldOfView;target.roll=camera.roll;
    const auto* subtitle=loadedScene.subtitleAt(state.elapsedMilliseconds);
    state.subtitleKey=subtitle?subtitle->key:std::string{};
    state.subtitleText=subtitle?subtitle->text:std::string{};
    // Native 0x4285EC advances cinematic time before checking the skip timer.
    // Continue the authored camera and actor motion throughout the outward fade.
    if(skipTransition.active) {advanceSkip(world);error.clear();return true;}
    if(!state.loop&&!completionFadeStarted) {
        const auto name=cutsceneLower(state.name);
        const bool vcs=archive.gameVariant()==eDtzGameVariant::Vcs;
        const uint32_t lead=name=="renic4"?1400u:name=="mara2"?5000u:1000u;

        if(name!="finale"&&uint64_t(state.elapsedMilliseconds)+lead>duration) {
            completionFadeStarted=true;
            completionFadeRevision=VcsBeginScreenFade(world,1000,false);
        }
    }
    if(state.elapsedMilliseconds>=duration&&!state.loop) {
        if(completionFadeStarted&&world.screenFadeRevision==completionFadeRevision) {
            world.fadeAlpha=world.fadeStartAlpha=world.fadeTargetAlpha=1;
            world.fadeDuration=0;world.fading=false;
        }
        state.playing=false;state.finished=true;
        state.subtitleKey.clear();state.subtitleText.clear();
    }
    else if(state.elapsedMilliseconds>=duration)state.elapsedMilliseconds=0;
    error.clear();return true;
}

bool CCutsceneMgr::actorAttachmentMatrix(const CDtzArchive& archive,
    CScriptWorld& world,int32_t handle,int32_t bone,const std::string& component,
    std::array<float,16>& matrix) {
    if(!loadedScene.ready()||std::none_of(world.cutscene.actors.begin(),world.cutscene.actors.end(),
        [&](const auto& actor){return actor.handle==handle;}))return false;
    std::string error;
    if(!loadedScene.sample(float(world.cutscene.elapsedMilliseconds)*0.001f,error)||
        !loadedScene.applyAttachments(world,error))return false;
    return loadedScene.actorAttachmentMatrix(handle,bone,component,matrix);
}

void CCutsceneMgr::skip(CScriptWorld& world,uint32_t fadeMilliseconds) {
    auto& state=world.cutscene;
    if(skipTransition.active||!state.playing)return;
    world.cutsceneSkipped=true;
    skipTransition.begin(world.gameMilliseconds,world.fadeAlpha,fadeMilliseconds);
    skipCamera={};skipCameraValid=world.camera.active&&world.camera.positionSet&&world.camera.targetSet;
    if(skipCameraValid) {
        skipCamera.eye={world.camera.x,world.camera.y,world.camera.z};
        skipCamera.target={world.camera.targetX,world.camera.targetY,world.camera.targetZ};
        skipCamera.fieldOfView=world.camera.fieldOfView;skipCamera.roll=world.camera.roll;
        skipCameraUp={world.camera.upX,world.camera.upY,world.camera.upZ};
    }
    skipFadeRevision=VcsBeginScreenFade(world,fadeMilliseconds,false);
    world.fadingColor={0,0,0};
    // # Do not seek to the final actor/camera frame or restore control here. Updates keep the cinematic timeline alive and publish completion at black.
    state.finished=false;
    state.subtitleKey.clear();state.subtitleText.clear();
}
