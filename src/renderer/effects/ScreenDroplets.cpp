// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ScreenDroplets.h"

#include <algorithm>
#include <cmath>

namespace {
using Vector=std::array<float,3>;

bool lensLiquid(eScreenLiquid liquid) {
    return liquid==eScreenLiquid::Water||liquid==eScreenLiquid::Blood;
}
Vector lensBasis(const Vector& v,const Vector& fallback) {
    const float length=std::hypot(v[0],v[1],v[2]);
    if(!std::isfinite(length)||length<.0001f)return fallback;
    return {v[0]/length,v[1]/length,v[2]/length};
}
float dropletDot(const std::array<float,3>& a,const std::array<float,3>& b) {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
}

std::array<std::uint8_t,64*64*4> ScreenDropletMask() {
    std::array<std::uint8_t,64*64*4> pixels{};
    for(int y=0;y<64;++y)for(int x=0;x<64;++x) {
        const float u=((float(x)+0.5f)/64.0f-0.5f)*2.0f;
        const float v=((float(y)+0.5f)/64.0f-0.5f)*2.0f;
        const std::uint8_t value=u*u+v*v<1.0f?255:0;
        for(int channel=0;channel<4;++channel)pixels[(y*64+x)*4+channel]=value;
    }
    return pixels;
}

std::array<std::uint8_t,64*128*4> EmissiveDropletAtlas() {
    // # RGB includes light scattered outside the bead, where coverage (alpha) is zero. All three renderers use ONE, ONE_MINUS_SRC_ALPHA for this atlas.
    std::array<std::uint8_t,64*128*4> pixels{};
    const auto unit=[](float value){return std::clamp(value,0.0f,1.0f);};
    for(int tile=0;tile<2;++tile)for(int y=0;y<64;++y)for(int x=0;x<64;++x) {
        const float u=(float(x)+0.5f)/32.0f-1.0f;
        const float v=(float(y)+0.5f)/32.0f-1.0f;
        const float radius=std::hypot(u,v);
        const float beadRadius=0.46f+0.032f*std::sin(7.0f*v+3.5f*u)+0.024f*std::sin(9.0f*u);
        const float coverage=unit((beadRadius-radius)*26.0f);
        const float halo=unit((0.96f-radius)/0.53f);
        const float emission=halo*halo*(1.0f-coverage);
        const float glint=unit(1.0f-6.0f*std::hypot(u+0.15f,v+0.18f));
        std::array<float,4> rgba{};
        if(tile==0) {
            const float rim=unit((radius-0.22f)*3.9f);
            rgba={coverage*(0.06f+0.32f*glint), coverage*(0.58f+0.31f*rim+0.39f*glint),
                coverage*(0.035f+0.25f*glint), 0.8f*coverage};
            rgba[0]+=0.065f*emission;rgba[1]+=0.45f*emission;rgba[2]+=0.026f*emission;
        } else {
            const float seam=unit(1.0f-std::abs(u-0.14f*std::sin(12.0f*v)-0.16f*v)*8.0f);
            const float heat=unit(0.18f+0.49f*seam+0.48f*glint);
            rgba={coverage*(0.56f+0.66f*heat),coverage*(0.055f+0.72f*heat*heat),
                coverage*(0.008f+0.13f*heat*heat),0.91f*coverage};
            rgba[0]+=0.48f*emission;rgba[1]+=0.095f*emission;rgba[2]+=0.006f*emission;
        }
        const auto offset=std::size_t((tile*64+y)*64+x)*4;
        for(unsigned channel=0;channel<4;++channel)pixels[offset+channel]=std::uint8_t(std::lround(unit(rgba[channel])*255.0f));
    }
    return pixels;
}

std::array<CScreenDropletVertex,4> EmissiveDropletQuad(
    const CScreenDroplet& drop,int height) {
    const float half=drop.size*float(height)/480.0f;
    const float v=drop.liquid==eScreenLiquid::Lava?0.5f:0.0f;
    return {{{drop.x-half,drop.y-half,0,v,0,0},{drop.x-half,drop.y+half,0,v+0.5f,0,0},
        {drop.x+half,drop.y+half,1,v+0.5f,0,0},{drop.x+half,drop.y-half,1,v,0,0}}};
}

std::array<CScreenDropletVertex,4> ScreenDropletQuad(
    const CScreenDroplet& drop,int width,int height) {
    if(width<=0||height<=0)return {};
    const float half=0.5f*drop.size*float(height)/480.0f;
    const float sampleRadius=(drop.magnification*260.0f+40.0f)*float(height)/480.0f;
    const float left=std::max(drop.x-sampleRadius,0.0f)/float(width);
    const float right=std::min(drop.x+sampleRadius,float(width))/float(width);
    const float top=std::max(drop.y-sampleRadius,0.0f)/float(height);
    const float bottom=std::min(drop.y+sampleRadius,float(height))/float(height);
    return {{{drop.x-half,drop.y-half,0,0,left,1.0f-bottom},
        {drop.x-half,drop.y+half,0,1,left,1.0f-top},
        {drop.x+half,drop.y+half,1,1,right,1.0f-top},
        {drop.x+half,drop.y-half,1,0,right,1.0f-bottom}}};
}

void CScreenDroplets::reset() {
    drops_={};moving_={};trails_={};lensVelocity_={};travelVelocity_={};
    trailCount_=trailCursor_=0;spawnSerial_=lensTick_=0;lensRemainder_=0;
    ultraProfile_=haveLensSample_=false;
    activeCount_=movingCount_=emissiveCount_=0;
    haveCamera_=false;rainBudget_=sprayBudget_=boatSprayBudget_=0.0;splashes_={};
    screenMove_={};cameraDistance_=forwardMotionAtThirty_=0.0f;
    previousForward_={};previousUp_={};
}

void CScreenDroplets::setViewport(int width,int height) {
    if(width<=0||height<=0||width>16384||height>16384)return;
    if(width!=width_||height!=height_) {
        const float xScale=float(width)/float(width_),yScale=float(height)/float(height_);
        for(auto& drop:drops_)if(drop.active) {drop.x*=xScale;drop.y*=yScale;}
        for(auto& trail:trails_)if(trail.active){
            trail.startX*=xScale;trail.endX*=xScale;
            trail.startY*=yScale;trail.endY*=yScale;
        }
        width_=width;height_=height;
    }
}

float CScreenDroplets::randomUnit() {
    randomState_^=randomState_<<13;randomState_^=randomState_>>17;randomState_^=randomState_<<5;
    return float(randomState_&0xFFFFFFu)/16777216.0f;
}

int CScreenDroplets::spawn(float x,float y,float size,float lifetime,eScreenLiquid liquid,bool boatSpray) {
    if(activeCount_>=MaximumDrops)return -1;
    for(std::size_t index=0;index<drops_.size();++index)if(!drops_[index].active) {
        auto& drop=drops_[index];drop={};drop.active=true;
        std::uint32_t seed=++spawnSerial_*0x9E3779B9u;
        seed=(seed^(seed>>16))*0x85EBCA6Bu;
        drop.visualSeed=seed^(seed>>13);
        drop.rotation=float(drop.visualSeed&65535u)*(6.2831853f/65536.0f);
        if(ultraProfile_&&liquid==eScreenLiquid::Blood)
            lifetime=std::max(lifetime,3.6f+1.8f*float(drop.visualSeed>>16)/65535.0f);
        drop.x=x;drop.y=y;drop.size=size;drop.lifetime=lifetime;drop.liquid=liquid;drop.boatSpray=boatSpray;
        drop.magnification=(16.0f-size)/12.0f;
        drop.color=liquid==eScreenLiquid::Blood?std::array<std::uint8_t,4>{255,0,0,255}:
            std::array<std::uint8_t,4>{255,255,255,255};
        if(drop.emissive())++emissiveCount_;
        ++activeCount_;return int(index);
    }
    return -1;
}

void CScreenDroplets::attachMoving(int index) {
    if(index<0||movingCount_>=MaximumMovingDrops)return;
    for(std::size_t slot=0;slot<moving_.size();++slot)if(moving_[slot].index<0) {
        moving_[slot]={index,0.0f};drops_[std::size_t(index)].movingSlot=int(slot);
        ++movingCount_;return;
    }
}

void CScreenDroplets::fillMoving(float amount,eScreenLiquid liquid) {
    if(!std::isfinite(amount)||amount<=0)return;
    const float multiplier=forwardMotionAtThirty_>5.0f?1.5f:1.0f;
    const int count=int(std::min(float(MaximumMovingDrops),std::max(0.0f,amount*20.0f*multiplier)));
    for(int i=0;i<count&&activeCount_<MaximumDrops&&movingCount_<MaximumMovingDrops;++i) {
        const float x=std::floor(randomUnit()*float(width_));
        const float y=std::floor(randomUnit()*float(height_));
        const float size=4.0f+11.0f*randomUnit();
        attachMoving(spawn(x,y,size,2.0f,liquid));
    }
}

void CScreenDroplets::addWater(float strength) {fillMoving(strength,eScreenLiquid::Water);}
void CScreenDroplets::addBlood(float strength,bool infected) {
    fillMoving(strength,infected?eScreenLiquid::InfectedBlood:eScreenLiquid::Blood);
}

void CScreenDroplets::registerSplash(const std::array<float,3>& position,bool validPosition,
    eScreenLiquid liquid) {
    const auto origin=validPosition?position:previousCamera_;
    std::array<float,3> delta{};
    for(std::size_t axis=0;axis<3;++axis) {
        if(!std::isfinite(origin[axis]))return;
        delta[axis]=origin[axis]-previousCamera_[axis];
    }
    if(dropletDot(delta,delta)>=50.0f)return;
    auto& splash=splashes_[liquid==eScreenLiquid::Lava?1u:0u];
    splash.position=origin;splash.tick=14;splash.clock=0.0;
}

void CScreenDroplets::deactivate(std::size_t index) {
    auto& drop=drops_[index];
    if(!drop.active)return;
    if(drop.movingSlot>=0) {
        moving_[std::size_t(drop.movingSlot)]={};--movingCount_;
    }
    if(drop.emissive())--emissiveCount_;
    drop.active=false;drop.movingSlot=-1;--activeCount_;
}

void CScreenDroplets::trace(MovingDrop& moving) {
    if(activeCount_>=MaximumDrops)return;
    const auto drop=drops_[std::size_t(moving.index)];
    moving.distance=0.0f;
    spawn(drop.x,drop.y,4.0f,0.5f,drop.liquid,drop.boatSpray);
}

void CScreenDroplets::clearLensMotion() {
    lensVelocity_={};travelVelocity_={};
    for(auto& moving:moving_)if(moving.index>=0) {
        auto& drop=drops_[std::size_t(moving.index)];
        if(!lensLiquid(drop.liquid))continue;
        drop.velocityX=drop.velocityY=drop.trailLength=0;
        moving.distance=0;moving.segment=-1;moving.segmentTime=0;
    }
}

void CScreenDroplets::advance(float seconds,const CScreenDropletCamera& source) {
    if(!std::isfinite(seconds)||seconds<0)return;
    for(const auto* v:{&source.position,&source.right,&source.up,&source.forward})
        for(const float value:*v)if(!std::isfinite(value))return;
    if(!source.ultraHigh) {
        if(ultraProfile_) {
            clearLensMotion();trails_={};trailCount_=trailCursor_=0;lensRemainder_=0;
            haveLensSample_=false;ultraProfile_=false;
        }
        advanceStep(seconds,source);
        return;
    }
    ultraProfile_=true;
    auto camera=source;
    camera.right=lensBasis(camera.right,{1,0,0});
    camera.up=lensBasis(camera.up,{0,0,1});
    camera.forward=lensBasis(camera.forward,{0,1,0});
    const Vector shift{camera.position[0]-lastLensCamera_.position[0],camera.position[1]-lastLensCamera_.position[1],
        camera.position[2]-lastLensCamera_.position[2]};
    const bool cut=haveLensSample_&&(std::hypot(shift[0],shift[1],shift[2])>std::max(5.f,100.f*seconds)||
        dropletDot(camera.forward,lastLensCamera_.forward)<.55f||dropletDot(camera.up,lastLensCamera_.up)<.55f||
        camera.firstPerson!=lastLensCamera_.firstPerson);
    const bool resumed=haveLensSample_&&!lastLensCamera_.movingEnabled&&camera.movingEnabled;
    if(!haveLensSample_||cut||resumed||seconds>.25f) {
        clearLensMotion();lensRemainder_=0;
        if(cut||seconds>.25f){splashes_={};rainBudget_=sprayBudget_=boatSprayBudget_=0;}
        lastLensCamera_=camera;haveLensSample_=true;
        previousCamera_=camera.position;previousForward_=camera.forward;previousUp_=camera.up;
        haveCamera_=true;
    }
    if(!camera.movingEnabled||!camera.enabled||seconds<=0||seconds>.25f) {
        if(seconds>.25f&&camera.enabled&&camera.movingEnabled)ageDrops(seconds,true);
        lastLensCamera_=camera;
        previousCamera_=camera.position;previousForward_=camera.forward;previousUp_=camera.up;
        return;
    }
    // # Camera orbit is independent of the vehicle or pedestrian moving through the air.
    const bool tracking=camera.travelSource!=-2&&camera.travelSource==lastLensCamera_.travelSource;
    Vector travel{};
    if(tracking)for(unsigned axis=0;axis<3;++axis)
        travel[axis]=(camera.travelPosition[axis]-lastLensCamera_.travelPosition[axis])/seconds;
    const float travelSpeed=std::hypot(travel[0],travel[1],travel[2]);
    if(!tracking||!std::isfinite(travelSpeed)||travelSpeed>100.f) {
        travelVelocity_={};
    } else {
        const float response=1.f-std::exp(-9.f*seconds);
        for(unsigned axis=0;axis<3;++axis)
            travelVelocity_[axis]+=(travel[axis]-travelVelocity_[axis])*response;
    }
    constexpr double tick=1.0/120.0;
    const double accumulated=lensRemainder_+double(seconds);
    const int steps=int(std::floor((accumulated+1.e-8)/tick));
    for(int i=1;i<=steps;++i) {
        const float t=std::clamp(float((double(i)*tick-lensRemainder_)/seconds),0.f,1.f);
        auto sample=camera;
        const auto interpolate=[&](const Vector& from,const Vector& to) {
            return Vector{from[0]+(to[0]-from[0])*t,from[1]+(to[1]-from[1])*t,from[2]+(to[2]-from[2])*t};
        };
        sample.position=interpolate(lastLensCamera_.position,camera.position);
        sample.right=lensBasis(interpolate(lastLensCamera_.right,camera.right),camera.right);
        sample.up=lensBasis(interpolate(lastLensCamera_.up,camera.up),camera.up);
        sample.forward=lensBasis(interpolate(lastLensCamera_.forward,camera.forward),camera.forward);
        advanceStep(float(tick),sample);
    }
    lensRemainder_=std::max(0.0,accumulated-double(steps)*tick);
    lastLensCamera_=camera;
}

void CScreenDroplets::depositTrail(MovingDrop& moving,const CScreenDroplet& drop,
    float oldX,float oldY,float dt,float scale) {
    const float dx=drop.x-oldX,dy=drop.y-oldY;
    const float distance=std::hypot(dx,dy)/scale;
    if(distance<.0002f)return;
    const bool blood=drop.liquid==eScreenLiquid::Blood;
    CScreenDropletTrail* trail=moving.segment>=0?&trails_[std::size_t(moving.segment)]:nullptr;
    if(trail&&(!trail->active||trail->visualSeed!=drop.visualSeed))trail=nullptr;
    if(trail) {
        const float pastX=trail->endX-trail->startX,pastY=trail->endY-trail->startY;
        const float length=std::hypot(pastX,pastY)/scale;
        const float alignment=pastX*dx+pastY*dy;
        const bool bend=length>.65f&&alignment<.88f*length*distance*scale*scale;
        if(length>=std::clamp(drop.size*.46f,2.5f,8.f)||(length>1.f&&moving.segmentTime>.22f)||bend)
            trail=nullptr;
    }
    if(!trail) {
        moving.segment=-1;
        if(moving.distance==0) {moving.originX=oldX;moving.originY=oldY;}
        moving.distance+=distance;
        if(moving.distance<.55f)return;
        moving.segment=int(trailCursor_);trail=&trails_[trailCursor_];
        trailCursor_=(trailCursor_+1)%MaximumTrails;
        if(!trail->active)++trailCount_;
        *trail={};
        trail->startX=moving.originX;trail->startY=moving.originY;
        trail->active=true;trail->boatSpray=drop.boatSpray;trail->liquid=drop.liquid;
        trail->visualSeed=drop.visualSeed;
        trail->width=std::clamp(drop.size*(blood?.26f:.235f),.8f,5.0f);
        trail->lifetime=blood?2.6f:1.12f;
        moving.distance=0;moving.segmentTime=0;
    }
    moving.segmentTime+=dt;
    trail->endX=drop.x;trail->endY=drop.y;trail->age=0;
}

void CScreenDroplets::coalesce(float scale) {
    // # Each candidate visits the adjacent contact cells, independent of screen dimensions.
    static constexpr std::uint32_t bucketCount=2048;
    std::array<int,bucketCount> head;
    std::array<int,MaximumDrops> next;
    head.fill(-1);
    const float cell=28.f*scale;
    const auto bucket=[](int x,int y) {
        return (std::uint32_t(x)*73856093u^std::uint32_t(y)*19349663u)&(bucketCount-1u);
    };
    for(std::size_t i=0;i<drops_.size();++i) {
        auto& incoming=drops_[i];
        if(!incoming.active||!lensLiquid(incoming.liquid)||incoming.trickleTrail)continue;
        const int x=int(std::floor(incoming.x/cell)),y=int(std::floor(incoming.y/cell));
        int nearest=-1;
        float best=1.f;
        for(int row=y-1;row<=y+1;++row)for(int col=x-1;col<=x+1;++col) {
            for(int j=head[bucket(col,row)];j>=0;j=next[std::size_t(j)]) {
                const auto& candidate=drops_[std::size_t(j)];
                if(candidate.liquid!=incoming.liquid||candidate.boatSpray!=incoming.boatSpray)continue;
                const float dx=candidate.x-incoming.x,dy=candidate.y-incoming.y;
                const float contact=(candidate.size+incoming.size)*.30f*scale;
                const float d=(dx*dx+dy*dy)/(contact*contact);
                if(d>=best)continue;
                const float combined=candidate.size*candidate.size*candidate.size+incoming.size*incoming.size*incoming.size;
                if(combined<=32.f*32.f*32.f){best=d;nearest=j;}
            }
        }
        if(nearest<0){
            const auto key=bucket(x,y);next[i]=head[key];head[key]=int(i);continue;
        }
        auto& bead=drops_[std::size_t(nearest)];
        const float a=bead.size*bead.size*bead.size,b=incoming.size*incoming.size*incoming.size;
        const float fraction=b/(a+b);
        bead.x+=(incoming.x-bead.x)*fraction;bead.y+=(incoming.y-bead.y)*fraction;
        bead.velocityX+=(incoming.velocityX-bead.velocityX)*fraction;
        bead.velocityY+=(incoming.velocityY-bead.velocityY)*fraction;
        bead.size=std::min(32.f,std::cbrt(a+b));
        bead.magnification=std::clamp((16.f-bead.size)/12.f,0.f,1.f);
        bead.lifetime=bead.age+std::max(bead.lifetime-bead.age,incoming.lifetime-incoming.age);
        if(bead.movingSlot>=0) {
            auto& moving=moving_[std::size_t(bead.movingSlot)];
            moving.segment=-1;moving.distance=0;
        }
        deactivate(i);
    }
}

void CScreenDroplets::advanceUltraLiquids(float dt,
    const CScreenDropletCamera& camera,const Vector& delta) {
    if(dt<=0||!camera.movingEnabled||!camera.enabled)return;
    const float width=float(width_),height=float(height_);
    const float scale=height/480.f;
    if((lensTick_++&3u)==0u&&activeCount_>1)coalesce(scale);
    Vector inertia{},air{},relativeWind{};
    for(unsigned i=0;i<3;++i) {
        const float v=std::clamp(delta[i]/dt,-70.f,70.f);
        const float previous=lensVelocity_[i];
        lensVelocity_[i]+=(v-previous)*(1.f-std::exp(-12.f*dt));
        inertia[i]=std::clamp((lensVelocity_[i]-previous)/dt,-110.f,110.f);
        const float wind=std::isfinite(camera.windVelocity[i])?camera.windVelocity[i]:0.f;
        air[i]=std::clamp(10.f*wind-.25f*lensVelocity_[i],-30.f,30.f);
        const float travel=camera.travelSource==-2?lensVelocity_[i]:travelVelocity_[i];
        relativeWind[i]=std::clamp(11.f*wind-travel,-65.f,65.f);
    }
    const float yaw=std::clamp(dropletDot(previousForward_,camera.right)/dt,-4.f,4.f);
    const float pitch=std::clamp(-dropletDot(previousForward_,camera.up)/dt,-4.f,4.f);
    const float roll=std::clamp(dropletDot(previousUp_,camera.right)/dt,-4.f,4.f);
    const float forward=std::clamp(dropletDot(lensVelocity_,camera.forward),-45.f,45.f);
    const float headwind=std::clamp(-dropletDot(relativeWind,camera.forward),-55.f,55.f);
    const float pressure=headwind*std::abs(headwind)*.105f;
    const float crosswind=dropletDot(relativeWind,camera.right);
    const float updraft=dropletDot(relativeWind,camera.up);
    const float xForce=-camera.right[2]*72.f-dropletDot(inertia,camera.right)*1.5f+
        dropletDot(air,camera.right)+yaw*26.f;
    const float yForce=camera.up[2]*72.f+dropletDot(inertia,camera.up)*1.5f-
        dropletDot(air,camera.up)+pitch*26.f;
    for(std::size_t i=0;i<drops_.size()&&movingCount_<MaximumMovingDrops;++i) {
        const auto& drop=drops_[i];
        if(drop.active&&lensLiquid(drop.liquid)&&!drop.trickleTrail&&drop.movingSlot<0&&drop.size>=7.f&&drop.age>=.15f)
            attachMoving(int(i));
    }
    for(auto& moving:moving_)if(moving.index>=0) {
        const auto index=std::size_t(moving.index);
        auto& drop=drops_[index];
        if(!drop.active||!lensLiquid(drop.liquid))continue;
        const float x=(drop.x-width*.5f)/height,y=(drop.y-height*.5f)/height;
        float fx=xForce-roll*y*110.f+forward*x,fy=yForce+roll*x*110.f+forward*y;
        const float surface=std::clamp((drop.size-4.f)/11.f,0.f,1.f);
        const bool blood=drop.liquid==eScreenLiquid::Blood;
        float adhesion=(blood?106.f-81.f*surface:81.f-73.f*surface)*
            (std::hypot(drop.velocityX,drop.velocityY)>.7f?.68f:1.f);
        float resistance=0.f;
        if(!blood&&camera.travelSource!=-2) {
            const float seed=float(drop.visualSeed&65535u)/65535.f;
            const float phase=seed*6.2831853f;
            const float path=drop.y/scale;
            const float wetting=.5f+.5f*std::sin(path*.13f+phase*3.f+drop.age*(4.1f+seed*3.f));
            const float pin=std::clamp((wetting-.63f)*3.4f,0.f,1.f);
            const float mobility=.36f+.64f*surface;
            const float sideForce=crosswind*(2.1f+.065f*std::abs(crosswind));
            const float wander=std::sin(path*.105f+phase)+.38f*std::sin(path*.27f-phase);
            fx+=mobility*(sideForce+pressure*x);
            fy+=mobility*(pressure*(y-.19f)-updraft*2.5f+camera.up[2]*78.f);
            fx+=mobility*(camera.up[2]*wander*33.f-camera.right[2]*78.f);
            adhesion=(166.f-144.f*surface)*(.87f+.24f*seed)+pin*(81.f-43.f*surface);
            if(std::hypot(drop.velocityX,drop.velocityY)>1.f)adhesion*=.78f;
            resistance=pin*pin*(12.f-8.f*surface);
        }
        const float force=std::hypot(fx,fy);
        const float release=force>adhesion?1.f-adhesion/force:0.f;
        const float drag=blood?4.80f:(camera.travelSource==-2?1.85f:1.62f+resistance);
        const float decay=std::exp(-drag*dt),time=(1.f-decay)/drag;
        const float accelerationTime=(dt-time)/drag;
        const float oldX=drop.x,oldY=drop.y;
        drop.x+=(drop.velocityX*time+fx*release*accelerationTime)*scale;
        drop.y+=(drop.velocityY*time+fy*release*accelerationTime)*scale;
        drop.velocityX=drop.velocityX*decay+fx*release*time;
        drop.velocityY=drop.velocityY*decay+fy*release*time;
        const float speed=std::hypot(drop.velocityX,drop.velocityY);
        drop.trailLength=std::min(20.f,speed*(blood?.30f:.20f));
        if(drop.color[3]>20)depositTrail(moving,drop,oldX,oldY,dt,scale);
        if(drop.x<0||drop.y<0||drop.x>width||drop.y>height)deactivate(index);
    }
}

void CScreenDroplets::advanceStep(float seconds,const CScreenDropletCamera& camera) {
    if(!std::isfinite(seconds)||seconds<0)return;
    for(const auto* basis:{&camera.position,&camera.right,&camera.up,&camera.forward})
        for(float value:*basis)if(!std::isfinite(value))return;
    if(!camera.boatSprayEligible) {
        if(ultraProfile_&&trailCount_)for(auto& trail:trails_)if(trail.active&&trail.boatSpray){
            trail.active=false;--trailCount_;
        }
        boatSprayBudget_=0.0;
        for(std::size_t index=0;index<drops_.size();++index)
            if(drops_[index].active&&drops_[index].boatSpray)deactivate(index);
    }
    const float dt=std::min(seconds,60.0f);
    std::array<float,3> delta{};
    if(haveCamera_)for(std::size_t axis=0;axis<3;++axis)delta[axis]=camera.position[axis]-previousCamera_[axis];
    previousCamera_=camera.position;haveCamera_=true;
    cameraDistance_=std::sqrt(std::max(0.0f,dropletDot(delta,delta)));
    screenMove_={-dropletDot(camera.right,delta)*10.0f,
        dropletDot(camera.up,delta)*10.0f,dropletDot(camera.forward,delta)*10.0f};
    if(!std::isfinite(cameraDistance_)||!std::isfinite(screenMove_[0])||
        !std::isfinite(screenMove_[1])||!std::isfinite(screenMove_[2])) {
        cameraDistance_=0.0f;screenMove_={};
    }
    const float referenceScale=dt>0?1.0f/(dt*30.0f):0.0f;
    forwardMotionAtThirty_=screenMove_[2]*referenceScale;
    const float distanceAtThirty=cameraDistance_*referenceScale;
    const float lateral=std::hypot(screenMove_[0],screenMove_[1]);
    if(camera.enabled&&!camera.rainBlocked&&std::isfinite(camera.rain)&&camera.rain>0&&dt>0) {
        const float angle=180.0f-std::acos(std::clamp(camera.forward[2],-1.0f,1.0f))*57.295779513f;
        const float amount=(std::max(angle,40.0f)-40.0f)/150.0f*
            std::clamp(camera.rain,0.0f,1.0f)*0.5f;
        const float multiplier=screenMove_[2]*referenceScale>5.0f?1.5f:1.0f;
        const int perReferenceFrame=int(amount*20.0f*multiplier);
        rainBudget_+=double(perReferenceFrame)*double(dt)*30.0;
        const int due=int(std::min(double(MaximumMovingDrops),std::floor(rainBudget_+0.000001)));
        rainBudget_=std::max(0.0,rainBudget_-std::floor(rainBudget_+0.000001));
        for(int i=0;i<due&&activeCount_<MaximumDrops&&movingCount_<MaximumMovingDrops;++i) {
            const float x=std::floor(randomUnit()*float(width_));
            const float y=std::floor(randomUnit()*float(height_));
            attachMoving(spawn(x,y,4.0f+11.0f*randomUnit(),camera.ultraHigh?3.1f:2.f,eScreenLiquid::Water));
        }
    }
    if(camera.enabled&&std::isfinite(camera.sprayStrength)&&camera.sprayStrength>0&&dt>0) {
        const int perReferenceFrame=int(std::min(float(MaximumMovingDrops),camera.sprayStrength*20.0f*
            (forwardMotionAtThirty_>5.0f?1.5f:1.0f)));
        sprayBudget_+=double(perReferenceFrame)*double(dt)*30.0;
        const int due=int(std::min(double(MaximumMovingDrops),std::floor(sprayBudget_+0.000001)));
        sprayBudget_=std::max(0.0,sprayBudget_-std::floor(sprayBudget_+0.000001));
        for(int i=0;i<due&&activeCount_<MaximumDrops&&movingCount_<MaximumMovingDrops;++i) {
            const float x=std::floor(randomUnit()*float(width_));
            const float y=std::floor(randomUnit()*float(height_));
            attachMoving(spawn(x,y,4.0f+11.0f*randomUnit(),2.0f,eScreenLiquid::Water));
        }
    }
    if(camera.enabled&&camera.boatSprayEligible&&std::isfinite(camera.boatSprayStrength)&&
        camera.boatSprayStrength>0&&dt>0) {
        const int perReferenceFrame=int(std::min(float(MaximumMovingDrops),camera.boatSprayStrength*20.0f*
            (forwardMotionAtThirty_>5.0f?1.5f:1.0f)));
        boatSprayBudget_+=double(perReferenceFrame)*double(dt)*30.0;
        const int due=int(std::min(double(MaximumMovingDrops),std::floor(boatSprayBudget_+0.000001)));
        boatSprayBudget_=std::max(0.0,boatSprayBudget_-std::floor(boatSprayBudget_+0.000001));
        for(int i=0;i<due&&activeCount_<MaximumDrops&&movingCount_<MaximumMovingDrops;++i) {
            const float x=std::floor(randomUnit()*float(width_));
            const float y=std::floor(randomUnit()*float(height_));
            attachMoving(spawn(x,y,4.0f+11.0f*randomUnit(),2.0f,
                camera.waterIsLava?eScreenLiquid::Lava:eScreenLiquid::Water,true));
        }
    }
    for(std::size_t index=0;index<splashes_.size();++index) {
        auto& splash=splashes_[index];
        if(splash.tick<0||dt<=0)continue;
        const auto liquid=index==0?eScreenLiquid::Water:eScreenLiquid::Lava;
        constexpr int counts[15]={125,250,500,1000,1000,0,0,0,0,0,0,0,0,0,0};
        splash.clock+=double(dt)*30.0;
        while(splash.tick>=0&&splash.clock+0.000001>=1.0) {
            splash.clock=std::max(0.0,splash.clock-1.0);
            std::array<float,3> separation{};
            for(std::size_t axis=0;axis<3;++axis)separation[axis]=splash.position[axis]-camera.position[axis];
            const float distance=std::sqrt(std::max(0.0f,dropletDot(separation,separation)));
            const float multiplier=std::max(0.0f,1.0f-(distance-5.0f)/15.0f);
            const int count=int(float(counts[splash.tick])*multiplier);
            for(int i=0;i<count&&activeCount_<MaximumDrops;++i) {
                const float x=std::floor(randomUnit()*float(width_));
                const float y=std::floor(randomUnit()*float(height_));
                spawn(x,y,4.0f+11.0f*randomUnit(),10.0f,liquid);
            }
            --splash.tick;
        }
    }
    if(camera.movingEnabled&&camera.enabled&&screenMove_[2]>0&&distanceAtThirty>0.3f) {
        for(auto& moving:moving_)if(moving.index>=0) {
            auto& drop=drops_[std::size_t(moving.index)];
            if(!drop.active) {moving={};--movingCount_;continue;}
            if(camera.ultraHigh&&lensLiquid(drop.liquid))continue;
            if(lateral*referenceScale>0.5f&&!camera.firstPerson) {
                moving.distance+=lateral;
                if(moving.distance>20.0f&&drop.color[3]>100)trace(moving);
                drop.x-=screenMove_[0];drop.y+=screenMove_[1];
            } else {
                const float distance=screenMove_[2]*0.2f;
                float x=drop.x-float(width_)*0.5f+screenMove_[0];
                float y=drop.y-float(height_)*(camera.firstPerson?1.2f:0.5f)-screenMove_[1];
                const float total=std::fabs(x)+std::fabs(y);
                if(total>0.001f) {x/=total;y/=total;}
                moving.distance+=distance;
                if(moving.distance>20.0f&&drop.color[3]>100)trace(moving);
                drop.x+=x*distance;drop.y+=y*distance;
            }
            if(drop.x<0||drop.y<0||drop.x>float(width_)||drop.y>float(height_)) {
                drop.movingSlot=-1;moving={};--movingCount_;
            }
        }
    }
    if(camera.ultraHigh)advanceUltraLiquids(dt,camera,delta);
    previousForward_=camera.forward;previousUp_=camera.up;
    ageDrops(dt,camera.ultraHigh);
}

void CScreenDroplets::ageDrops(float dt,bool ultraHigh) {
    if(ultraHigh)for(auto& trail:trails_)if(trail.active) {
        trail.age+=dt;
        if(trail.age>=trail.lifetime){trail.active=false;--trailCount_;}
    }
    for(std::size_t index=0;index<drops_.size();++index)if(drops_[index].active) {
        auto& drop=drops_[index];drop.age+=dt;
        if(drop.age>=drop.lifetime)deactivate(index);
        else if(ultraHigh&&lensLiquid(drop.liquid)&&!drop.trickleTrail) {
            const float remaining=(drop.lifetime-drop.age)/std::max(.001f,drop.lifetime*.35f);
            drop.color[3]=std::uint8_t(255.0f*std::clamp(remaining,0.0f,1.0f));
        } else drop.color[3]=std::uint8_t(std::clamp(255.0f-drop.age/drop.lifetime*255.0f,0.0f,255.0f));
    }
}

void CScreenDropletPlayback::reset() {
    simulation_.reset();haveFrame_=haveSerials_=false;
    waterSerial_=bloodSerial_=infectedBloodSerial_=lavaSerial_=0;
}

void CScreenDropletPlayback::advance(bool enabled,float gameSeconds,
    std::uint32_t waterSerial,std::uint32_t bloodSerial,float waterStrength,
    float bloodStrength,const CScreenDropletCamera& camera,int width,int height) {
    if(!enabled) {
        reset();waterSerial_=waterSerial;bloodSerial_=bloodSerial;
        infectedBloodSerial_=camera.infectedBloodSerial;lavaSerial_=camera.lavaSerial;haveSerials_=true;return;
    }
    if(!std::isfinite(gameSeconds)||width<=0||height<=0)return;
    simulation_.setViewport(width,height);
    float elapsed=0.0f;
    if(haveFrame_&&gameSeconds>=lastGameSeconds_)elapsed=gameSeconds-lastGameSeconds_;
    else if(haveFrame_) {simulation_.reset();haveSerials_=false;}
    haveFrame_=true;lastGameSeconds_=gameSeconds;
    simulation_.advance(elapsed,camera);
    if(!haveSerials_) {
        waterSerial_=waterSerial;bloodSerial_=bloodSerial;
        infectedBloodSerial_=camera.infectedBloodSerial;lavaSerial_=camera.lavaSerial;haveSerials_=true;
    }
    const std::uint32_t waterEvents=waterSerial-waterSerial_;
    const std::uint32_t bloodEvents=bloodSerial-bloodSerial_;
    const std::uint32_t infectedEvents=camera.infectedBloodSerial-infectedBloodSerial_;
    const std::uint32_t lavaEvents=camera.lavaSerial-lavaSerial_;
    waterSerial_=waterSerial;bloodSerial_=bloodSerial;
    infectedBloodSerial_=camera.infectedBloodSerial;lavaSerial_=camera.lavaSerial;
    if(waterEvents>0&&waterEvents<0x80000000u&&std::isfinite(waterStrength)&&waterStrength>0)
        simulation_.registerSplash(camera.splashPosition,camera.splashPositionValid);
    if(lavaEvents>0&&lavaEvents<0x80000000u&&std::isfinite(camera.lavaStrength)&&camera.lavaStrength>0)
        simulation_.registerSplash(camera.splashPosition,camera.splashPositionValid,eScreenLiquid::Lava);
    if(infectedEvents<0x80000000u)
        for(std::uint32_t event=0;event<std::min(infectedEvents,700u);++event)
            simulation_.addBlood(camera.infectedBloodStrength,true);
    if(bloodEvents<0x80000000u)
        for(std::uint32_t event=0;event<std::min(bloodEvents,700u);++event)
            simulation_.addBlood(bloodStrength);
}
