// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/control/CutsceneDetails.h"
#include <optional>
#include "MocapArchive.h"
#include "src/peds/PlayerPed.h"
#include "MobileAnim.h"
#include <algorithm>
#include <cmath>
#include <optional>

struct CCutsceneCamera {
    CVector eye,target;
    float fieldOfView=70,roll=0;
};

inline float CutsceneActorOriginLift(eDtzGameVariant variant,bool psp) {
    return variant==eDtzGameVariant::Vcs?1.0f:0.0f;
}

struct CScriptWorld;

class CCutscene {
public:
    struct Subtitle {
        uint32_t start=0,end=0;
        std::string key,text,audioStream;
    };
    struct Actor {
        CGameModel asset;
        mutable CSceneDetails hdScene;
        std::optional<CGameModel> originalPlayerVisual;
        std::string replacementTestedClip;
        CAnimFile animation;
        std::string clipName;
        // Presence identifies an authored CUT row; SCM-created objects have
        // no CUT declaration. Neither represents an MDL class.
        std::optional<int> authoredDeclarationType;
        uint32_t nativeModelId=UINT32_MAX;
        eNativeModelInfoType modelInfoType=eNativeModelInfoType::Unknown;
        bool rootMotion=false;
        bool staticBindPose=false;
        int32_t scriptHandle=-1;
        std::vector<CModelPoint> posed;
        std::vector<CCutsceneFramePose> frames;
        std::array<float,16> entityMatrix{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    };
    bool load(const CMocapArchive& mocap,const CDtzArchive& archive,
        const std::string& name,std::string& error);
    void clear();
    bool sample(float seconds,std::string& error);
    bool replaceEditorAnimationBank(const CAnimFile& decoded,float seconds,std::string& error);
    bool replaceEditorActorAnimation(size_t index,const CAnimFile& decoded,
        const std::string& clip,float seconds,std::string& error);
    void applyPlayerAppearance(const CGameModel* replacement,bool vcs);
    bool synchronizeScriptActors(const CDtzArchive& archive,
        const CScriptWorld& world,std::string& error);
    bool applyAttachments(const CScriptWorld& world,std::string& error);
    bool actorAttachmentMatrix(int32_t handle,int32_t bone,const std::string& component,
        std::array<float,16>& matrix) const;
    CCutsceneCamera cameraAt(float seconds) const;
    uint32_t cameraShotAt(float seconds) const;
    const Subtitle* subtitleAt(uint32_t milliseconds) const;
    std::string audioStreamName() const;
    bool ready() const {return loaded;}
    float durationSeconds() const {return duration;}
    const CVector& origin() const {return offset;}
    const std::vector<Actor>& actors() const {return actorRows;}
    const std::vector<Subtitle>& subtitles() const {return subtitleRows;}
private:
    struct SplineKey {
        float time=0;
        std::array<float,3> incoming{},value{},outgoing{};
    };
    bool loaded=false,nativePsp=false,pspCameraSpline=false;
    float duration=0,actorVerticalOffset=0;
    CVector offset;
    std::vector<Actor> actorRows;
    std::vector<Subtitle> subtitleRows;
    std::array<std::vector<SplineKey>,4> splines;
    std::vector<float> cameraShotMarkers;
    bool loadDefinition(const std::vector<uint8_t>& bytes,std::vector<std::string>& models,
        std::vector<std::string>& clips,std::vector<int>& declarationTypes,
        std::vector<bool>& rootMotion,std::string& error);
    bool loadCamera(const std::vector<uint8_t>& bytes,std::string& error);
    std::array<float,3> sampleSpline(size_t spline,float seconds) const;
    std::array<float,3> samplePspCameraSpline(size_t spline,float seconds) const;
};

struct CCutsceneSkipTransition {
    bool active=false;
    uint32_t startedAt=0,durationMilliseconds=1000;
    float initialAlpha=0;
    void begin(uint32_t now,float alpha,uint32_t duration=1000) {
        active=true;startedAt=now;durationMilliseconds=duration;
        initialAlpha=std::isfinite(alpha)?std::clamp(alpha,0.0f,1.0f):0;
    }
    float alphaAt(uint32_t now) const {
        const float amount=durationMilliseconds?std::clamp(float(uint32_t(now-startedAt))/
            float(durationMilliseconds),0.0f,1.0f):1;
        return initialAlpha+(1-initialAlpha)*amount;
    }
};

struct CScriptWorld;
class CCutsceneMgr {
public:
    bool update(uint32_t elapsedMilliseconds,const CMocapArchive& mocap,
        const CDtzArchive& archive,CScriptWorld& world,std::string& error,
        bool sampleActors=true,const CGameModel* playerReplacement=nullptr);
    void clear();
    void skip(CScriptWorld& world,uint32_t fadeMilliseconds=1000);
    void discard(CScriptWorld& world);
    bool skipping() const {return skipTransition.active;}
    bool advanceSkip(CScriptWorld& world);
    bool actorAttachmentMatrix(const CDtzArchive& archive,CScriptWorld& world,
        int32_t handle,int32_t bone,const std::string& component,std::array<float,16>& matrix);
    const CCutscene& scene() const {return loadedScene;}
private:
    CCutscene loadedScene;
    uint32_t loadSeen=0,startSeen=0,clearSeen=0;
    bool completionFadeStarted=false;
    uint64_t completionFadeRevision=0,skipFadeRevision=0;
    CCutsceneSkipTransition skipTransition;
    CCutsceneCamera skipCamera;
    std::array<float,3> skipCameraUp{};
    bool skipCameraValid=false;
};
