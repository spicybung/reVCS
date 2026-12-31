// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string>

inline std::string GxtPlainText(const std::u16string& units, bool separateLines = true) {
    std::string result;
    for (size_t index = 0; index < units.size(); ++index) {
        uint32_t codepoint = units[index];
        if (codepoint == '~') {
            const auto end = units.find(u'~', index + 1);
            if (end != std::u16string::npos) {
                if (separateLines && end == index + 2 &&
                    (units[index + 1] == u'n' || units[index + 1] == u'N')) result.push_back(' ');
                index = end;
                continue;
            }
        }
        if (codepoint >= 0xD800 && codepoint <= 0xDBFF && index + 1 < units.size() &&
            units[index + 1] >= 0xDC00 && units[index + 1] <= 0xDFFF) {
            codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + units[++index] - 0xDC00;
        } else if (codepoint >= 0xD800 && codepoint <= 0xDFFF) codepoint = 0xFFFD;
        if (codepoint < 0x80) result.push_back(char(codepoint));
        else if (codepoint < 0x800) {
            result.push_back(char(0xC0 | (codepoint >> 6)));
            result.push_back(char(0x80 | (codepoint & 63)));
        } else if (codepoint < 0x10000) {
            result.push_back(char(0xE0 | (codepoint >> 12)));
            result.push_back(char(0x80 | ((codepoint >> 6) & 63)));
            result.push_back(char(0x80 | (codepoint & 63)));
        } else {
            result.push_back(char(0xF0 | (codepoint >> 18)));
            result.push_back(char(0x80 | ((codepoint >> 12) & 63)));
            result.push_back(char(0x80 | ((codepoint >> 6) & 63)));
            result.push_back(char(0x80 | (codepoint & 63)));
        }
    }
    const auto begin = result.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    result = result.substr(begin, result.find_last_not_of(" \t\r\n") - begin + 1);
    return result;
}
