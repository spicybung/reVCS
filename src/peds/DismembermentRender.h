// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "HeadFragments.h"
#include "PlayerPed.h"
#include "HeadCheats.h"
#include "src/core/Game.h"
#include "src/renderer/effects/BloodEffects.h"
#include "PedHit.h"

namespace VcsDismemberment {

inline std::array<float, 16> groundFrame(const CModelFile& model,
    const CVector& position, float yaw, float height = 1.8f,float bodyWidth=1.0f) {
    return PedGroundFrame(model.previewPoints(), {position.x, position.y, position.z},
        yaw - 90.0f, PedModelForwardAngle(model), height,bodyWidth);
}

inline void updateHitSpheres(State& state, const CModelFile& model,
    const std::vector<std::array<float, 16>>& bones, const std::array<float, 16>& root,
    float now, const CVector& position, float yaw) {
    state.poseTime = now;
    state.posePosition = position;
    state.poseYaw = yaw;
    std::vector<CScriptWorld::CharacterHitSphere> spheres;
    state.hitSpheres.clear();
    if (!PedHitSpheres(model.armatureBones(), bones, root, spheres)) return;
    state.hitSpheres.reserve(spheres.size());
    for (const auto& sphere : spheres) {
        if (state.removedMask & maskForPiece(sphere.piece)) continue;
        state.hitSpheres.push_back({{sphere.center[0], sphere.center[1], sphere.center[2]},
            sphere.radius, sphere.piece});
    }
}

inline void transformFragment(Mesh& mesh, const std::array<float, 16>& root,
    CVector& center, float& radius) {
    center = {};
    for (auto& point : mesh.points) {
        const float x = point.x, y = point.y, z = point.z;
        point.x = root[0]*x + root[4]*y + root[8]*z + root[12];
        point.y = root[1]*x + root[5]*y + root[9]*z + root[13];
        point.z = root[2]*x + root[6]*y + root[10]*z + root[14];
        const auto transformNormal = [&](float& nx, float& ny, float& nz) {
            const float a = root[0]*nx + root[4]*ny + root[8]*nz;
            const float b = root[1]*nx + root[5]*ny + root[9]*nz;
            const float c = root[2]*nx + root[6]*ny + root[10]*nz;
            const float length = std::hypot(a, b, c);
            if (length > 0.00001f) { nx = a/length; ny = b/length; nz = c/length; }
        };
        if (point.hasNormal) transformNormal(point.nx, point.ny, point.nz);
        if (point.hasPs2Normal) transformNormal(point.ps2Nx, point.ps2Ny, point.ps2Nz);
        center.x += point.x; center.y += point.y; center.z += point.z;
    }
    if (mesh.points.empty()) return;
    const float count = float(mesh.points.size());
    center.x /= count; center.y /= count; center.z /= count;
    float minimumZ = 0;
    for (auto& point : mesh.points) {
        point.x -= center.x; point.y -= center.y; point.z -= center.z;
        minimumZ = std::min(minimumZ, point.z);
    }
    radius = std::clamp(-minimumZ, 0.08f, 0.30f);
}

template<class AssetFactory>
inline bool prepareBody(CGame& runtime, State& state,
    const CModelFile& model, const std::vector<CModelPoint>& pose,
    const std::array<float, 16>& root, Mesh& body, AssetFactory makeAsset,
    const std::array<uint32_t, 6>* clothing = nullptr) {
    if (!state.removedMask || (!runtime.extendedAndSaFeatures &&
        !(runtime.cheats.halloween && state.tyrantSwipe))) return false;
    if (state.sourcePoints != model.previewPoints().data() || state.sourcePointCount != model.previewPoints().size()) {
        state.sourcePoints = model.previewPoints().data();
        state.sourcePointCount = model.previewPoints().size();
        state.body.reset();
        state.preparedMask = 0;
        state.preparationFailed = false;
    }
    if (state.preparationFailed) return false;
    if (state.preparedMask != state.removedMask || !state.body) {
        Surface retained;
        std::array<Surface, 5> parts;
        std::string error;
        if (!prepare(model, state.removedMask, retained, parts, error)) {
            state.preparationFailed = true;
            return false;
        }
        const uint8_t newParts = uint8_t(state.removedMask & ~state.preparedMask);
        std::shared_ptr<const CGameModel> asset;
        if (runtime.elapsed - state.eventTime <= 0.75f) {
            for (size_t part = 0; part < parts.size(); ++part) {
                if (!(newParts & (1u << part))) continue;
                Fragment fragment;
                if (!sample(parts[part], pose, fragment.mesh, &error) || fragment.mesh.triangles.empty()) continue;
                transformFragment(fragment.mesh, root, fragment.position, fragment.radius);
                if (part == 4 && state.shatteredHead) {
                    if (state.emittedHeadDebris) continue;
                    if (runtime.advancedSaAnimations()) {
                        emitHeadFragments(runtime.headFragments, fragment.position, fragment.radius, state.impulse,
                            runtime.visibleArea, uint32_t(state.modelId) ^ uint32_t(runtime.dismembermentSequence));
                        EmitBloodImpact(runtime, fragment.position, 30.0f, nullptr, true, state.infectedBlood);
                        state.emittedHeadDebris = true;
                        continue;
                    }
                    state.shatteredHead = false;
                }
                if (!asset) asset = makeAsset();
                if (!asset) break;
                fragment.asset = asset;
                fragment.tyrantSwipe = state.tyrantSwipe;
                fragment.area = runtime.visibleArea;
                fragment.velocity = state.impulse;
                fragment.velocity.z += 0.2f * float(part % 3);
                fragment.angularVelocity = {60.0f + 11.0f*float(part), 40.0f, 25.0f};
                fragment.remaining = runtime.detachedLimbs.size() > 16 ? 15.0f : 30.0f;
                if (clothing) { fragment.clothingColors = *clothing; fragment.hasClothingColors = true; }
                if (runtime.detachedLimbs.size() >= MaximumFragments)
                    runtime.detachedLimbs.erase(runtime.detachedLimbs.begin());
                EmitBloodImpact(runtime, fragment.position, 30.0f, nullptr, part == 4, state.infectedBlood);
                runtime.detachedLimbs.push_back(std::move(fragment));
            }
        }
        state.body = std::make_shared<Surface>(std::move(retained));
        state.preparedMask = state.removedMask;
    }
    std::vector<CModelPoint> headPose;
    const CHeadMotion motion{-1.0f, 0, &state == &runtime.playerDismemberment};
    const auto& displayPose = ApplyHeadCheat(model, pose, runtime.cheats.headMode,
        runtime.crime.vcs, motion, runtime.elapsed, headPose) ? headPose : pose;
    return sample(*state.body, displayPose, body);
}

inline bool prepareBody(CGame& runtime, State& state,
    const CGameModel& asset, const std::vector<CModelPoint>& pose,
    const std::array<float, 16>& root, Mesh& body,
    const std::array<uint32_t, 6>* clothing = nullptr,eHalloweenSkin skin=eHalloweenSkin::Original) {
    return prepareBody(runtime, state, asset.model, pose, root, body,[&]() {
        auto snapshot=std::make_shared<CGameModel>(asset);
        if(skin==eHalloweenSkin::Alexia) {
            auto& replacements=snapshot->halloweenSkinTextures[size_t(skin)-1];
            for(size_t i=0;i<std::min(replacements.size(),snapshot->images.size());++i)
                if(!replacements[i].rgba.empty())snapshot->images[i]=std::move(replacements[i]);
        }
        return snapshot;
    },clothing);
}

inline void advance(CGame& runtime, const CWorld* world, float seconds) {
    if (!runtime.advancedSaAnimations()) runtime.headFragments.clear();
    if (!runtime.extendedAndSaFeatures) {
        runtime.detachedLimbs.erase(std::remove_if(runtime.detachedLimbs.begin(),runtime.detachedLimbs.end(),
            [&](const Fragment& part) {return !runtime.cheats.halloween || !part.tyrantSwipe;}),
            runtime.detachedLimbs.end());
        runtime.playerDismemberment = {};
        runtime.remoteDismemberment = {};
        for (auto& pedestrian : runtime.pedestrians)
            if (!runtime.cheats.halloween || !pedestrian.dismemberment.tyrantSwipe) pedestrian.dismemberment = {};
        for (auto& item : runtime.missionCombat) item.second.dismemberment = {};
        if (runtime.missionEnvironment)
            for (auto& item : runtime.missionEnvironment->missionCharacters) item.second.dismemberedParts = 0;
        if (!runtime.cheats.halloween) return;
    }
    for (auto& pedestrian : runtime.pedestrians) {
        auto& state = pedestrian.dismemberment;
        if ((pedestrian.health > 0 && state.removedMask) ||
            (state.modelId >= 0 && state.modelId != int32_t(pedestrian.stats.modelId))) state = {};
    }
    if (runtime.missionEnvironment) {
        for (auto& item : runtime.missionEnvironment->missionCharacters) {
            auto& character = item.second;
            const auto combat = runtime.missionCombat.find(item.first);
            if (character.health > 0 && character.dismemberedParts) character.dismemberedParts = 0;
            if (combat == runtime.missionCombat.end()) continue;
            auto& state = combat->second.dismemberment;
            if ((character.health > 0 && state.removedMask) ||
                (state.modelId >= 0 && state.modelId != character.model)) {
                state = {};
                character.dismemberedParts = 0;
            }
        }
    }
    if (!std::isfinite(seconds) || seconds <= 0) return;
    for (auto& piece : runtime.headFragments) {
        if (piece.area != runtime.visibleArea) { piece.remaining = 0; continue; }
        advanceHeadFragment(piece, seconds, [world](const auto& from, const auto& to, auto& normal) {
            uint8_t surface = 0;
            return world ? TraceNativeGround(*world, from, to, surface, &normal) : 1.0f;
        });
    }
    runtime.headFragments.erase(std::remove_if(runtime.headFragments.begin(), runtime.headFragments.end(),
        [](const auto& piece) { return piece.remaining <= 0; }), runtime.headFragments.end());
    for (auto& fragment : runtime.detachedLimbs) {
        fragment.remaining -= seconds;
        if (fragment.area != runtime.visibleArea) { fragment.remaining = 0; continue; }
        if (fragment.resting || fragment.remaining <= 0) continue;
        const unsigned steps = unsigned(std::clamp(std::ceil(seconds / 0.016f), 1.0f, 16.0f));
        const float dt = std::min(seconds, 0.25f) / float(steps);
        for (unsigned step = 0; step < steps && !fragment.resting; ++step) {
            fragment.velocity.z -= 9.81f * dt;
            CVector next{fragment.position.x + fragment.velocity.x*dt,
                fragment.position.y + fragment.velocity.y*dt, fragment.position.z + fragment.velocity.z*dt};
            const float wall = world ? TraceNativeSegment(*world, fragment.position, next) : 1.0f;
            if (wall < 1.0f) {
                const float safe = std::max(0.0f, wall - 0.02f);
                next = {fragment.position.x + (next.x-fragment.position.x)*safe,
                    fragment.position.y + (next.y-fragment.position.y)*safe,
                    fragment.position.z + (next.z-fragment.position.z)*safe};
                fragment.velocity.x *= -0.12f;
                fragment.velocity.y *= -0.12f;
                if (fragment.velocity.z < 0) fragment.velocity.z *= -0.08f;
            }
            uint8_t surface = 0;
            CVector normal{};
            const CVector above{next.x, next.y, std::max(next.z, fragment.position.z)+0.15f};
            const CVector below{next.x, next.y, next.z-fragment.radius-0.12f};
            const float fraction = world ? TraceNativeGround(*world, above, below, surface, &normal) : 1.0f;
            if (fraction < 1.0f) {
                const float floor = above.z + (below.z-above.z)*fraction + fragment.radius;
                if (next.z <= floor && fragment.velocity.z <= 0) {
                    next.z = floor;
                    fragment.velocity.z *= -0.08f;
                    fragment.velocity.x *= 0.60f; fragment.velocity.y *= 0.60f;
                    for (auto& speed : fragment.angularVelocity) speed *= 0.55f;
                    if (std::hypot(fragment.velocity.x, fragment.velocity.y, fragment.velocity.z) < 0.35f) {
                        fragment.velocity = {};
                        fragment.resting = true;
                    }
                }
            }
            fragment.position = next;
            for (size_t axis = 0; axis < 3; ++axis)
                fragment.angles[axis] = std::remainder(fragment.angles[axis] + fragment.angularVelocity[axis]*dt, 360.0f);
        }
    }
    runtime.detachedLimbs.erase(std::remove_if(runtime.detachedLimbs.begin(), runtime.detachedLimbs.end(),
        [](const Fragment& fragment) { return fragment.remaining <= 0; }), runtime.detachedLimbs.end());
}

inline void advance(CGame& runtime, const CWorld& world, float seconds) {
    advance(runtime, &world, seconds);
}

}
