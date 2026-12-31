// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/text/Text.h"
#include "src/renderer/DrawHud.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

inline std::string NativeVehicleNameKey(const std::vector<uint8_t>& data, uint32_t model, bool vcs) {
    const auto word = [&](size_t offset) -> uint32_t {
        if (offset > data.size() || data.size() - offset < 4) return 0;
        return uint32_t(data[offset]) | uint32_t(data[offset + 1]) << 8 |
            uint32_t(data[offset + 2]) << 16 | uint32_t(data[offset + 3]) << 24;
    };
    const uint32_t count = word(0x38), table = word(0x3C);
    if (!table || model >= count || uint64_t(table) + uint64_t(model) * 4 + 4 > data.size()) return {};
    const uint32_t info = word(size_t(table) + size_t(model) * 4);
    const size_t nameOffset = 0x158;
    if (!info || uint64_t(info) + nameOffset + 10 > data.size() || data[size_t(info) + 0x10] != 6) return {};
    std::string key;
    for (size_t index = 0; index < 10; ++index) {
        const uint8_t value = data[size_t(info) + nameOffset + index];
        if (!value) return key;
        if (index >= 8 || !((value >= 'A' && value <= 'Z') ||
                (value >= '0' && value <= '9') || value == '_')) return {};
        key.push_back(char(value));
    }
    return {};
}

inline std::string WorldNameUtf8(const std::u16string& text) {
    std::string result;
    for (size_t index = 0; index < text.size(); ++index) {
        uint32_t value = text[index];
        if (value >= 0xD800 && value <= 0xDBFF && index + 1 < text.size() &&
                text[index + 1] >= 0xDC00 && text[index + 1] <= 0xDFFF) {
            value = 0x10000 + ((value - 0xD800) << 10) + (text[++index] - 0xDC00);
        } else if (value >= 0xD800 && value <= 0xDFFF) value = 0xFFFD;
        if (value < 0x80) result.push_back(char(value));
        else if (value < 0x800) {
            result.push_back(char(0xC0 | (value >> 6)));
            result.push_back(char(0x80 | (value & 63)));
        } else if (value < 0x10000) {
            result.push_back(char(0xE0 | (value >> 12)));
            result.push_back(char(0x80 | ((value >> 6) & 63)));
            result.push_back(char(0x80 | (value & 63)));
        } else {
            result.push_back(char(0xF0 | (value >> 18)));
            result.push_back(char(0x80 | ((value >> 12) & 63)));
            result.push_back(char(0x80 | ((value >> 6) & 63)));
            result.push_back(char(0x80 | (value & 63)));
        }
    }
    return result;
}

class CWorldNameHud {
public:
    void update(const std::vector<uint8_t>& data, const CTheZones& zones,
        const CGxtFile& gxt, const CGame& runtime,
        const CScriptWorld& world, const CVector& player, bool vcs) {
        const double now = runtime.elapsed;
        if (!std::isfinite(now)) return;
        if (now < lastTime) reset();
        lastTime = now;
        const int slot = runtime.occupiedVehicle;
        uint32_t model = UINT32_MAX;
        if (slot >= 0 && size_t(slot) < runtime.vehicles.size())
            model = runtime.vehicles[size_t(slot)].nativeDefinition.modelId;
        if (slot != vehicleSlot || model != vehicleModel) {
            vehicleSlot = slot;
            vehicleModel = model;
            if (model != UINT32_MAX) {
                const auto key = NativeVehicleNameKey(data, model, vcs);
                std::u16string text;
                vehicleText = !key.empty() && gxt.lookup(key, "MAIN", text) ? WorldNameUtf8(text) : std::string{};
                vehicleStartedAt = now;
            }
        }
    }

    void draw(ImDrawList* drawList, const CRetailHudAssets* assets,
        const CGame& runtime, const CScriptWorld& world, bool vcs) const {
        if (!drawList || !runtime.hud || runtime.paused || runtime.pauseMenu || !world.wantsHud ||
            world.widescreen || world.cutscene.playing || world.credits.active) return;
        const auto display = ImGui::GetIO().DisplaySize;
        const float scale = display.y / 272.f;
        const float right = display.x - 18.f * scale;
        const float height = 19.f * scale;
        const auto label = [&](const std::string& text, double started, float y, ImU32 color, bool forced) {
            const double elapsed = double(runtime.elapsed) - started;
            const float opacity = forced ? 1.f : float(std::clamp(std::min(elapsed * 4, 6 - elapsed), 0.0, 1.0));
            if (text.empty() || opacity <= 0) return;
            color = (color & ~IM_COL32_A_MASK) | (ImU32(255.f * opacity) << IM_COL32_A_SHIFT);
            const float width = std::max(1.f, display.x - 36.f * scale);
            float fontHeight = height;
            auto extent = revcsMeasureText(assets, text.c_str(), fontHeight, 0, "fancytext");
            if (extent.x > width) {
                fontHeight *= width / extent.x;
                extent = revcsMeasureText(assets, text.c_str(), fontHeight, 0, "fancytext");
            }
            revcsDrawText(drawList, assets, {right - extent.x + scale, y + scale},
                IM_COL32(0, 0, 0, int(255.f * opacity)), text.c_str(), fontHeight, 0, "fancytext");
            revcsDrawText(drawList, assets, {right - extent.x, y}, color,
                text.c_str(), fontHeight, 0, "fancytext");
        };
        label(vehicleText, vehicleStartedAt, 245.f * scale, IM_COL32(170, 215, 165, 255), false);
    }

    const std::string& zone() const { return zoneText; }
    const std::string& vehicle() const { return vehicleText; }

private:
    void reset() {
        zoneKey.clear(); zoneText.clear(); vehicleText.clear();
        vehicleSlot = -1; vehicleModel = UINT32_MAX;
        zoneStartedAt = vehicleStartedAt = 0;
    }
    std::string zoneKey, zoneText, vehicleText;
    int vehicleSlot = -1;
    uint32_t vehicleModel = UINT32_MAX;
    bool forcedZone = false;
    double zoneStartedAt = 0, vehicleStartedAt = 0, lastTime = 0;
};
