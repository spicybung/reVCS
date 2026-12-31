// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
namespace reVCS {
template<class Vehicle>
bool releaseAmbientJetSkiDriver(Vehicle& vehicle,bool playerDriving) {
    // # Traffic can draw a driver from the model alone. There's no ped handle to give the fall to.
    if(playerDriving||vehicle.scriptHandle>=0||vehicle.coopControlled||!vehicle.hasDriver)return false;
    vehicle.hasDriver=false;
    vehicle.missionDriver=false;
    vehicle.parked=false;
    vehicle.driverModel=SIZE_MAX;
    vehicle.ambientDriverSpeechIdentity=0;
    vehicle.ambientDriverSpeechModel=SIZE_MAX;
    vehicle.driverAim={};
    vehicle.throttle=0;
    vehicle.vcsJetSkiBrake=1;
    vehicle.vcsJetSkiPose={};
    return true;
}
}
