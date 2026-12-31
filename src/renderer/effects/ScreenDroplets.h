// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

inline bool ScreenDropletFeatureEnabled(bool vcs,bool extendedAndSa,bool aeroLow,
    bool ultraHigh=false) {
    return (extendedAndSa)||aeroLow||ultraHigh;
}

inline bool ScreenDropletsEnabled(bool gameplay,bool playerInWater,bool playerUnderwater) {
    return gameplay&&!(playerInWater&&playerUnderwater);
}

struct CScreenDropletCamera {
    std::array<float,3> position{};
    std::array<float,3> right{1.0f,0.0f,0.0f};
    std::array<float,3> up{0.0f,0.0f,1.0f};
    std::array<float,3> forward{0.0f,1.0f,0.0f};
    std::array<float,3> splashPosition{};
    float rain=0.0f;
    float sprayStrength=0.0f;
    float boatSprayStrength=0.0f;
    bool splashPositionValid=false;
    bool rainBlocked=false;
    bool firstPerson=false;
    bool enabled=true;
    bool movingEnabled=true;
    bool boatSprayEligible=false;
    bool ultraHigh=false;
    bool waterIsLava=false;
    std::uint32_t infectedBloodSerial=0, lavaSerial=0;
    float infectedBloodStrength=0.0f, lavaStrength=0.0f;
    std::array<float,3> windVelocity{};
    std::array<float,3> travelPosition{};
    int travelSource=-2; // -2 untracked, -1 pedestrian, otherwise vehicle slot
};

enum class eScreenLiquid : std::uint8_t { Water, Blood, InfectedBlood, Lava };

struct CScreenDroplet {
    float x=0.0f, y=0.0f;
    float size=4.0f, magnification=1.0f;
    float age=0.0f, lifetime=2.0f;
    std::array<std::uint8_t,4> color{255,255,255,255};
    int movingSlot=-1;
    bool active=false;
    eScreenLiquid liquid=eScreenLiquid::Water;
    bool emissive() const {return liquid==eScreenLiquid::InfectedBlood||liquid==eScreenLiquid::Lava;}
    bool boatSpray=false;
    // # Screen-space velocity and wet trail length use the 480-pixel reference height used by size, so their appearance is independent of resolution.
    float velocityX=0.0f,velocityY=0.0f,trailLength=0.0f;
    bool trickleTrail=false;
    std::uint32_t visualSeed=0;
    float rotation=0.0f;
};

struct CScreenDropletTrail {
    float startX=0,startY=0,endX=0,endY=0,width=0;
    float age=0,lifetime=0;
    eScreenLiquid liquid=eScreenLiquid::Water;
    std::uint32_t visualSeed=0;
    bool active=false,boatSpray=false;
};

inline std::array<float,4> ScreenDropletOverlayColor(const CScreenDroplet& drop) {
    const float alpha=float(drop.color[3])/255.0f;
    return drop.liquid==eScreenLiquid::Blood ? std::array<float,4>{.65f,.015f,.015f,alpha*.65f} :
        std::array<float,4>{.78f,.9f,1.0f,alpha*.2f};
}

struct CScreenDropletVertex {
    float x=0.0f, y=0.0f;
    float maskU=0.0f, maskV=0.0f;
    float sceneU=0.0f, sceneV=0.0f;
};

std::array<CScreenDropletVertex,4> ScreenDropletQuad(
    const CScreenDroplet& drop,int width,int height);
std::array<std::uint8_t,64*64*4> ScreenDropletMask();

std::array<std::uint8_t,64*128*4> EmissiveDropletAtlas();
std::array<CScreenDropletVertex,4> EmissiveDropletQuad(
    const CScreenDroplet& drop,int height);

class CScreenDroplets {
public:
    static constexpr std::size_t MaximumDrops=2000;
    static constexpr std::size_t MaximumMovingDrops=700;
    static constexpr std::size_t MaximumTrails=768;

    void reset();
    void setViewport(int width,int height);
    void addWater(float strength);
    void addBlood(float strength,bool infected=false);
    void registerSplash(const std::array<float,3>& position,bool validPosition=true,
        eScreenLiquid liquid=eScreenLiquid::Water);
    void advance(float seconds,const CScreenDropletCamera& camera);
    void advance(float seconds) {advance(seconds,CScreenDropletCamera{});}
    const std::array<CScreenDroplet,MaximumDrops>& droplets() const {return drops_;}
    std::size_t count() const {return activeCount_;}
    const std::array<CScreenDropletTrail,MaximumTrails>& trails() const {return trails_;}
    std::size_t trailCount() const {return trailCount_;}
    std::size_t emissiveCount() const {return emissiveCount_;}
    std::size_t movingCount() const {return movingCount_;}

private:
    struct MovingDrop {int index=-1;float distance=0.0f;int segment=-1;float segmentTime=0,originX=0,originY=0;};
    void advanceStep(float seconds,const CScreenDropletCamera& camera);
    void ageDrops(float seconds,bool ultraHigh);
    void coalesce(float scale);
    void depositTrail(MovingDrop& moving,const CScreenDroplet& drop,float oldX,float oldY,float dt,float scale);
    void clearLensMotion();
    float randomUnit();
    int spawn(float x,float y,float size,float lifetime,eScreenLiquid liquid,bool boatSpray=false);
    void fillMoving(float amount,eScreenLiquid liquid);
    void attachMoving(int index);
    void deactivate(std::size_t index);
    void trace(MovingDrop& moving);
    void advanceUltraLiquids(float seconds,const CScreenDropletCamera& camera,
        const std::array<float,3>& cameraDelta);
    std::array<CScreenDroplet,MaximumDrops> drops_{};
    std::array<MovingDrop,MaximumMovingDrops> moving_{};
    std::array<CScreenDropletTrail,MaximumTrails> trails_{};
    CScreenDropletCamera lastLensCamera_{};
    std::array<float,3> lensVelocity_{},travelVelocity_{};
    double lensRemainder_=0;
    std::size_t trailCursor_=0,trailCount_=0;
    std::uint32_t spawnSerial_=0,lensTick_=0;
    bool ultraProfile_=false,haveLensSample_=false;
    std::array<float,3> previousCamera_{};
    std::array<float,3> previousForward_{};
    std::array<float,3> previousUp_{};
    std::array<float,3> screenMove_{};
    float cameraDistance_=0.0f;
    float forwardMotionAtThirty_=0.0f;
    double rainBudget_=0.0,sprayBudget_=0.0,boatSprayBudget_=0.0;
    struct Splash {
        std::array<float,3> position{};
        double clock=0.0;
        int tick=-1;
    };
    std::array<Splash,2> splashes_{};
    int width_=640,height_=480;
    std::size_t activeCount_=0,movingCount_=0,emissiveCount_=0;
    bool haveCamera_=false;
    std::uint32_t randomState_=0xD021B25Bu;
};

class CScreenDropletPlayback {
public:
    void reset();
    void advance(bool enabled,float gameSeconds,std::uint32_t waterSerial,
        std::uint32_t bloodSerial,float waterStrength,float bloodStrength,
        const CScreenDropletCamera& camera,int width,int height);
    const CScreenDroplets& simulation() const {return simulation_;}
private:
    CScreenDroplets simulation_;
    bool haveFrame_=false,haveSerials_=false;
    float lastGameSeconds_=0.0f;
    std::uint32_t waterSerial_=0,bloodSerial_=0,infectedBloodSerial_=0,lavaSerial_=0;
};
