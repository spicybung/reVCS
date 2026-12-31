// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "PspStatsEnglish.h"
#include "StatsDay.h"
#include "StatsNumber.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

inline std::string VcsStatsLanguage(std::string locale) {
    for (char& c : locale) if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    if (locale == "SP" || locale == "ES" || locale == "SPANISH") return "SP";
    if (locale == "GE" || locale == "DE" || locale == "GERMAN") return "GE";
    if (locale == "IT" || locale == "ITALIAN") return "IT";
    if (locale == "FR" || locale == "FRENCH") return "FR";
    return {};
}

struct CVcsPspStatRow {
    std::string labelKey, fallback, value;
    unsigned indent = 0;
};

template<class World, class Translate>
std::vector<CVcsPspStatRow> VcsPspStatsRows(
    const World& world, const std::string& language, const Translate& translate,
    CVcsPspDailyPoliceSpending* daily = nullptr, bool ps2 = false) {
    const auto number = [&](const std::string& key, double fallback = 0.0) {
        const auto found = world.statistics.find(key);
        return found != world.statistics.end() && std::isfinite(found->second) ? found->second : fallback;
    };
    const auto integer = [](double value) {
        return int64_t(std::clamp(value, double(INT32_MIN), double(UINT32_MAX)));
    };
    const auto localized = [&](const std::string& key) {
        const std::string translated = translate(key);
        return translated.empty() || translated == key ? VcsPspStatEnglish(key) : translated;
    };
    std::vector<CVcsPspStatRow> rows;
    const auto row = [&](const std::string& key, const std::string& value = {}, unsigned indent = 0) {
        rows.push_back({key, VcsPspStatEnglish(key), value, indent});
    };
    const auto digits = [&](double value) { return std::to_string(integer(value)); };
    const auto count = [&](const char* key, const char* stat) { row(key, digits(number(stat))); };
    const auto indexed = [](const std::string& stat, int index) {
        return stat + "[" + std::to_string(index) + "]";
    };
    const auto time = [](int64_t seconds) {
        seconds = std::max<int64_t>(0, seconds);
        const int64_t mins = seconds / 60;
        const int64_t remainder = seconds % 60;
        return std::to_string(mins) + ":" + (remainder < 10 ? "0" : "") + std::to_string(remainder);
    };
    const auto locale = VcsStatsLanguage(language);
    const bool spanish = locale == "SP";
    const bool metric = !locale.empty();
    const auto money = [&](double value) {
        const std::string amount = StatsMenuNumber(float(value), 2);
        return spanish ? amount + " $" : "$" + amount;
    };
    const auto fraction = [&](double first, double second) {
        return digits(first) + " " + localized("FEST_OO") + " " + digits(second);
    };

    const double total = number("TotalProgressInGame", world.progressTotal);
    const double progress = std::isfinite(total) && total > 0
        ? std::clamp(number("ProgressMade", world.progressMade) / total * 100.0, 0.0, 100.0) : 0.0;
    row("PER_COM", StatsMenuNumber(progress, std::trunc(progress) == progress ? 0 : 1) + "%");
    row("NMISON", digits(number("MissionsGiven", world.missionsGiven)));
    const uint32_t session = world.gameMilliseconds;
    const uint64_t previous = uint64_t(std::max<int64_t>(0, integer(number("PreviousPlayingMilliseconds"))));
    // These labels use hours:minutes; trial times below use minutes:seconds.
    row("ST_TIME", time(session / 60000u));
    row("ST_OVTI", time((previous + session) / 60000u));
    count("DAYSPS", "DaysPassed");
    count("NUMSHV", "TimesSaved");
    struct Field { const char* label; const char* stat; };
    if (world.empireStatsEnabled) {
        row("EMP_STA");
        for (const Field& f : {Field{"ST_E_CD", "EmpireMoneySpentOnDevelopment"},
                {"ST_E_CR", "EmpireMoneySpentOnRepair"}, {"ST_E_BP", "EmpireLargestBuildingEarning"},
                {"ST_E_TE", "EmpireMoneyEarnedFromBuildings"}}) {
            const double value = number(f.stat);
            if (value != 0) row(f.label, money(value), 4);
        }
        const auto& sites = world.empireSitesOwned;
        const auto siteCount = world.empireSites.size();
        if (sites[0]) row("ST_E_OW", fraction(sites[0], double(siteCount)), 4);
        constexpr const char* gangs[] = {"ST_E_OV", "ST_E_OC", "ST_E_OS", "ST_E_OB"};
        for (unsigned i = 0; i < 4; ++i)
            if (sites[i] && siteCount) row(gangs[i], std::to_string(sites[i] * 100 / siteCount) + "%", 4);
        for (const Field& f : {Field{"ATT_SUC", "EmpireAttacks"}, {"DEF_SUC", "EmpireDefenses"}}) {
            const std::string prefix = f.stat;
            const int64_t good = std::max<int64_t>(0, integer(number(prefix + "Successful")));
            const int64_t all = good + std::max<int64_t>(0, integer(number(prefix + "Unsuccessful")));
            if (all) row(f.label, std::to_string(good * 100 / all) + "%", 4);
        }
        for (int i = 1; i <= 6; ++i) {
            const auto kind = std::to_string(i + 1);
            row("PROP_T" + kind, {}, 4);
            const auto level = integer(number("EmpireBusinessesOwnedType" + std::to_string(i)));
            row("CUR_RES", localized(level ? "RES_" + kind + "_" + std::to_string(level) : "RESP_1"), 8);
            row("JOBS_CP", digits(number("EmpireJobsCompletedType" + std::to_string(i))), 8);
        }
    }
    row("FEST_RP", fraction(number("NumberKillFrenziesPassed"), number("TotalNumberKillFrenzies", world.totalRampages)));
    if (number("BalloonsBurst") > 0) row("BAL_BUR", fraction(number("BalloonsBurst"), world.totalBalloons));
    for (const Field& f : {Field{"PE_WAST", "PeopleKilledByPlayer"}, {"NUM_NS", "NecksSnapped"},
            {"PE_WSOT", "PeopleKilledByOthers"}, {"CAR_EXP", "CarsExploded"}, {"BOA_EXP", "BoatsExploded"},
            {"HEL_DST", "HelisDestroyed"}, {"TYREPOP", "TyresPopped"}, {"ST_STAR", "WantedStarsAttained"},
            {"ST_STGN", "WantedStarsEvaded"}, {"TM_BUST", "TimesArrested"}, {"TM_DED", "TimesDied"},
            {"ST_HEAD", "HeadsPopped"}}) count(f.label, f.stat);

    // The retail menu chooses this amount once on the first Stats visit of a game day.
    CVcsPspDailyPoliceSpending transient;
    auto& police = daily ? *daily : transient;
    const int64_t day = integer(number("DaysPassed"));
    if (police.day != day) {
        police.day = day;
        police.amount = int(float((session & 255u) + 80u) * 255.44f);
    }
    row("DAYPLC", money(police.amount));
    int favorite = -1;
    double most = 0, gangKills = 0;
    for (int gang : {8, 9, 12}) {
        const double killed = number(indexed("PedTypeKills", gang));
        gangKills += killed;
        if (killed > most) { favorite = gang; most = killed; }
    }
    if (favorite >= 0) row("ST_GANG", localized("ST_GNG" + std::to_string(favorite - 6)));
    row("GNG_WST", digits(gangKills));
    row("DED_CRI", digits(number(indexed("PedTypeKills", 18))));
    count("KGS_EXP", "KgsOfExplosivesUsed");
    count("BUL_FIR", "RoundsFiredByPlayer");
    count("BUL_HIT", "BulletsThatHit");
    const float shots = float(number("RoundsFiredByPlayer"));
    row("ACCURA", digits(shots > 0 ? std::clamp(number("BulletsThatHit") / shots * 100.0, 0.0, 100.0) : 0) + "%");
    constexpr const char* distances[] = {"OnFoot", "BySwimming", "ByCar", "ByBike", "ByBoat", "ByAir"};
    constexpr const char* miles[] = {"FEST_DF", "DISTSWI", "FEST_DC", "DISTBIK", "DISTBOA", "DISTHEL", "TOT_DIS"};
    constexpr const char* meters[] = {"FESTDFM", "DISTSWM", "FESTDCM", "DISTBIM", "DISTBOM", "DISTHEM", "TOTDISM"};
    std::array<float, 7> distance{};
    for (int i = 0; i < 6; ++i) distance[i] = float(number(std::string("DistanceTravelled") + distances[i]));
    distance[6] = distance[0] + distance[1] + distance[2] + distance[4] + distance[5] + distance[3];
    for (int i = 0; i <= 6; ++i)
        row(metric ? meters[i] : miles[i], StatsMenuNumber(metric ? std::trunc(distance[i]) : distance[i] / 1670.0f, 2));
    row("MXCARDM", StatsMenuNumber(std::trunc(number("MaximumJumpDistance")), 2));
    row("MXCARJM", StatsMenuNumber(std::trunc(number("MaximumJumpHeight")), 2));
    count("MXFLIP", "MaximumJumpFlips");
    row("MXJUMP", digits(number("MaximumJumpSpins")) + "\xC2\xB0");
    row("BSTSTU");
    constexpr const char* stunts[] = {"NOSTUC", "INSTUN", "FLINST", "PRINST", "DBINST", "DBFINS",
        "DBPINS", "TRINST", "FLTRST", "PRTRST", "QUINST", "FQUINS", "PQUINS"};
    const auto stunt = integer(number("BestStuntJump"));
    row(stunts[stunt >= 1 && stunt <= 12 ? stunt : 0]);
    row("NOUNIF", fraction(number("NumberOfUniqueJumpsFound", world.uniqueJumpsFound),
        number("TotalNumberOfUniqueJumps", world.totalUniqueJumps)));
    const auto stuntRecord = [&](const char* label, const char* live, const char* legacy, unsigned decimals) {
        row(label, StatsMenuNumber(std::max(number(live), number(legacy)), decimals));
    };
    stuntRecord("ST_WHEE", "LongestWheelieTime", "LongestWheelie", 0);
    stuntRecord("ST_WHED", "LongestWheelieDistance", "LongestWheelieDist", 2);
    stuntRecord("ST_STOP", "LongestStoppieTime", "LongestStoppie", 0);
    stuntRecord("ST_STOD", "LongestStoppieDistance", "LongestStoppieDist", 2);
    row("ST_FAPD", StatsMenuNumber(number("LongestFacePlantDistance"), 2));
    stuntRecord("ST_2WHE", "Longest2WheelTime", "Longest2Wheel", 0);
    stuntRecord("ST_2WHD", "Longest2WheelDistance", "Longest2WheelDist", 2);
    enum class Format { Count, Cash, Time };
    const auto record = [&](const char* key, const char* stat, Format format = Format::Count) {
        const int64_t value = integer(number(stat, format == Format::Time ? INT32_MAX : 0));
        if (format == Format::Time ? value < INT32_MAX : value > 0)
            row(key, format == Format::Time ? time(value) : format == Format::Cash ? money(double(value)) : std::to_string(value));
    };
    record("FEST_CC", "CriminalsCaught");
    record("FEST_HV", "HighestLevelVigilanteMission");
    record("PASDRO", "PassengersDroppedOffWithTaxi");
    record("MONTAX", "MoneyMadeWithTaxi", Format::Cash);
    record("FEST_LS", "LivesSavedWithAmbulance");
    record("FEST_HA", "HighestLevelAmbulanceMission");
    record("FEST_FE", "FiresExtinguished");
    record("FIRELVL", "HighestLevelFireMission");
    if (world.exportedCars) row("CARSEXP", fraction(world.exportedCars, world.totalExportedCars));
    record("ST_CRA", "CrashMissionMostDamage", Format::Cash);
    if (ps2) record("ST_CRA2", "RushMostDamage", Format::Cash);
    record("BMX_MAL", "MashingUpTheMallFastestTime", Format::Time);
    record("ST_HOVA", "HarborHoverRaceFastestTime", Format::Time);
    record("ST_HOVB", "HaitiHoverRaceFastestTime", Format::Time);
    record("FEST_SH", "ShopliftersApprehended");
    record("ST_SLGS", "CrimewaveValueOfGoodsSaved", Format::Cash);
    record("ST_SLHL", "CrimewaveHighestLevel");
    record("ST_ARHL", "AirAmbulanceHighestLevel");
    record("ST_HTHL", "ViceSightsHighestLevel");
    record("ST_HTSW", "ViceSightsViewed");
    record("ST_FHHL", "FireCopterHighestLevel");
    record("ST_BPHL", "BeachPatrolHighestLevel");
    record("ST_ARFT", "CrimsOnWingsFastestTime", Format::Time);
    if (ps2) record("ST_ARF2", "AirRace2FastestTime", Format::Time);
    record("ST_PCJ1", "PCJPlayTownFastestTime", Format::Time);
    record("ST_PCJ2", "PCJPlayPointFastestTime", Format::Time);
    if (ps2) {
        record("ST_PCJ3", "DockPCJPlayFastestTime", Format::Time);
        record("ST_PCJ4", "ParkPCJPlayFastestTime", Format::Time);
    }
    record("ST_M_FT", "MVRaceFastestTime", Format::Time);
    if (ps2) record("ST_M_F2", "MVRace2FastestTime", Format::Time);
    record("ST_H_FT", "SkywolfFastestTime", Format::Time);
    if (number("DrivingRangeBestScore") > 0) {
        count("ST_BSDR", "DrivingRangeBestScore");
        row("ST_HDDR", StatsMenuNumber(number("DrivingRangeFurthestDrive"), 2));
    }
    if (number("ShootingRangeBestScore") > 0) {
        count("ST_BSSR", "ShootingRangeBestScore");
        const auto rangeTime=integer(number("ShootingRangeFastestTime",INT32_MAX));
        if (rangeTime >= 0 && rangeTime < INT32_MAX) row("ST_BSST",time(rangeTime));
        row("ST_BSSA", digits(number("ShootingRangeBestAccuracy")) + "%");
    }
    const auto courseKey = [](const char* prefix, int i) {
        return std::string(prefix) + (i < 9 ? "0" : "") + std::to_string(i + 1);
    };
    for (int i = 0; i < 9; ++i) {
        const double place = number(indexed("TurismoBestPosition", i), INT32_MAX);
        if (place == INT32_MAX) continue;
        row(courseKey("ST_R_", i));
        row("ST_BPOS", digits(place), 2);
        const auto raceTime = [&](const char* label, const char* stat) {
            const auto seconds = integer(number(indexed(stat, i), INT32_MAX));
            if (seconds > 0 && seconds < INT32_MAX) row(label, time(seconds), 2);
        };
        raceTime("ST_FTIM", "TurismoFastestTime");
        raceTime("ST_FLAP", "TurismoBestLap");
    }
    struct Trial { const char* label; const char* name; int courses; bool jumps; };
    for (const Trial& trial : {Trial{"TT_JSKI", "Watersports", 8, false}, {"ST_SATT", "DTrial", 12, true},
            {"ST_BMXT", "BTrial", 8, true}, {"ST_QBTT", "QTTrial", 4, true}}) {
        bool shown = false;
        const std::string name = trial.name;
        for (int i = 0; i < trial.courses; ++i) {
            const auto lap = integer(number(indexed(name + "BestLap", i)));
            if (lap <= 0 || lap >= INT32_MAX) continue;
            if (!shown) { row(trial.label); shown = true; }
            row(courseKey("ST_C_", i), {}, 2);
            row("ST_FTIM", time(integer(number(indexed(name + "FastestTime", i)))), 4);
            row("ST_FLAP", time(lap), 4);
        }
        const auto air = number(name + "FurthestHoop");
        if (shown && trial.jumps && air > 0) row("ST_MAIR", StatsMenuNumber(air, 2), 2);
    }
    const auto golfLap=integer(number("GTrialBestLap",0));
    if (ps2 && golfLap > 0 && golfLap < INT32_MAX) {
        row("TT_GOLF");
        const auto golfTime=integer(number("GTrialFastestTime",INT32_MAX));
        if (golfTime > 0 && golfTime < INT32_MAX) row("ST_FTIM",time(golfTime),4);
        row("ST_FLAP",time(golfLap),4);
    }
    record("ST_PHOT", "PhotosTaken");
    if (number("NativeStatSTHC04") != 0) count("STHC_04", "NativeStatSTHC04");
    count("ST_DRWN", "TimesDrowned");
    record("SEAGULL", "SeagullsKilled");
    std::array<double, 9> stations{};
    for (int i = 0; i < 9; ++i) stations[i] = number(indexed("RadioTime", i));
    if (std::any_of(stations.begin(), stations.end(), [](double value) { return value != 0; })) {
        const auto station = [&](auto i) { return localized("FEA_FM" + std::to_string(i - stations.begin())); };
        row("FST_MFR", station(std::max_element(stations.begin(), stations.end())));
        row("FST_LFR", station(std::min_element(stations.begin(), stations.end())));
    }
    count("SPRAYIN", "Sprayings");
    row("ST_WEAP", money(number("WeaponBudget")));
    row("ST_AUTO", money(number("AutoPaintingBudget")));
    row("ST_DAMA", money(number("PropertyDestroyed")));
    constexpr int attention[] = {20,50,75,100,150,200,250,300,350,400,500,600,700,800,900,1000,1200,1400,1600,1800};
    const auto level = std::upper_bound(std::begin(attention), std::end(attention), number("HighestMediaAttention"));
    row("CHASE", localized("CHASE" + std::to_string(1 + (level - std::begin(attention)))));
    count("TMSOUT", "TimesOutfitChanged");
    const uint32_t costumes = uint32_t(integer(number("CostumeUnlockMask"))) & 0xffffu;
    if (costumes) row("OUTFITS");
    for (int i = 0; i < 16; ++i)
        if (costumes & (1u << i)) row("OUT_F" + std::to_string(i + 1), {}, 4);
    return rows;
}
