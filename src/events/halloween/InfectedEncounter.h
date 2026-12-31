// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstdint>

enum class eInfectedRole : std::uint8_t { None, Grabber, Grabbed, Feeder, FedOn, Rising, AlexiaSwipe, AlexiaLift, AlexiaLifted, TyrantImpale, TyrantImpaled, TyrantThrown, SecondaryFeeder, TyrantKnockback, TyrantDowned, TyrantTackle, Turning };

struct CInfectedTurn {
    enum class Phase : std::uint8_t { None, Pending, PendingProne, Collapse, Prone, Change, Rise };
    static constexpr float collapseDuration=1.f;
    static constexpr float proneDuration=2.f;
    static constexpr float changeDuration=1.f;
    Phase phase=Phase::None;
    float time=0,originalHealth=0;
    bool tyrant=false,secondLife=false;

    bool scheduled() const {return phase!=Phase::None;}
    bool pending() const {return phase==Phase::Pending||phase==Phase::PendingProne;}
    bool active() const {return scheduled()&&!pending();}
    bool collapsing() const {return phase==Phase::Collapse;}
    bool prone() const {return phase==Phase::Prone;}
    bool changing() const {return phase==Phase::Change;}
    bool rising() const {return phase==Phase::Rise;}
    float changeProgress() const {return rising()?1.f:changing()?time/changeDuration:0.f;}
    float riseDuration() const {return tyrant?151.f/30.f:79.f/30.f;}
};

namespace VcsTyrantImpale {
inline constexpr float contactTime=12.f/30.f;
inline constexpr float raiseTime=28.f/30.f;
inline constexpr float throwTime=46.f/30.f;
inline constexpr float slamTime=48.f/30.f;
}

inline constexpr float InfectedBiteTime=23.f/30.f;
inline constexpr float InfectedFeedStart=.90f;
inline constexpr float InfectedFeedInterval=1.10f;
inline constexpr float InfectedSecondBite=.72f;

inline float AlexiaGripDistance(float seconds,float initialDistance=.70f) {
    const float frame=seconds*30.0f;
    if(frame<=8.f)return initialDistance;
    if(frame>=33.f)return .32f;
    const float pull=(frame-8.f)/25.f;
    return initialDistance+(.32f-initialDistance)*pull*pull*(3.f-2.f*pull);
}

inline constexpr float AlexiaIgnitionSeconds=65.f/30.f;

inline float AlexiaLiftHeight(float seconds) {
    const float frame = seconds * 30.0f;
    if (frame <= 33.0f || frame >= 78.0f) return 0.0f;
    const float fraction = frame < 49.0f ? (frame-33.0f)/16.0f :
        frame > 66.0f ? (78.0f-frame)/12.0f : 1.0f;
    return .65f * fraction * fraction * (3.0f-2.0f*fraction);
}

struct CInfectedEncounter {
    eInfectedRole role=eInfectedRole::None;
    bool tyrantSlam=false;
    bool suppressBiteGroan=false;
    float time=0, cooldown=0, nextBite=0, lastDurability=0;
    std::array<float,3> alexiaGripCenter{};
    float alexiaReleasedAt=0,alexiaInitialDistance=.70f;
    std::array<float,3> tyrantGripCenter{},throwVelocity{},throwOrigin{};
    float tyrantInitialDistance=0;
    int partner=-2;
    std::uint64_t partnerIdentity=0;
    unsigned escapeTaps=0;
    std::array<float,4> jumpTimes{};
    bool active() const { return role!=eInfectedRole::None; }
    bool inFlight() const { return role==eInfectedRole::TyrantThrown||role==eInfectedRole::TyrantKnockback; }
    bool attacking() const { return role==eInfectedRole::Grabber||role==eInfectedRole::Feeder||role==eInfectedRole::SecondaryFeeder||role==eInfectedRole::AlexiaLift||role==eInfectedRole::TyrantImpale; }
    bool held() const { return role==eInfectedRole::Grabbed||role==eInfectedRole::FedOn||role==eInfectedRole::AlexiaLifted||role==eInfectedRole::TyrantImpaled; }
    void release(float delay,bool standUp=false) {
        *this={};
        cooldown=delay;
        if(standUp)role=eInfectedRole::Rising;
    }
};

struct CGame;
struct CPed;
struct CVector;
bool TyrantLeapTarget(const CGame& runtime,const CPed& ped);
void TyrantTouchdown(CGame& runtime,const CVector& impact,
    const CVector& player,bool hit);
bool InfectedJumpPressed(CGame& runtime);
