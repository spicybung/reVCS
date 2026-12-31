// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/animation/SpeechPose.h"

#include "src/animation/SkinBinding.h"
#include "src/animation/AnimManager.h"
#include "src/core/Cheats.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

// # VCS's player and cutscene wardrobe banks use PLR, CSPLR and suffixes 2..14.
inline bool IsVictorHeadModel(std::wstring_view path) {
    const auto separator = path.find_last_of(L"/\\");
    if (separator != path.npos) path.remove_prefix(separator + 1);
    path = path.substr(0, path.find_last_of(L'.'));
    const auto consume = [&](std::wstring_view prefix) {
        if (path.size() < prefix.size()) return false;
        for (size_t i = 0; i < prefix.size(); ++i) {
            wchar_t c = path[i];
            if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
            if (c != prefix[i]) return false;
        }
        path.remove_prefix(prefix.size());
        return true;
    };
    consume(L"cs");
    if (!consume(L"plr")) return false;
    return path.empty() || (path.size() == 1 && path[0] >= L'2' && path[0] <= L'9') ||
        (path.size() == 2 && path[0] == L'1' && path[1] >= L'0' && path[1] <= L'4');
}

inline bool IsVictorCharacterModel(const CModelFile& model) {
    if (IsVictorHeadModel(model.sourcePath())) return true;
    const auto& materials = model.previewMaterialTextureNames();
    const auto has = [&](const char* name) {
        return std::find(materials.begin(), materials.end(), name) != materials.end();
    };
    return has("ig_vance_head_new") || has("ig_vance_hood_head") ||
        (has("cs_vance_head_x") && has("cs_vic_head_details_x"));
}

struct CHeadMotion {
    float speed = 0;
    uint32_t identity = 0;
    bool localPlayer = false;
    CSpeechPose speech{};
    std::array<float,2> gaze{};
    float penanceTime=0;
    bool riderCutscene=false;
};

inline CHeadMotion CutsceneHeadMotion(eHeadMode mode,
    const CAnimFile& animation, uint32_t elapsedMilliseconds, bool playing) {
    if (mode != eHeadMode::Bobbleheads || !playing || animation.tracks().empty()) return {};
    const auto& root = animation.tracks().front();
    if (!(root.channelFlags & 2u) || root.keys.size() < 2) return {};
    const auto next = NextAnimKey(root, elapsedMilliseconds * 0.001f);
    if (next == root.keys.begin() || next == root.keys.end()) return {};
    const auto& before = *(next - 1);
    const float duration = next->time - before.time;
    if (duration <= 0.0001f) return {};
    return {std::hypot(next->tx - before.tx, next->ty - before.ty, next->tz - before.tz) / duration};
}

struct CHeadCheatPose {
    float scale = 1, pitch = 0, roll = 0;
};

inline CHeadCheatPose HeadCheatPose(eHeadMode mode, bool victor,
    CHeadMotion motion, double seconds) {
    switch (mode) {
    case eHeadMode::TinyWorld: return {victor ? 1.0f : 0.45f};
    case eHeadMode::TinyHeads: return {0.45f};
    case eHeadMode::BigHeads: return {1.8f};
    case eHeadMode::Bobbleheads: {
        if (!std::isfinite(motion.speed) || !std::isfinite(seconds) || motion.speed < 0.0f) return {1.8f};
        const float gait = std::clamp((motion.speed - 0.025f) / 3.8f, 0.0f, 1.0f);
        const float amplitude = gait * (2.0f - gait);
        constexpr double tau = 6.283185307179586;
        const double phase = double((motion.identity * 2654435761u) >> 16) * (tau / 65536.0);
        const double stride = std::fmod(seconds, 2.0) * tau + phase;
        // # A small idle sway remains visible at rest. Faster gait adds a second, bounded oscillation.
        return {1.8f, float(0.055 * std::sin(stride) + 0.19 * amplitude * std::sin(2.0 * stride)),
            float(0.038 * std::sin(0.5 * stride + 0.4) + 0.13 * amplitude * std::sin(1.5 * stride + 0.4))};
    }
    default: return {};
    }
}

inline std::string HeadBoneName(const std::string& input) {
    std::string name;
    for (unsigned char letter : input) {
        if (letter >= 'A' && letter <= 'Z') letter = static_cast<unsigned char>(letter - 'A' + 'a');
        if (letter != ' ' && letter != '_' && letter != '-' && letter != '~') name.push_back(char(letter));
    }
    if (name.compare(0, 5, "bip01") == 0) name.erase(0, 5);
    return name;
}

inline bool ScaleHeadGeometry(const std::vector<CModelBone>& bones,
    const std::vector<CModelSkinWeights>& skin, const CSkinBoneBinding& binding,
    const std::vector<CModelPoint>& source, CHeadCheatPose pose,
    std::vector<CModelPoint>& output) {
    const float scale = pose.scale;
    if (scale == 1.0f || !std::isfinite(scale) || scale <= 0.0f ||
        source.empty() || skin.size() != source.size() || bones.empty()) return false;

    size_t head = bones.size();
    for (size_t index = 0; index < bones.size(); ++index) {
        if (HeadBoneName(bones[index].name) == "head") { head = index; break; }
    }
    if (head == bones.size()) {
        bool torso = false, neck = false;
        for (const auto& bone : bones) {
            torso |= bone.boneId == 3;
            neck |= bone.boneId == 4;
        }
        if (torso && neck) for (size_t index = 0; index < bones.size(); ++index) {
            if (bones[index].boneId == 5) { head = index; break; }
        }
    }
    if (head == bones.size()) return false;

    std::vector<bool> headBones(bones.size(), false);
    headBones[head] = true;
    for (size_t index = 0; index < bones.size(); ++index) {
        size_t current = index;
        for (size_t depth = 0; depth < bones.size() && current < bones.size(); ++depth) {
            if (current == head) { headBones[index] = true; break; }
            const uint32_t parent = bones[current].parentIndex;
            if (parent == current || parent == UINT32_MAX) break;
            current = parent;
        }
        if (HeadBoneName(bones[index].name) == "jaw") headBones[index] = true;
    }

    struct WeightedVertex { size_t index; float weight; };
    std::vector<WeightedVertex> influenced;
    double seamX = 0, seamY = 0, seamZ = 0, seamWeight = 0;
    float lowest = std::numeric_limits<float>::max();
    const bool bobbling = pose.pitch != 0 || pose.roll != 0;
    double x = 0.0, y = 0.0, z = 0.0, count = 0.0;
    for (size_t index = 0; index < source.size(); ++index) {
        if (!skin[index].valid) continue;
        float total = 0.0f, headWeight = 0.0f;
        for (uint32_t item = 0; item < std::min(skin[index].influenceCount,
            CModelSkinWeights::MaxInfluences); ++item) {
            const auto& weight = skin[index].influences[item];
            if (!std::isfinite(weight.weight) || weight.weight <= 0.0f) continue;
            total += weight.weight;
            const uint32_t bone = binding.boneIndex(weight);
            if (bone < headBones.size() && headBones[bone]) headWeight += weight.weight;
        }
        if (total <= 0.0f) continue;
        const float amount = std::clamp(headWeight / total, 0.0f, 1.0f);
        if (amount <= 0.0f) continue;
        const auto& point = source[index];
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) return false;
        influenced.push_back({index, amount});
        if (bobbling) {
            // # Vertices shared with the neck locate the pivot in this animation pose.
            const double seam = amount * (1.0f - amount);
            seamX += point.x * seam; seamY += point.y * seam; seamZ += point.z * seam;
            seamWeight += seam;
            lowest = std::min(lowest, point.z);
        }
        x += point.x * amount; y += point.y * amount; z += point.z * amount; count += amount;
    }
    if (count <= 0.0) return false;
    x /= count; y /= count; z /= count;
    output = source;
    const double pivotX = seamWeight > 0 ? seamX / seamWeight : x;
    const double pivotY = seamWeight > 0 ? seamY / seamWeight : y;
    const double pivotZ = seamWeight > 0 ? seamZ / seamWeight : lowest;
    const float cp = std::cos(pose.pitch), sp = std::sin(pose.pitch);
    const float cr = std::cos(pose.roll), sr = std::sin(pose.roll);
    const auto tilt = [&](float& vx, float& vy, float& vz, float weight) {
        const float pitchedY = cp * vy - sp * vz;
        const float pitchedZ = sp * vy + cp * vz;
        const float rolledX = cr * vx + sr * pitchedZ;
        const float rolledZ = -sr * vx + cr * pitchedZ;
        vx += weight * (rolledX - vx);
        vy += weight * (pitchedY - vy);
        vz += weight * (rolledZ - vz);
    };
    for (const auto& entry : influenced) {
        auto& point = output[entry.index];
        const float amount = entry.weight * (scale - 1.0f);
        point.x += float((source[entry.index].x - x) * amount);
        point.y += float((source[entry.index].y - y) * amount);
        point.z += float((source[entry.index].z - z) * amount);
        if (bobbling) {
            float vx = float(point.x - pivotX), vy = float(point.y - pivotY), vz = float(point.z - pivotZ);
            tilt(vx, vy, vz, entry.weight);
            point.x = float(pivotX + vx); point.y = float(pivotY + vy); point.z = float(pivotZ + vz);
            if (point.hasNormal) tilt(point.nx, point.ny, point.nz, entry.weight);
            if (point.hasPs2Normal) tilt(point.ps2Nx, point.ps2Ny, point.ps2Nz, entry.weight);
        }
    }
    return true;
}

inline bool ApplyHeadCheat(const CModelFile& model,
    const std::vector<CModelPoint>& source, eHeadMode mode, bool vcs,
    CHeadMotion motion, double seconds, std::vector<CModelPoint>& output) {
    if (mode == eHeadMode::Normal || (model.modelKind() != eModelKind::PedModel &&
        model.modelKind() != eModelKind::CutsceneModel)) return false;
    const bool victor = (mode == eHeadMode::TinyWorld) &&
        (motion.localPlayer || IsVictorCharacterModel(model));
    const auto pose = HeadCheatPose(mode, victor, motion, seconds);
    if (pose.scale == 1.0f) return false;
    CSkinBoneBinding binding;
    std::string error;
    if (!ResolveSkinBoneBinding(model, binding, error)) return false;
    return ScaleHeadGeometry(model.armatureBones(), model.previewSkinWeights(),
        binding, source, pose, output);
}
