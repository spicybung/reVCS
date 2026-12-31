// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/renderer/MeshEffects.h"
#include "src/renderer/RenderPerformance.h"
#include "src/renderer/ShaderProfile.h"
#include "src/renderer/VehicleEnvironment.h"
#include "src/frontend/DisplaySettings.h"
#include "src/frontend/PCHelp.h"
#include "src/control/RunningScript.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>

class CLinuxSession;
class CDtzArchive;
struct CRetailHudAssets;

// # All methods run on the SDL window thread with its OpenGL context current.
class CLinuxRenderer {
public:
    CLinuxRenderer();
    ~CLinuxRenderer();
    CLinuxRenderer(const CLinuxRenderer&) = delete;
    CLinuxRenderer& operator=(const CLinuxRenderer&) = delete;

    bool initialize(CLinuxSession& session, int profile, std::string& error);
    bool setShaderProfile(int profile, std::string& error);
    void prepareCameraVisibility(CLinuxSession& session, int width, int height);
    void draw(CLinuxSession& session, int width, int height);
    void drawEnvironmentControls(CLinuxSession& session);
    void drawWeatherMenu(CLinuxSession& session);
    bool loadScene(CLinuxSession& session,
        const std::array<float, 3>& point, std::string& error);
    bool prepareCredits(CLinuxSession& session,int32_t group,
        std::vector<CScriptWorld::CreditsLine>& lines,std::string& error);
    void shutdown();
    const std::string& status() const;
    const CRetailHudAssets* frontendAssets() const;
    double ps2EnvironmentCaptureMilliseconds() const;
    int shaderProfile() const { return selectedShader; }
    bool graphicsQualityApplies() const;
    float maximumAnisotropy();
    std::string fxaaStatus() const;
    CGraphicsQualitySettings graphicsQuality;
    CRenderPerformance performance;
    bool trails=true;
    bool showWater=true;
    bool fullMapDetail=false;
    bool viewerLod=false;
    bool viewerSlod=false;
    unsigned geometryAoTargetFps=60;
    CMeshEffects meshEffects;
    CVehicleEnvironmentState vehicleEnvironment;
    eAspectRatio aspectRatio = eAspectRatio::Auto;
    bool showBounds=false;
    eWeaponIconColor weaponIconColor=eWeaponIconColor::Original;
    CPcHelpBindings helpBindings;

private:
    struct Resources;
    std::unique_ptr<Resources> resources;
    std::unique_ptr<CRetailHudAssets> frontendArtwork;
    std::string statusMessage;
    int selectedShader = 2;
};
