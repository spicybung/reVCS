// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <array>
#include "src/renderer/Lightning.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <cstddef>
#include <string>
#include <string_view>
#include "src/renderer/Renderer.h"
#include "WeatherProfiles.h"
#include "Rainbow.h"
#include "Moon.h"
#include "src/control/ScriptCorona.h"
#include "src/renderer/PSPSun.h"
#include "src/renderer/PSPCloudMotion.h"
#include "src/renderer/PS2Clouds.h"

struct CSkyColor {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;
};

struct CSkyRotation {
    float w = 1.0f;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

inline float SkyViewElevation(const std::array<float,16>& view,
    float horizontalProjection,float verticalProjection,float x,float y) {
    if(!std::isfinite(horizontalProjection)||!std::isfinite(verticalProjection)||
        std::fabs(horizontalProjection)<.000001f||std::fabs(verticalProjection)<.000001f)return 0;
    const float rayX=x/horizontalProjection,rayY=y/verticalProjection;
    const float elevation=(view[8]*rayX+view[9]*rayY-view[10])/std::hypot(rayX,rayY,1.0f);
    return std::isfinite(elevation)?std::clamp(elevation,-1.0f,1.0f):0;
}

enum class eSkyWeather {
    Sunny,
    Cloudy,
    Rainy,
    Foggy
};

// # Blended timecycle state. The sky, fog, water and Aero all read these colours.
struct CSkyState {
    CSkyColor zenith;
    CSkyColor upper;
    CSkyColor horizon;
    CSkyColor lower;
    CSkyColor fog;
    CSkyColor ambient;
    CSkyColor objectAmbient;
    CSkyColor ambientBlur;
    CSkyColor objectAmbientBlur;
    CSkyColor directional;
    CSkyColor sunCore;
    CSkyColor sunCorona;
    CSkyColor moon;
    CSkyColor cloud;
    CSkyColor water{.12f,.34f,.43f,.78f};

    float previewFogStart = 4.0f;
    float previewFarClip = 12.0f;
    float worldFogStart = 200.0f;
    float worldFarClip = 800.0f;
    float sunDirectionX = 0.0f;
    float sunDirectionY = -1.0f;
    float sunDirectionZ = 0.25f;
    float moonDirectionX = 0.0f;
    float moonDirectionY = 1.0f;
    float moonDirectionZ = 0.25f;
    float sunSize = 0.075f;
    float nativeSunSize = 1.0f;
    float spriteSize = 1, spriteBrightness = 1;
    float shadowStrength = 128;
    float radiosityIntensity = 0, radiosityLimit = 0, frameGlowIntensity = 0, frameGlowRadius = 0;
    CSkyColor frameFilter;
    float moonSize = 0.055f;
    float starIntensity = 0.0f;
    float cloudOpacity = 0.0f;
    float cloudOffset = 0.0f;
    float rainIntensity = 0.0f;
    float lightningIntensity = 0.0f;
    float rainOffset = 0.0f;
    float snowIntensity = 0.0f;
    float windStrength = 0.0f, windX = 0.0f, windY = 0.0f;
};

struct CSkyLiveOverrides {
    bool enabled=false;
    float worldFarClip=800.0f;
    float worldFogStart=200.0f;
    float ambientScale=1.0f;
    float directionalScale=1.0f;
};

inline CSkyState ApplySkyLiveOverrides(const CSkyState& source,
    const CSkyLiveOverrides& overrides) {
    CSkyState result=source;
    if(!overrides.enabled)return result;
    if(std::isfinite(overrides.worldFarClip))result.worldFarClip=std::clamp(overrides.worldFarClip,100.0f,2000.0f);
    if(std::isfinite(overrides.worldFogStart))result.worldFogStart=std::clamp(overrides.worldFogStart,0.0f,result.worldFarClip-1.0f);
    const auto scale=[](CSkyColor& color,float factor) {
        if(!std::isfinite(factor))return;
        factor=std::clamp(factor,0.0f,2.0f);
        color.r*=factor;color.g*=factor;color.b*=factor;
    };
    scale(result.ambient,overrides.ambientScale);
    scale(result.objectAmbient,overrides.ambientScale);
    scale(result.directional,overrides.directionalScale);
    return result;
}

class CSky {
public:
    CSky();

    void setEnabled(bool enabled);
    bool isEnabled() const;

    void setTime(float hour);
    float time() const;
    void stepTime(float hours);
    void update(float elapsedSeconds,float nativeTimeStep=-1.0f,uint32_t nativeFrame=0);

    bool loadVcsTimecycle(const std::wstring& filePath, std::string& errorMessage);
    bool loadVcsTimecycleText(const std::string& text, std::string& errorMessage);
    bool hasVcsTimecycle() const;
    bool loadNativeTimecycle(const std::vector<uint8_t>& dtz, bool vcs, bool psp,
        std::string& error, bool activate = true);
    eWeatherProfile weatherProfile() const { return selectedWeatherProfile; }
    void setWeatherProfile(eWeatherProfile profile);
    bool selectWeather(eWeatherProfile profile, unsigned index);
    unsigned selectedWeather() const;
    bool hasWeatherTable(eWeatherProfile profile) const;
    bool weatherPresetAvailable(eWeatherProfile profile, unsigned index) const;
    const char* weatherSource(eWeatherProfile profile) const;
    void setNativeWeather(unsigned index);
    void setNativeArea(unsigned area) { nativeArea=area; }
    void setMoonSize(uint8_t size) { moonSizeStep=size&7u; }
    std::array<float,3> moonAimDirection() const;
    void setNativeWeatherState(unsigned previous, unsigned current, float interpolation, float rain);
    unsigned previousNativeWeather() const { return nativeWeatherPrevious; }
    float nativeWeatherInterpolation() const { return nativeWeatherBlend; }
    float nativeWeatherRain() const { return nativeRainIntensity; }
    void setExtraColours(int index,bool fade);
    float extraColourInterpolation() const { return extraColourWeight; }
    unsigned nativeWeather() const { return nativeWeatherIndex; }
    bool hasNativeTimecycle() const {
        return activeNativeTimecycle().isLoaded();
    }
    bool underwaterExtraColour(std::array<float,3>& color) const;
    void setWindDirection(float degrees);
    float windDirection() const { return windDirectionDegrees; }

    void setSanAndreasStyle(bool enabled);
    void setPspLighting(bool enabled);
    void setPs2Lighting(bool enabled);
    void updateRainbow(VcsRainbow::Game game,bool enabled,uint32_t milliseconds,uint32_t sessionSeed) {
        weatherBow.observe({game,enabled,nativeWeatherPrevious,nativeWeatherIndex,nativeWeatherBlend,
            currentHour,milliseconds,sessionSeed});
    }
    bool isSanAndreasStyle() const { return sanAndreasStyle; }
    const CSkyState& state() const;
    const CSkyLiveOverrides& liveOverrides() const { return editorOverrides; }
    void setLiveOverrides(const CSkyLiveOverrides& overrides) { editorOverrides=overrides; }
    void clearLiveOverrides() { editorOverrides=CSkyLiveOverrides{}; }

    void setUltraHighSkybox(bool value) { ultraHighSkybox=value; }
    void drawBackground(const CSkyRotation& viewRotation, float radius = 100.0f,
        bool useCurrentView = false, float nativeFieldOfView = 0.0f,
        std::optional<uint32_t> previewMilliseconds = std::nullopt,bool showWeatherBow = false) const;
    void updateNativeLightning(uint32_t frame,uint32_t milliseconds,
        const std::array<float,3>& camera,const std::array<float,3>& player);
    void drawWeatherOverlay(bool drawSnow = true, bool drawRain = true) const;
    void drawNativeSunCoronas(bool clearLine,uint32_t milliseconds,float nativeTimeStep,
        bool interior=false,float nativeFieldOfView=0.0f) const;

    struct NativeFlareRaster {
        unsigned width = 0;
        unsigned height = 0;
        std::vector<uint8_t> rgba;
        std::vector<uint8_t> ps2Alpha;
        bool ps2FiveBitColor=false;
        bool valid() const {
            return width >= 4u && height >= 4u && width <= 1024u && height <= 1024u &&
                rgba.size() == size_t(width) * size_t(height) * 4u;
        }
    };
    const NativeFlareRaster& nativeFlareRaster(unsigned type) const;
    void setImprovedLighting(bool enabled) { improvedLightingEnabled=enabled; }
    unsigned improvedLightingTexture(std::string_view name) const;
    uint32_t improvedCoronaMask() const;

    const NativeFlareRaster& nativeCloudRaster(unsigned type) const;
    void releaseNativeFlareGpu() const;

private:
    bool enabled = true;
    bool ultraHighSkybox=false;
    mutable std::array<uint32_t,2> skyboxTextures{};
    mutable std::array<bool,2> skyboxUploadAttempted{};
    void releaseNativeFlareTextures() const;
    bool sanAndreasStyle = false;
    bool pspLighting = false;
    bool ps2Lighting = false;
    VcsRainbow::WeatherBow weatherBow;
    int extraColour=-1,extraColourRow=0;
    bool extraColourFade=false;
    float extraColourWeight=0;
    eSkyWeather currentWeather = eSkyWeather::Sunny;
    unsigned nativeArea=0;
    uint8_t moonSizeStep=VcsMoon::defaultSize;
    CVcsLightning nativeLightning;
    std::array<CVcsRainShelters,2> nativeRainShelters;
    bool usesNativeLightning() const;
    float currentHour = 12.0f;
    float cloudOffset = 0.0f;
    float rainOffset = 0.0f;
    float windDirectionDegrees = 45.0f;
    CSkyState currentState;
    CSkyLiveOverrides editorOverrides;
    mutable CSkyState editorState;

    std::array<std::array<NativeFlareRaster, 14>, WeatherProfileCount> nativeFlareRasters{};
    unsigned nativeFlareRevision = 1u;
    mutable unsigned nativeFlareUploadedRevision = 0u;
    mutable std::array<uint32_t, 14> nativeFlareGpu{};
    bool improvedLightingEnabled=false;
    mutable std::array<uint32_t,4> improvedLightTextures{};
    mutable std::array<bool,4> improvedLightAttempted{};

    mutable uint32_t nativePs2CloudProgram=0;
    mutable std::array<uint8_t,2> nativeSunAlpha{};
    mutable std::array<CVcsSunRegistration,2> nativeSunRegistrations{};
    mutable uint32_t nativeSunMilliseconds=0;
    mutable bool nativeSunInitialized=false;
    mutable CVcsPspSunState nativePspSunState;
    mutable uint32_t nativePspSkyRandomState=1;
    mutable uint32_t nativePs2SkyRandomState=1;
    CVcsPspCloudMotion nativePspCloudMotion;
    uint32_t nativePspCloudFrame=0;
    bool nativePspCloudFrameInitialized=false;
    mutable float nativePspCameraHeading=0;
    mutable bool nativePspSunBlocked=false,nativePspPendingSunBlocked=false;
    CVcsPs2CloudMotion nativePs2CloudMotion;
    uint32_t nativePs2CloudFrame=0;
    bool nativePs2CloudFrameInitialized=false;
    mutable float nativePs2CameraHeading=0;
    mutable bool nativePs2SunBlocked=false,nativePs2PendingSunBlocked=false;
    void readNativeFlareRasters(const std::vector<uint8_t>& dtz, eWeatherProfile profile);
    unsigned nativeFlareGpuTexture(unsigned type) const;
    bool drawNativeCelestial(float x,float y,float z,float radius,float size,
        const CSkyColor& color,unsigned type) const;
    std::array<uint8_t,3> nativePs2SkyColor(
        std::array<uint8_t,3> CNativeTimecycleRow::* member) const;

    struct TimecycleRow {
        CSkyColor ambient;
        CSkyColor objectAmbient;
        CSkyColor ambientBlur;
        CSkyColor objectAmbientBlur;
        CSkyColor directional;
        CSkyColor skyTop;
        CSkyColor skyBottom;
        CSkyColor sunCore;
        CSkyColor sunCorona;
        CSkyColor lowCloud;
        CSkyColor topCloud;
        CSkyColor bottomCloud;
        CSkyColor water{.12f,.34f,.43f,.78f};
        float sunSize = 1.0f;
        float spriteSize = 1, spriteBrightness = 1;
        float shadowStrength = 128;
        float radiosityIntensity = 0, radiosityLimit = 0, frameGlowIntensity = 0, frameGlowRadius = 0;
        CSkyColor frameFilter;
        float farClip = 800.0f;
        float fogStart = 200.0f;
    };

    std::array<std::array<TimecycleRow, 24>, 8> vcsTimecycleRows{};
    std::array<uint32_t, 8> vcsTimecycleRowCounts{};
    bool vcsTimecycleLoaded = false;
    eWeatherProfile selectedWeatherProfile = eWeatherProfile::VcsPs2;
    std::array<CNativeTimecycle, WeatherProfileCount> nativeTimecycles;
    const CNativeTimecycle& activeNativeTimecycle() const {
        return nativeTimecycles[unsigned(selectedWeatherProfile)];
    }
    struct NativeWeatherSelection {
        unsigned previous = 0, current = 0;
        float interpolation = 0, rain = 0;
    };
    std::array<NativeWeatherSelection, WeatherProfileCount> nativeSelections{};
    unsigned nativeWeatherIndex = 0;
    unsigned nativeWeatherPrevious = 0;
    float nativeWeatherBlend = 0;
    float nativeRainIntensity = 0;

    CSkyState evaluateSanAndreasState() const;
    void evaluateState();
    CSkyState evaluateVcsTimecycleState() const;
    void applyNativeWeatherEffects(CSkyState& state) const;
};
