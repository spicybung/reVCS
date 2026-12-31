// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "WeaponIconColor.h"
#include <imgui.h>

inline bool VcsDrawWeaponIconColor(eWeaponIconColor& preference,
    bool betaBlue, bool menu = false) {
    bool changed = false;
    const auto selected = WeaponIconColorIndex(betaBlue ? eWeaponIconColor::Blue : preference);
    const char* label = betaBlue ? "Weapon icon color: Beta blue" : "Weapon icon color";
    if (menu) {
        if (!ImGui::BeginMenu(label, !betaBlue)) return false;
    } else {
        ImGui::BeginDisabled(betaBlue);
        if (!ImGui::BeginCombo("Weapon icon color", WeaponIconPalettes[selected].label)) {
            ImGui::EndDisabled();
            return false;
        }
    }
    for (size_t i = 0; i < WeaponIconPalettes.size(); ++i) {
        const auto* name = WeaponIconPalettes[i].label;
        const bool pressed = menu ? ImGui::MenuItem(name, nullptr, i == selected)
                                  : ImGui::Selectable(name, i == selected);
        if (pressed && selected != i) {
            preference = static_cast<eWeaponIconColor>(i);
            changed = true;
        }
        if (!menu && i == selected) ImGui::SetItemDefaultFocus();
    }
    if (menu) ImGui::EndMenu();
    else {
        ImGui::EndCombo();
        ImGui::EndDisabled();
    }
    return changed;
}
