// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

struct CPcShoulderButtons {
    bool l1 = false;
    bool l2 = false;
    bool r1 = false;
    bool r2 = false;
};

inline CPcShoulderButtons PcShoulderButtons(
    bool driving, bool q, bool e, bool /*radio*/, bool z, bool c, bool space, bool aim, bool centre) {
    return {
        !driving && centre,
        z || (driving && q),
        driving ? space : aim,
        c || (driving && e)
    };
}
