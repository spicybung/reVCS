// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "imgui.h"

inline bool GameplayUiKeyboardBlocked() {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || ImGui::IsAnyItemActive() ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
        return true;
    // # ImGui reports keyboard capture for a focused window even when the navigation cursor is hidden and no widget is using the keyboard.
    return io.WantCaptureKeyboard && io.NavVisible;
}
