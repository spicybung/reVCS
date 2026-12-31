// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/world/StadiumMarquee.h"

const CDotMatrixBoard& MissionDotMatrixBoard(bool vcs, size_t index) {
    return VcsStadiumMarquee::board;
}

static void AdvanceDotMatrixSigns(CScriptWorld& world, bool vcs, uint32_t elapsed) {
    if (!elapsed) return;
    const size_t count = 1u;
    if (world.dotMatrixSigns.size() != count) {
        world.dotMatrixSigns.assign(count, {});
        for (auto& sign : world.dotMatrixSigns) {
            sign.message = 0u;
            sign.length = 2;  // Native startup message ". ".
        }
    }
    const uint64_t accumulated = uint64_t(world.dotMatrixTickRemainder) + uint64_t(elapsed) * 30u;
    const unsigned ticks = unsigned(accumulated / 1000u);
    world.dotMatrixTickRemainder = uint32_t(accumulated % 1000u);
    if (!ticks) return;
    auto eye = std::array<float,3>{world.x, world.y, world.z};
    if (world.camera.active && world.camera.positionSet) eye = {world.camera.x, world.camera.y, world.camera.z};
    else if (world.particleCameraPosition) eye = world.particleCameraPosition();
    for (unsigned tick = 0; tick < ticks; ++tick) {
        ++world.dotMatrixTicks;
        for (size_t index = 0; index < count; ++index) {
            auto& sign = world.dotMatrixSigns[index];
            if (!sign.active && ((world.dotMatrixTicks + index) & 7u)) continue;
            const auto& board = MissionDotMatrixBoard(vcs, index);
            const float dx = eye[0] - board.start[0];
            const float dy = eye[1] - board.start[1];
            const float distanceSquared = dx * dx + dy * dy;
            sign.active = distanceSquared <= 10000.0f;
            if (!sign.active) continue;
            sign.intensity = distanceSquared <= 5625.0f ? 1.0f : (100.0f - std::sqrt(distanceSquared)) * 0.04f;
            auto random = [&] { return world.nextNativeRandom(); };
            bool restart = false;
            const bool halloween = world.stadiumHalloween;
            const bool concert = halloween && world.activeMissionScriptName && world.activeMissionScriptName() == "renc7";
            const auto nextStadiumMessage = [&] {
                using namespace VcsStadiumMarquee;
                const auto calendar = halloween || world.stadiumChristmas ? Holiday::None : localCalendarHoliday(std::time(nullptr));
                return selectMessage(world.stadiumBillboardMode, sign.message, random, world.stadiumChristmas,
                    halloween, concert, calendar);
            };
            {
                using namespace VcsStadiumMarquee;
                const bool halloweenMessage = sign.message == halloweenGreeting || sign.message == halloweenConcert;
                const bool christmasMessage = sign.message == holidayGreeting || sign.message == christmasGreeting;
                const bool replace = halloween ? sign.message != (concert ? halloweenConcert : halloweenGreeting)
                    : halloweenMessage || (christmasMessage && !world.stadiumChristmas);
                if (sign.message >= messages.size() || (sign.message != rubyGreeting && replace)) {
                    sign.message = nextStadiumMessage();
                    sign.length = uint16_t(messages[sign.message].size());
                    sign.scroll = 0;
                    sign.character = 0;
                    sign.columns.fill(0);
                    restart = true;
                }
            }
            const unsigned phase = restart ? 0u : ++sign.scroll & 7u;
            if (!restart && phase == 0 && ++sign.character >= sign.length) {
                {
                    sign.message = nextStadiumMessage();
                    sign.length = uint16_t(VcsStadiumMarquee::messages[sign.message].size());
                }
                sign.character = 0;
            }
            std::move(sign.columns.begin() + 1, sign.columns.end(), sign.columns.begin());
            uint8_t glyph = 0;
            if (phase < 5 && sign.character < sign.length) {
                {
                    const auto ch = uint8_t(VcsStadiumMarquee::messages[sign.message][sign.character]);
                    glyph = VcsStadiumMarquee::glyph(ch, phase);
                }
            }
            sign.columns.back() = glyph;
        }
    }
}
