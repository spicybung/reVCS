// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EmpireBoard.h"
#include "TheScripts.h"
#include <cmath>

namespace VcsEmpire {

bool Board::ready() const {
    return site >= 0 && mission >= 0 && !blocked;
}

bool Board::accepts(const Board& request) const {
    return ready() && request.ready() && site == request.site &&
        type == request.type && mission == request.mission;
}

// # Vance businesses on the player's current street level
Board nearestBoard(const CScriptWorld& world) {
    Board board;
    if (world.inVehicle || world.health <= 0 || !world.control || world.widescreen ||
        world.playerCutsceneSafe || world.area != 0 || world.saveMenuRequested ||
        !std::isfinite(world.z)) return board;

    constexpr int vanceOwner = 6;
    float closest = 24.0f;
    for (std::size_t i = 0; i < world.empireSites.size(); ++i) {
        const auto& site = world.empireSites[i];
        if (site.owner != vanceOwner || site.type < 1 || std::size_t(site.type) >= activities.size() ||
            site.scale < 1 || site.scale > 3) continue;

        const auto& position = VcsEmpireSites[i];
        const float distance = std::hypot(world.x - position[0], world.y - position[1]);
        if (!(distance < closest) || std::fabs(world.z - position[2]) > 6.0f) continue;

        closest = distance;
        board.site = int(i);
        board.type = site.type;
        board.blocked = site.state == 5 ? "Construction in progress" :
            site.damaged ? "Repair this business first" : nullptr;
    }
    return board;
}

// # A launch queued by another script owns the next mission slot.
bool available(const CTheScripts& program, const CRunningScript& player,
    const CScriptWorld& world) {
    if (!program.active() || program.activeMission() >= 0 ||
        player.scriptStoppedWithError() || player.state == eMissionState::Running ||
        player.state == eMissionState::Waiting) return false;

    const auto& globals = program.persistentSaveGlobals();
    const int flag = world.declaredMissionFlag;
    if (flag >= 0 && (std::size_t(flag) >= globals.size() || globals[flag] != 0)) return false;

    bool pending = false;
    program.visitThreads(player, [&](const auto& thread) {
        for (const auto& launch : thread.pendingLaunches) {
            if (launch.internalMission) pending = true;
        }
    });
    return !pending;
}

}
