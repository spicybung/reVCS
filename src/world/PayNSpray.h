// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/MissionGarage.h"
#include "ResprayEffects.h"

namespace VcsPayNSpray {

inline bool acceptsModel(int model, int nativeType) {
    // # PSP 0x16A470. The two signed IDs are internal vehicle aliases.
    switch (model) {
    case -966: case -950: case 191: case 193: case 194: case 204: case 207:
    case 209: case 218: case 227: case 234: case 237: case 246:
        return false;
    default:
        return nativeType != 4 && nativeType != 5;
    }
}

using Vehicle = CScriptWorld::VehicleScriptState;
using Garage = CScriptWorld::Garage;

inline bool chargeable(const Vehicle& car, int wanted) {
    return wanted > 0 || (car.maximumHealth > 0 && car.health / car.maximumHealth < 0.97f);
}

inline void message(CScriptWorld& world, const char* key) {
    world.resprayMessage = key;
    world.resprayMessageStartedAt = world.gameMilliseconds;
}

inline void finish(CScriptWorld& world, Garage& garage, Vehicle& car, int type, bool vcs = true) {
    const bool needsService = chargeable(car, world.wanted);
    if (world.wanted > 0) {
        if (world.scriptState.suspendWanted) world.scriptState.suspendWanted();
        else {
            world.scriptState.minSuspendedWanted = world.wanted;
            world.scriptState.wantedSuspendedAt = world.gameMilliseconds;
            world.statistics["WantedStarsEvaded"] += world.wanted;
            world.wanted = 0;
        }
    }
    car.health = car.maximumHealth;
    car.healthChangedByScript = true;
    car.tyreStatus = {};
    car.tyresChangedByScript = true;
    car.burstTyreForcesMask = 0;
    car.doorDamage = {};
    car.panelDamage = {};
    car.lightDamage = {};
    car.doorOpenRatios = {};
    car.doorsChangedByScript = true;
    car.visiblyDamaged = false;
    car.extinguishRequested = true;
    using Action = CScriptWorld::GarageVehicleAction;
    const bool changedPaint = car.canRespray && world.serviceGarageVehicle &&
        world.serviceGarageVehicle(garage.serviceVehicle, Action::ChoosePaint);
    if (changedPaint) VcsResprayPaintEffects(world, garage, car);
    ++world.statistics["Sprayings"];
    if (needsService) {
        if (world.freeResprays) message(world, type == 8 ? "GA_17B" : "GA_17");
        else {
            world.money = world.money >= 100 ? world.money - 100 : 0;
            world.statistics["AutoPaintingBudget"] += 100;
            message(world, type == 8 ? "GA_2B" : "GA_2");
        }
    } else if (changedPaint) {
        message(world, (world.nextNativeRandom() & 1u) ? "GA_15" : "GA_16");
    }
    if (world.serviceGarageVehicle) world.serviceGarageVehicle(garage.serviceVehicle, Action::Repair);
    garage.resprayDone = true;
}

} // namespace VcsPayNSpray
