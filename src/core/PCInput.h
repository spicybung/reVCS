// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

struct CPcMovementKeys {
    bool forward = false;
    bool backward = false;
    float bikeLean = 0;
    int16_t nativeVertical = 0;
};

inline CPcMovementKeys PcMovementKeys(bool driving, bool motorcycle,
    bool forward, bool backward, bool up, bool down,
    bool leanForward = false, bool leanBackward = false) {
    CPcMovementKeys result;
    motorcycle = driving && motorcycle;
    result.forward = forward || (!motorcycle && up);
    result.backward = backward || (!motorcycle && down);
    if (motorcycle) {
        result.bikeLean = float(up || leanForward) - float(down || leanBackward);
        result.nativeVertical = int16_t(-128 * result.bikeLean);
    } else {
        result.nativeVertical = int16_t(128 * (int(result.backward) - int(result.forward)));
    }
    return result;
}

// # A new input event also covers a complete press/release between two render frames.
struct CVehicleInteractionButton {
    bool held = false;
    bool pending = false;

    void suspend() {
        held = true; // Require release if a menu or focus change hid the physical state.
        pending = false;
    }

    bool update(bool down, bool pressedEvent, bool enabled, bool advance = true) {
        if (!enabled) {
            suspend();
            return false;
        }
        pending = pending || pressedEvent || (down && !held);
        held = down;
        if (!advance) return false; // Save the edge until there is a gameplay tick.
        const bool pressed = pending;
        pending = false;
        return pressed;
    }
};

// # A tap can start and end between frames. Consume one press per game tick.
struct CPcActionButton {
    void press() {
        if (pending < UINT8_MAX) ++pending;
    }

    void suspend() {
        pending = 0;
        held = true;
    }

    bool update(bool down, bool enabled, bool advance = true) {
        if (!enabled) {
            suspend();
            return false;
        }
        if (down && !held && !pending) press();
        held = down;
        if (!advance || !pending) return false;
        --pending;
        return true;
    }

private:
    uint8_t pending = 0;
    bool held = false;
};

struct CPcKeyPress {
    bool held = false;

    bool update(bool down, bool enabled) {
        const bool pressed = enabled && down && !held;
        held = down;
        return pressed;
    }
};
