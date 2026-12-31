// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/modelinfo/VehicleModelInfo.h"

inline int NativePassengerCapacity(const CVehicleDefinition& definition) {
    if (definition.nativeType < 0) return 0;
    const int32_t model = int32_t(definition.modelId);
    int doors = definition.numberOfDoors;
    {
        // # SLUS_215.90 GetMaximumNumberOfPassengersFromNumberOfDoors, 395868.
        if (definition.nativeType == 8 || (definition.modelFlags & 0x4200u)) return 0;
        if (definition.nativeType == 1) return 1;
        if (model == -939) doors = 3;
        else if (model == 194) doors = 2;
        else if (model == 275) doors = 1;
        if (doors == 0) return model == -943 || model == 174 ? 0 : 1;
        return model == 237 ? 8 : doors - 1;
    }
}
