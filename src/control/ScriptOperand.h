// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>

struct CRunningScript;

namespace revcs {

struct Operand {
    int32_t bits=0;
    uint8_t type=0;
    uint16_t variable=0;
    bool reference=false;
    bool global=false;
    bool arrayScratch=false;
    bool characterOutput=false;
};

bool readRawOperand(CRunningScript& vm, Operand& result);
bool readOperand(CRunningScript& vm, Operand& result);
bool writeOperand(CRunningScript& vm, const Operand& operand, int32_t value);

}
