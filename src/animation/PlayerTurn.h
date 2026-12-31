// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

enum class eTurnClip : unsigned {
    ReverseLeft, ReverseRight, SkidLeft, SkidRight, None
};

inline constexpr std::array<const char*,4> TurnClipNames{
    "turn_180_left", "turn_180_right", "skid_turn_180_left", "skid_turn_180_right"
};

// # Boundary between the rear diagonal (135 degrees) and a full reversal.
inline constexpr float ReverseTurnAngle=157.5f;

struct CTurnClips {
    std::array<float,TurnClipNames.size()> seconds{};

    bool hasStandingPair() const {
        return seconds[0]>0 && seconds[1]>0;
    }
    eTurnClip choose(float delta,bool crouched,bool running) const {
        if(crouched || !std::isfinite(delta) || std::abs(delta)<ReverseTurnAngle)
            return eTurnClip::None;
        const auto clip=running ?
            (delta<0 ? eTurnClip::SkidRight : eTurnClip::SkidLeft) :
            (delta<0 ? eTurnClip::ReverseRight : eTurnClip::ReverseLeft);
        return seconds[size_t(clip)]>0 ? clip : eTurnClip::None;
    }
};

struct CPlayerTurn {
    eTurnClip clip=eTurnClip::None;
    float elapsed=0.0f;
    float signedAngle=0.0f;
    float startHeading=0.0f;
    bool aimDriven=false;
    bool redirected=false;

    bool active() const {return clip!=eTurnClip::None;}
};

inline bool AdvancePlayerTurn(CPlayerTurn& turn,const CTurnClips& clips,
    float& heading,float desiredHeading,float stickAmount,bool crouched,bool running,float dt,
    bool vcs,float headingRate=420.0f) {
    if(crouched || !std::isfinite(heading) || !std::isfinite(desiredHeading) ||
        !std::isfinite(dt) || dt<=0 || !std::isfinite(headingRate) ||
        headingRate<=0 || !(stickAmount>=.25f)) {
        turn={};
        return false;
    }
    float delta=std::remainder(desiredHeading-heading,360.0f);
    if(turn.active() || turn.redirected) {
        const float requested=std::remainder(desiredHeading-turn.startHeading,360.0f);
        if(std::abs(requested)<ReverseTurnAngle) {
            // # A redirected stick can still lie behind the rotating actor. Finish steering to that bearing before accepting another reversal.
            const float start=turn.startHeading;
            turn={};
            turn.startHeading=start;
            turn.redirected=std::abs(delta)>=ReverseTurnAngle;
            return false;
        }
        if(turn.redirected || delta==0)turn={};
        else if(turn.signedAngle*delta<0) {
            // # The stick can cross the +/-180 seam while asking for the same reversal.
            if(std::abs(delta)>=ReverseTurnAngle)
                delta+=std::copysign(360.0f,turn.signedAngle);
            else turn={};
        }
    }
    if(!turn.active()) {
        const auto clip=clips.choose(delta,false,running);
        if(clip==eTurnClip::None)return false;
        turn.clip=clip;
        turn.signedAngle=delta;
        turn.startHeading=heading;
    }
    const float length=clips.seconds[size_t(turn.clip)];
    if(!(length>0)){turn={};return false;}
    headingRate=std::min(headingRate,180.0f/length);
    const float step=std::clamp(delta,-headingRate*dt,headingRate*dt);
    heading=std::remainder(heading+step,360.0f);
    turn.elapsed+=length*std::abs(step/turn.signedAngle);
    if(std::abs(step)>=std::abs(delta)||turn.elapsed>=length)turn={};
    return true;
}
