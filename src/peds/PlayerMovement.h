// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include <cstdint>

struct CGame;

enum class eExtendedAction : uint8_t {
    None,
    ClimbJump,
    ClimbIdle,
    ClimbPull,
    ClimbStand,
    ClimbFinish,
    ClimbVault,
    ClimbVaultFinish,
    CrouchRollLeft,
    CrouchRollRight
};

struct CExtendedMovement {
    bool crouched = false;
    bool crouchPressed = false;
    bool crouchHeld = false;
    bool leftHeld = false;
    bool rightHeld = false;
    bool justLanded = false;
    float crouchMoveAmount = 0.0f;
    float crouchMoveCommand = 0.0f;
    float crouchStanceBlend = 0.0f;
    float crouchMoveBlend = 0.0f;
    float crouchAnimationTime = 0.0f;
    float crouchMoveHeading = 0.0f;
    float crouchTravelDistance = 0.0f;
    int crouchMotionDirection = 0;
    eExtendedAction action = eExtendedAction::None;
    float elapsed = 0.0f;
    float fallingDistance = 0.0f;
    float highestFallZ = 0.0f;
    CVector climbStart{};
    CVector climbDestination{};
    CVector climbLedge{};
    CVector climbHang{};
    CVector climbEdge{};
    float climbHeading = 0.0f;
    bool climbPullRequested = false;
    bool climbDropRequested = false;
    bool climbAligning = false;
    bool climbVault = false;
    bool climbSideLip = false;
    bool sprintJumpBoost = false;

    bool busy() const {
        return action != eExtendedAction::None;
    }
    bool climbing() const {
        return action >= eExtendedAction::ClimbJump &&
            action <= eExtendedAction::ClimbVaultFinish;
    }
    bool rolling() const {
        return action == eExtendedAction::CrouchRollLeft ||
            action == eExtendedAction::CrouchRollRight;
    }
    void cancel() {
        action = eExtendedAction::None;
        elapsed = 0.0f;
        justLanded = false;
        fallingDistance = 0.0f;
        climbPullRequested = false;
        climbDropRequested = false;
        climbAligning = false;
        climbVault = false;
        climbSideLip = false;
        sprintJumpBoost = false;
    }
};

float ExtendedActionDuration(eExtendedAction action);
const char* ExtendedActionClip(eExtendedAction action);
bool ExtendedActionLoops(eExtendedAction action);
bool TryStartClimb(CExtendedMovement& state, const CWorld& world,
    const CVector& position, float headingDegrees, bool airborne = false);
bool StepExtendedMovement(CExtendedMovement& state,
    CGame& runtime, const CWorld& world,
    CVector& position, float headingDegrees, float seconds);
void CancelExtendedMovement(CGame& runtime, bool clearCrouch);
