// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <string>
#include <vector>

struct CDebugGame;

class CDebugMenu {
public:
    void SetDefault(bool psp) { SetProfile(psp ? 3 : 2); }
    void SetProfile(int profile);
    int Profile() const;
    bool IsOpen() const { return m_bOpen; }
    void Toggle();
    void Close();
    void Prepare(CDebugGame& game);
    void Draw();

    void AddAction(const std::string& group, const std::string& name, std::function<void()> action);
    void AddValue(const std::string& group, const std::string& name, const std::string& value,
                  std::function<void(int)> change);
    void AddToggle(const std::string& group, const std::string& name, bool& value);
    void Message(const std::string& text);

private:
    struct Entry {
        std::string name, value;
        std::function<void(int)> change;
        std::function<void()> action;
    };
    struct Group {
        std::string name;
        std::vector<Entry> entries;
    };
    Group& Section(const std::string& name);
    void Move(int direction);

    std::vector<Group> m_aGroups;
    std::string m_message;
    double m_messageUntil = 0.0;
    bool m_bOpen = false, m_bInSection = false;
    int m_nShader = 1, m_nSection = 0, m_nRow = 0, m_nFirstRow = 0;
};
