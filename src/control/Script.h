// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

class CTheScripts;
class CScriptFile;
struct CScriptWorld;
struct CRunningScript;
struct CGame;

namespace revcs {

struct Scripts {
    CScriptWorld& world;
    CRunningScript& mission;
    CTheScripts& program;
    const CScriptFile& script;
    CGame& game;
    bool vcs;

    uint32_t advanceClock(float seconds, double& remainder) const;
    bool process(uint32_t elapsed, bool waitingForHost) const;
};

}
