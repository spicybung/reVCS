// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

struct CBrawnZombie {
    static constexpr unsigned model = 154;
    static constexpr int animationGroup = 83;
    static constexpr int pedestrianType = 21;
    static constexpr float shootingHealth = 20.0f;
    static constexpr float shopHealth = 10.0f;
    static constexpr float tyrantHeight=2.5f;
    static constexpr float lankySpeedMultiplier=1.30f;
    static constexpr float lankyHeight=2.10f;
    static constexpr float lankyHealthMultiplier=1.40f;
    static constexpr float lankyDamageMultiplier=.40f;
    static constexpr float healthMultiplier(bool tyrant,bool lanky) {
        return tyrant?2.f:lanky?lankyHealthMultiplier:1.f;
    }
    static constexpr float renderHeight(bool tyrant,bool lanky=false) {
        return tyrant?tyrantHeight:lanky?lankyHeight:1.80f;
    }
    static constexpr float bodyScale(bool tyrant,bool lanky=false) {
        return tyrant?tyrantHeight/1.70f:lanky?lankyHeight/1.70f:1.0f;
    }
    static constexpr float renderWidth(bool lanky) {return lanky?.72f:1.f;}
    static constexpr float widthScale(bool tyrant,bool lanky=false) {
        return tyrant?bodyScale(true):lanky?.84f:1.0f;
    }
    static constexpr float arrivalRadius = 0.5f;
};
