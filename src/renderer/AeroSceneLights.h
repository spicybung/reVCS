// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "C2dLights.h"
#include "AeroTrafficLights.h"
#include "src/control/ScriptObject.h"
#include "src/world/ObjectVisibility.h"

template<class Archive, class Environment, class Scene>
inline std::vector<CDtz2dfxWorldInstance> VcsAeroSceneLights(
    const Archive& archive, const Environment& world, const Scene& scene, bool vcs) {
    std::vector<CDtz2dfxWorldInstance> lights;
    const auto& effects = archive.leeds2dfxEffects();
    for (const auto& object : world.objects) {
        if (!object.damage.visible ||
            world.invisibleScriptObjects.count(object.handle) ||
            (!VcsScriptObjectAreaVisible(object.area, world.area))) continue;
        const auto matrix = ScriptObjectMatrix(object.x, object.y, object.z,
            object.rotationX, object.rotationY, object.heading);
        AppendAeroModelLights(effects, object.model, matrix,
            uint32_t(object.handle) & 0x3fffffffu, lights);
    }
    if (world.cutscene.loaded && (world.cutscene.playing || world.cutscene.finished) && scene.ready()) {
        uint32_t actorIndex = 0;
        for (const auto& actor : scene.actors()) {
            std::string name = actor.asset.name;
            const auto separator = name.find_last_of("/\\");
            if (separator != std::string::npos) name.erase(0, separator + 1);
            const auto extension = name.find_last_of('.');
            if (extension != std::string::npos) name.resize(extension);
            const uint32_t hash = AeroTrafficModelHash(name.c_str());
            const auto matching = std::find_if(effects.begin(), effects.end(), [&](const auto& effect) {
                return effect.valid && effect.isLight && effect.hasModelAssociation && effect.modelHash == hash;
            });
            if (matching != effects.end()) {
                auto matrix = actor.entityMatrix;
                {
                    matrix[12] += world.cutscene.offsetX;
                    matrix[13] += world.cutscene.offsetY;
                    matrix[14] += world.cutscene.offsetZ;
                }
                AppendAeroModelLights(effects, matching->modelIndex, matrix,
                    0x40000000u | actorIndex, lights);
            }
            ++actorIndex;
        }
    }
    return lights;
}
