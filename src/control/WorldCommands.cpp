// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ScriptHost.h"
#include "src/peds/PlayerPed.h"
#include "ScriptWorld.h"
#include "ScriptObject.h"
#include "src/modelinfo/ModelBounds.h"
#include "src/world/SafehouseGarages.h"

namespace revcs {

void bindWorldCommands(const ScriptHost& host) {
    auto& environment = host.environment;
    auto& runtime = host.runtime;
    auto& archive = host.archive;
    const bool vcs = host.vcs;
    auto& vehicles = host.vehicles;
    auto& pedestrians = host.pedestrians;

    const auto& world = archive.nativeWorld();
    BindVcsScriptPopulationQuery(runtime, world, vehicles, pedestrians);
    BindExplosionModels(environment, archive.unpackedBytes(), vcs);
    environment.objectWorld = &world;
    environment.zones = &world.zones;
    environment.modelIdByName = [&archive](const std::string& name) -> int32_t {
        uint32_t model = 0;
        return archive.findModelIdByName(name, model) && model <= uint32_t(INT32_MAX) ? int32_t(model) : -1;
    };
    environment.modelIdsByNames = [&archive](const std::vector<std::string>& names) {
        return archive.findModelIdsByNames(names);
    };
    environment.nativeModelAvailable = [&archive](int32_t model) {
        return NativeModelAvailable(archive, model);
    };
    environment.nativeModelBaseOffset = [&archive](int32_t model, float& offset) {
        return ReadNativeModelBaseOffset(archive.unpackedBytes(),
            archive.nativeWorld(), model, offset);
    };
    environment.nativeObjectProperties = [&archive, vcs](
        int32_t model, CScriptWorld::Object::DamageState& damage) {
        return ReadObjectProperties(archive.unpackedBytes(), model, damage, vcs);
    };
    environment.nativeObjectBreakableGlass = [&archive](int32_t model) {
        return ObjectIsBreakableGlass(archive.unpackedBytes(), model);
    };
    environment.nativeObjectMeleeDamage = [&archive](int32_t weapon, uint32_t sequence, bool moving) {
        return NativeObjectMeleeDamage(archive.unpackedBytes(), weapon, sequence, moving);
    };
    environment.objectSegmentCollision = [&archive](const std::array<float, 3>& a, const std::array<float, 3>& b) {
        return TraceNativeSegment(archive.nativeWorld(), {a[0], a[1], a[2]}, {b[0], b[1], b[2]});
    };
    environment.objectInWater = [&archive](const CScriptWorld::Object& object) {
        float height = 0;
        return NativeWaterHeight(archive.nativeWorld(), object.x, object.y, height) && object.z < height;
    };
    environment.shadowCollision = [&archive](const std::array<float, 3>& from, const std::array<float, 3>& to,
        std::array<float, 3>& hit) {
        const float fraction = TraceNativeSegmentCategories(archive.nativeWorld(),
            {from[0], from[1], from[2]}, {to[0], to[1], to[2]}, true, false);
        if (fraction >= 1) return false;
        for (size_t axis = 0; axis < 3; ++axis) hit[axis] = from[axis]+(to[axis]-from[axis]) * fraction;
        return true;
    };
    environment.pedestrianLineClear = [&archive](const std::array<float, 3>& from, const std::array<float, 3>& to) {
        return TraceNativeSegment(archive.nativeWorld(),
            {from[0], from[1], from[2]}, {to[0], to[1], to[2]}) >= 1.0f;
    };
    environment.waterHeightAt = [&archive](const std::array<float, 3>& position, float& height) {
        return NativeWaterHeight(archive.nativeWorld(), position[0], position[1], height);
    };
    environment.scriptLineOfSightHit = [&runtime, &archive, &vehicles, &pedestrians](
        const std::array<float, 3>& start,
        const std::array<float, 3>& end, uint32_t mask) {
        return ScriptLineOfSightHit(runtime, archive.nativeWorld(),
            vehicles, pedestrians,
            {start[0], start[1], start[2]}, {end[0], end[1], end[2]}, mask);
    };
    environment.photographLineClear = [&runtime, &archive, &vehicles, &pedestrians](
        int32_t character, const std::array<float, 3>& start,
        const std::array<float, 3>& end) {
        return PhotographLineClear(runtime, archive.nativeWorld(),
            vehicles, pedestrians, character, {start[0], start[1], start[2]},
            {end[0], end[1], end[2]});
    };
    environment.photographVehicleLineClear = [&runtime, &archive, &vehicles, &pedestrians](
        int32_t vehicle, const std::array<float, 3>& start,
        const std::array<float, 3>& end) {
        return PhotographVehicleLineClear(runtime, archive.nativeWorld(),
            vehicles, pedestrians, vehicle, {start[0], start[1], start[2]},
            {end[0], end[1], end[2]});
    };
    environment.prepareGarageDoors = [&archive](const CScriptWorld::Garage& garage,
        CScriptWorld::GarageDoorState& state, std::string& error) {
        return PrepareVcsGarageDoors(archive.unpackedBytes(), archive.nativeWorld(), garage, state, error);
    };
}

}
