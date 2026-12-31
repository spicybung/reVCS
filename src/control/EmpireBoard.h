// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Empire.h"
#include <cstddef>
#include <string_view>

struct CScriptWorld;
struct CRunningScript;
class CTheScripts;

namespace VcsEmpire {

struct Activity {
    const char* script;
    const char* title;
};
inline constexpr std::array<Activity,7> activities{{
    {"",""},{"E_PR","Protection Racket"},{"E_RE","Loan Shark"},
    {"E_PI","Prostitution"},{"E_DR","Drug Running"},{"E_SM","Smuggling"},{"E_RO","Robbery"}
}};

struct Board {
    int site = -1;
    int type = 0;
    int mission = -1;
    const char* blocked = nullptr;

    bool ready() const;
    bool accepts(const Board& request) const;
};

Board nearestBoard(const CScriptWorld& world);
bool available(const CTheScripts& program, const CRunningScript& player,
    const CScriptWorld& world);

// # Match each game's MAIN.SCM by script name. Mission numbers vary between editions.
template<class Missions>
Board findBoard(const CScriptWorld& world, const Missions& missions) {
    Board board = nearestBoard(world);
    if (board.site < 0 || board.blocked) return board;

    const std::string_view name = activities[board.type].script;
    for (std::size_t i = 0; i < missions.size(); ++i) {
        const auto& row = missions[i];
        if ((row.scriptName.empty() ? row.textTable : row.scriptName) != name) continue;
        if (board.mission >= 0) {
            board.blocked = "Multiple matching activities in MAIN.SCM";
            return board;
        }
        board.mission = int(i);
    }
    if (board.mission < 0) board.blocked = "Activity unavailable in this MAIN.SCM";
    return board;
}

}
