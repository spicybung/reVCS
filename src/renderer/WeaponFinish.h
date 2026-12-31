// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/modelinfo/ModelInfo.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <limits>
#include <string>
#include <vector>

namespace VcsWeaponFinish {

enum class Surface {
    None, BatAlloy, BatWood, BatGrip, GolfClub, GolfClubHd,
    KnifeBlade, KnifeGuard, KnifeHd, ButterflyKnife, Cleaver,
    MachineReceiver, MachineSights, MachineFurniture, MachineBelt, Cartridge,
    PumpRetail, PumpIthaca, ActionBar, Spas, Python, PythonHd, Scope
};

struct Profile {
    std::vector<Surface> materials;
    int bladeAxis = 2;
    float bladeTransition = 0;
    float bladeDirection = 1;
    explicit operator bool() const { return !materials.empty(); }
};

inline float smooth(float low, float high, float value) {
    const float t = std::clamp((value - low) / (high - low), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

inline Surface material(const std::string& name, size_t slot) {
    if (name == "iz_bballbat") return slot == 1 ? Surface::BatGrip : Surface::BatAlloy;
    if (name == "baseballbat") return Surface::BatWood;
    if (name == "ps_golf_club") return Surface::GolfClub;
    if (name == "gclb") return Surface::GolfClubHd;
    if (name == "iz_gun_butknife") return Surface::ButterflyKnife;
    if (name == "iz_gun_trenchknife") return slot == 1 ? Surface::KnifeBlade : Surface::KnifeGuard;
    if (name == "vcsknife") return Surface::KnifeHd;
    if (name == "m249upper") return Surface::MachineReceiver;
    if (name == "m249sights") return Surface::MachineSights;
    if (name == "m249mag" || name == "m249handguard" || name == "m249stock") return Surface::MachineFurniture;
    if (name == "556" || name == "coltpythonbullettex") return Surface::Cartridge;
    if (name == "iz_gun_minim") {
        static constexpr Surface slots[] = {Surface::MachineReceiver, Surface::MachineFurniture,
            Surface::MachineFurniture, Surface::MachineBelt};
        return slot < 4 ? slots[slot] : Surface::None;
    }
    if (name == "chrome_shot") return Surface::PumpRetail;
    if (name == "ithaca") return Surface::PumpIthaca;
    if (name == "actionbar") return Surface::ActionBar;
    if (name == "gun_spas12" || name == "spas12") return Surface::Spas;
    if (name == "gun_python") return Surface::Python;
    if (name == "python357") return Surface::PythonHd;
    if (name == "scope") return Surface::Scope;
    return Surface::None;
}

inline std::array<float, 3> position(const CModelPoint& point) {
    return {point.x, point.y, point.z};
}

// # A cleaver may come from a separate game archive. Locate the broad end of the blade in that mesh's own coordinate system, including reversed axes.
inline bool locateCleaverBlade(const CModelFile& model, Profile& profile) {
    const auto& points = model.previewPoints();
    if (points.empty()) return false;
    std::array<float, 3> low = position(points.front()), high = low;
    for (const auto& point : points) {
        const auto p = position(point);
        for (int axis = 0; axis < 3; ++axis) {
            low[axis] = std::min(low[axis], p[axis]);
            high[axis] = std::max(high[axis], p[axis]);
        }
    }
    std::array<int, 3> axes = {0, 1, 2};
    std::sort(axes.begin(), axes.end(), [&](int a, int b) {
        return high[a] - low[a] > high[b] - low[b];
    });
    const int lengthAxis = axes[0], widthAxis = axes[1];
    const float length = high[lengthAxis] - low[lengthAxis];
    if (length < .001f) return false;
    const float mid = (high[lengthAxis] + low[lengthAxis]) * .5f;
    std::array<float, 2> minWidth = {high[widthAxis], high[widthAxis]};
    std::array<float, 2> maxWidth = {low[widthAxis], low[widthAxis]};
    for (const auto& point : points) {
        const auto p = position(point);
        const size_t half = p[lengthAxis] >= mid ? 1 : 0;
        minWidth[half] = std::min(minWidth[half], p[widthAxis]);
        maxWidth[half] = std::max(maxWidth[half], p[widthAxis]);
    }
    profile.bladeAxis = lengthAxis;
    profile.bladeDirection = maxWidth[1] - minWidth[1] >= maxWidth[0] - minWidth[0] ? 1.f : -1.f;
    profile.bladeTransition = mid;
    return true;
}

inline Profile classify(const CModelFile& model) {
    const auto& path = model.sourcePath();
    const auto slash = path.find_last_of(L"/\\");
    const auto start = slash == std::wstring::npos ? 0 : slash + 1;
    const auto dot = path.find(L'.', start);
    auto stem = path.substr(start, dot == std::wstring::npos ? dot : dot - start);
    for (auto& c : stem) if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
    const bool cleaver = stem == L"cleaver" || stem == L"meatcleaver" || stem == L"butcherknife";
    if (!cleaver && stem != L"bat" && stem != L"golfclub" && stem != L"knifecur" &&
        stem != L"butt_knife" && stem != L"m249" && stem != L"m60" &&
        stem != L"chromegun" && stem != L"shotgspa" && stem != L"python") return {};
    Profile profile;
    if (cleaver && !locateCleaverBlade(model, profile)) return {};
    const auto& names = model.previewMaterialTextureNames();
    bool active = false;
    for (size_t slot = 0; slot < names.size(); ++slot) {
        auto name = names[slot];
        for (auto& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        auto surface = cleaver ? Surface::Cleaver : material(name, slot);
        profile.materials.push_back(surface);
        active |= surface != Surface::None;
    }
    if (!active) return {};
    return profile;
}

inline float strength(const Profile& profile, uint32_t slot, const CModelPoint& point, float u, float v) {
    if (slot >= profile.materials.size()) return 0;
    u -= std::floor(u);
    v -= std::floor(v);
    const float x = point.x, z = point.z;
    switch (profile.materials[slot]) {
    case Surface::BatAlloy: return .58f;
    case Surface::BatWood: return .19f + .09f * smooth(.13f, .22f, z);
    case Surface::BatGrip: return 0;
    case Surface::GolfClub:
    case Surface::GolfClubHd: {
        const bool hd = profile.materials[slot] == Surface::GolfClubHd;
        const float shaft = smooth(hd ? .035f : .07f, hd ? .065f : .10f, z);
        return shaft * (.63f + .20f * smooth(hd ? .56f : .78f, hd ? .60f : .83f, z));
    }
    case Surface::KnifeBlade: return .90f;
    case Surface::KnifeGuard: return .45f * smooth(.085f, .109f, z);
    case Surface::KnifeHd: return u > .692f ? .90f : .42f * smooth(.052f,.065f,z);
    case Surface::ButterflyKnife: return .85f * smooth(.111f,.13f,z);
    case Surface::Cleaver: return .88f * smooth(-.003f,.007f,
        (position(point)[profile.bladeAxis] - profile.bladeTransition) * profile.bladeDirection);
    case Surface::MachineReceiver: return .41f;
    case Surface::MachineSights: return .36f;
    case Surface::MachineFurniture: return 0;
    case Surface::MachineBelt: return .36f;
    case Surface::Cartridge: return .46f;
    case Surface::ActionBar: return .70f;
    case Surface::PumpRetail: {
        // # The chrome and the two pieces of wood share a diffuse atlas.
        const float barrel = smooth(.06f, .078f, z - .204f * x);
        if (slot == 0) return .70f;
        return x > .52f || (x > .17f && v > .40f && v < .67f) ? .58f * barrel : 0;
    }
    case Surface::PumpIthaca: {
        // # Rear stock and slide are separate UV islands on the Ithaca atlas.
        if (x < .14f && v > .155f && v < .71f) return 0;
        if (x > .41f && x < .68f && u < .303f && v > .145f && v < .755f) return 0;
        return .64f;
    }
    case Surface::Spas: {
        const float height = z - .21f * x;
        if (x > .065f && x < .187f && height < .061f) return 0;
        if (x > .32f && x < .62f && height < .085f) return .03f;
        return x < .04f ? .32f : .46f;
    }
    case Surface::Python:
    case Surface::PythonHd: {
        if (x < .164f && z < .1f) return 0;
        if (profile.materials[slot] == Surface::PythonHd &&
            x < .18f && u > .35f && u < .58f && v > .42f && v < .70f) return 0;
        return .76f;
    }
    case Surface::Scope: return .15f;
    default: return 0;
    }
}

}
