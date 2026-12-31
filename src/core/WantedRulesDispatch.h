// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/WantedRules.h"

inline const CWantedRules& GetWantedRules(bool vcs) {
    return VcsWantedRules;
}
