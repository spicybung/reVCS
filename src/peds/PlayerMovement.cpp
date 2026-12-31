// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PlayerMovement.h"
#include "src/core/Game.h"
#include "src/entities/Physical.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace {
constexpr float Radians = 0.01745329251994329577f;
constexpr float PedOriginAboveFeet = 1.0f;
constexpr float HangingHorizontal = -0.40f;
constexpr float HangingVertical = -1.10f;
constexpr float EdgeHorizontal = -0.40f;
constexpr float StandHorizontal = 0.15f;
constexpr float StandVertical = 1.0f;
constexpr float MinimumStretchGrab = 1.40f;
constexpr float MinimumLedgeRelief = 0.65f;

void changeAction(CExtendedMovement& state, eExtendedAction action) {
    state.action = action;
    state.elapsed = 0.0f;
}

CVector interpolation(const CVector& a,
    const CVector& b, float fraction) {
    return {a.x + (b.x - a.x) * fraction,
        a.y + (b.y - a.y) * fraction,
        a.z + (b.z - a.z) * fraction};
}

CVector ledgeOffset(const CVector& ledge,
    float heading, float horizontal, float vertical) {
    return {ledge.x + std::cos(heading * Radians) * horizontal,
        ledge.y + std::sin(heading * Radians) * horizontal, ledge.z + vertical};
}

bool sphereClear(const CWorld& world, const CVector& center,
    float radius) {
    bool hit = false;
    return NativeWorldSphereContact(world, center, radius, 0x3FFFu, true, hit) && !hit;
}

bool climbPoseClear(const CWorld& world, const CVector& ledge,
    float heading, float floorHeight, bool vault) {
    struct Sphere { float forward, height, radius; };
    // SA's climb task checks its stand/vault volumes, not a standing ped box
    // through the lip while the authored pose is pulling the legs over it.
    constexpr std::array<Sphere,7> stand{{{.6f,1.75f,.35f},{.6f,1.30f,.35f},
        {.6f,.85f,.35f},{.3f,.65f,.35f},{0,.50f,.35f},
        {0,.10f,.35f},{0,-.30f,.35f}}};
    constexpr std::array<Sphere,6> over{{{1.10f,-.2f,.3f},{1.10f,.2f,.3f},
        {1.10f,.6f,.3f},{.70f,.6f,.3f},{.35f,.6f,.3f},{0,.6f,.3f}}};
    const auto clear = [&](const Sphere& sphere) {
        auto center = ledgeOffset(ledge,heading,EdgeHorizontal+sphere.forward,sphere.height);
        // reVCS stores feet rather than the SA ped origin. A grounded
        // approach must not count its own support floor as a blocked pose.
        if(sphere.forward == 0 && center.z-sphere.radius < floorHeight)
            center.z = floorHeight+sphere.radius+.001f;
        return sphereClear(world,center,sphere.radius);
    };
    if(vault) {
        for(const auto& sphere:over)if(!clear(sphere))return false;
    } else {
        for(const auto& sphere:stand)if(!clear(sphere))return false;
    }
    return true;
}

bool supportAt(const CWorld& world, const CVector& point,
    float above, float below, CVector& floor) {
    const CVector top{point.x,point.y,point.z+above};
    const CVector bottom{point.x,point.y,point.z-below};
    CVector normal{};uint8_t surface=0;
    const float hit=TraceNativeGround(world,top,bottom,surface,&normal);
    if(!(hit>=0&&hit<1.0f&&normal.z>=.70f))return false;
    floor={point.x,point.y,top.z+(bottom.z-top.z)*hit};
    return true;
}

bool sideLipPresent(const CWorld& world,const CVector& ledge,float heading) {
    const auto outside=ledgeOffset(ledge,heading,-.18f,-.04f);
    const auto inside=ledgeOffset(ledge,heading,.18f,-.04f);
    return TraceNativeSegment(world,outside,inside)<.99f;
}

bool climbableFace(const CWorld& world, const CVector& ledge,
    float heading) {
    // Measure the exposed riser at the contact, independent of the jumping
    // player's feet or the height gained walking up a sloping approach.
    const float walkableNormalZ = .50f;
    const auto approachTop = ledgeOffset(ledge,heading,-.18f,.04f);
    const auto approachBottom = ledgeOffset(ledge,heading,-.18f,-MinimumLedgeRelief);
    CVector normal{};
    uint8_t surface = 0;
    if (TraceNativeGround(world,approachTop,approachBottom,surface,&normal) < 1 &&
        std::fabs(normal.z) >= walkableNormalZ) return false;
    for (float depth : {.04f, MinimumLedgeRelief}) {
        const auto outside = ledgeOffset(ledge,heading,-.18f,-depth);
        const auto inside = ledgeOffset(ledge,heading,.18f,-depth);
        const float hit = TraceNativeGround(world,outside,inside,surface,&normal);
        if (hit <= 0 || hit >= .99f || std::fabs(normal.z) >= walkableNormalZ) return false;
    }
    return true;
}

CNativeBody climbBody(float heading) {
    auto body=NativeCharacterBody();
    body.yaw=heading;
    return body;
}

bool moveApproach(const CWorld& world, CVector& position,
    const CVector& next, float heading) {
    const auto moved=MoveNativeBody(world,position,next,climbBody(heading));
    if(!moved.clear || moved.blocked || moved.recovered)return false;
    position=moved.position;
    return true;
}

void dropClimb(CExtendedMovement& state, CGame& runtime,
    const CWorld& world, CVector& position) {
    auto outside=ledgeOffset(state.climbLedge,state.climbHeading,EdgeHorizontal,
        position.z-state.climbLedge.z);
    // # Dropping a grip must not snap a player back across a fence.
    const float along=(position.x-state.climbLedge.x)*std::cos(state.climbHeading*Radians)+
        (position.y-state.climbLedge.y)*std::sin(state.climbHeading*Radians);
    if(along<0&&std::hypot(position.x-outside.x,position.y-outside.y)<.45f)
        moveApproach(world,position,outside,state.climbHeading);
    state.cancel();
    runtime.grounded=false;
    runtime.verticalSpeed=-.5f;
    runtime.jumpHorizontalValid=runtime.jumpFromLaunch=false;
    BeginVcsFall(runtime.playerFall,false);
    runtime.movementSpeed=0;
    runtime.airborneTime=0;
}

float rootProgress(const CGame& runtime, eExtendedAction action,
    float seconds, float fallback) {
    if(runtime.extendedClimbRootProgress) {
        const float sampled=runtime.extendedClimbRootProgress(action,seconds);
        if(std::isfinite(sampled))return std::clamp(sampled,0.0f,1.0f);
    }
    return fallback;
}
}

float ExtendedActionDuration(eExtendedAction action) {
    switch (action) {
    case eExtendedAction::ClimbJump: return 0.566667f;
    case eExtendedAction::ClimbIdle: return 0.8f;
    case eExtendedAction::ClimbPull: return 0.866667f;
    case eExtendedAction::ClimbStand: return 0.8f;
    case eExtendedAction::ClimbFinish: return 0.2f;
    case eExtendedAction::ClimbVault: return 0.966667f;
    case eExtendedAction::ClimbVaultFinish: return 0.0333333f;
    case eExtendedAction::CrouchRollLeft:
    case eExtendedAction::CrouchRollRight: return 0.933333f;
    case eExtendedAction::None: return 0.0f;
    }
    return 0.0f;
}

const char* ExtendedActionClip(eExtendedAction action) {
    switch (action) {
    case eExtendedAction::ClimbJump: return "CLIMB_jump";
    case eExtendedAction::ClimbIdle: return "CLIMB_idle";
    case eExtendedAction::ClimbPull: return "CLIMB_Pull";
    case eExtendedAction::ClimbStand: return "CLIMB_Stand";
    case eExtendedAction::ClimbFinish: return "CLIMB_Stand_finish";
    case eExtendedAction::ClimbVault: return "CLIMB_jump_B";
    case eExtendedAction::ClimbVaultFinish: return "CLIMB_jump2fall";
    case eExtendedAction::CrouchRollLeft: return "Crouch_Roll_L";
    case eExtendedAction::CrouchRollRight: return "Crouch_Roll_R";
    case eExtendedAction::None: return "";
    }
    return "";
}

bool ExtendedActionLoops(eExtendedAction action) {
    return action==eExtendedAction::ClimbIdle;
}

bool TryStartClimb(CExtendedMovement& state, const CWorld& world,
    const CVector& position, float headingDegrees, bool airborne) {
    if(state.busy() || state.crouched || !std::isfinite(headingDegrees) ||
        !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))return false;
    const float heading=headingDegrees*Radians;
    const float forwardX=std::cos(heading),forwardY=std::sin(heading);
    constexpr float maximumProbe=1.75f;
    float wallDistance=maximumProbe;
    bool wallFound=false;
    for(float height:{airborne?.18f:.40f,airborne?.65f:1.15f}) {
        const CVector start{position.x,position.y,position.z+height};
        const CVector end{start.x+forwardX*maximumProbe,
            start.y+forwardY*maximumProbe,start.z};
        const float hit=TraceNativeSegment(world,start,end);
        if(!(hit>=0&&hit<.99f))continue;
        wallFound=true;
        wallDistance=std::min(wallDistance,std::max(0.0f,hit)*maximumProbe);
    }
    if(!wallFound)return false;

    constexpr float maximumRise=3.30f;
    const float minimumRise=airborne?.08f:MinimumLedgeRelief;
    // Use the first clear height above the contacted wall. A single ray from
    // maximum reach sees the top of an awning instead of the usable lip below.
    for(float probeHeight=minimumRise+.16f;probeHeight<=maximumRise+.20f;probeHeight+=.16f) {
        const CVector head{position.x,position.y,position.z+probeHeight};
        const CVector lipProbe{head.x+forwardX*(wallDistance+.04f),
            head.y+forwardY*(wallDistance+.04f),head.z};
        if(TraceNativeSegment(world,head,lipProbe)<.99f)continue;
        // A radius-wide first offset skipped the entire cap of ordinary thin walls.
        for(float forward=std::max(.04f,wallDistance+.02f);forward<=3.20f;forward+=.08f) {
            const CVector top{head.x+forwardX*forward,head.y+forwardY*forward,head.z};
            if(TraceNativeSegment(world,head,top)<.99f)continue;
            const CVector bottom{top.x,top.y,position.z+.06f};
            uint8_t surface=0;CVector normal{};
            const float hit=TraceNativeGround(world,top,bottom,surface,&normal);
            if(!(hit>=0&&hit<1&&normal.z>=.70f))continue;
            const float ledgeZ=top.z+(bottom.z-top.z)*hit;
            const float rise=ledgeZ-position.z;
            if(rise<minimumRise || rise>maximumRise)continue;
            const CVector ledge{position.x+forwardX*wallDistance,
                position.y+forwardY*wallDistance,ledgeZ};
            if (!climbableFace(world,ledge,headingDegrees)) continue;
            const auto edge=ledgeOffset(ledge,headingDegrees,EdgeHorizontal,
                std::max(position.z,ledgeZ-PedOriginAboveFeet)-ledgeZ);
            // Start the jump-and-grab as soon as the hanging feet clear the
            // approach floor; otherwise the high ledge uses the short mantle.
            const bool stretch=rise>PedOriginAboveFeet-HangingVertical;
            const auto hang=ledgeOffset(ledge,headingDegrees,HangingHorizontal,
                HangingVertical-PedOriginAboveFeet);
            CVector destination=ledgeOffset(ledge,headingDegrees,StandHorizontal,0);
            CVector supported{};
            const bool standSupported=supportAt(world,destination,.08f,.20f,supported) &&
                std::fabs(supported.z-ledgeZ)<.05f &&
                NativeBodyClear(world,supported,climbBody(headingDegrees));

            bool vault=false;
            // The short-wall branch uses SA's separate vault clearance volume.
            // Finish beyond the lip on a supported, clear body position.
            if(!stretch && rise<=MinimumStretchGrab) {
                const auto beyond=ledgeOffset(ledge,headingDegrees,1.15f,0);
                CVector farFloor{};
                if(supportAt(world,beyond,.08f,rise+1.0f,farFloor) &&
                    farFloor.z<ledgeZ-.40f && farFloor.z>=position.z-1.0f &&
                    NativeBodyClear(world,farFloor,climbBody(headingDegrees)) &&
                    climbPoseClear(world,ledge,headingDegrees,position.z,true)) {
                    destination=farFloor;vault=true;
                }
            }
            if(!vault && (!standSupported ||
                !climbPoseClear(world,ledge,headingDegrees,position.z,false)))continue;
            const auto approach=stretch?hang:edge;
            const auto move=MoveNativeBody(world,position,approach,climbBody(headingDegrees));
            if(!move.clear || move.blocked || move.recovered)continue;
            state.climbStart=position;
            state.climbLedge=ledge;
            state.climbHang=hang;
            state.climbEdge=edge;
            state.climbDestination=vault?destination:supported;
            state.climbHeading=headingDegrees;
            state.climbVault=vault;
            state.climbSideLip=false;
            state.climbAligning=!stretch;
            state.climbPullRequested=false;
            state.climbDropRequested=false;
            state.crouched=false;
            state.justLanded=false;
            changeAction(state,stretch?eExtendedAction::ClimbJump:
                vault?eExtendedAction::ClimbVault:eExtendedAction::ClimbStand);
            return true;
        }
    }
    // Fences and other thin collision meshes may have vertical faces without
    // an upward-facing cap. Find their upper edge from the last blocked and
    // first clear horizontal rays, then vault only when the far side has a
    // safe, supported landing. This does not turn an unsupported cliff into
    // a climbable platform.
    for(float high=minimumRise+.16f;high<=maximumRise+.20f;high+=.16f) {
        const auto traceAt=[&](float height) {
            const CVector start{position.x,position.y,position.z+height};
            const CVector end{start.x+forwardX*(wallDistance+.08f),
                start.y+forwardY*(wallDistance+.08f),start.z};
            return TraceNativeSegment(world,start,end);
        };
        if(traceAt(high)<.99f || traceAt(high-.16f)>=.99f)continue;
        float low=high-.16f,upper=high;
        for(unsigned step=0;step<12;++step) {
            const float middle=(low+upper)*.5f;
            if(traceAt(middle)<.99f)low=middle;else upper=middle;
        }
        const float rise=upper;
        if(rise<minimumRise || rise>maximumRise)continue;
        const CVector ledge{position.x+forwardX*wallDistance,
            position.y+forwardY*wallDistance,position.z+rise};
        if(!climbableFace(world,ledge,headingDegrees))continue;
        const auto landingProbe=ledgeOffset(ledge,headingDegrees,1.15f,0);
        CVector landing{};
        if(!supportAt(world,landingProbe,.08f,rise+1.0f,landing) ||
            landing.z>=ledge.z-.40f || landing.z<position.z-1.0f ||
            !NativeBodyClear(world,landing,climbBody(headingDegrees)) ||
            !climbPoseClear(world,ledge,headingDegrees,position.z,true))continue;
        const bool stretch=rise>MinimumStretchGrab;
        const auto hang=ledgeOffset(ledge,headingDegrees,HangingHorizontal,
            std::max(position.z,ledge.z+HangingVertical-PedOriginAboveFeet)-ledge.z);
        const auto edge=ledgeOffset(ledge,headingDegrees,EdgeHorizontal,
            std::max(position.z,ledge.z-PedOriginAboveFeet)-ledge.z);
        const auto approach=stretch?hang:edge;
        const auto move=MoveNativeBody(world,position,approach,climbBody(headingDegrees));
        if(!move.clear || move.blocked || move.recovered)continue;
        state.climbStart=position;state.climbLedge=ledge;state.climbHang=hang;
        state.climbEdge=edge;state.climbDestination=landing;state.climbHeading=headingDegrees;
        state.climbVault=true;state.climbSideLip=true;state.climbAligning=!stretch;
        state.climbPullRequested=false;state.climbDropRequested=false;
        state.crouched=false;state.justLanded=false;
        changeAction(state,stretch?eExtendedAction::ClimbJump:eExtendedAction::ClimbVault);
        return true;
    }
    return false;
}

bool StepExtendedMovement(CExtendedMovement& state,
    CGame& runtime, const CWorld& world,
    CVector& position, float headingDegrees, float seconds) {
    if(!state.busy() || !std::isfinite(seconds) || seconds<=0)return false;
    float remaining=std::min(seconds,.1f);
    if(state.climbing()) {
        CVector ledgeSupport{};
        const auto contact=ledgeOffset(state.climbLedge,state.climbHeading,.02f,0);
        const bool lipValid=state.climbSideLip?sideLipPresent(world,state.climbLedge,state.climbHeading):
            (supportAt(world,contact,.08f,.20f,ledgeSupport) &&
             std::fabs(ledgeSupport.z-state.climbLedge.z)<=.05f);
        const bool crossing=state.action==eExtendedAction::ClimbStand||
            state.action==eExtendedAction::ClimbVault||
            state.action==eExtendedAction::ClimbFinish||
            state.action==eExtendedAction::ClimbVaultFinish;
        CVector landing{};
        const bool landingClear=!crossing||(supportAt(world,state.climbDestination,.08f,.20f,landing)&&
            std::fabs(landing.z-state.climbDestination.z)<=.05f&&
            NativeBodyClear(world,landing,climbBody(state.climbHeading)));
        if(state.climbDropRequested || !landingClear || !lipValid || !climbPoseClear(world,state.climbLedge,
            state.climbHeading,state.climbStart.z,state.climbVault)) {
            dropClimb(state,runtime,world,position);return true;
        }
        runtime.movementSpeed=0;runtime.grounded=false;
        runtime.verticalSpeed=0;runtime.airborneTime=0;
        if(state.climbAligning) {
            // SA holds the first stand/vault frame until its ped root reaches
            // the edge anchor. Convert that anchor to reVCS's feet origin.
            const float fraction=1.0f-std::exp(-8.630462f*remaining);
            const auto next=interpolation(position,state.climbEdge,fraction);
            if(!moveApproach(world,position,next,state.climbHeading)) {
                dropClimb(state,runtime,world,position);return true;
            }
            if(std::hypot(std::hypot(position.x-state.climbEdge.x,
                position.y-state.climbEdge.y),position.z-state.climbEdge.z)>.025f)return true;
            position=state.climbEdge;state.climbAligning=false;
            return true;
        }
        if(state.action==eExtendedAction::ClimbIdle) {
            position=state.climbHang;
            if(!state.climbPullRequested) {
                state.elapsed=std::fmod(state.elapsed+remaining,
                    ExtendedActionDuration(eExtendedAction::ClimbIdle));
                return true;
            }
            changeAction(state,eExtendedAction::ClimbPull);
        }
    }
    while(remaining>0 && state.busy()) {
        const auto action=state.action;
        const float duration=ExtendedActionDuration(action);
        const float available=std::max(0.0f,duration-state.elapsed);
        const float dt=std::min(remaining,available);
        const float begin=state.elapsed;
        state.elapsed+=dt;remaining-=dt;
        const float to=std::clamp(state.elapsed/std::max(.001f,duration),0.0f,1.0f);
        if(state.rolling() && dt>0) {
            if(!runtime.extendedRollRootDelta) {state.cancel();return false;}
            const auto root=runtime.extendedRollRootDelta(action,begin,state.elapsed);
            if(!std::isfinite(root.x)||!std::isfinite(root.y)||!std::isfinite(root.z)) {
                state.cancel();return false;
            }
            const float rotation=headingDegrees*Radians;
            // Converted SA animations face local+Y. Consume both authored
            // horizontal channels; vertical curl remains in the pose.
            const auto before=position;
            const CVector next{position.x+std::cos(rotation)*root.y+std::sin(rotation)*root.x,
                position.y+std::sin(rotation)*root.y-std::cos(rotation)*root.x,position.z};
            const auto move=MoveGameCharacter(world,runtime,position,next);
            if(move.clear)position=move.position;
            const std::array<float,2> velocity{(position.x-before.x)/dt,(position.y-before.y)/dt};
            runtime.movementSpeed=std::hypot(velocity[0],velocity[1]);
            CVector floor{};
            if(!supportAt(world,position,.08f,.35f,floor)) {
                state.cancel();runtime.grounded=false;
                runtime.verticalSpeed=std::min(0.0f,runtime.verticalSpeed);
                runtime.jumpHorizontalVelocity=velocity;
                runtime.jumpHorizontalValid=true;runtime.jumpFromLaunch=false;
                runtime.airborneTime=runtime.landingTime=0;
                BeginVcsFall(runtime.playerFall,false);
                return true;
            }
            position.z=floor.z;
        } else if(state.climbing()) {
            CVector next=position;
            const float progress=rootProgress(runtime,action,state.elapsed,to);
            if(action==eExtendedAction::ClimbJump)
                next=interpolation(state.climbStart,state.climbHang,to);
            else if(action==eExtendedAction::ClimbPull)
                next=interpolation(state.climbHang,state.climbEdge,progress);
            else if(action==eExtendedAction::ClimbStand || action==eExtendedAction::ClimbVault) {
                // # Lift the feet before crossing the wall and descend on the far side.
                const auto ease=[](float value) {
                    const float t=std::clamp(value,0.f,1.f);
                    return t*t*(3.f-2.f*t);
                };
                const float phase=to>=1.f?1.f:progress;
                if(action==eExtendedAction::ClimbVault) {
                    next=interpolation(state.climbEdge,state.climbDestination,phase);
                    const float crest=state.climbLedge.z+.10f;
                    next.z=state.climbEdge.z+(crest-state.climbEdge.z)*ease(phase/.25f)
                        +(state.climbDestination.z-crest)*ease((phase-.73f)/.27f);
                } else {
                    next=interpolation(state.climbEdge,state.climbDestination,ease((phase-.45f)/.55f));
                    next.z=state.climbEdge.z+(state.climbDestination.z-state.climbEdge.z)*ease(phase/.72f);
                }
            }
            if(action==eExtendedAction::ClimbJump || action==eExtendedAction::ClimbPull) {
                if(!moveApproach(world,position,next,state.climbHeading)) {
                    dropClimb(state,runtime,world,position);return true;
                }
            } else position=next;
        }
        if(state.elapsed+0.000001f<duration)return true;
        switch(action) {
        case eExtendedAction::ClimbJump:
            changeAction(state,state.climbPullRequested?eExtendedAction::ClimbPull:
                eExtendedAction::ClimbIdle);break;
        case eExtendedAction::ClimbIdle: return true;
        case eExtendedAction::ClimbPull:
            changeAction(state,state.climbVault?eExtendedAction::ClimbVault:
                eExtendedAction::ClimbStand);break;
        case eExtendedAction::ClimbStand:
            changeAction(state,eExtendedAction::ClimbFinish);break;
        case eExtendedAction::ClimbVault:
            changeAction(state,eExtendedAction::ClimbVaultFinish);break;
        case eExtendedAction::ClimbFinish:
        case eExtendedAction::ClimbVaultFinish: {
            CVector floor{};
            if(!supportAt(world,state.climbDestination,.08f,.20f,floor)||
                std::fabs(floor.z-state.climbDestination.z)>.05f||
                !NativeBodyClear(world,floor,climbBody(state.climbHeading))) {
                dropClimb(state,runtime,world,position);return true;
            }
            position=floor;
            state.cancel();
            runtime.grounded=true;
            runtime.jumpHorizontalValid=runtime.jumpFromLaunch=false;
            runtime.playerFall={};
            runtime.verticalSpeed=0;
            runtime.airborneTime=0;runtime.landingTime=0;
            break;
        }
        default: state.cancel();break;
        }
        if(state.action==eExtendedAction::ClimbIdle)return true;
    }
    return true;
}

void CancelExtendedMovement(CGame& runtime, bool clearCrouch) {
    runtime.extendedMovement.cancel();
    if(clearCrouch) {
        auto& state=runtime.extendedMovement;
        state.crouched=false;state.crouchStanceBlend=0;state.crouchMoveBlend=0;
        state.crouchAnimationTime=0;state.crouchMoveAmount=0;state.crouchMoveCommand=0;
        state.crouchTravelDistance=0;state.crouchMotionDirection=0;
    }
}
