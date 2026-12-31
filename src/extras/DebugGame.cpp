// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DebugGame.h"
#include "src/control/ScriptVehicleCapacity.h"
#include "src/control/TheScripts.h"
#include "src/control/scm/ScriptFile.h"
#include "src/core/Game.h"
#include "src/frontend/Wardrobe.h"
#include "src/peds/GangResponse.h"
#include "src/streaming/DtzArchive.h"
#include "src/vehicles/VehiclePassengers.h"
#include "src/weapons/Weapon.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <iterator>
#include <utility>

namespace {
struct CSpawnChoice {
    uint32_t model = 0;
    int firstColour = -1, secondColour = -1;
    int32_t lastHandle = -1;
};

CSpawnChoice spawn;
int selectedMission = 0;

CVehicle* PlayerCar(CDebugGame& game) {
    const int slot = game.runtime.occupiedVehicle;
    if (slot < 0 || size_t(slot) >= game.runtime.vehicles.size() || size_t(slot) >= game.vehicles.size())
        return nullptr;
    return &game.runtime.vehicles[slot];
}

CScriptWorld::VehicleScriptState* ScriptCar(CDebugGame& game, const CVehicle& car) {
    const auto found = game.world.missionVehicles.find(car.scriptHandle);
    if (found == game.world.missionVehicles.end() || found->second.deleted) return nullptr;
    return &found->second;
}

void FixCar(CDebugMenu& menu, CDebugGame& game) {
    auto* car = PlayerCar(game);
    if (!car) {
        menu.Message("Get in a vehicle first.");
        return;
    }
    ExtinguishGameVehicle(game.runtime, size_t(game.runtime.occupiedVehicle));
    car->health = 1000;
    car->wrecked = car->charred = car->visiblyDamaged = false;
    car->engineOn = true;
    car->engineFireTime = car->engineFireParticleTime = 0;
    car->engineFireSpent = false;
    car->fireSource = {};
    car->delayedExplosionTime = -1;
    car->delayedExplosionSource = {};
    car->panelDamage = {};
    car->lightDamage = {};
    car->doorDamage = {};
    car->doorOpenRatios = {};
    car->bonnetOpenRatio = car->bootOpenRatio = car->bootAngularVelocity = 0;
    car->tyreStatus = {};
    car->tyres = {};
    car->wheelTyreStates.fill(VcsVehicleContact::TyreState::Rolling);
    car->wheelTyreSlip = {};
    car->tyreForcesApplied = false;
    car->nativeRest = {};
    if (auto* state = ScriptCar(game, *car)) {
        state->health = car->health;
        state->alive = state->engineOn = true;
        state->wrecked = state->visiblyDamaged = false;
        state->healthChangedByScript = true;
        state->tyreStatus = {};
        state->burstTyreForcesMask = 0;
        state->panelDamage = {};
        state->lightDamage = {};
        state->doorDamage = {};
        state->doorOpenRatios = {};
        state->bootAngularVelocity = 0;
        state->tyresChangedByScript = state->doorsChangedByScript = false;
    }
    menu.Message("Vehicle fixed.");
}

bool PlaceCar(CDebugGame& game, CVehicle& car, const CVector& position) {
    auto& actor = game.vehicles[size_t(game.runtime.occupiedVehicle)];
    auto placed = actor;
    placed.position = position;
    if (car.nativeDefinition.domain == eVehicleDomain::Road) {
        auto upright = car;
        upright.bodyPitch = upright.bodyRoll = 0;
        upright.suspension = 0;
        if (!PlaceParkedRoadVehicle(upright, placed, game.archive.nativeWorld())) return false;
        car = std::move(upright);
    }
    actor = placed;
    car.speed = car.lateralSpeed = car.verticalSpeed = car.yawVelocity = 0;
    car.suspensionVelocity = car.springRollVelocity = car.springPitchVelocity = 0;
    car.nativeRest = {};
    car.playerExitAnchor.reset();
    car.contactsValid = false;
    car.wheelTravelInitialized = false;
    if (auto* state = ScriptCar(game, car)) {
        state->x = actor.position.x;
        state->y = actor.position.y;
        state->z = actor.position.z;
        state->speed = 0;
        state->velocity = {};
        state->angularVelocity = {};
        state->rotation = {car.bodyRoll - car.roadRoll, car.bodyPitch + car.roadPitch, actor.yaw - 90.f};
    }
    return true;
}

void MovePlayer(CDebugGame& game, const CVector& position) {
    game.x = game.world.x = position.x;
    game.y = game.world.y = position.y;
    game.z = game.world.z = position.z;
    game.runtime.playerPosition = position;
    game.runtime.verticalSpeed = 0;
    game.runtime.grounded = true;
    game.runtime.jumpLaunching = false;
    game.runtime.jumpHorizontalValid = false;
    ResetStoriesCamera(game.camera, position, game.heading + 180.f);
}

void Teleport(CDebugMenu& menu, CDebugGame& game) {
    const auto& point = game.runtime.pauseMapWaypoint;
    if (!point.active) {
        menu.Message("Set a waypoint on the map first.");
        return;
    }
    if (game.runtime.visibleArea != 0 || game.runtime.entryTransition >= 0 || game.world.cutscene.playing) {
        menu.Message("Go outside first.");
        return;
    }
    auto* car = PlayerCar(game);
    CVector destination{point.x, point.y, 0};
    const bool byBoat = car && car->nativeDefinition.domain == eVehicleDomain::Water;
    const bool reached = byBoat
        ? NativeWaterHeight(game.archive.nativeWorld(), point.x, point.y, destination.z)
        : game.world.groundHeightAt && game.world.groundHeightAt({point.x, point.y, 1000.f}, destination.z);
    if (!reached || !std::isfinite(destination.z)) {
        menu.Message(byBoat ? "Choose a spot on the water." : "Choose a spot on the ground.");
        return;
    }
    if (car) {
        if (!PlaceCar(game, *car, destination)) {
            menu.Message("There is no room for this vehicle there.");
            return;
        }
        destination = game.vehicles[size_t(game.runtime.occupiedVehicle)].position;
    }
    MovePlayer(game, destination);
    menu.Close();
}

void SpawnCar(CDebugMenu& menu, CDebugGame& game, uint32_t model) {
    auto& world = game.world;
    if (!world.constructMissionVehicle || !ScriptVehicleCapacityAvailable(world.missionVehicles, 256) ||
        world.nextMissionVehicleHandle < 1 || world.nextMissionVehicleHandle == INT32_MAX ||
        world.missionVehicles.count(world.nextMissionVehicleHandle)) {
        menu.Message("There is no room for another vehicle.");
        return;
    }
    const float angle = game.heading * .01745329252f;
    CScriptWorld::VehicleScriptState state;
    state.model = int32_t(model);
    state.x = game.x + std::cos(angle) * 8.f;
    state.y = game.y + std::sin(angle) * 8.f;
    state.z = game.z;
    state.heading = game.heading - 90.f;
    state.persistent = false;
    state.primaryColor = spawn.firstColour;
    state.secondaryColor = spawn.secondColour;
    const int32_t handle = world.nextMissionVehicleHandle++;
    auto& car = world.missionVehicles.emplace(handle, state).first->second;
    // # Use the same model, wheels and seats as a car created by a mission.
    const int type = world.vehicleNativeType ? world.vehicleNativeType(handle) : -1;
    car.bikeStandingOverride = type == 6 || type == 8;
    float floor = 0;
    if (world.groundHeightAt && world.groundHeightAt({car.x, car.y, game.z + 5.f}, floor))
        car.z = floor;
    float water = 0;
    if (NativeWaterHeight(game.archive.nativeWorld(), car.x, car.y, water) && water > car.z)
        car.z = water;
    std::string error;
    if (!world.constructMissionVehicle(handle, error)) {
        world.missionVehicles.erase(handle);
        menu.Message("This vehicle could not be placed here.");
        return;
    }
    if (car.spawnedSlot < 0 || size_t(car.spawnedSlot) >= game.vehicles.size() ||
        size_t(car.spawnedSlot) >= game.runtime.vehicles.size() ||
        game.runtime.vehicles[car.spawnedSlot].scriptHandle != handle) {
        car.deleted = true;
        menu.Message("No free vehicle slots.");
        return;
    }
    auto& vehicle = game.runtime.vehicles[car.spawnedSlot];
    auto& actor = game.vehicles[car.spawnedSlot];
    if (vehicle.nativeDefinition.domain == eVehicleDomain::Road &&
        PlaceParkedRoadVehicle(vehicle, actor, game.archive.nativeWorld()))
        car.z = actor.position.z;
    if (spawn.firstColour >= 0) vehicle.primaryColor = spawn.firstColour;
    if (spawn.secondColour >= 0) vehicle.secondaryColor = spawn.secondColour;
    spawn.lastHandle = handle;
    menu.Message("Vehicle spawned.");
}

void ChangeColour(CDebugGame& game, bool first, int direction) {
    int& value = first ? spawn.firstColour : spawn.secondColour;
    value = (value + direction + 258) % 257 - 1;
    const auto found = game.world.missionVehicles.find(spawn.lastHandle);
    if (found == game.world.missionVehicles.end() || found->second.deleted) return;
    auto& state = found->second;
    if (state.spawnedSlot < 0 || size_t(state.spawnedSlot) >= game.runtime.vehicles.size()) return;
    auto& vehicle = game.runtime.vehicles[state.spawnedSlot];
    if (vehicle.scriptHandle != spawn.lastHandle) return;
    if (first) state.primaryColor = vehicle.primaryColor = value;
    else state.secondaryColor = vehicle.secondaryColor = value;
}

std::string Stem(std::string name) {
    const auto dot = name.find_last_of('.');
    if (dot != std::string::npos) name.resize(dot);
    for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    return name;
}

void AddSpawnOptions(CDebugMenu& menu, CDebugGame& game) {
    struct VehicleName {
        uint32_t id;
        std::string name;
    };
    std::vector<VehicleName> models;
    for (const auto& field : game.archive.headerFields()) {
        if (field.name != "IdeCount" || field.value > 200000) continue;
        // # Both versions of VCS use 170 to 280 for vehicles.
        for (uint32_t id = 170; id <= 280 && id < field.value; ++id) {
            if (game.archive.nativeModelInfoType(id) != eNativeModelInfoType::Vehicle) continue;
            size_t index = 0;
            std::string name;
            if (!game.archive.findModelDirEntryByModelId(id, index, name)) continue;
            name = Stem(name);
            if (name != "chopper" && name != "airtrain")
                models.push_back({id, std::move(name)});
        }
        break;
    }
    if (models.empty()) return;
    auto selected = std::find_if(models.begin(), models.end(), [](const auto& model) {
        return model.id == spawn.model;
    });
    if (selected == models.end()) {
        selected = std::find_if(models.begin(), models.end(), [](const auto& model) {
            return model.name == "landstal";
        });
        if (selected == models.end()) selected = models.begin();
        spawn.model = selected->id;
    }
    const auto next = std::next(selected) == models.end() ? models.front().id : std::next(selected)->id;
    const auto previous = selected == models.begin() ? models.back().id : std::prev(selected)->id;
    menu.AddValue("Spawn", "Spawn Car ID", std::to_string(selected->id) + "  " + selected->name,
                  [next, previous](int change) { spawn.model = change > 0 ? next : previous; });
    menu.AddAction("Spawn", "Spawn Car", [&] { SpawnCar(menu, game, spawn.model); });
    const auto colour = [](int value) { return value < 0 ? "Default" : std::to_string(value); };
    menu.AddValue("Spawn", "First colour", colour(spawn.firstColour),
                  [&](int direction) { ChangeColour(game, true, direction); });
    menu.AddValue("Spawn", "Second colour", colour(spawn.secondColour),
                  [&](int direction) { ChangeColour(game, false, direction); });

    static constexpr struct { const char* name; const char* model; } shortcuts[] = {
        {"Stinger", "stinger"}, {"Infernus", "infernus"}, {"Cheetah", "cheetah"},
        {"Banshee", "banshee"}, {"Esperanto", "esperant"}, {"Stallion", "stallion"},
        {"Sabre Turbo", "sabretb"}, {"Comet", "comet"}, {"Taxi", "taxi"}, {"Police", "policem"},
        {"Enforcer", "enforce"}, {"BF Injection", "bfinject"}, {"Maverick", "maverick"},
        {"Hunter", "hunter"}, {"Rhino", "rhino"}, {"Firetruck", "firetruk"}, {"Predator", "predator"},
        {"PCJ 600", "pcj600"}, {"Faggio", "faggio"}, {"Freeway", "freeway"}, {"Jet Ski", "jetski"},
        {"Deluxo", "deluxo"}, {"Cuban Hermes", "cuban"}, {"Cholo Sabre", "chollo"},
        {"Gang Burrito", "gangbur"}, {"FBI Rancher", "fbiran"}
    };
    for (const auto& shortcut : shortcuts) {
        const auto match = std::find_if(models.begin(), models.end(),
                                        [&](const auto& row) { return row.name == shortcut.model; });
        if (match == models.end()) continue;
        auto action = [&, id = match->id] { SpawnCar(menu, game, id); };
        menu.AddAction("Spawn", std::string("Spawn ") + shortcut.name, action);
        if (match->name == "rhino") menu.AddAction("Cheats", "Tank", action);
    }
}

void AddMissionOptions(CDebugMenu& menu, CDebugGame& game) {
    const auto& missions = game.script.missions();
    if (missions.empty()) return;
    const int count = int(missions.size());
    selectedMission = std::clamp(selectedMission, 0, count - 1);
    const auto& mission = missions[selectedMission];
    const auto& name = mission.name.empty() ? mission.scriptName : mission.name;
    menu.AddValue("Game", "Select mission", std::to_string(selectedMission) + "  " + name,
                  [count](int direction) { selectedMission = (selectedMission + count + direction) % count; });
    menu.AddAction("Game", "Start selected mission", [&] {
        if (game.world.cutscene.playing || game.runtime.entryTransition >= 0) {
            menu.Message("Finish the current scene first.");
            return;
        }
        if (game.program.startSelectedMission(game.script, selectedMission, game.mission, game.world,
                                              true, game.mission.vcsOpcodePlatform)) {
            menu.Close();
        } else {
            menu.Message("This mission cannot be started.");
        }
    });
}

void ChangePlayer(CDebugMenu& menu, CDebugGame& game) {
    auto& world = game.world;
    if (!world.replaceCharacterSkin || world.cutscene.playing || game.runtime.occupiedVehicle >= 0) {
        menu.Message("Change clothes while on foot.");
        return;
    }
    const auto& outfits = VcsWardrobe::models;
    const auto current = Stem(world.playerOutfit);
    size_t index = 0;
    while (index < outfits.size() && Stem(outfits[index]) != current) ++index;
    const auto outfit = Stem(outfits[index == outfits.size() ? 0 : (index + 1) % outfits.size()]);
    std::string error;
    if (!world.replaceCharacterSkin(0, outfit, true, error)) {
        menu.Message("This outfit is unavailable.");
        return;
    }
    world.playerOutfit = outfit;
    world.characterSkins[0] = outfit;
    menu.Message("Outfit changed.");
}

void ArmPedestrians(CDebugMenu& menu, CDebugGame& game) {
    auto& runtime = game.runtime;
    const auto pistol = std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
                                     [](const auto& weapon) { return weapon.nativeId == 19; });
    if (pistol == runtime.weapons.end()) {
        menu.Message("The pistol is unavailable.");
        return;
    }
    unsigned armed = 0;
    for (auto& ped : runtime.pedestrians) {
        if (ped.health <= 0 || ped.scriptHandle >= 0 || ped.weapon != 0 || ped.populationFadeOut) continue;
        ped.weapon = size_t(pistol - runtime.weapons.begin());
        ped.ammunition = 60;
        ped.magazine = std::min(pistol->clipSize, ped.ammunition);
        ++armed;
    }
    menu.Message(armed ? "Pedestrians armed." : "No unarmed pedestrians nearby.");
}

void Mayhem(CDebugMenu& menu, CDebugGame& game) {
    const CVector player{game.x, game.y, game.z};
    const size_t count = std::min(game.pedestrians.size(), game.runtime.pedestrians.size());
    unsigned affected = 0;
    for (size_t index = 0; index < count; ++index) {
        auto& ped = game.runtime.pedestrians[index];
        const auto& point = game.pedestrians[index].position;
        if (ped.scriptHandle >= 0 || ped.health <= 0 || ped.water.active || ped.populationFadeOut ||
            ped.serviceRole != eServiceRole::Civilian || ped.serviceVehicleIdentity || ped.emergencyScriptOwned ||
            std::hypot(point.x - game.x, point.y - game.y, point.z - game.z) > 60.f) continue;
        if (AmbientGangAvailable(ped)) {
            ped.clearFlee();
            ped.clearGunThreat();
            ped.hostile = true;
            ped.personallyProvoked = true;
            ped.state = ePedState::Combat;
        } else if (!ped.hostile) {
            ped.startFlee(player, 20.f);
        }
        ++affected;
    }
    if (affected) menu.Close();
    else menu.Message("No pedestrians nearby.");
}

void PickUpChicks(CDebugMenu& menu, CDebugGame& game) {
    auto& runtime = game.runtime;
    auto& world = game.world;
    auto* car = PlayerCar(game);
    if (!car || runtime.playerVehicleSeat >= 0 || car->health <= 0 || car->wrecked ||
        (car->nativeDefinition.nativeType != 0 && !car->nativeDefinition.motorcycle()) ||
        runtime.vehicleAction != CGame::VehicleAction::None || world.cutscene.playing ||
        !world.acquireAmbientCharacters || !world.prepareCharacterVehicleTask ||
        !world.vehiclePassengerCapacity || !world.acquireOccupiedVehicle) {
        menu.Message("Get behind the wheel of a car or on a bike first.");
        return;
    }

    const size_t slot = size_t(runtime.occupiedVehicle);
    const auto& centre = game.vehicles[slot].position;
    const size_t count = std::min(game.pedestrians.size(), runtime.pedestrians.size());
    size_t nearest = count;
    float distance = 6.f;
    for (size_t i = 0; i < count; ++i) {
        const auto& ped = runtime.pedestrians[i];
        if (ped.scriptHandle >= 0 || ped.serviceVehicleIdentity || ped.emergencyScriptOwned ||
            ped.serviceRole != eServiceRole::Civilian || ped.hostile || ped.health <= 0 ||
            !ped.stats.valid || (ped.stats.pedType != 4 && ped.stats.pedType != 5) ||
            (ped.state != ePedState::Walk && ped.state != ePedState::Idle) ||
            ped.water.active || ped.ragdoll.active || ped.populationFadeOut || !ped.renderAlpha) continue;
        const auto& point = game.pedestrians[i].position;
        const float range = std::hypot(point.x - centre.x, point.y - centre.y, point.z - centre.z);
        if (range <= distance) {
            nearest = i;
            distance = range;
        }
    }
    if (nearest == count) {
        menu.Message("No one is close enough to get in.");
        return;
    }

    const int32_t oldHandle = car->scriptHandle;
    const int capacity = std::min(3, NativePassengerCapacity(car->nativeDefinition));
    std::vector<int> freeSeats;
    for (int seat = 0; seat < capacity; ++seat) {
        if (VehicleExitSeatOccupied(runtime, slot, unsigned(seat + 1))) continue;
        if (car->serviceCrewIdentity && std::any_of(runtime.pedestrians.begin(), runtime.pedestrians.end(),
            [&](const auto& ped) {
                return ped.serviceVehicleIdentity == car->serviceCrewIdentity && ped.servicePassengerSeat == seat;
            })) continue;
        if (oldHandle >= 0 && std::any_of(world.characterVehicleTasks.begin(), world.characterVehicleTasks.end(),
            [&](const auto& entry) {
                return entry.second.vehicle == oldHandle && entry.second.seat == seat;
            })) continue;
        freeSeats.push_back(seat);
    }
    if (freeSeats.empty()) {
        menu.Message("There are no free passenger seats.");
        return;
    }
    if (oldHandle < 0 && (!ScriptVehicleCapacityAvailable(world.missionVehicles, 256) ||
        world.missionVehicles.count(world.nextMissionVehicleHandle))) {
        menu.Message("This vehicle is unavailable.");
        return;
    }
    const int32_t handle = world.acquireOccupiedVehicle();
    if (handle < 0) {
        menu.Message("This vehicle is unavailable.");
        return;
    }
    const auto original = runtime.pedestrians[nearest];
    const auto targeted = runtime.targetedPed;
    const auto seed = world.nativeRandomState;
    std::vector<int32_t> handles;
    if (world.acquireAmbientCharacters({int32_t(nearest)}, false, handles) && handles.size() == 1) {
        const int32_t person = handles.front();
        auto& passenger = world.missionCharacters.at(person);
        // # 00E9 asks the pedestrian to walk to the door and get in.
        passenger.objective = 0x00E9;
        passenger.objectiveTarget = handle;
        passenger.objectiveCompleted = false;
        for (int seat : freeSeats) {
            CScriptWorld::CharacterVehicleTask task;
            task.vehicle = handle;
            task.seat = seat;
            std::string error;
            if (!world.prepareCharacterVehicleTask(person, task, error) || task.entryRouteBlocked) continue;
            passenger.passengerSeat = seat;
            world.characterVehicleTasks.emplace(person, std::move(task));
            world.occupiedMissionVehicle = handle;
            menu.Close();
            return;
        }
        // # Put the pedestrian back if no door could be reached.
        runtime.pedestrians[nearest] = original;
        runtime.targetedPed = targeted;
        runtime.missionCombat.erase(person);
        world.missionCharacters.erase(person);
        world.nextMissionCharacterHandle = person;
        world.nativeRandomState = seed;
    }
    if (oldHandle < 0) {
        car->scriptHandle = oldHandle;
        world.missionVehicles.erase(handle);
        world.nextMissionVehicleHandle = handle;
    }
    menu.Message("No passenger can reach a free seat.");
}

void AddCheats(CDebugMenu& menu, CDebugGame& game) {
    static constexpr struct { const char* name; eCheatAction action; } cheats[] = {
        {"Weapon set 1", eCheatAction::WeaponSet1},
        {"Weapon set 2", eCheatAction::WeaponSet2},
        {"Weapon set 3", eCheatAction::WeaponSet3},
        {"Money", eCheatAction::AddMoney},
        {"Health", eCheatAction::RestoreHealth},
        {"Armour", eCheatAction::RestoreArmour},
        {"Wanted level up", eCheatAction::RaiseWanted},
        {"Wanted level down", eCheatAction::ClearWanted}
    };
    for (const auto& cheat : cheats) {
        menu.AddAction("Cheats", cheat.name, [&, action = cheat.action] {
            if (!ApplyCheat(game.runtime, action)) menu.Message("Cheat unavailable.");
            else menu.Message("Cheat activated.");
        });
    }
    menu.AddAction("Cheats", "Blow up cars", [&] {
        const CVector player{game.x, game.y, game.z};
        const auto count = std::min(game.vehicles.size(), game.runtime.vehicles.size());
        for (size_t slot = 0; slot < count; ++slot) {
            const auto& car = game.runtime.vehicles[slot];
            if (car.visible && !car.wrecked && !car.charred && car.health > 0)
                DetonateGameVehicle(game.runtime, &game.archive.nativeWorld(), game.vehicles,
                                    game.pedestrians, player, slot);
        }
        menu.Close();
    });
    menu.AddAction("Cheats", "Change player", [&] { ChangePlayer(menu, game); });
    menu.AddAction("Cheats", "Mayhem", [&] { Mayhem(menu, game); });
    menu.AddToggle("Cheats", "Everybody attacks player", game.runtime.aggressivePedestrians);
    menu.AddAction("Cheats", "Weapons for all", [&] { ArmPedestrians(menu, game); });
    menu.AddToggle("Cheats", "Chitty chitty bang bang", game.runtime.cheats.flyingCars);
    menu.AddAction("Cheats", "Pickup chicks", [&] { PickUpChicks(menu, game); });
    menu.AddAction("Cheats", "Strong grip", [&] {
        auto* car = PlayerCar(game);
        if (!car) {
            menu.Message("Get in a vehicle first.");
            return;
        }
        car->tractionMultiplier = car->tractionMultiplier >= 2.f ? 1.f : 2.f;
        if (auto* state = ScriptCar(game, *car)) state->tractionMultiplier = car->tractionMultiplier;
        menu.Message(car->tractionMultiplier > 1.f ? "Strong grip on." : "Strong grip off.");
    });
}
}

void AddGameOptions(CDebugMenu& menu, CDebugGame& game) {
    if (!game.active) {
        spawn = {};
        selectedMission = 0;
        return;
    }
    AddCheats(menu, game);
    AddSpawnOptions(menu, game);
    menu.AddAction("Game", "Teleport to map waypoint", [&] { Teleport(menu, game); });
    menu.AddAction("Game", "Fix Car", [&] { FixCar(menu, game); });
    menu.AddAction("Game", "Place Car on Road", [&] {
        auto* car = PlayerCar(game);
        if (!car || car->nativeDefinition.domain != eVehicleDomain::Road) {
            menu.Message("Get in a car or on a bike first.");
            return;
        }
        const auto slot = size_t(game.runtime.occupiedVehicle);
        CVector position = game.vehicles[slot].position;
        if (!game.world.groundHeightAt ||
            !game.world.groundHeightAt({position.x, position.y, position.z + 2.f}, position.z) ||
            !PlaceCar(game, *car, position)) {
            menu.Message("There is no road beneath this vehicle.");
            return;
        }
        MovePlayer(game, game.vehicles[slot].position);
        menu.Message("Vehicle back on the road.");
    });
    menu.AddAction("Game", "Switch car collision", [&] {
        auto* car = PlayerCar(game);
        if (!car) {
            menu.Message("Get in a vehicle first.");
            return;
        }
        car->collisionEnabled = !car->collisionEnabled;
        if (auto* state = ScriptCar(game, *car)) state->collisionEnabled = car->collisionEnabled;
        menu.Message(car->collisionEnabled ? "Collision on." : "Collision off.");
    });
    menu.AddToggle("Game", "Toggle Comedy Controls", DebugRender.comedyControls);
    AddMissionOptions(menu, game);
}
