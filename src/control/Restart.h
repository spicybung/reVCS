// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/World.h"
#include "OpcodePlatform.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <cstdint>
#include <string>
#include <vector>

inline constexpr char FirstWastedNoticeStat[] = "FirstWastedNotice";
inline constexpr char FirstBustedNoticeStat[] = "FirstBustedNotice";

enum class eRestartCause : uint8_t { None, Death, Arrest, Critical };

// # Captured once from the last visible camera, independently of follow/aim controller resets while the death sequence owns the view.
struct CDeathCameraShot {
    bool initialized = false;
    CVector startEye{}, startTarget{}, startPlayer{};
    float azimuth = 0, turn = 0, startFov = 70;
};

struct CRestartState {
    eRestartCause cause = eRestartCause::None;
    bool quietOpening = false, firstOutcomeNotice = false;
    uint32_t startedAt = 0, elapsedMilliseconds = 0, fadeInStartedAt = 0;
    uint32_t resurrectedAt = 0;
    int wantedAtStart = 0;
    CDeathCameraShot deathCamera;
    bool resurrected = false, fadeOutStarted = false, controlReleased = false;
    bool introMissionRestart = false;
    bool active() const { return cause != eRestartCause::None; }
    bool canBegin() const { return !active() || controlReleased; }
};

struct CRestartStep {
    bool fadeOutStarted = false, resurrectionRequested = false;
    bool controlReleased = false, finished = false;
};

struct CPlayerRestartPresentation {
    float fadeAlpha = 0;
    std::array<uint8_t, 3> fadeColor{0, 0, 0};
    bool showMessage = false;
    const char* messageKey = "";
    const char* noticeKey = "";
};

struct CPlayerRestartPolicy {
    int fee = 0;
    uint32_t minutesPassed = 0;
    bool consumeHospitalPass = false, consumeJailPass = false;
    bool clearWeapons = false, storeReturnableWeapons = false;
};

struct CRestartPoint {
    CVector position{};
    float heading = 0;
    bool overridden = false;
};

enum class eRestartTaxiPhase : uint8_t { None, AwaitModel, Waiting, Entering, FadingOut, Arriving, Exiting };

struct CRestartTaxiState {
    eRestartTaxiPhase phase = eRestartTaxiPhase::None;
    CVector start{}, destination{};
    float startHeading = 0, destinationHeading = 0;
    int32_t vehicle = -1, driver = -1, blip = -1;
    uint32_t deadline = 0;
    bool holdsControl = false, previousPlayerControl = true, previousWorldControl = true;
    bool active() const { return phase != eRestartTaxiPhase::None; }
    template <class Archive> void saveState(Archive& archive) {
        archive(phase, start.x, start.y, start.z, destination.x, destination.y, destination.z, startHeading,
                destinationHeading, vehicle, driver, blip, deadline, holdsControl, previousPlayerControl,
                previousWorldControl);
    }
};

inline bool ValidRestartTaxiState(const CRestartTaxiState& state) {
    if (unsigned(state.phase) > unsigned(eRestartTaxiPhase::Exiting) || !std::isfinite(state.start.x) ||
        !std::isfinite(state.start.y) || !std::isfinite(state.start.z) || !std::isfinite(state.destination.x) ||
        !std::isfinite(state.destination.y) || !std::isfinite(state.destination.z) ||
        !std::isfinite(state.startHeading) || !std::isfinite(state.destinationHeading) || state.vehicle < -1 ||
        state.driver < -1)
        return false;
    if (state.phase == eRestartTaxiPhase::None || state.phase == eRestartTaxiPhase::AwaitModel)
        return state.vehicle == -1 && state.driver == -1 && state.blip == -1 && !state.holdsControl;
    return state.vehicle > 0 && state.driver > 0 &&
           state.holdsControl == (state.phase != eRestartTaxiPhase::Waiting);
}

inline bool BeginPlayerRestart(CRestartState& state, eRestartCause cause, uint32_t now, int wanted) {
    if (!state.canBegin() || cause == eRestartCause::None)
        return false;
    state = {};
    state.cause = cause;
    state.startedAt = now;
    state.resurrectedAt = now + 4096u;
    state.wantedAtStart = std::clamp(wanted, 0, 6);
    return true;
}

inline CRestartStep StepPlayerRestart(CRestartState& state, uint32_t now) {
    CRestartStep result;
    if (!state.active())
        return result;
    state.elapsedMilliseconds = uint32_t(now - state.startedAt);
    if (!state.fadeOutStarted && state.elapsedMilliseconds > 2048) {
        state.fadeOutStarted = true;
        result.fadeOutStarted = true;
    }
    result.resurrectionRequested = !state.resurrected && state.elapsedMilliseconds >= 4096;
    // # PS2 releases the player 4608 ms after the restart began.
    if (state.resurrected && !state.controlReleased && uint32_t(now - state.resurrectedAt) >= 512u) {
        state.controlReleased = true;
        state.fadeInStartedAt = now;
        result.controlReleased = true;
    }
    if (state.controlReleased && uint32_t(now - state.fadeInStartedAt) >= 3000) {
        state = {};
        result.finished = true;
    }
    return result;
}

inline CPlayerRestartPresentation PlayerRestartPresentation(const CRestartState& state,
                                                                     bool vcs = false) {
    CPlayerRestartPresentation result;
    if (!state.active())
        return result;
    const bool death = state.cause == eRestartCause::Death;
    result.fadeColor = death ? std::array<uint8_t, 3>{200, 200, 200} : std::array<uint8_t, 3>{0, 0, 0};
    result.messageKey = death ? "DEAD" : state.cause == eRestartCause::Arrest ? "BUSTED" : "";
    const uint32_t messageDuration = death ? 4000 : 5000;
    result.showMessage = !state.resurrected && state.elapsedMilliseconds < messageDuration &&
                         state.cause != eRestartCause::Critical;
    if (result.showMessage && !state.introMissionRestart && !state.quietOpening && state.firstOutcomeNotice)
        result.noticeKey = death ? ("H_HOSP1") : ("H_BUST3");
    if (state.controlReleased) {
        const uint32_t releaseElapsed = uint32_t(state.fadeInStartedAt - state.startedAt);
        const uint32_t fadeElapsed =
            state.elapsedMilliseconds >= releaseElapsed ? state.elapsedMilliseconds - releaseElapsed : 0;
        result.fadeAlpha = 1.0f - std::clamp(float(fadeElapsed) / 3000.0f, 0.0f, 1.0f);
    } else if (state.elapsedMilliseconds > 2048) {
        result.fadeAlpha = std::clamp(float(state.elapsedMilliseconds - 2048) / 2000.0f, 0.0f, 1.0f);
    }
    return result;
}

inline CPlayerRestartPolicy PlayerRestartPolicy(eRestartCause cause, int wanted, bool hospitalPass,
                                                bool jailPass, bool vcs) {
    CPlayerRestartPolicy result;
    if (cause == eRestartCause::None || cause == eRestartCause::Critical)
        return result;
    result.minutesPassed = 720;
    if (cause == eRestartCause::Death) {
        result.consumeHospitalPass = hospitalPass;
        result.fee = hospitalPass ? 0 : 100;
        result.clearWeapons = !hospitalPass;
        result.storeReturnableWeapons = !hospitalPass;
    } else {
        constexpr int fees[]{100, 100, 200, 400, 600, 900, 1500};
        result.consumeJailPass = jailPass;
        result.fee = jailPass ? 0 : fees[std::clamp(wanted, 0, 6)];
        result.clearWeapons = true;
        result.storeReturnableWeapons = !jailPass;
    }
    return result;
}

inline uint32_t AdvancePickupRestartTimer(uint32_t deadline, uint32_t passed, uint32_t now) {
    if (deadline == 0)
        return 0;
    const uint32_t adjusted = deadline > passed ? deadline - passed : 0;
    // # Native zero is an expired timer, whereas the host uses zero for no timer.
    if (adjusted)
        return adjusted;
    return now ? now : UINT32_MAX;
}

inline bool
NormalizeRestartHeight(const std::function<bool(const std::array<float, 3>&, float&)>& groundHeightAt, float x,
                       float y, float& z, bool vcs, std::string& error) {
    error.clear();
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
        error = "Native restart coordinates must be finite.";
        return false;
    }
    const bool sentinel = (z == -100.0f || z <= -250.0f);
    if (!sentinel)
        return true;
    if (!groundHeightAt) {
        error = "Native restart sentinel height requires loaded ground collision.";
        return false;
    }
    float ground = 0;
    if (groundHeightAt({x, y, 1000.0f}, ground)) {
        if (!std::isfinite(ground)) {
            error = "Native restart ground height is not finite.";
            return false;
        }
        z = ground;
    } else
        z = 20.0f;
    return true;
}

struct CGame;
struct CScriptWorld;

bool BeginPlayerRestart(CGame& runtime, CScriptWorld& world, CRestartState& state, eRestartCause cause,
                        bool quietOpening = false);
bool ChoosePlayerRestart(CScriptWorld& world, const CVector& origin, eRestartCause cause, bool vcs,
                         CRestartPoint& point, std::string& error);
bool LoadPlayerRestartDefinitions(CScriptWorld& world, const std::vector<uint8_t>& scm, uint32_t mainOffset,
                                  uint32_t mainEnd, bool vcs, std::string& error,
                                  eVcsOpcodePlatform platform = eVcsOpcodePlatform::Ps2);
bool ApplyPlayerRestart(CGame& runtime, CScriptWorld& world, std::vector<CTrafficActor>& vehicles,
                        CRestartState& state, const CVector& origin, bool vcs, bool advanceClock,
                        CRestartPoint& point, std::string& error);
bool PrepareIntroMissionRestart(CGame& runtime, CScriptWorld& world, const CVector& origin, bool vcs,
                                std::string& error);
void ReleasePlayerRestartControl(CGame& runtime, CScriptWorld& world);
void ApplyPlayerRestartPresentation(CGame& runtime, CScriptWorld& world, const CRestartState& state);
bool SetUpAfterDeathRestartTaxi(CGame& runtime, CScriptWorld& world, CRestartTaxiState& state,
                                const CVector& player, std::string& error);
bool UpdateRestartTaxi(CGame& runtime, CScriptWorld& world, std::vector<CTrafficActor>& vehicles,
                       CRestartTaxiState& state, CVector& player, float& heading, std::string& error);
void ClearRestartTaxi(CGame& runtime, CScriptWorld& world, CRestartTaxiState& state);
