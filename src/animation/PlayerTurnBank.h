// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/peds/WeightedMovement.h"

#include "src/peds/PlayerPed.h"
#include "src/core/Game.h"
#include "src/control/RunningScript.h"
#include "MobileAnim.h"

#include "RageIvIfp.h"

struct CPlayerTurnBank {
    VcsRageIV::Bank rage;

    const CPlayerRunBank& gaitFor(bool weighted) const {
        return weighted&&rage.motion.available()?rage.motion:running;
    }

    VcsRageIV::WeaponPose weaponPose(const CGame& runtime) const {
        if(!runtime.weightedMovement||rage.weapons.empty()||runtime.equippedWeapon>=runtime.weapons.size()||
           !runtime.playerControl||runtime.health<=0||runtime.occupiedVehicle>=0||
           runtime.vehicleAction!=eVehicleAction::None||runtime.playerWater.active||
           (runtime.missionEnvironment&&runtime.missionEnvironment->cutscene.playing))return {};
        const auto& weapon=runtime.weapons[runtime.equippedWeapon];
        return rage.playerPose(weapon.name,runtime.playerMelee.sequence,weapon.nativeId,runtime.crime.vcs);
    }

    CPlayerRunBank running;
    CAnimFile animation;
    CTurnClips clips;
    std::array<CAnimTrack,TurnClipNames.size()> torsoTracks;

    bool validate(bool vcs,std::string& error) {
        clips={};
        torsoTracks={};
        const unsigned boneFlag=0x8u;
        for(const auto& clip:animation.clips()) {
            const auto name=std::find(TurnClipNames.begin(),TurnClipNames.end(),clip.name);
            if(name==TurnClipNames.end() || !std::isfinite(clip.duration) || clip.duration<=0 ||
                !animation.setActiveClipIndex(clip.index) || !animation.hasDecodedMotion())continue;
            const auto& tracks=animation.tracks();
            const auto torso=std::find_if(tracks.begin(),tracks.end(),[boneFlag](const auto& track) {
                return track.boneId==3u && (track.channelFlags&boneFlag) &&
                    (track.channelFlags&1u) && track.keys.size()>1;
            });
            if(torso==tracks.end())continue;
            const auto index=size_t(name-TurnClipNames.begin());
            torsoTracks[index]=*torso;
            clips.seconds[index]=clip.duration;
        }
        if(!clips.hasStandingPair()) {
            clips={};
            error="Missing upper-spine rotations for the left or right 180-degree turn.";
            return false;
        }
        error.clear();
        return true;
    }

    CTorsoTurn torso(const CGame& runtime) const {
        const auto& turn=runtime.playerTurn;
        if(!runtime.advancedSaAnimations() || !turn.active() || runtime.extendedMovement.crouched ||
            runtime.extendedMovement.crouchStanceBlend>0 || !std::isfinite(turn.elapsed))return {};
        const auto index=size_t(turn.clip);
        if(index>=torsoTracks.size() || clips.seconds[index]<=0)return {};
        const float duration=clips.seconds[index];
        const float seconds=std::clamp(turn.elapsed,0.0f,duration);
        const float fade=std::min(.08f,duration*.25f);
        const float weight=std::min(1.0f,std::min(seconds,duration-seconds)/fade);
        return {&torsoTracks[index],seconds,weight};
    }

    bool sampleLocomotion(const CGame& runtime,CPedAnimations& player,
        const CModelFile& model,ePedMotion motion,float clock,
        CAnimationBlendState& blend,std::vector<CModelPoint>& points,
        std::string& error,bool skinGeometry=true) const {
        const auto* world=runtime.missionEnvironment;
        const auto& contact=runtime.playerPedContact;
        if(contact.active()&&runtime.grounded&&runtime.health>0&&runtime.occupiedVehicle<0&&
            runtime.vehicleAction==eVehicleAction::None&&motion<=ePedMotion::Sprint&&
            player.sampleRetailAnimationId(model,contact.animation,contact.animationTime,points,error,
                0,&blend.boneFrames,motion,blend.locomotionPhase,contact.weight(),skinGeometry,
                &blend.poseTransition,8))return true;
        const auto weapon=weaponPose(runtime);
        const bool movingKnife=weapon.knife&&runtime.playerMelee.moving&&weapon.action(false,false);
        const bool advanced=runtime.advancedSaAnimations() && runtime.playerControl &&
            runtime.health>0 && runtime.grounded && runtime.occupiedVehicle<0 &&
            runtime.vehicleAction==eVehicleAction::None && !runtime.playerWater.active &&
            !runtime.extendedMovement.busy() && !runtime.extendedMovement.crouched &&
            runtime.extendedMovement.crouchStanceBlend<=0 && !runtime.jumpLaunching &&
            runtime.landingTime<=0 && (!runtime.playerMelee.active || movingKnife) &&
            (!world || (world->control && !world->cutscene.playing && !world->playerWalkTask.active));
        const bool armed=runtime.equippedWeapon<runtime.weapons.size() &&
            runtime.weapons[runtime.equippedWeapon].nativeId>0;
        // # A pivot uses the game's complete base pose, even if the actor entered it at a sprint.
        const auto* gait=advanced && !runtime.playerTurn.active() ? &gaitFor(runtime.weightedMovement) : nullptr;
        const bool cornerPose=advanced&&runtime.weightedMovement&&runtime.weightedStep&&
            !runtime.playerAiming&&motion<=ePedMotion::Sprint;
        const VcsMovement::PoseScope corner(cornerPose?runtime.cornerLean+runtime.cornerLead*8.f:0.f,
            cornerPose?runtime.cornerLead*15.f:0.f);
        return player.sampleTree(model,motion,clock,blend,points,error,skinGeometry,
            gait,armed,advanced ? torso(runtime) : CTorsoTurn{},
            advanced && !runtime.playerTurn.active(),weapon);
    }
};
