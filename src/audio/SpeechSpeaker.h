// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/RunningScript.h"
#include "CharacterAudio.h"

inline bool VcsMissionSpeaker(const CScriptWorld& world, int32_t handle) {
    // # Model 0 also represents Vic on scripted stand-ins with separate ped handles.
    if (handle <= 0) return false;
    const auto actor = world.missionCharacters.find(handle);
    return actor != world.missionCharacters.end() && actor->second.model > 0;
}

inline bool VcsGangDialogueNpc(const std::string& name) {
    // # The native GDVIC dispatcher uses AA–AT for Vic. The other four pairs of recordings belong to models 89, 90, 107 and 108 respectively.
    return name.size() == 7 && name.compare(0,5,"GDVIC") == 0 &&
        name[5] >= 'B' && name[5] <= 'E' && (name[6] == 'A' || name[6] == 'B');
}

inline bool NpcSolo(const CScriptWorld::AudioSlot& slot) {
    return slot.vcsResourceActive && slot.vcsNpcVoice && !slot.name.empty() &&
        slot.name.compare(0, 3, "SX_") != 0;
}

inline bool VictorSolo(const CScriptWorld::AudioSlot& slot) {
    if (!slot.vcsResourceActive || slot.vcsNpcVoice || slot.name.empty()) return false;
    if (slot.name.compare(0, 5, "GDVIC") == 0) {
        // # These unowned lines are selected by the retail gang dialogue dispatcher.
        return slot.name.size() == 7 && slot.name[5] == 'A' &&
            slot.name[6] >= 'A' && slot.name[6] <= 'T';
    }
    return slot.vcsVictorDialogue && slot.name.compare(0, 3, "SX_") != 0;
}


inline void BindVcsMissionAudioOwner(CScriptWorld& world,
    CScriptWorld::AudioSlot& slot) {
    slot.vcsOwner = {};
    slot.vcsOwner.captured = true;
    if (!slot.vcsExtendedLoad || slot.flags < 0) return;
    if (slot.flags == 0) {
        slot.vcsOwner.identity = PlayerSpeechIdentity;
        return;
    }
    const auto found = world.missionCharacters.find(slot.flags);
    if (found == world.missionCharacters.end()) return;
    auto& character = found->second;
    if (!character.speechIdentity) character.speechIdentity = NewCharacterSpeechIdentity();
    slot.vcsOwner.identity = character.speechIdentity;
    slot.vcsOwner.model = character.model;
    const auto name = world.specialModelNames.find(character.model);
    if (name != world.specialModelNames.end()) slot.vcsOwner.modelName = name->second;
}

inline bool VcsMissionAudioOwnerAlive(CScriptWorld& world,
    CScriptWorld::AudioSlot& slot, bool playerAlive) {
    if (!slot.vcsExtendedLoad || slot.flags < 0) return true;
    // # ULUS-10160 0xC618C / SLUS_215.90 0x1C6FA8 release a character's owned mission stream on deletion or death. Explicit XYZ determines positioning.
    if (!slot.vcsOwner.captured) BindVcsMissionAudioOwner(world, slot);
    if (slot.flags == 0) return playerAlive;
    const auto found = world.missionCharacters.find(slot.flags);
    if (found == world.missionCharacters.end()) return false;
    const auto& character = found->second;
    if (!character.alive || character.health <= 0 || !slot.vcsOwner.identity ||
        character.speechIdentity != slot.vcsOwner.identity || character.model != slot.vcsOwner.model) return false;
    const auto name = world.specialModelNames.find(character.model);
    return slot.vcsOwner.modelName == (name == world.specialModelNames.end() ? std::string{} : name->second);
}
