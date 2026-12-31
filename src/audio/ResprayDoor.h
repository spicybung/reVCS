// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/Garages.h"

struct CResprayDoorSource {
    CScriptWorld::GarageDoor door;
    float travel = 0;

    bool bind(const CScriptWorld& world, const CScriptWorld::Garage& garage) {
        const auto existing = world.garageDoors.find(garage.handle);
        CScriptWorld::GarageDoorState imported;
        if (existing == world.garageDoors.end()) {
            std::string error;
            if (!world.prepareGarageDoors || !world.prepareGarageDoors(garage, imported, error)) return false;
        }
        const auto& source = existing == world.garageDoors.end() ? imported : existing->second;
        if (source.doors.empty() || !(source.height > 0)) return false;
        door = source.doors.front();
        travel = source.height;
        return true;
    }

    std::array<float,3> position(const CScriptWorld::Garage& garage) const {
        CScriptWorld::GarageDoorState motion;
        motion.height = travel;
        motion.position = travel * std::clamp(garage.doorPosition, 0.0f, 1.0f);
        const auto matrix = GarageDoorMatrix(door, motion, garage.swingDoor);
        return {matrix[12], matrix[13], matrix[14]};
    }
};

class CResprayMotors {
public:
    using Sounds = std::map<int32_t, CScriptWorld::ContinuousSound>;

    void stop() { active.clear(); }

    const Sounds& mix(const CScriptWorld& world, Sounds& frame) {
        if (!world.audioSubsystemEnabled || world.vcsAudioServiceSuppressed) {
            stop();
            return world.continuousSounds;
        }
        for (auto it = active.begin(); it != active.end();) {
            const bool moving = std::any_of(world.garages.begin(), world.garages.end(), [&](const auto& garage) {
                return garage.handle == it->first && garage.type == 5 && (garage.state == 2 || garage.state == 3);
            });
            if (moving) ++it;
            else it = active.erase(it);
        }
        for (const auto& garage : world.garages) {
            if (garage.handle < 0 || garage.type != 5 || (garage.state != 2 && garage.state != 3)) continue;
            auto it = active.find(garage.handle);
            if (it == active.end()) {
                it = active.try_emplace(garage.handle).first;
                it->second.bind(world, garage);
            }
            if (!(it->second.travel > 0)) continue;
            frame.emplace(~garage.handle, CScriptWorld::ContinuousSound{4, it->second.position(garage)});
        }
        if (frame.empty()) return world.continuousSounds;
        frame.insert(world.continuousSounds.begin(), world.continuousSounds.end());
        return frame;
    }

private:
    std::map<int32_t, CResprayDoorSource> active;
};
