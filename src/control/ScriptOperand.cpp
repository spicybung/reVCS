// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ScriptOperand.h"
#include "src/peds/CharacterHandles.h"
#include "RunningScript.h"

namespace revcs {

bool readRawOperand(CRunningScript& vm, Operand& result) {
    if (vm.pc >= vm.scriptBytes().size()) return false;
    const uint8_t kind = vm.scriptBytes()[vm.pc++];
    result = {};
    result.type = kind;
    auto take = [&](size_t bytes, uint32_t& value) {
        if (bytes > vm.scriptBytes().size() - vm.pc) return false;
        value = 0;
        for (size_t index = 0; index < bytes; ++index)
            value |= uint32_t(vm.scriptBytes()[vm.pc++]) << (index * 8);
        return true;
    };
    uint32_t value = 0;
    if (kind == 1 || kind == 2) return true;
    if (kind >= 3 && kind <= 5) {
        const size_t bytes = kind - 2;
        if (!take(bytes, value)) return false;
        result.bits = int32_t(value << ((4 - bytes) * 8));
        return true;
    }
    if (kind == 6 || kind == 9) {
        if (!take(4, value)) return false;
        result.bits = int32_t(value);
        return true;
    }
    if (kind == 7 || kind == 8) {
        if (!take(kind == 7 ? 1 : 2, value)) return false;
        result.bits = kind == 7 ? int8_t(value) : int16_t(value);
        return true;
    }
    if (kind < 10) return false;
    constexpr unsigned localStart = 13;
    constexpr unsigned localArrayStart = 109;
    constexpr unsigned globalStart = 205;
    constexpr unsigned globalArrayStart = 230;
    size_t slot = 0;
    result.global = kind >= globalStart;
    if (result.global) {
        if (!take(1, value)) return false;
        slot = ((kind - (kind >= globalArrayStart ? globalArrayStart : globalStart)) << 8) + value;
    } else if (kind >= localArrayStart) slot = kind - localArrayStart;
    else if (kind >= localStart) slot = kind - localStart;
    else {
        constexpr unsigned timerStart = 11;
        if(kind<timerStart)return false;
        slot=104+kind-timerStart;
    }
    if (kind >= globalArrayStart || (kind >= localArrayStart && kind < globalStart)) {
        uint32_t indexSlot = 0, count = 0;
        if (!take(1, indexSlot) || !take(1, count) || indexSlot >= 96) return false;
        const int32_t index = vm.locals[indexSlot];
        if (index < 0 || uint32_t(index) >= count) {
            // # VCS PS2 resolves either kind of out-of-range array to 0x50C140.
            if (!vm.environment) return false;
            result.reference = true;
            result.arrayScratch = true;
            result.bits = vm.environment->vcsArrayScratch;
            return true;
        }
        slot += size_t(index);
    }
    if (result.global ? slot >= vm.globals.size() : slot >= vm.locals.size()) return false;
    result.reference = true;
    result.variable = uint16_t(slot);
    result.bits = result.global ? vm.globals[slot] : vm.locals[slot];
    return true;
}

bool readOperand(CRunningScript& vm, Operand& result) {
    const size_t operandOffset = vm.pc;
    if (!readRawOperand(vm, result)) return false;
    if (!vm.environment || !vm.environment->vcsCharacterHandleBridge ||
        vm.executionTrace.empty()) return true;
    const auto& instruction = vm.executionTrace.back();
    const uint16_t command = instruction.opcode & 0x7FFFu;
    auto masks = VcsCharacterOperandMasks(command);
    if (!masks.inputs && !masks.outputs) return true;
    const int index = VcsOperandIndex(vm.scriptBytes(), instruction.offset, operandOffset);
    if (index < 0) return true;
    if (command == 0x0505 && index == 2) {
        size_t kindOffset = 0;
        if (!VcsOperandOffset(vm.scriptBytes(), instruction.offset, 1, kindOffset)) return false;
        const size_t continuation = vm.pc;
        vm.pc = kindOffset;
        Operand kind;
        const bool valid = readRawOperand(vm, kind);
        vm.pc = continuation;
        if (!valid) return false;
        if (kind.bits == 0) masks.inputs |= 1u << 2;
    }
    const uint32_t bit = 1u << unsigned(index);
    result.characterOutput = (masks.outputs & bit) != 0;
    if (masks.inputs & bit)
        result.bits = VcsCharacterFromScript(result.bits, true);
    return true;
}

// # Write back to the variable identified when the operand was read.
bool writeOperand(CRunningScript& vm, const Operand& operand, int32_t value) {
    if (!operand.reference) return false;
    if (operand.characterOutput)
        value = VcsCharacterToScript(value, vm.environment &&
            vm.environment->vcsCharacterHandleBridge);
    if (operand.arrayScratch) {
        vm.environment->vcsArrayScratch = value;
        return true;
    }
    if (operand.global) {
        if (operand.variable >= vm.globals.size()) return false;
        vm.globals[operand.variable] = value;
        vm.globalStrings.erase(operand.variable);
    } else {
        if (operand.variable >= vm.locals.size()) return false;
        vm.locals[operand.variable] = value;
        vm.localStrings.erase(operand.variable);
    }
    return true;
}
}
