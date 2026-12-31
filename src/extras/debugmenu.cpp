// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DebugGame.h"
#include "src/renderer/ShaderProfile.h"
#include <imgui.h>
#include <algorithm>
#include <utility>

void CDebugMenu::SetProfile(int profile)
{
    for (int i = 0; i < int(ShaderProfiles.size()); ++i) {
        if (ShaderProfiles[i] == profile) {
            m_nShader = i;
            return;
        }
    }
}

int CDebugMenu::Profile() const
{
    return ShaderProfiles[m_nShader];
}

void CDebugMenu::Toggle()
{
    if (m_bOpen)
        Close();
    else
        m_bOpen = true;
}

void CDebugMenu::Close()
{
    m_bOpen = false;
    m_bInSection = false;
    m_message.clear();
}

void CDebugMenu::Move(int direction)
{
    const int count = int(ShaderProfiles.size());
    m_nShader = (m_nShader + direction + count) % count;
}

CDebugMenu::Group& CDebugMenu::Section(const std::string& name)
{
    for (auto& group : m_aGroups)
        if (group.name == name)
            return group;
    m_aGroups.push_back({name, {}});
    return m_aGroups.back();
}

void CDebugMenu::AddAction(const std::string& group, const std::string& name, std::function<void()> action)
{
    Section(group).entries.push_back({name, {}, {}, std::move(action)});
}

void CDebugMenu::AddValue(const std::string& group, const std::string& name, const std::string& value,
                          std::function<void(int)> change)
{
    Section(group).entries.push_back({name, value, std::move(change), {}});
}

void CDebugMenu::AddToggle(const std::string& group, const std::string& name, bool& value)
{
    AddValue(group, name, value ? "On" : "Off", [&value](int) { value = !value; });
}

void CDebugMenu::Message(const std::string& text)
{
    m_message = text;
    m_messageUntil = ImGui::GetTime() + 4.0;
}

void CDebugMenu::Prepare(CDebugGame& game)
{
    if (!m_bOpen) return;
    m_aGroups.clear();
    for (auto name : {"Time & Weather", "Cheats", "Spawn", "Render", "Debug Render", "Debug", "Game", "Cam"})
        Section(name);
    AddValue("Render", "Shader", ShaderNames[m_nShader], [this](int direction) { Move(direction); });
    AddGameOptions(*this, game);
    AddDebugOptions(*this, game);
}

void CDebugMenu::Draw()
{
    if (!m_bOpen)
        return;
    if (m_aGroups.empty())
        AddValue("Render", "Shader", ShaderNames[m_nShader], [this](int direction) { Move(direction); });

    auto& io = ImGui::GetIO();
    auto* draw = ImGui::GetForegroundDrawList();
    const auto pressed = [](ImGuiKey key) { return ImGui::IsKeyPressed(key, false); };
    const bool accept = !io.KeyShift && (pressed(ImGuiKey_Enter) || pressed(ImGuiKey_KeypadEnter));
    const bool back = pressed(ImGuiKey_Backspace) || ImGui::IsMouseClicked(ImGuiMouseButton_Right);
    if (pressed(ImGuiKey_Escape) || (back && !m_bInSection)) {
        Close();
        m_aGroups.clear();
        return;
    }
    if (back)
        m_bInSection = false;

    const float font = ImGui::GetFontSize();
    const float row = font + 5.f;
    const float left = 10.f, top = std::min(40.f, io.DisplaySize.y * .07f);
    const float y = top + row + 6.f;
    const float right = left + std::max(132.f, ImGui::CalcTextSize("Time & Weather >").x + 17.f);
    const float edge = std::min(io.DisplaySize.x - 10.f, right + std::max(320.f, font * 23.f));
    const int pageSize = std::max(2, int((io.DisplaySize.y - y - row * 2.f - 14.f) / row));
    const int groups = int(m_aGroups.size());
    const ImVec2 mouse = io.MousePos;
    const bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    int upDown = int(ImGui::IsKeyPressed(ImGuiKey_DownArrow)) - int(ImGui::IsKeyPressed(ImGuiKey_UpArrow));
    int change = int(ImGui::IsKeyPressed(ImGuiKey_RightArrow)) - int(ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
    if (mouse.x >= left && mouse.x < edge && mouse.y >= y && io.MouseWheel != 0.f) {
        m_bInSection = mouse.x >= right;
        upDown = io.MouseWheel > 0.f ? -1 : 1;
    }

    const int previous = m_nSection;
    m_nSection = std::clamp(m_nSection, 0, groups - 1);
    if (!m_bInSection && upDown)
        m_nSection = (m_nSection + upDown + groups) % groups;
    const bool groupClick = click && mouse.x >= left && mouse.x < right &&
                            mouse.y >= y && mouse.y < y + row * groups;
    if (groupClick)
        m_nSection = std::clamp(int((mouse.y - y) / row), 0, groups - 1);
    if (m_nSection != previous)
        m_nFirstRow = m_nRow = 0;

    auto& group = m_aGroups[m_nSection];
    auto& entries = group.entries;
    const int count = int(entries.size());
    const bool enter = groupClick || (!m_bInSection && (accept || change > 0));
    if (enter) {
        m_bInSection = true;
        change = 0;
    }

    if (count) {
        m_nRow = std::clamp(m_nRow, 0, count - 1);
        if (m_bInSection && !enter) {
            m_nRow = (m_nRow + upDown + count) % count;
            if (pressed(ImGuiKey_Home)) m_nRow = 0;
            if (pressed(ImGuiKey_End)) m_nRow = count - 1;
            if (pressed(ImGuiKey_PageUp)) m_nRow = std::max(0, m_nRow - pageSize);
            if (pressed(ImGuiKey_PageDown)) m_nRow = std::min(count - 1, m_nRow + pageSize);
        }
        m_nFirstRow = std::clamp(m_nFirstRow, std::max(0, m_nRow - pageSize + 1), m_nRow);
        m_nFirstRow = std::min(m_nFirstRow, std::max(0, count - pageSize));
        const bool itemClick = click && mouse.x >= right && mouse.x < edge && mouse.y >= y &&
                               mouse.y < y + row * std::min(pageSize, count - m_nFirstRow);
        if (itemClick) {
            m_bInSection = true;
            m_nRow = std::min(count - 1, m_nFirstRow + int((mouse.y - y) / row));
            change = mouse.x >= edge - row ? 1 : mouse.x >= edge - 2.f * row ? -1 : 1;
        }
        auto& entry = entries[m_nRow];
        if (m_bInSection && !enter && !back) {
            if (entry.action && (accept || itemClick)) {
                entry.action();
            } else if (entry.change && (change || accept)) {
                DebugRender.enabled = true;
                entry.change(change ? change : 1);
            }
        }
    }
    if (!m_bOpen) {
        m_aGroups.clear();
        return;
    }

    const ImU32 white = IM_COL32_WHITE;
    const ImU32 faded = IM_COL32(200, 200, 200, 255);
    const ImU32 shade = IM_COL32(0, 0, 0, 193);
    const ImU32 active = IM_COL32(132, 132, 132, 255);
    const int last = std::min(count, m_nFirstRow + pageSize);
    const float bottom = y + std::max(groups, last - m_nFirstRow) * row;
    draw->AddRectFilled({left, top - 4.f}, {edge, y - 3.f}, shade);
    draw->AddText({left + 10.f, top}, white, "Debug Menu");
    if (count > pageSize) {
        const auto counter = std::to_string(m_nRow + 1) + " / " + std::to_string(count);
        draw->AddText({edge - ImGui::CalcTextSize(counter.c_str()).x - 8.f, top}, faded, counter.c_str());
    }
    draw->AddRectFilled({left, y}, {right - 5.f, y + groups * row}, shade);
    for (int i = 0; i < groups; ++i) {
        const float line = y + i * row;
        if (i == m_nSection) {
            draw->AddRectFilled({left, line}, {right - 5.f, line + row},
                                m_bInSection ? IM_COL32(55, 55, 55, 230) : active);
            draw->AddText({right - 18.f, line + 2.f}, white, ">");
        }
        draw->AddText({left + 6.f, line + 2.f}, white, m_aGroups[i].name.c_str());
    }
    draw->AddRectFilled({right, y}, {edge, y + (last - m_nFirstRow) * row}, shade);
    for (int i = m_nFirstRow; i < last; ++i) {
        const auto& item = entries[i];
        const float line = y + (i - m_nFirstRow) * row;
        const bool selected = i == m_nRow && m_bInSection;
        if (selected)
            draw->AddRectFilled({right, line}, {edge, line + row}, active);
        float valueX = edge - 7.f;
        if (item.change) {
            const auto& value = item.value;
            const auto valueWidth = ImGui::CalcTextSize(value.c_str()).x;
            const float start = right + ImGui::CalcTextSize(item.name.c_str()).x + 18.f;
            valueX = std::max(start, edge - 2.1f * row - valueWidth);
            draw->PushClipRect({right, line}, {edge - 2.f * row, line + row}, true);
            draw->AddText({valueX, line + 2.f}, selected ? white : faded, value.c_str());
            draw->PopClipRect();
            draw->AddText({edge - 1.7f * row, line + 2.f}, white, "<");
            draw->AddText({edge - .7f * row, line + 2.f}, white, ">");
        }
        draw->PushClipRect({right, line}, {valueX - 4.f, line + row}, true);
        draw->AddText({right + 6.f, line + 2.f}, white, item.name.c_str());
        draw->PopClipRect();
    }
    const char* help = m_bInSection ? "Left / Right  Change     Enter  Select     Backspace  Back"
                                    : "Up / Down  Move     Enter  Open     Esc  Close";
    if (!count)
        help = "Start a game to use these options.";
    if (m_messageUntil > ImGui::GetTime() && !m_message.empty())
        help = m_message.c_str();
    draw->AddRectFilled({left, bottom + 4.f}, {edge, bottom + row + 7.f}, shade);
    draw->AddText({left + 6.f, bottom + 7.f}, faded, help);
    m_aGroups.clear();
}
