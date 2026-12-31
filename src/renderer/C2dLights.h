// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/DtzArchive.h"
#include "src/extras/LightSettings.h"
#include "src/streaming/World.h"
#include "src/control/ScriptCorona.h"
#include "src/control/RunningScript.h"
#include "src/core/WeatherWetRoads.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>

struct CC2dLightClock {
    uint32_t milliseconds = 0;
    unsigned hour = 12;
    float wetRoads = 0;
    bool vcs = true;
    bool bridgeWarning = false;
    uint32_t nativeFrame = 0;
    float nativeTimeStep = -1;
    bool playerUnderground = false;
};

inline CC2dLightClock C2dClock(uint32_t milliseconds, float hour,
    float wetRoads, bool vcs, bool bridgeWarning = false) {
    if (!std::isfinite(hour)) hour = 12;
    hour = std::fmod(hour, 24.0f);
    if (hour < 0) hour += 24;
    return {milliseconds, unsigned(hour), wetRoads, vcs, bridgeWarning};
}

inline CC2dLightClock C2dClock(const CScriptWorld& env, bool vcs) {
    auto clock = C2dClock(env.gameMilliseconds, env.hour, NativeWetRoads(env.weatherState, vcs), vcs);
    clock.nativeFrame = env.nativeFrameCounter;
    clock.nativeTimeStep = env.nativeScriptTimeStep;
    clock.playerUnderground = env.z <= -50.0f;
    return clock;
}

inline bool C2dBuildingLightEligible(const CDtz2dfxWorldInstance& source,
    float ownerZ, const CC2dLightClock& clock) {
    if (clock.nativeTimeStep < 0 || source.poolHeader != 0x24) return true;
    return clock.playerUnderground ? ownerZ <= -50.0f : ownerZ >= -50.0f;
}

struct CC2dLightActivation {
    bool lit = false;
    bool registerDark = false;
    bool controlsEntityVisibility = false;
};

inline CC2dLightActivation C2dLightActivation(
    const CDtz2dfxEffect& effect, uint16_t entityPhase,
    const CC2dLightClock& clock) {
    CC2dLightActivation result;
    const bool night = clock.hour < 7 || clock.hour >= 19;
    const uint32_t time = clock.milliseconds;
    const uint32_t local = effect.modelEffectIndex;
    const auto flicker = [&](bool indexed) {
        const uint32_t fastPhase = indexed ? uint32_t(entityPhase) << 3 : entityPhase;
        result.lit = ((fastPhase ^ time) & 0x60) != 0;
        result.registerDark = !result.lit;
        if (((entityPhase ^ (time >> 11)) & 3) != 0) result.lit = true;
    };
    switch (effect.lightType) {
    case 0: result.lit = true; break;
    case 1: result.lit = night; break;
    case 2: flicker(false); break;
    case 3:
        if (night || clock.wetRoads > .5f) flicker(false);
        break;
    case 4: result.lit = ((time + (local << 7)) & 0x200) != 0; break;
    case 5: result.lit = night && ((time + (local << 7)) & 0x200) != 0; break;
    case 6: result.lit = ((time + (local << 8)) & 0x400) != 0; break;
    case 7: result.lit = night && ((time + (local << 8)) & 0x400) != 0; break;
    case 8: result.lit = ((time + (local << 9)) & 0x800) != 0; break;
    case 9: result.lit = night && ((time + (local << 9)) & 0x800) != 0; break;
    case 10:
    case 11:
        if (effect.lightType == 10 || night) {
            if (uint8_t(entityPhase) < 17) flicker(true);
            else result.lit = true;
        }
        break;
    case 12: break;
    case 13: result.lit = false; break;
    case 14: result.lit = false; break;
    default: break;
    }
    result.controlsEntityVisibility = (effect.flags & 8) != 0;
    if (result.controlsEntityVisibility) result.registerDark = false;
    return result;
}

struct CC2dObjectLightState {
    bool authored = false;
    bool lit = false;
    bool controlsVisibility = false;
    bool visible = true;

    bool emissionEnabled() const { return !authored || lit; }
    bool placementVisible(bool lightPass) const {
        // The WRLD light pass inherits its IPL visibility, including any authored hours.
        return visible && (!lightPass || !authored || lit);
    }
};

// A draw-frame view of the authored switches, shared by colour, shadow and
// reflection submissions. It is rebuilt from the current clock and entity state.
class CC2dWorldLightState {
public:
    CC2dWorldLightState(const std::vector<CDtz2dfxEffect>& effects,
        const std::vector<CDtz2dfxWorldInstance>& instances,
        const CC2dLightClock& clock) {
        models.reserve(effects.size());
        for (const auto& effect : effects) {
            if (!effect.valid || !effect.isLight || effect.modelIndex < 0) continue;
            models.push_back({uint32_t(effect.modelIndex), effect.modelEffectIndex,
                stateFor(effect, 0, clock, true)});
        }
        merge(models);
        entities.reserve(instances.size());
        for (const auto& instance : instances) {
            if (!instance.valid || instance.effectIndex >= effects.size()) continue;
            const auto& effect = effects[instance.effectIndex];
            if (!effect.valid || !effect.isLight) continue;
            const uint64_t identity = uint64_t(instance.poolHeader) << 32 | instance.poolIndex;
            entities.push_back({identity, effect.modelEffectIndex,
                stateFor(effect, instance.lightPhase, clock, instance.nativeProcessLights &&
                    C2dBuildingLightEligible(instance, instance.entityZ, clock))});
        }
        merge(entities);
    }

    CC2dObjectLightState object(int32_t model, uint32_t poolHeader = 0,
        uint32_t poolIndex = UINT32_MAX) const {
        if (poolHeader && poolIndex != UINT32_MAX) {
            const uint64_t identity = uint64_t(poolHeader) << 32 | poolIndex;
            if (const auto* state = find(entities, identity)) return *state;
        }
        if (model >= 0)
            if (const auto* state = find(models, uint32_t(model))) return *state;
        return {};
    }

private:
    struct Entry {
        uint64_t identity = 0;
        uint32_t effectIndex = 0;
        CC2dObjectLightState state;
    };
    std::vector<Entry> models, entities;

    static CC2dObjectLightState stateFor(const CDtz2dfxEffect& effect,
        uint16_t phase, const CC2dLightClock& clock, bool processLights) {
        CC2dObjectLightState state;
        state.authored = true;
        if (!processLights) return state;
        const auto activation = C2dLightActivation(effect, phase, clock);
        state.lit = activation.lit;
        state.controlsVisibility = activation.controlsEntityVisibility;
        state.visible = !state.controlsVisibility || activation.lit;
        return state;
    }

    static void merge(std::vector<Entry>& entries) {
        const auto compare = [](const Entry& first, const Entry& second) {
            if (first.identity != second.identity) return first.identity < second.identity;
            return first.effectIndex < second.effectIndex;
        };
        bool needsSort = false;
        for (size_t index = 1; index < entries.size(); ++index) {
            const auto& previous = entries[index - 1];
            const auto& current = entries[index];
            if (compare(current, previous)) {
                needsSort = true;
                break;
            }
            if (previous.identity == current.identity && previous.effectIndex == current.effectIndex &&
                (previous.state.authored != current.state.authored || previous.state.lit != current.state.lit ||
                 previous.state.controlsVisibility != current.state.controlsVisibility ||
                 previous.state.visible != current.state.visible)) {
                needsSort = true;
                break;
            }
        }
        if (needsSort) std::sort(entries.begin(), entries.end(), compare);
        size_t output = 0;
        for (size_t index = 0; index < entries.size(); ++index) {
            if (output && entries[output - 1].identity == entries[index].identity) {
                auto& target = entries[output - 1].state;
                const auto& source = entries[index].state;
                target.lit |= source.lit;
                if (!target.controlsVisibility && source.controlsVisibility) {
                    target.controlsVisibility = true;
                    target.visible = source.visible;
                }
            } else {
                if (output != index) entries[output] = entries[index];
                ++output;
            }
        }
        entries.resize(output);
    }

    static const CC2dObjectLightState* find(const std::vector<Entry>& entries, uint64_t identity) {
        const auto found = std::lower_bound(entries.begin(), entries.end(), identity,
            [](const Entry& entry, uint64_t value) { return entry.identity < value; });
        return found != entries.end() && found->identity == identity ? &found->state : nullptr;
    }
};

struct CC2dCorona {
    uint64_t identity = 0;
    CVector position;
    float radius = 0, farClip = 0;
    std::array<uint8_t, 3> color{};
    uint8_t alpha = 0, targetAlpha = 0;
    uint8_t flare = 0, roadReflection = 0;
    bool checkObstacles = false, longDistance = false;
    std::string texture;
};

struct CC2dLightFrame {
    // # The sprite pool is separate from the lamps used for lighting geometry.
    std::array<CC2dCorona, 56> coronas{};
    std::vector<CC2dCorona> propSprites;
    uint32_t milliseconds = 0, nativeFrame = 0;
    bool initialized = false;
    bool vcs = true;
    size_t registered = 0, dropped = 0;
};

inline const CNativeCollisionInstance* C2dLiveInstance(
    const CDtz2dfxWorldInstance& source,const CWorld& world) {
    const uint64_t identity=uint64_t(source.poolHeader)<<32|source.poolIndex;
    const auto instance=std::lower_bound(world.instances.begin(),world.instances.end(),identity,
        [](const CNativeCollisionInstance& entry,uint64_t key) {
            return (uint64_t(entry.poolHeader)<<32|entry.poolIndex)<key;
        });
    return instance!=world.instances.end()&&instance->poolHeader==source.poolHeader&&
        instance->poolIndex==source.poolIndex?&*instance:nullptr;
}

inline bool C2dResolveLightPosition(const CDtz2dfxEffect& effect,
    const CDtz2dfxWorldInstance& source, const CWorld& world,
    CVector& position, const CC2dLightClock& clock = {}) {
    if (source.poolHeader == UINT32_MAX) {
        position = {source.worldX, source.worldY, source.worldZ};
        return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
    }
    const auto* instance=C2dLiveInstance(source,world);
    if (!C2dBuildingLightEligible(source, instance ? instance->matrix[14] : source.entityZ, clock))
        return false;
    if (!instance) {
        position = {source.worldX, source.worldY, source.worldZ};
        return source.atZ >= .96f;
    }
    if (instance->modelId != uint32_t(source.modelIndex) || instance->matrix[10] < .96f) return false;
    const auto& matrix = instance->matrix;
    position = {
        matrix[0] * effect.localX + matrix[4] * effect.localY + matrix[8] * effect.localZ + matrix[12],
        matrix[1] * effect.localX + matrix[5] * effect.localY + matrix[9] * effect.localZ + matrix[13],
        matrix[2] * effect.localX + matrix[6] * effect.localY + matrix[10] * effect.localZ + matrix[14]};
    return true;
}

struct CC2dPointLight {
    CVector position;
    std::array<float,3> color{};
    float radius=0;
    bool wetReflection=false;
    bool muzzleFlash=false;
    bool emergencySiren=false;
    std::array<float,3> direction{};
    bool directional=false;
    bool billboardLamp=false,coronaOnly=false,headlamp=false;
    bool playerFlame=false;
    float coneCosine=.5f;
};

// # Native model-name hashes for the advertising boards billbd1, billbd2 and billbd3.
inline bool C2dBillboardLamp(uint32_t modelHash) {
    return modelHash==0x63449E2Du||modelHash==0xFA4DCF97u||modelHash==0x8D4AFF01u;
}

template<class Selection>
inline void SubmitAeroC2dVolume(Selection& selection,const CC2dPointLight& source,
    const std::array<float,3>& camera,float scale,bool ultraHigh) {
    const std::array<float,3> position{source.position.x,source.position.y,source.position.z};
    auto color=source.color;
    for(auto& channel:color)channel*=scale;
    if(ultraHigh&&source.billboardLamp)
        selection.addCone(position,color,source.radius,camera,{0,0,-1},.75f,false,!source.headlamp);
    else
        selection.add(position,color,source.radius,camera,!source.headlamp);
}

inline bool C2dSourceVisible(const CDtz2dfxWorldInstance& source,
    const CWorld& world) {
    if (source.poolHeader == UINT32_MAX || !world.scriptEnvironment) return true;
    const uint64_t key = uint64_t(source.poolHeader) << 32 | source.poolIndex;
    return !world.scriptEnvironment->invisibleNativeObjects.count(key);
}

inline void AppendAeroModelLights(const std::vector<CDtz2dfxEffect>& effects,
    int32_t model, const std::array<float,16>& matrix, uint32_t identity,
    std::vector<CDtz2dfxWorldInstance>& output) {
    if (model < 0 || matrix[10] < .96f || !std::all_of(matrix.begin(), matrix.end(),
        [](float value) { return std::isfinite(value); })) return;
    for (size_t index = 0; index < effects.size(); ++index) {
        const auto& effect = effects[index];
        if (!effect.valid || !effect.isLight || !effect.hasModelAssociation || effect.modelIndex != model) continue;
        CDtz2dfxWorldInstance instance;
        instance.valid = true;
        instance.effectIndex = uint32_t(index);
        instance.modelIndex = model;
        instance.poolHeader = UINT32_MAX;
        instance.entityOffset = 0x80000000u | (identity & 0x7fffffffu);
        instance.lightPhase = uint16_t(identity);
        instance.worldX = matrix[0]*effect.localX + matrix[4]*effect.localY + matrix[8]*effect.localZ + matrix[12];
        instance.worldY = matrix[1]*effect.localX + matrix[5]*effect.localY + matrix[9]*effect.localZ + matrix[13];
        instance.worldZ = matrix[2]*effect.localX + matrix[6]*effect.localY + matrix[10]*effect.localZ + matrix[14];
        output.push_back(instance);
    }
}

// # Corona size is for the sprite. The point-light range belongs to the world.
template<class Visit>
inline void ForEachC2dPointLight(const std::vector<CDtz2dfxEffect>& effects,
    const std::vector<CDtz2dfxWorldInstance>& instances,const CWorld& world,
    const CC2dLightClock& clock,const CVector& focus,Visit visit,
    bool includeCoronaOnlyGlow=false,int visibleArea=-1,float drawDistance=float(DebugLights.glowDistance)) {
    if(drawDistance<=0||!DebugLights.lampBrightness)return;
    for(const auto& source:instances) {
        if(!source.valid||!source.nativeProcessLights||source.effectIndex>=effects.size()||
            !C2dSourceVisible(source,world))continue;
        const auto& effect=effects[source.effectIndex];
        if(!effect.valid||!effect.isLight||!(effect.red||effect.green||effect.blue))continue;
        float radius=effect.pointLightRange;
        const bool coronaOnly=!std::isfinite(radius)||radius<=0;
        if(coronaOnly) {
            if(!includeCoronaOnlyGlow||!std::isfinite(effect.coronaSize)||
                effect.coronaSize==0||!effect.alpha)continue;
            // Corona-only lamps get a modest local light rather than a
            // billboard. Authored point-light ranges always take priority.
            radius=std::clamp(std::abs(effect.coronaSize)*8.0f,1.5f,12.0f);
        }
        const float limit=drawDistance+radius;
        const float dx=source.worldX-focus.x,dy=source.worldY-focus.y;
        if(std::abs(dx)>limit||std::abs(dy)>limit||dx*dx+dy*dy>limit*limit)continue;
        const auto activation=C2dLightActivation(effect,source.lightPhase,clock);
        if(!activation.lit||activation.controlsEntityVisibility)continue;
        CVector position;
        if(!C2dResolveLightPosition(effect,source,world,position,clock))continue;
        CC2dPointLight light{position,{effect.red/255.f,effect.green/255.f,effect.blue/255.f},
            radius,effect.roadReflection!=0};
        light.billboardLamp=effect.hasModelAssociation&&C2dBillboardLamp(effect.modelHash);
        light.coronaOnly=coronaOnly;
        if(DebugLights.lampBrightness!=100) {
            for(auto& channel:light.color)channel*=float(DebugLights.lampBrightness)/100.f;
        }
        visit(light);
    }
}

inline void VcsUpdateC2dLights(CC2dLightFrame& frame,
    const std::vector<CDtz2dfxEffect>& effects,
    const std::vector<CDtz2dfxWorldInstance>& instances,
    const CWorld& world, const CVector& camera,
    const CC2dLightClock& clock, float spriteSize,
    const std::function<bool(const CVector&, float)>& onScreen,
    const std::function<bool(const CVector&, const CVector&)>& visible,
    const std::vector<CDtz2dfxWorldInstance>* additional = nullptr) {
    if (frame.initialized && clock.milliseconds < frame.milliseconds) frame = {};
    const uint32_t elapsed = frame.initialized ? clock.milliseconds - frame.milliseconds : 0;
    const bool nextFrame = frame.initialized && clock.nativeFrame != frame.nativeFrame;
    const float change = clock.nativeTimeStep >= 0 ? (nextFrame ? 15.0f * clock.nativeTimeStep : 0.0f) :
        float(elapsed) * .75f;
    frame.initialized = true;
    frame.vcs = clock.vcs;
    frame.milliseconds = clock.milliseconds;
    frame.nativeFrame = clock.nativeFrame;
    frame.registered = frame.dropped = 0;
    for (auto& corona : frame.coronas) {
        if (!additional && (corona.identity & (uint64_t(0x80000000u) << 32))) corona = {};
        else corona.targetAlpha = 0;
    }
    if (!std::isfinite(spriteSize) || spriteSize < 0) spriteSize = 1;
    const auto registerSource = [&](const CDtz2dfxWorldInstance& source) {
        if (!source.valid || source.effectIndex >= effects.size()) return;
        const auto& effect = effects[source.effectIndex];
        if(!source.nativeProcessLights)return;
        if (!C2dSourceVisible(source, world)) {
            const uint64_t identity = (uint64_t(source.entityOffset) << 32) | (uint64_t(effect.modelEffectIndex) + 1);
            const auto hidden = std::find_if(frame.coronas.begin(), frame.coronas.end(),
                [&](const auto& value) { return value.identity == identity; });
            if (hidden != frame.coronas.end()) *hidden = {};
            return;
        }
        if (!effect.valid || !effect.isLight || effect.coronaSize <= 0 || effect.coronaFarClip <= 0) return;
        const auto activation = C2dLightActivation(effect, source.lightPhase, clock);
        if (activation.controlsEntityVisibility || (!activation.lit && !activation.registerDark)) return;
        CVector position;
        if (!C2dResolveLightPosition(effect, source, world, position, clock)) return;
        const float dx = position.x - camera.x, dy = position.y - camera.y;
        const float horizontalDistance2 = dx * dx + dy * dy;
        const float farClip=DebugLights.coronaDistance?float(DebugLights.coronaDistance):effect.coronaFarClip;
        if (horizontalDistance2 > farClip * farClip) return;
        // # Registration uses the map plane for far clipping and the full distance for flag 0x10.
        uint8_t targetAlpha = 255;
        if (effect.flags & 0x10) {
            const float dz = position.z - camera.z;
            const float distance2 = horizontalDistance2 + dz * dz;
            if (distance2 < 35.0f * 35.0f) return;
            if (distance2 < 50.0f * 50.0f)
                targetAlpha = uint8_t(255.0f * ((std::sqrt(distance2) - 35.0f) / 15.0f));
        }
        const float radius = effect.coronaSize * spriteSize;
        if (onScreen && !onScreen(position, radius)) return;
        const uint64_t identity = (uint64_t(source.entityOffset) << 32) | (uint64_t(effect.modelEffectIndex) + 1);
        auto slot = std::find_if(frame.coronas.begin(), frame.coronas.end(),
            [&](const auto& value) { return value.identity == identity; });
        if (slot == frame.coronas.end()) {
            if (!targetAlpha) return;
            slot = std::find_if(frame.coronas.begin(), frame.coronas.end(),
                [](const auto& value) { return value.identity == 0; });
            if (slot == frame.coronas.end()) { ++frame.dropped; return; }
            *slot = {};
            slot->identity = identity;
        }
        slot->position = position;
        slot->radius = radius;
        slot->farClip = farClip;
        slot->color = activation.lit ? std::array<uint8_t, 3>{effect.red, effect.green, effect.blue} :
            std::array<uint8_t, 3>{0, 0, 0};
        slot->targetAlpha = targetAlpha;
        slot->flare = effect.flareType;
        slot->roadReflection = effect.roadReflection;
        slot->checkObstacles = (effect.flags & 1) != 0;
        slot->longDistance = (effect.flags & 16) != 0;
        slot->texture = effect.coronaTextureName.empty() ? "coronastar" : effect.coronaTextureName;
        ++frame.registered;
    };
    for (const auto& source : instances) registerSource(source);
    if (additional) for (const auto& source : *additional) registerSource(source);
    for (auto& corona : frame.coronas) {
        if (!corona.identity) continue;
        uint8_t target = corona.targetAlpha;
        if (corona.checkObstacles && visible && !visible(corona.position, camera)) target = 0;
        if (corona.alpha < target) corona.alpha = uint8_t(std::min(float(target), float(corona.alpha) + change));
        else if (corona.alpha > target) corona.alpha = uint8_t(std::max(float(target), float(corona.alpha) - change));
        if (corona.alpha == 0 && corona.targetAlpha == 0) corona = {};
    }
}

inline float C2dCoronaDistanceAlpha(float depth, float farClip) {
    if (!std::isfinite(depth) || !std::isfinite(farClip) || depth <= 0 || farClip <= 0 || depth >= farClip) return 0;
    return depth < farClip * .5f ? 1.0f : 2.0f * (1 - depth / farClip);
}

struct CC2dCoronaSprite {
    CVector position;
    float radius = 0, rotation = 0, alpha = 0;
    std::array<float, 3> color{};
    std::string texture;
    bool depthTest = true, flareGhost = false, spriteOnly = false;
};

inline bool C2dUseSoftGlow(const CC2dCoronaSprite& sprite,
    bool textureAvailable, bool softProfile) {
    return !textureAvailable && (sprite.spriteOnly || softProfile) && !sprite.flareGhost;
}

template<class DrawSprite>
inline void ForEachC2dCoronaSprite(const CC2dLightFrame& frame,
    const float* view, const float* projection, int viewportHeight, DrawSprite draw,float fogginess=0,
    bool onlyPropSprites=false) {
    const auto emit = [&](const CC2dCorona& corona, bool spriteOnly) {
        if (!corona.identity || !corona.alpha) return;
        CCoronaProjection projected;
        if (!ProjectCorona({corona.position.x, corona.position.y, corona.position.z},
            view, projection, projected, corona.farClip, spriteOnly ? 0.035f : 1.5f,
            spriteOnly)) return;
        const float alpha = corona.alpha / 255.0f * CoronaDistanceFade(projected.depth, corona.farClip);
        if (alpha <= 0) return;
        // # A small prop is often viewed from up close. The road-light fade would otherwise hide its glow even after successful projection.
        const float nearFade = spriteOnly ? std::clamp((projected.depth-.12f)/.35f,0.0f,1.0f) :
            std::clamp(projected.biasedDepth - 1.3f, 0.0f, 1.0f);
        CC2dCoronaSprite sprite;
        sprite.position = {projected.center[0], projected.center[1], projected.center[2]};
        const float nativeProjectionScale=std::fabs(projection[5])>1.0e-6f?
            2/std::fabs(projection[5]):1;
        const float fogScale=CoronaFogScale(projected.depth,fogginess);
        sprite.radius = (corona.radius)*projected.depthScale*nativeProjectionScale*fogScale;
        sprite.rotation = 20 / projected.depth;
        sprite.alpha = alpha * nearFade * nearFade;
        sprite.color = {corona.color[0] / 255.0f, corona.color[1] / 255.0f, corona.color[2] / 255.0f};
        const uint8_t nativeAlpha=CoronaFadedAlpha(corona.alpha,projected.depth,corona.farClip);
        {
            sprite.color=CoronaSpriteColor(CoronaFogColor(corona.color,fogScale),
                nativeAlpha,projected.biasedDepth,!spriteOnly);
            sprite.alpha=spriteOnly?nearFade*nearFade:1;
        }
        sprite.texture = corona.texture;
        sprite.depthTest = !corona.checkObstacles;
        sprite.spriteOnly = spriteOnly;
        if(!spriteOnly&&DebugLights.coronaBrightness!=100) {
            if(!DebugLights.coronaBrightness)return;
            for(auto& channel:sprite.color)channel*=float(DebugLights.coronaBrightness)/100.f;
        }
        draw(sprite);
        if (spriteOnly || viewportHeight <= 0 || std::fabs(projection[5]) < 1.0e-6f) return;
        size_t count = 0;
        const auto& flares = CoronaFlares(corona.flare, count,frame.vcs);
        for (size_t index = 0; index < count; ++index) {
            const auto& flare = flares[index];
            const float x = projected.cameraX * (flare.position - 1) * projected.depthScale;
            const float y = projected.cameraY * (flare.position - 1) * projected.depthScale;
            CC2dCoronaSprite ghost = sprite;
            ghost.position = {sprite.position.x + view[0] * x + view[1] * y,
                sprite.position.y + view[4] * x + view[5] * y,
                sprite.position.z + view[8] * x + view[9] * y};
            ghost.radius = 8*flare.size*projected.biasedDepth/
                ((448)*std::fabs(projection[5]));
            ghost.rotation = 0;
            ghost.alpha = alpha * 200 / 256;
            ghost.texture = CoronaTextureName(flare.texture);
            ghost.flareGhost = true;
            for (size_t channel = 0; channel < 3; ++channel)
                ghost.color[channel] *= flare.color[channel] / 256.0f;
            {
                ghost.color=CoronaFlareColor(corona.color,nativeAlpha,flare);
                ghost.alpha=1;
                if(DebugLights.coronaBrightness!=100)
                    for(auto& channel:ghost.color)channel*=float(DebugLights.coronaBrightness)/100.f;
            }
            draw(ghost);
        }
    };
    if (!onlyPropSprites) for (const auto& corona : frame.coronas) emit(corona, false);
    for (const auto& corona : frame.propSprites) emit(corona, true);
}
