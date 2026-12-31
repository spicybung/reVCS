// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/weapons/WeaponTypes.h"
#include <set>
#include <string>

inline std::set<std::string> ParticleTextureNames(bool vcs, bool psp)
{
    std::set<std::string> names;
    const auto addFrames = [&](eParticleKind kind, int type) {
        for (unsigned frame = 0; frame < 8; ++frame) {
            for (const char* name : ParticleTextureCandidates(kind, frame, type, vcs, psp)) {
                if (name) names.insert(name);
            }
        }
    };

    // # Moving sparks use rainsmall. Water sparks and camera flashes use spark.
    for (int type = 0; type < 90; ++type) {
        eParticleKind kind;
        if (NativeParticleKind(type, kind, vcs)) addFrames(kind, type);
    }
    for (int kind = 0; kind <= int(eParticleKind::Fly); ++kind)
        addFrames(eParticleKind(kind), -1);
    return names;
}
