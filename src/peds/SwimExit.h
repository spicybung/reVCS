// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

// # SLUS-21590 2159E8: cast at the upper body, then the origin. Only a forward-facing edge starts the jump. Open water has no jump animation.
static bool vcsSwimExitLedge(const CWorld& world,
    const CVector& feet,float originOffset,float heading,float& distanceToEdge) {
    const float dx=std::cos(heading*radians),dy=std::sin(heading*radians);
    for(float offset:{.5f,0.f}) {
        const CVector start{feet.x+dx*.24f,feet.y+dy*.24f,feet.z+originOffset+offset};
        const CVector end{start.x+dx*1.5f,start.y+dy*1.5f,start.z};
        uint8_t material=0;
        CVector normal{};
        const float hit=TraceNativeGround(world,start,end,material,&normal);
        if(hit>=1)continue;
        if(-normal.x*dx-normal.y*dy<.93969f)return false;
        distanceToEdge=.24f+1.5f*hit;
        return true;
    }
    return false;
}

static bool vcsSwimExitSupport(const CWorld& world,
    const CGame& runtime,const CVector& origin,
    CVector& target,uint8_t& material) {
    CVector top{target.x,target.y,origin.z+VcsSwimClimbHeight+.05f};
    CVector bottom{target.x,target.y,runtime.playerWater.exitSurface-.7f};
    CVector normal{};
    const float hit=TraceNativeGround(world,top,bottom,material,&normal);
    if(hit>=1||normal.z<.5f)return false;
    target.z=top.z+(bottom.z-top.z)*hit;
    const CVector raised{origin.x,origin.y,target.z};
    const auto lift=MoveGameCharacter(world,runtime,origin,raised,-1,false,false);
    if(!lift.clear||lift.blocked||lift.recovered)return false;
    const auto across=MoveGameCharacter(world,runtime,raised,target,-1,false,false);
    return across.clear&&!across.blocked&&!across.recovered;
}

static void beginVcsSwimExit(CGame& runtime,const CWorld& world,
    const CVector& player,float heading,float surface,float originOffset) {
    float edge=0;
    if(!vcsSwimExitLedge(world,player,originOffset,heading,edge))return;
    auto& water=runtime.playerWater;
    water.exitSurface=surface;
    // # The final pull (260) carries the feet another .664 m onto the bank.
    const float reach=edge+.66382f;
    CVector target{player.x+std::cos(heading*radians)*reach,
        player.y+std::sin(heading*radians)*reach,player.z};
    uint8_t material=0;
    water.exitSupported=vcsSwimExitSupport(world,runtime,player,target,material);
    water.exitOrigin={player.x,player.y,player.z};
    water.exitTarget={target.x,target.y,target.z};
    water.exitHeading=heading;
    water.surfaceAnimationId=257;
    water.surfaceAnimationTime=0;
    water.verticalSpeed=0;
    water.underwater=false;
    water.particles={};
    runtime.movementSpeed=0;
}

// # PS2 211B58..211F6C, PSP 10162C..1018EC. Preserve unconsumed frame time across callbacks, and recheck the grip before leaving the water.
static bool advanceVcsSwimExit(CGame& runtime,const CWorld& world,
    CVector& player,float& heading,float seconds) {
    auto& water=runtime.playerWater;
    if(!water.climbingOut())return false;
    const auto& origin=water.exitOrigin;
    const CVector start{origin[0],origin[1],origin[2]};
    CVector target{water.exitTarget[0],water.exitTarget[1],water.exitTarget[2]};
    auto& id=water.surfaceAnimationId;
    auto& time=water.surfaceAnimationTime;
    const auto release=[&] {
        id=250;time=0;water.exitSupported=false;
    };
    const auto pose=[&] {
        const auto progress=VcsSwimClimbProgress(id,time);
        return CVector{start.x+(target.x-start.x)*progress.advance,
            start.y+(target.y-start.y)*progress.advance,start.z+(target.z-start.z)*progress.rise};
    };
    const auto expected=water.exitSupported?pose():start;
    if(!world.waterEnabled||water.drowning||!runtime.playerCanSwim||
        (runtime.missionEnvironment&&runtime.missionEnvironment->playerWarped)||
        std::hypot(player.x-expected.x,player.y-expected.y,player.z-expected.z)>.15f) {
        release();
        return false;
    }
    heading=water.exitHeading;
    runtime.movementSpeed=0;
    time+=seconds;
    water.time+=seconds;
    uint8_t material=0;
    constexpr float gripTime=VcsSwimMissSeconds;
    if(id==257&&time>=gripTime&&time-seconds<gripTime&&water.exitSupported) {
        water.exitSupported=vcsSwimExitSupport(world,runtime,start,target,material)&&
            std::fabs(target.z-water.exitTarget[2])<.05f;
        if(!water.exitSupported)player=start;
    }
    const float duration=id==257&&!water.exitSupported?gripTime:
        VcsSwimDuration(runtime.reactionBindings,id);
    if(time+.000001f>=duration) {
        time=std::max(0.f,time-duration);
        if(id==261) {
            release();
        } else if(id==260) {
            const bool supported=vcsSwimExitSupport(world,runtime,start,target,material)&&
                std::fabs(target.z-water.exitTarget[2])<.05f;
            if(supported) {
                player=target;
                runtime.groundSurface=material;
            }
            runtime.grounded=supported;
            const float air=water.air;
            water={};
            water.air=air;
            runtime.playerPosition=player;
            return true;
        } else id=water.exitSupported?id+1:261;
    }
    if(water.exitSupported)player=pose();
    runtime.playerPosition=player;
    return true;
}
