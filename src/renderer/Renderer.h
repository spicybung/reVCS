// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

enum class eGraphicsPlatform { Ps2, Psp, Mobile, Desktop };
// # Keep the byte colours in the row until the sky blends the hours/weather.
struct CNativeTimecycleRow {
    std::array<uint8_t,3> ambient{}, objectAmbient{}, directional{}, skyTop{}, skyBottom{};
    std::array<uint8_t,3> ambientBlur{}, objectAmbientBlur{};
    std::array<uint8_t,3> sunCore{}, sunCorona{}, lowCloud{}, cloudTop{}, cloudBottom{};
    uint8_t sunSizeTenths=10, spriteSizeTenths=10, spriteBrightnessTenths=10;
    float farClip = 800, fogStart = 200;
    uint8_t shadowStrength = 0, lightShadowStrength = 0, poleShadowStrength = 0;
    float radiosityIntensity = 0, radiosityLimit = 0, frameGlowIntensity = 0, frameGlowRadius = 0;
    std::array<uint8_t,3> frameFilter{};
    std::array<uint8_t,4> water{31,87,110,199};
};
class CNativeTimecycle {
public:
    bool load(const std::vector<uint8_t>& dtz, bool vcs, std::string& error, bool psp=false);
    bool isLoaded() const { return loaded; }
    bool isVcs() const { return vcsGame; }
    const CNativeTimecycleRow& row(unsigned hour,unsigned weather) const;
private:
    bool loaded = false, vcsGame = false;
    std::array<std::array<CNativeTimecycleRow,24>,8> rows{};
};
std::vector<std::array<uint8_t,3>> NativeClothingPalette(const std::vector<uint8_t>& dtz,bool vcs);
std::vector<std::array<uint8_t,3>> NativeVehiclePalette(const std::vector<uint8_t>& dtz,bool vcs);
bool VehiclePaintRgb(const std::vector<uint8_t>& dtz, bool vcs, int32_t model, int32_t index,
    std::array<uint8_t,3>& color);
inline bool VcsVehiclePaintRgb(const std::vector<uint8_t>& dtz, int32_t model, int32_t index,
    std::array<uint8_t,3>& color) {
    return VehiclePaintRgb(dtz, true, model, index, color);
}
int NativeClothingSlot(uint32_t materialRgba);
uint32_t NativePedMaterialColor(uint32_t materialRgba,
    const std::array<uint32_t,6>& clothingColors);
std::array<uint8_t,4> GraphicsDecode5551(uint16_t packed,eGraphicsPlatform platform);
