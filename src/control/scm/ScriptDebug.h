// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <set>

struct CRunningScript;

struct CScmDebugger {
    std::set<size_t> breakpoints;
    bool trace = false;
    bool paused = false;
    bool stepPending = false;
    bool skipOnce = false;
    const CRunningScript* stoppedThread = nullptr;
    size_t stoppedOffset = 0;

    bool beforeInstruction(const CRunningScript* thread, size_t offset) {
        if (paused) {
            if (stepPending && thread == stoppedThread) {
                stepPending = false;
                stoppedOffset = offset;
                return true;
            }
            return false;
        }
        if (skipOnce && thread == stoppedThread) {
            skipOnce = false;
            if (offset == stoppedOffset) return true;
        }
        if (breakpoints.count(offset)) {
            paused = true;
            stoppedThread = thread;
            stoppedOffset = offset;
            return false;
        }
        return true;
    }

    void pause(const CRunningScript* thread, size_t offset) {
        paused = true;
        stepPending = false;
        skipOnce = false;
        stoppedThread = thread;
        stoppedOffset = offset;
    }

    void resume() {
        skipOnce = paused && stoppedThread;
        paused = false;
        stepPending = false;
    }

    void resetSession() {
        paused = stepPending = skipOnce = false;
        stoppedThread = nullptr;
        stoppedOffset = 0;
    }
};

inline CScmDebugger ScmDebugger;
