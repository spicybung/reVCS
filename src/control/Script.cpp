// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Script.h"
#include "src/core/Game.h"
#include "IntroMission.h"
#include "src/control/scm/ScriptDebug.h"

namespace revcs {

uint32_t Scripts::advanceClock(float seconds, double& remainder) const {
    const double milliseconds = double(seconds) * 1000.0 + remainder;
    const uint32_t elapsed = uint32_t(milliseconds);
    remainder = milliseconds - elapsed;

    // # PSP uses the frame time before rounding.
    const bool psp = mission.vcsOpcodePlatform == eVcsOpcodePlatform::Psp;
    const float step = psp ? seconds * 50.0f : float(elapsed) * 0.05f;
    world.nativeScriptTimeStepSource = [step] { return step; };
    return elapsed;
}

bool Scripts::process(uint32_t elapsed, bool waitingForHost) const {
    world.syncVcsTutorials(game.extendedAndSaFeatures, game.missionHelp);

    if (HoldIntroMissionForRestart(world, program, mission, script)) {
        AdvanceIntroRestartClock(world, vcs, elapsed, mission.vcsOpcodePlatform);
    } else if (game.coopGuest && waitingForHost) {
        world.gameMilliseconds += elapsed;
    } else if (program.active()) {
        program.tick(elapsed, mission);
    } else {
        mission.tick(elapsed);
    }

    return !ScmDebugger.paused;
}

}
