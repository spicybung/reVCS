// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <string>

struct CRunningScript;

namespace reVCS {

// # Like the other MAIN.SCM handlers, return 0 for unrelated commands.
int executeEmpireCommand(CRunningScript& vm, uint16_t command, std::string& error);

}
