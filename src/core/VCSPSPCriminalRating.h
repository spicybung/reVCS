// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <limits>
#include <string>

struct CVcsPspRank {
    int32_t minimum;
    const char* key;
    const char* english;
};

inline constexpr CVcsPspRank VcsPspRanks[] = {
    {std::numeric_limits<int32_t>::min(), "RATNG57", "The Don of all Liars"},
    {-5999, "RATNG56", "Con Artist"},
    {-3999, "RATNG55", "Shark"},
    {-1999, "RATNG54", "Cheating Rat"},
    {-499, "RATNG53", "Dishonorable"},
    {0, "RATNG1", "Upstanding Citizen"},
    {20, "RATNG2", "Nobody Special"},
    {50, "RATNG3", "Litterer"},
    {75, "RATNG4", "Shoplifter"},
    {100, "RATNG5", "Vandal"},
    {120, "RATNG6", "Do Boy"},
    {150, "RATNG7", "Pickpocket"},
    {200, "RATNG8", "Klepto"},
    {240, "RATNG9", "Snitch"},
    {270, "RATNG10", "Rat"},
    {300, "RATNG11", "Leech"},
    {335, "RATNG12", "Scam Artist"},
    {370, "RATNG13", "Trickster"},
    {400, "RATNG14", "Numbers Runner"},
    {450, "RATNG15", "Hustler"},
    {500, "RATNG16", "Bully"},
    {550, "RATNG17", "Riff-Raff"},
    {600, "RATNG18", "Scalawag"},
    {610, "RATNG19", "Ruffian"},
    {650, "RATNG20", "Outlaw"},
    {700, "RATNG21", "Thug"},
    {850, "RATNG22", "Drop Man"},
    {1000, "RATNG23", "Goon"},
    {1005, "RATNG24", "Goon"},
    {1150, "RATNG25", "Jailbird"},
    {1300, "RATNG26", "Ex-Con"},
    {1500, "RATNG27", "Felon"},
    {1700, "RATNG28", "Bag Man"},
    {2000, "RATNG29", "Wiseguy"},
    {2100, "RATNG30", "Wheelman"},
    {2300, "RATNG31", "Hired Muscle"},
    {2500, "RATNG32", "Hatchetman"},
    {2750, "RATNG33", "Headhunter"},
    {3000, "RATNG34", "Enforcer"},
    {3500, "RATNG35", "Ronin"},
    {4000, "RATNG36", "Fixer"},
    {5000, "RATNG37", "Hitman"},
    {7500, "RATNG38", "Associate"},
    {10000, "RATNG39", "Butcher"},
    {20000, "RATNG40", "Cleaner"},
    {30000, "RATNG41", "Assassin"},
    {40000, "RATNG42", "Consigliere"},
    {50000, "RATNG43", "Made Man"},
    {65000, "RATNG44", "Right-Hand Man"},
    {80000, "RATNG45", "Executioner"},
    {100000, "RATNG46", "Lieutenant"},
    {150000, "RATNG47", "Underboss"},
    {200000, "RATNG48", "Capo"},
    {300000, "RATNG49", "Boss"},
    {375000, "RATNG50", "Kingpin"},
    {500000, "RATNG51", "Don"},
    {1000000, "RATNG52", "Godfather"},
};

inline const CVcsPspRank& VcsPspRank(int32_t score, int32_t arrests, int32_t cash) {
    const auto after = std::upper_bound(std::begin(VcsPspRanks), std::end(VcsPspRanks),
        score, [](int32_t value, const CVcsPspRank& rank) { return value < rank.minimum; });
    auto rank = std::prev(after);
    if ((rank->minimum == 1150 && arrests <= 0) || (rank->minimum == 1000000 && cash <= 10000000))
        --rank;
    return *rank;
}

template<class World>
inline double VcsPspRatingStat(const World& world, const char* key, double fallback = 0) {
    const auto found = world.statistics.find(key);
    return found != world.statistics.end() && std::isfinite(found->second) ? found->second : fallback;
}

inline int32_t VcsPspRatingInteger(double value) {
    return static_cast<int32_t>(std::clamp(value,
        double(std::numeric_limits<int32_t>::min()), double(std::numeric_limits<int32_t>::max())));
}

template<class World>
inline int32_t VcsPspCriminalScore(const World& world) {
    const auto counter = [&](const char* key) -> int64_t {
        return VcsPspRatingInteger(VcsPspRatingStat(world,key));
    };
    const int64_t penalties = counter("CheatedCount");
    int64_t points = world.money / 5000 + counter("TotalLegitimateKills")
        - 3 * (counter("TimesArrested") + counter("TimesDied"))
        + 30 * counter("HelisDestroyed") + counter("LivesSavedWithAmbulance")
        + counter("CriminalsCaught") + counter("FiresExtinguished")
        + 10 * (counter("HighestLevelAmbulanceMission") + counter("HighestLevelFireMission"));
    if (penalties > 0 || counter("HasCheated") != 0)
        points = std::max<int64_t>(-10000, points - penalties);
    else
        points = std::max<int64_t>(0, points);
    int32_t score = VcsPspRatingInteger(double(points));
    const auto rounds = counter("RoundsFiredByPlayer");
    if (rounds > 100) {
        const float accuracy = float(counter("BulletsThatHit")) / float(rounds);
        score = VcsPspRatingInteger(float(score) + 500.0f * accuracy);
    }
    const float total = float(VcsPspRatingStat(world,"TotalProgressInGame",world.progressTotal));
    if (total != 0) {
        const float completed = float(VcsPspRatingStat(world,"ProgressMade",world.progressMade));
        score = VcsPspRatingInteger(float(score) + 1000.0f * (completed / total));
    }
    return score;
}

template<class World, class Translate>
inline std::string VcsPspCriminalRating(const World& world, Translate&& translate) {
    const auto& rank = VcsPspRank(VcsPspCriminalScore(world),
        VcsPspRatingInteger(VcsPspRatingStat(world,"TimesArrested")),world.money);
    return translate(rank.key,rank.english);
}
