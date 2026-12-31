// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <vector>
#include "src/core/Game.h"

class CGameStart {
public:
    void newGame() { phase = Phase::NewGame; }
    void loadGame() { phase = Phase::Restoring; }
    void cancel() { phase = Phase::Idle; }
    bool pending() const { return phase != Phase::Idle; }
    bool restoring() const { return phase == Phase::Restoring; }

    // # Ignore Vic touching down at the temporary spawn position before the opening fade.
    void discardSpawnFootsteps(bool vcs, std::vector<CSoundEvent>& sounds) const {
        if (!pending() || restoring()) return;
        sounds.erase(std::remove_if(sounds.begin(), sounds.end(), [](const auto& event) {
            return event.speaker < 0 && event.nativeSpeech < 0 &&
                (event.type == eSound::Footstep || event.type == eSound::Land);
        }), sounds.end());
    }

    template<class Sound>
    bool suppressOpeningGate(bool vcs, const Sound& event) const {
        // # GA_ARM1 and GA_ARM2 can run while the player is still at the loading position.
        if (!pending() || restoring() || event.frontend || event.resprayGarageDoor ||
            event.vcsVehicle039a || event.vcsVehicleAudioEvent != -1) return false;
        return event.id == 68 || event.id == 69;
    }

    // # Called only after the script, streaming, player and camera updates have all run.
    template<class World>
    void afterSimulation(const World& world, bool cameraReady) {
        if (!pending()) return;
        if (!std::isfinite(world.fadeAlpha) || !std::isfinite(world.fadeTargetAlpha)) return;
        // # A zero-duration fade can set its target a tick before the screen goes dark.
        if (world.fadeAlpha >= 1.f || world.fadeTargetAlpha >= 1.f) {
            if (phase == Phase::NewGame) phase = Phase::OpeningFade;
            return;
        }
        if (!cameraReady || !std::isfinite(world.x) || !std::isfinite(world.y) ||
            !std::isfinite(world.z) || !std::isfinite(world.heading)) return;
        if (phase == Phase::NewGame && !world.camera.active && !world.cutscene.playing &&
            world.x == 0.f && world.y == 0.f) return;
        if (world.cutscene.loaded && !world.cutscene.playing && !world.cutscene.finished) return;
        cancel();
    }

private:
    enum class Phase : unsigned char { Idle, NewGame, OpeningFade, Restoring };
    Phase phase = Phase::Idle;
};
