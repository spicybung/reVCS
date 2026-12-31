// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TheScripts.h"
#include "MissionGlobals.h"
#include "src/control/scm/ScriptFile.h"
#include "src/control/scm/ScriptTools.h"
#include "src/control/scm/ScriptDebug.h"
#include "ScriptObject.h"
#include "src/core/Attachment.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <new>

namespace {
struct WorldServiceEntry {
    uint32_t offset = 0;
    bool mission = false;
    bool initialize = false;
};

// # MAIN.SCM - Background scripts
bool findWorldService(const std::vector<uint8_t>& bytes, size_t begin, size_t end, const char* name,
                      WorldServiceEntry& entry) {
    constexpr std::array<uint8_t, 3> nameOpcode{0x38, 0x02, 0x0A};
    std::vector<uint8_t> marker(nameOpcode.begin(), nameOpcode.end());
    marker.insert(marker.end(), name, name + std::char_traits<char>::length(name));
    marker.push_back(0);
    for (size_t cursor = begin; cursor + marker.size() <= end; ++cursor) {
        if (!std::equal(marker.begin(), marker.end(), bytes.begin() + cursor))
            continue;
        for (size_t launch = begin; launch + 8 <= end; ++launch) {
            if (bytes[launch + 1] != 0 || bytes[launch + 2] != 6)
                continue;
            const bool ordinary = bytes[launch] == 0x24 && bytes[launch + 7] == 0;
            const bool missionThread = bytes[launch] == 0x79;
            if (!ordinary && !missionThread)
                continue;
            uint32_t label = 0;
            for (size_t byte = 0; byte < 4; ++byte)
                label |= uint32_t(bytes[launch + 3 + byte]) << (8 * byte);
            const uint64_t target = uint64_t(label) + 8;
            if (target < begin || target > cursor || cursor - target > 256)
                continue;
            // # Some retail workers initialize locals or death/arrest before SCRIPT_NAME.
            const auto firstName =
                std::search(bytes.begin() + size_t(target), bytes.begin() + cursor + nameOpcode.size(),
                            nameOpcode.begin(), nameOpcode.end());
            if (firstName != bytes.begin() + cursor)
                continue;
            if (entry.offset && entry.offset != target)
                return false;
            entry = {uint32_t(target), missionThread,
                     (std::string_view(name) == "AMMUNAT" || std::string_view(name) == "ZONEMO")};
        }
    }
    return true;
}

void bindVcsInitializerMissionFlag(const CScriptFile& script, eVcsOpcodePlatform platform,
                                   CScriptWorld& environment) {
    if (environment.declaredMissionFlag >= 0)
        return;
    // # Retail VCS declares this in INITGEN, outside the MAIN instruction range.
    const auto& bytes = script.rawBytes();
    for (const auto& row : script.missions()) {
        const std::string_view name = row.scriptName;
        if (name.size() != 7 || !std::equal(name.begin(), name.end(), "INITGEN",
                                            [](unsigned char a, char b) { return std::toupper(a) == b; }))
            continue;
        if (!row.hasBinaryRange || row.binaryOffset > bytes.size() ||
            row.binarySize > bytes.size() - row.binaryOffset)
            return;
        CScriptReader initializer;
        std::string error;
        if (!initializer.loadFragment(
                {bytes.begin() + row.binaryOffset, bytes.begin() + row.binaryOffset + row.binarySize},
                eScmDialect::Vcs, "INITGEN", error, platform))
            return;
        for (const auto& op : initializer.instructions()) {
            if (op.valid && op.opcode == 0x00D6 && op.operands.size() == 1 &&
                op.operands.front().kind == eScmOperandKind::Global) {
                environment.declaredMissionFlag = op.operands.front().variable;
                return;
            }
        }
        return;
    }
}

class MissionAllocationError : public std::exception {
    char text[256]{};

  public:
    MissionAllocationError(const char* phase, const CRunningScript& vm) noexcept {
        std::snprintf(text, sizeof(text),
                      "Mission memory allocation failed during %s; script %.24s, PC 0x%zX, instructions %zu.",
                      phase, vm.scriptName.c_str(), vm.pc, vm.instructions);
    }
    const char* what() const noexcept override { return text; }
};
}

bool CTheScripts::start(const std::vector<uint8_t>& scm, uint32_t mainOffset,
                        const std::vector<uint32_t>& missionOffsets, CRunningScript& mission,
                        CScriptWorld& environment, bool vcs, eVcsOpcodePlatform platform) {
    stop();
    mission.stop();
    if (scm.empty() || mainOffset >= scm.size() || missionOffsets.empty()) {
        diagnostic = "MAIN.SCM has no valid start or mission list.";
        return false;
    }
    main.environment = &environment;
    mission.environment = &environment;
    main.vcsOpcodePlatform = platform;
    mission.vcsOpcodePlatform = platform;
    environment.scriptTerminationRequests.clear();
    mission.vcs = true;
    main.startRetail(scm, mainOffset, vcs);
    main.isMissionThread = false;
    mission.sharedRetailScript = main.sharedRetailScript;
    main.isInternalMission = false;
    background.reserve(96);
    offsets = missionOffsets;
    globals = main.globals;
    strings = main.globalStrings;
    running = true;
    diagnostic = "MAIN.SCM is starting the game.";
    return true;
}

bool CTheScripts::startWorldServices(const CScriptFile& script, CRunningScript& mission,
                                     CScriptWorld& environment, bool vcs,
                                     const std::vector<int32_t>& initialGlobals,
                                     const std::map<size_t, std::string>& initialStrings,
                                     eVcsOpcodePlatform platform) {
    if (script.header().dialect != eScmDialect::Vcs) {
        diagnostic = "Select a Vice City Stories script.";
        return false;
    }
    if (running) {
        diagnostic = "A script is already running.";
        return false;
    }
    const auto& bytes = script.rawBytes();
    const size_t begin = script.header().mainScriptOffset, end = script.header().mainScriptSize;
    if (begin >= end || end > bytes.size()) {
        diagnostic = "World services need the original MAIN script range.";
        return false;
    }
    constexpr const char* names[] = {"ZONEMO",  "GLOBMON", "99RED",   "SAFEHOU", "GAMHELP", "AUDIMON", "RADIA",
                                     "SHOPMON", "JANDW",   "FACEPLA", "USJ",     "GANGMO",  "AMMUNAT"};
    std::vector<WorldServiceEntry> entries;
    for (const char* name : names) {
        WorldServiceEntry entry;
        if (!findWorldService(bytes, begin, end, name, entry)) {
            diagnostic = std::string("MAIN contains ambiguous world service entries for ") + name + ".";
            return false;
        }
        if (!entry.offset) {
            // # Custom scripts may leave these out.
            const std::string_view serviceName = name;
            if (serviceName == "ZONEMO" || serviceName == "GANGMO" || serviceName == "RADIA" ||
                serviceName == "SHOPMON" || serviceName == "AMMUNAT")
                continue;
            diagnostic = std::string("MAIN does not contain its original ") + name + " world service.";
            return false;
        }
        entries.push_back(entry);
    }
    std::vector<uint32_t> missionOffsets;
    for (const auto& row : script.missions())
        missionOffsets.push_back(row.binaryOffset);
    if (!start(bytes, script.header().mainScriptOffset, missionOffsets, mission, environment, vcs, platform))
        return false;
    if (initialGlobals.size() != globals.size()) {
        diagnostic = "World initializer globals do not match MAIN.";
        running = false;
        return false;
    }
    globals = initialGlobals;
    strings = initialStrings;
    for (size_t cursor = begin; cursor + 4 <= end; ++cursor) {
        const uint16_t opcode = uint16_t(bytes[cursor]) | (uint16_t(bytes[cursor + 1]) << 8);
        const uint8_t globalBase = 205;
        if (opcode != 0x00D6 || bytes[cursor + 2] < globalBase || bytes[cursor + 2] >= 230)
            continue;
        const size_t flag = (size_t(bytes[cursor + 2] - globalBase) << 8) | bytes[cursor + 3];
        if (flag >= globals.size())
            continue;
        environment.declaredMissionFlag = int32_t(flag);
        break;
    }
    bindVcsInitializerMissionFlag(script, platform, environment);
    main.state = eMissionState::Finished;
    main.scriptName = "FREEPLAY";
    main.globals = globals;
    main.globalStrings = strings;
    mission.globals = globals;
    mission.globalStrings = strings;
    if (!bindWorldServices()) {
        diagnostic = "MAIN's native world-area bindings could not be restored.";
        running = false;
        return false;
    }
    synchronizeWorldArea();
    for (const auto& entry : entries)
        addWorldService(entry.offset, entry.mission, entry.initialize);
    diagnostic = "Native collectable, reward, vehicle and stunt world services are running.";
    return true;
}

// # Some shops need the globals set before the first WAIT.
void CTheScripts::addWorldService(uint32_t offset, bool missionThread, bool initialize, bool preserveGlobals) {
    CRunningScript service;
    service.environment = main.environment;
    service.vcsOpcodePlatform = main.vcsOpcodePlatform;
    service.startRetailShared(main.sharedRetailScript, offset, main.vcs, false);
    service.isMissionThread = missionThread;
    service.isInternalMission = false;
    service.missionBase = 0;
    service.globals = globals;
    service.globalStrings = strings;
    if (initialize) {
        // # ZONEMO sets empire locations. AMMUNAT sets up the tutorial.
        for (unsigned pass = 0; pass < 64 && service.state == eMissionState::Running; ++pass)
            service.tick(0, false);
        if (!preserveGlobals)
            publish(service);
    }
    background.push_back(std::move(service));
}

// # Start the debug menu if MAIN skipped it.
const char* CTheScripts::openRetailDebugMenu() {
    if (!running || !main.environment || !main.sharedRetailScript)
        return "Start a native game with MAIN.SCM loaded.";
    const auto entry = RetailDebugMenu::locate(main.scriptBytes(), main.fileOffset, main.vcs);
    if (!entry.thread)
        return "No verified DEBMENU launcher and pad check in this MAIN.SCM.";
    auto worker = std::find_if(background.begin(), background.end(), [&](const auto& vm) {
        return vm.fileOffset == entry.thread && vm.state != eMissionState::Finished;
    });
    if (worker == background.end()) {
        if (background.size() >= 96)
            return "No free background script slot.";
        addWorldService(entry.thread, false);
        worker = background.end() - 1;
    }
    if (worker->state != eMissionState::Running && worker->state != eMissionState::Waiting)
        return "DEBMENU stopped. Check its script report.";
    main.environment->developerMode = true;
    worker->retailMenuButtons = entry.buttons;
    return nullptr;
}

void CTheScripts::restoreLegacyFreeplayRadio(const CRunningScript& foreground) {
    restoreFreeplayService(foreground, "RADIA");
}

void CTheScripts::restoreFreeplayService(const CRunningScript& foreground, const char* name) {
    // # In free play, MAIN stays at the first command.
    const bool shop = std::string_view(name) == "AMMUNAT";
    const bool zone = std::string_view(name) == "ZONEMO";
    const bool selectedService =
        main.scriptName.empty() &&
        (shop || zone || std::string_view(name) == "SHOPMON" || std::string_view(name) == "GANGMO");
    if (!running || !main.environment || (main.scriptName != "FREEPLAY" && !selectedService) ||
        main.state != eMissionState::Finished || main.instructions || main.pc != main.fileOffset ||
        !main.sharedRetailScript || background.size() >= 96)
        return;
    const auto& bytes = main.scriptBytes();
    if (bytes.size() < 8)
        return;
    uint32_t mainLength = 0;
    for (size_t byte = 0; byte < 4; ++byte)
        mainLength |= uint32_t(bytes[byte]) << (8 * byte);
    const uint64_t end = uint64_t(mainLength) + 8;
    if (main.fileOffset >= end || end > bytes.size())
        return;
    WorldServiceEntry entry;
    if (!findWorldService(bytes, main.fileOffset, size_t(end), name, entry) || !entry.offset)
        return;

    bool exists = false;
    visitThreads(foreground, [&](const CRunningScript& thread) {
        if (thread.state == eMissionState::Finished && thread.pendingLaunches.empty())
            return;
        if (thread.fileOffset == entry.offset ||
            (thread.scriptName.size() == std::char_traits<char>::length(name) &&
             std::equal(thread.scriptName.begin(), thread.scriptName.end(), name,
                        [](unsigned char a, char b) { return std::toupper(a) == b; })))
            exists = true;
        for (const auto& launch : thread.pendingLaunches) {
            if (launch.internalMission)
                continue;
            const int64_t address =
                launch.target < 0 ? int64_t(thread.missionBase) - launch.target : int64_t(launch.target) + 8;
            if (address == entry.offset)
                exists = true;
        }
    });
    if (!exists) {
        // # Legacy saves blocked at the gun-shop entrance already carry the live tutorial state. Start the missing worker with those shared globals.
        constexpr std::array<uint8_t, 10> tutorialName{0x38, 0x02, 0x0a, 'M', 'A', 'R', '_', 'A', '4', 0};
        const bool activeTutorial =
            shop && missionIndex >= 0 && foreground.fileOffset <= bytes.size() &&
            bytes.size() - foreground.fileOffset >= tutorialName.size() &&
            std::equal(tutorialName.begin(), tutorialName.end(), bytes.begin() + foreground.fileOffset);
        const bool initializedSites =
            zone && std::any_of(main.environment->empireSites.begin(), main.environment->empireSites.end(),
                                [](const auto& site) {
                                    return site.type != 0 || site.owner != -1 || site.state != -1;
                                });
        if (initializedSites)
            return;
        addWorldService(entry.offset, entry.mission, entry.initialize, activeTutorial);
        if (activeTutorial && globals.size() > 5619) {
            constexpr std::array<uint8_t, 18> lookup{0x7b, 0x03, 1, 3,    51,   6,    0xab, 0x39, 1,
                                                     0,    7,    8, 0xe2, 0xf1, 0xe2, 0xf2, 0xe2, 0xf3};
            const size_t begin = foreground.fileOffset;
            const size_t end = std::min(bytes.size(), begin + 0x3000u);
            if (std::search(bytes.begin() + begin, bytes.begin() + end, lookup.begin(), lookup.end()) !=
                    bytes.begin() + end &&
                globals[5617] == 0 && globals[5618] == 0 && globals[5619] == 0) {
                globals[5617] = globals[2176];
                globals[5618] = globals[2206];
                globals[5619] = globals[2236];
            }
        }
    }
}

namespace {
bool worldServiceInteger(const std::vector<uint8_t>& bytes, size_t& cursor, int32_t& value) {
    if (cursor >= bytes.size())
        return false;
    const uint8_t kind = bytes[cursor++];
    if (kind == 1 || kind == 2) {
        value = 0;
        return true;
    }
    const size_t count = kind == 7 ? 1 : kind == 8 ? 2 : (kind == 6 || kind == 9) ? 4 : 0;
    if (!count || count > bytes.size() - cursor)
        return false;
    uint32_t bits = 0;
    for (size_t index = 0; index < count; ++index)
        bits |= uint32_t(bytes[cursor++]) << (8 * index);
    value = count == 1 ? int8_t(bits) : count == 2 ? int16_t(bits) : int32_t(bits);
    return true;
}
}

bool CTheScripts::bindWorldServices() {
    worldAreaGlobal = -1;
    worldDefaultArea = -1;
    worldAreaModes.clear();
    if (main.scriptName != "FREEPLAY")
        return true;
    scriptVisibleArea = main.environment->area;
    const auto& bytes = main.scriptBytes();
    if (bytes.size() < 8)
        return false;
    uint32_t mainEnd = 0;
    for (size_t index = 0; index < 4; ++index)
        mainEnd |= uint32_t(bytes[index]) << (8 * index);
    const size_t end = std::min(bytes.size(), size_t(mainEnd) + 8);
    for (size_t cursor = 8; cursor + 5 < end; ++cursor) {
        // # The native area function first publishes its local0 selector to a global.
        if (bytes[cursor] != 0x35 || bytes[cursor + 1] != 0 || bytes[cursor + 2] < 205 ||
            bytes[cursor + 2] >= 230 || bytes[cursor + 4] != 13)
            continue;
        std::vector<std::pair<int32_t, int32_t>> modes;
        int32_t defaultArea = -1;
        const size_t limit = std::min(end, cursor + 256);
        for (size_t compare = cursor + 5; compare + 4 < limit; ++compare) {
            if (bytes[compare] != 0x1B || bytes[compare + 1] != 0 || bytes[compare + 2] != 13)
                continue;
            size_t argument = compare + 3;
            int32_t mode = 0;
            if (!worldServiceInteger(bytes, argument, mode) || argument + 7 > limit ||
                bytes[argument] != 0x22 || bytes[argument + 1] != 0 || bytes[argument + 2] != 6)
                continue;
            uint32_t alternate = 0;
            for (size_t byte = 0; byte < 4; ++byte)
                alternate |= uint32_t(bytes[argument + 3 + byte]) << (8 * byte);
            const size_t branch = size_t(alternate) + 8;
            if (branch <= argument + 7 || branch > limit)
                continue;
            for (size_t instruction = argument + 7; instruction + 2 < branch; ++instruction) {
                if (bytes[instruction] != 0xEA || bytes[instruction + 1] != 0x02)
                    continue;
                size_t valueAt = instruction + 2;
                int32_t area = 0;
                if (worldServiceInteger(bytes, valueAt, area) && valueAt <= branch) {
                    modes.emplace_back(mode, area);
                    break;
                }
            }
            if (branch + 2 < limit && bytes[branch] == 0xEA && bytes[branch + 1] == 0x02) {
                size_t valueAt = branch + 2;
                worldServiceInteger(bytes, valueAt, defaultArea);
            }
        }
        if (modes.size() < 3 || defaultArea < 0)
            continue;
        if (worldAreaGlobal >= 0)
            return false;
        worldAreaGlobal = (int32_t(bytes[cursor + 2] - 205) << 8) | bytes[cursor + 3];
        worldDefaultArea = defaultArea;
        worldAreaModes = std::move(modes);
    }
    return worldAreaGlobal >= 0 && size_t(worldAreaGlobal) < globals.size();
}

void CTheScripts::synchronizeWorldArea() {
    if (worldAreaGlobal < 0 || !main.environment)
        return;
    int32_t& mode = globals[size_t(worldAreaGlobal)];
    int32_t currentArea = worldDefaultArea;
    for (const auto& entry : worldAreaModes)
        if (entry.first == mode)
            currentArea = entry.second;
    const int32_t visibleArea = main.environment->area;
    if (currentArea == visibleArea)
        return;
    for (const auto& entry : worldAreaModes)
        if (entry.second == visibleArea) {
            mode = entry.first;
            return;
        }
    // # An externally selected interior uses the native function's default branch.
    mode = 0;
    while (std::any_of(worldAreaModes.begin(), worldAreaModes.end(),
                       [mode](const auto& entry) { return entry.first == mode; }))
        ++mode;
}

int32_t CTheScripts::stuntSuppressionGlobal() const {
    const auto& bytes = main.scriptBytes();
    constexpr std::array<const char*, 2> names{"JANDW", "FACEPLA"};
    std::set<size_t> candidates;
    for (size_t worker = 0; worker < names.size(); ++worker) {
        std::vector<uint8_t> marker{0x38, 0x02, 0x0A};
        const std::string name = names[worker];
        marker.insert(marker.end(), name.begin(), name.end());
        marker.push_back(0);
        const auto found = std::search(bytes.begin(), bytes.end(), marker.begin(), marker.end());
        if (found == bytes.end())
            return -1;
        const size_t start = size_t(found - bytes.begin());
        const size_t end = std::min(bytes.size(), start + 512);
        const uint8_t globalBase = 205;
        std::set<size_t> referenced;
        for (size_t cursor = start + marker.size(); cursor + 5 < end; ++cursor) {
            if (bytes[cursor] != 0x1B || bytes[cursor + 1] != 0 || bytes[cursor + 2] < globalBase ||
                bytes[cursor + 2] >= 230)
                continue;
            size_t argument = cursor + 4;
            int32_t value = 0;
            if (!worldServiceInteger(bytes, argument, value) || value != 1)
                continue;
            const size_t index = (size_t(bytes[cursor + 2] - globalBase) << 8) | bytes[cursor + 3];
            if (index < globals.size() && (!worker || candidates.count(index)))
                referenced.insert(index);
        }
        candidates = std::move(referenced);
    }
    return candidates.size() == 1 ? int32_t(*candidates.begin()) : -1;
}

void CTheScripts::stop() {
    ScmDebugger.resetSession();
    running = false;
    missionIndex = -1;
    main.stop();
    background.clear();
    main.isMissionThread = false;
    main.isInternalMission = false;
    offsets.clear();
    globals.clear();
    strings.clear();
    diagnostic.clear();
    backgroundErrors.clear();
    worldAreaGlobal = -1;
    worldDefaultArea = -1;
    worldAreaModes.clear();
}

void CTheScripts::discardMissionAttempt(CRunningScript& mission) {
    if (!mission.isInternalMission || !mission.missionBase)
        return;
    mission.removeMissionMarkers();
    // # Label-launched children inherit the mission binary's base. MAIN and its world services own separate threads and keep running through a retry.
    background.erase(
        std::remove_if(background.begin(), background.end(),
                       [&](const auto& child) { return child.missionBase == mission.missionBase; }),
        background.end());
}

void CTheScripts::stopSelectedMission(CRunningScript& mission) {
    ScmDebugger.resetSession();
    auto* environment = mission.environment ? mission.environment : main.environment;
    if (environment) {
        auto& world = *environment;
        CleanupVcsMissionAttempt(world);
        ReleaseVcsCharacterAttachmentState(world, 0);
        const int32_t flag = world.declaredMissionFlag;
        if (flag >= 0 && size_t(flag) < globals.size())
            globals[size_t(flag)] = 0;
        const int32_t stuntGuard = stuntSuppressionGlobal();
        if (stuntGuard >= 0)
            globals[size_t(stuntGuard)] = 0;
        ResetMissionPresentation(world);
        world.control = true;
        world.cameraControlEnabled = true;
        world.playerPositionFrozen = false;
        world.applyPlayerCarBrakes = false;
        world.playerCollisionEnabled = true;
        world.playerVisible = true;
        world.playerSuffersCriticalHits = true;
        world.playerCanBeShotInVehicle = true;
        world.playerCantBeDraggedOut = false;
        world.playerAttachedVehicle = -1;
        world.camera.active = false;
        world.camera.restoreRequested = true;
        world.camera.cutsceneOwned = false;
        world.camera.transitioning = false;
        world.camera.transitionPending = false;
        world.fadeAlpha = 0;
        world.fading = false;
        world.widescreen = false;
        world.timeFrozen = false;
        world.nativeTimeScale = 1;
        world.statistics["TimeScale"] = 1;
        world.introMissionProtected = false;
        world.introMissionRestartQueued = false;
        world.carDensityMultiplier = 1;
        world.pedDensityMultiplier = 1;
        for (size_t index = 0; index < 5; ++index) {
            world.audioSlots[index] = {};
            world.audioSlots[index].serial = world.nextAudioSerial++;
        }
    }
    discardMissionAttempt(mission);
    const bool hasProgram = !main.scriptBytes().empty();
    const auto source = hasProgram ? main.sharedRetailScript : mission.sharedRetailScript;
    const auto script = hasProgram ? main.script : mission.script;
    const bool vcs = hasProgram ? main.vcs : mission.vcs;
    const auto platform = hasProgram ? main.vcsOpcodePlatform : mission.vcsOpcodePlatform;
    const auto discardSelectedLaunch = [&](CRunningScript& thread) {
        auto& pending = thread.pendingLaunches;
        pending.erase(std::remove_if(pending.begin(), pending.end(),
                                     [&](const auto& request) {
                                         return request.internalMission && request.target == missionIndex;
                                     }),
                      pending.end());
    };
    discardSelectedLaunch(main);
    for (auto& thread : background)
        discardSelectedLaunch(thread);
    mission.stop();
    missionIndex = -1;
    mission.environment = environment;
    mission.vcs = vcs;
    mission.vcsOpcodePlatform = platform;
    mission.sharedRetailScript = source;
    mission.script = script;
    mission.isMissionThread = false;
    mission.isInternalMission = false;
    mission.globals = globals;
    mission.globalStrings = strings;
    main.globals = globals;
    main.globalStrings = strings;
    for (auto& thread : background) {
        thread.globals = globals;
        thread.globalStrings = strings;
    }
    if (!main.scriptBytes().empty() && !main.scriptStoppedWithError())
        running = true;
    diagnostic = "The selected mission stopped; native world services continue.";
}

bool CTheScripts::debuggerStep(CRunningScript& mission, const CRunningScript* target) {
    if (!running || !ScmDebugger.paused || !target)
        return false;
    CRunningScript* selected = nullptr;
    if (target == &mission)
        selected = &mission;
    else if (target == &main)
        selected = &main;
    else
        for (auto& thread : background)
            if (target == &thread) {
                selected = &thread;
                break;
            }
    if (!selected)
        return false;
    ScmDebugger.stoppedThread = selected;
    ScmDebugger.stepPending = true;
    const size_t before = selected->instructions;
    run(*selected, 0, false);
    ScmDebugger.stepPending = false;
    ScmDebugger.stoppedOffset =
        selected->wholeScm ? selected->pc : size_t(selected->fileOffset) + selected->pc;
    return selected->instructions == before + 1;
}

bool CTheScripts::startCoopMission(int32_t index, CRunningScript& mission) {
    if (!running || index < 0 || size_t(index) >= offsets.size() || !main.environment)
        return false;
    if (missionIndex == index &&
        (mission.state == eMissionState::Running || mission.state == eMissionState::Waiting))
        return true;
    if (missionIndex >= 0) {
        discardMissionAttempt(mission);
        CleanupVcsMissionAttempt(*main.environment);
    }
    mission.stop();
    CRunningScript caller;
    CRunningScript::ScriptLaunch request;
    request.internalMission = true;
    request.missionThread = true;
    request.target = index;
    caller.pendingLaunches.push_back(std::move(request));
    return launch(caller, mission);
}

// # Restarting a mission
bool CTheScripts::restartMission(int32_t index, CRunningScript& mission) {
    if (!running || index < 0 || size_t(index) >= offsets.size() || !main.environment)
        return false;
    discardMissionAttempt(mission);
    CleanupVcsMissionAttempt(*main.environment);
    const auto discardDuplicate = [index](CRunningScript& thread) {
        auto& requests = thread.pendingLaunches;
        requests.erase(std::remove_if(requests.begin(), requests.end(),
                                      [index](const auto& request) {
                                          return request.internalMission && request.target == index;
                                      }),
                       requests.end());
    };
    discardDuplicate(main);
    for (auto& thread : background)
        discardDuplicate(thread);
    mission.stop();
    missionIndex = -1;
    return startCoopMission(index, mission);
}

bool CTheScripts::startSelectedMission(const CScriptFile& script, int32_t index, CRunningScript& mission,
                                       CScriptWorld& environment, bool vcs, eVcsOpcodePlatform platform) {
    if (script.header().dialect != eScmDialect::Vcs) {
        diagnostic = "Select a Vice City Stories script.";
        return false;
    }
    if (index < 0 || size_t(index) >= script.missions().size() ||
        !script.missions()[size_t(index)].hasBinaryRange) {
        diagnostic = "The selected mission has no native script.";
        return false;
    }
    if (running) {
        if (missionIndex >= 0 && mission.isInternalMission) {
            stopSelectedMission(mission);
        }
        return restartMission(index, mission);
    }

    WorldServiceEntry audioMonitor;
    std::vector<WorldServiceEntry> shopServices;
    const auto& bytes = script.rawBytes();
    const size_t begin = script.header().mainScriptOffset, end = script.header().mainScriptSize;
    if (begin >= end || end > bytes.size()) {
        diagnostic = "The mission points outside MAIN.SCM.";
        return false;
    }
    if (!findWorldService(bytes, begin, end, "AUDIMON", audioMonitor) || !audioMonitor.offset) {
        diagnostic = "The mission needs AUDIMON in MAIN.SCM.";
        return false;
    }
    const std::array<const char*, 4> names = {"ZONEMO", "GANGMO", "SHOPMON", "AMMUNAT"};
    for (const char* name : names) {
        WorldServiceEntry entry;
        if (!findWorldService(bytes, begin, end, name, entry)) {
            diagnostic = std::string("MAIN contains ambiguous world service entries for ") + name + ".";
            return false;
        }
        if (entry.offset)
            shopServices.push_back(entry);
    }

    const auto savedGlobals = mission.globals;
    const auto savedStrings = mission.globalStrings;
    std::vector<uint32_t> missionOffsets;
    for (const auto& entry : script.missions())
        missionOffsets.push_back(entry.binaryOffset);
    if (!start(script.rawBytes(), script.header().mainScriptOffset, missionOffsets, mission, environment, vcs,
               platform))
        return false;
    if (savedGlobals.size() == globals.size()) {
        globals = savedGlobals;
        strings = savedStrings;
    }
    // # Run the selected mission while MAIN waits.
    main.state = eMissionState::Finished;
    main.globals = globals;
    main.globalStrings = strings;
    bindVcsInitializerMissionFlag(script, platform, environment);
    CRunningScript service;
    service.environment = &environment;
    service.vcsOpcodePlatform = platform;
    service.startRetailShared(main.sharedRetailScript, audioMonitor.offset, true, false);
    service.isMissionThread = service.isInternalMission = false;
    service.missionBase = 0;
    service.globals = globals;
    service.globalStrings = strings;
    service.tick(0, false);
    if (service.scriptStoppedWithError()) {
        diagnostic = "AUDIMON failed. " + service.diagnostic;
        running = false;
        return false;
    }
    publish(service);
    background.push_back(std::move(service));
    for (const auto& entry : shopServices)
        addWorldService(entry.offset, entry.mission, entry.initialize);
    return startCoopMission(index, mission);
}

void CTheScripts::publish(const CRunningScript& vm) {
    globals = vm.globals;
    strings = vm.globalStrings;
    if (worldAreaGlobal >= 0 && vm.environment)
        scriptVisibleArea = vm.environment->area;
}

// # Stopping scripts
void CTheScripts::processScriptTerminations(CRunningScript& mission) {
    if (!main.environment)
        return;
    auto requests = std::move(main.environment->scriptTerminationRequests);
    main.environment->scriptTerminationRequests.clear();
    for (const auto& name : requests) {
        const auto terminate = [&](CRunningScript& vm) {
            if (vm.state != eMissionState::Running && vm.state != eMissionState::Waiting)
                return;
            std::string normalized = vm.scriptName;
            for (char& character : normalized)
                if (character >= 'A' && character <= 'Z')
                    character += char('a' - 'A');
            if (normalized != name)
                return;
            vm.state = eMissionState::Finished;
            vm.pendingLaunches.clear();
            vm.delayMilliseconds = 0;
            vm.vcsAbsoluteWait = false;
            if (vm.isMissionThread) {
                vm.missionCleanupRequested = true;
                if (vm.environment)
                    CleanupVcsMissionActors(*vm.environment);
            }
            vm.diagnostic.clear();
        };
        terminate(main);
        terminate(mission);
        for (auto& vm : background)
            terminate(vm);
    }
}

void CTheScripts::run(CRunningScript& vm, uint32_t elapsedMilliseconds, bool advanceEnvironment) {
    if (vm.globals.size() != globals.size())
        return;
    // # A host doorway changes the logical interior. SCM can independently select a temporary visibility area for a cutscene while Vic remains outside.
    if (worldAreaGlobal >= 0 && vm.environment && vm.environment->area != scriptVisibleArea)
        synchronizeWorldArea();
    vm.globals.swap(globals);
    vm.globalStrings.swap(strings);
    try {
        vm.tick(elapsedMilliseconds, advanceEnvironment);
    } catch (...) {
        vm.globals.swap(globals);
        vm.globalStrings.swap(strings);
        throw;
    }
    vm.globals.swap(globals);
    vm.globalStrings.swap(strings);
    if (worldAreaGlobal >= 0 && vm.environment)
        scriptVisibleArea = vm.environment->area;
}

bool CTheScripts::launch(CRunningScript& caller, CRunningScript& mission) {
    while (!caller.pendingLaunches.empty()) {
        if (caller.pendingLaunches.front().internalMission &&
            (mission.state == eMissionState::Running || mission.state == eMissionState::Waiting))
            return true;
        auto request = std::move(caller.pendingLaunches.front());
        caller.pendingLaunches.pop_front();
        uint32_t offset = 0;
        if (request.internalMission) {
            if (request.target < 0 || size_t(request.target) >= offsets.size()) {
                diagnostic = "Retail mission launch index is outside MAIN.SCM's mission table.";
                return false;
            }
            offset = offsets[size_t(request.target)];
        } else {
            const int64_t address =
                request.target < 0 ? int64_t(caller.missionBase) - request.target : int64_t(request.target) + 8;
            if (address < 0 || address >= int64_t(main.scriptBytes().size())) {
                diagnostic = "Retail thread launch label is outside MAIN.SCM.";
                return false;
            }
            offset = uint32_t(address);
        }
        if (main.state == eMissionState::Finished && !main.instructions && !request.internalMission &&
            request.arguments.empty() && request.strings.empty()) {
            const bool activeService =
                std::any_of(background.begin(), background.end(), [&](const auto& worker) {
                    if (worker.fileOffset != offset || worker.state == eMissionState::Finished)
                        return false;
                    return worker.scriptName == "ammunat" || worker.scriptName == "shopmon" ||
                           worker.scriptName == "zonemo" || worker.scriptName == "gangmo";
                });
            if (activeService)
                continue;
        }
        if (!request.internalMission && background.size() >= 96) {
            diagnostic = "Native background script pool is full.";
            return false;
        }
        if (request.arguments.size() > 128) {
            diagnostic = "Script launch has too many arguments.";
            return false;
        }
        CRunningScript child;
        child.environment = main.environment;
        child.vcsOpcodePlatform = main.vcsOpcodePlatform;
        child.startRetailShared(main.sharedRetailScript, offset, main.vcs, false);
        child.isMissionThread = request.missionThread;
        child.isInternalMission = request.internalMission;
        child.missionSlot = request.internalMission ? request.target : -1;
        if (!request.internalMission)
            child.missionBase = caller.missionBase;
        if (request.internalMission &&
            !ClearRetailMissionGlobals(main.scriptBytes(), main.vcs, globals, strings, diagnostic))
            return false;
        child.globals = globals;
        child.globalStrings = strings;
        for (size_t index = 0; index < request.arguments.size(); ++index)
            child.locals[index] = request.arguments[index];
        child.localStrings = std::move(request.strings);
        if (request.internalMission) {
            for (unsigned pass = 0;
                 pass < 64 && child.state == eMissionState::Running && !ScmDebugger.paused; ++pass)
                child.tick(0, false);
            publish(child);
            const bool stoppedChild = ScmDebugger.stoppedThread == &child;
            mission = std::move(child);
            missionIndex = request.target;
            if (stoppedChild)
                ScmDebugger.stoppedThread = &mission;
            diagnostic = "Retail mission " + std::to_string(missionIndex) + " launched by MAIN.";
            if (mission.state == eMissionState::Unsupported || mission.state == eMissionState::Fault) {
                diagnostic = "Startup/mission slot " + std::to_string(missionIndex) + " (" +
                             mission.scriptName + "): " + mission.diagnostic;
                return false;
            }
            if (mission.state == eMissionState::Finished) {
                missionIndex = -1;
                diagnostic = mission.diagnostic;
            }
        } else {
            if (background.size() >= 96) {
                diagnostic = "Native background script pool is full.";
                return false;
            }
            background.push_back(std::move(child));
        }
    }
    return true;
}

void CTheScripts::tick(uint32_t elapsedMilliseconds, CRunningScript& mission) {
    if (!running || ScmDebugger.paused)
        return;
    const char* phase = "foreground script";
    const CRunningScript* activeVm = &mission;
    try {
        if (mission.globals.empty()) {
            mission.globals = globals;
            mission.globalStrings = strings;
        }
        run(mission, elapsedMilliseconds, true);
        if (ScmDebugger.paused)
            return;
        if (mission.state == eMissionState::Unsupported || mission.state == eMissionState::Fault) {
            diagnostic = "Mission " + mission.scriptName + ": " + mission.diagnostic;
            running = false;
            mission.globals = globals;
            mission.globalStrings = strings;
            return;
        }
        if (mission.environment)
            elapsedMilliseconds = mission.environment->nativeFrameMilliseconds;
        processScriptTerminations(mission);
        phase = "foreground launch";
        if (!launch(mission, mission)) {
            running = false;
            return;
        }
        if (ScmDebugger.paused)
            return;
        if (mission.state == eMissionState::Finished && missionIndex >= 0) {
            if (mission.missionOutcome == eMissionOutcome::Failed)
                discardMissionAttempt(mission);
            missionIndex = -1;
            diagnostic = mission.diagnostic;
        }
        processScriptTerminations(mission);
        phase = "MAIN script";
        activeVm = &main;
        if (main.pendingLaunches.empty())
            run(main, elapsedMilliseconds, false);
        if (ScmDebugger.paused)
            return;
        processScriptTerminations(mission);
        phase = "MAIN launch";
        if (!launch(main, mission)) {
            running = false;
            return;
        }
        if (ScmDebugger.paused)
            return;
        processScriptTerminations(mission);
        const size_t count = background.size();
        for (size_t index = 0; index < count; ++index) {
            phase = "background script";
            activeVm = &background[index];
            if (background[index].pendingLaunches.empty())
                run(background[index], elapsedMilliseconds, false);
            if (ScmDebugger.paused)
                return;
            processScriptTerminations(mission);
        }
        phase = "background launch";
        for (size_t index = 0; index < count; ++index) {
            if (background[index].pendingLaunches.empty())
                continue;
            activeVm = &background[index];
            CRunningScript caller = std::move(background[index]);
            const bool valid = launch(caller, mission);
            background[index] = std::move(caller);
            processScriptTerminations(mission);
            if (!valid) {
                running = false;
                return;
            }
            if (ScmDebugger.paused)
                return;
        }
        phase = "finished thread cleanup";
        activeVm = &main;
        for (const auto& thread : background)
            if (thread.state == eMissionState::Finished && thread.missionCleanupRequested)
                main.missionCleanupRequested = true;
        background.erase(std::remove_if(background.begin(), background.end(),
                                        [](const auto& vm) { return vm.state == eMissionState::Finished; }),
                         background.end());
        if (main.state == eMissionState::Unsupported || main.state == eMissionState::Fault) {
            diagnostic = "MAIN: " + main.diagnostic;
            running = false;
            mission.state = main.state;
            mission.diagnostic = diagnostic;
        }
        for (const auto& vm : background)
            if (vm.scriptStoppedWithError()) {
                const std::string reason = "Background " + vm.scriptName + ": " + vm.diagnostic;
                backgroundErrors.insert(reason);
                if (vm.scriptName == "audimon" || vm.scriptName == "AUDIMON") {
                    diagnostic = reason;
                    running = false;
                    mission.recordRuntimeFault(reason);
                }
            }
        phase = "foreground globals";
        activeVm = &mission;
        mission.globals = globals;
        mission.globalStrings = strings;
    } catch (const std::bad_alloc&) {
        throw MissionAllocationError(phase, *activeVm);
    }
}

void CTheScripts::failMission(CRunningScript& mission, const std::string& reason) {
    if (!running)
        return;
    const bool arrested = (mission.environment && mission.environment->playerArrested) ||
                          reason.find("Busted") != std::string::npos;
    const auto failure = arrested ? eMissionFailure::Arrest : eMissionFailure::Death;
    const auto unwind = [&](CRunningScript& thread) {
        if (!thread.isMissionThread ||
            (thread.state != eMissionState::Running && thread.state != eMissionState::Waiting))
            return;
        thread.globals = globals;
        thread.globalStrings = strings;
        if (thread.handleDeathArrest(failure)) {
            publish(thread);
            diagnostic = thread.diagnostic;
        } else if (thread.state == eMissionState::Unsupported || thread.state == eMissionState::Fault) {
            diagnostic = thread.diagnostic;
        }
    };
    unwind(mission);
    if (mission.state == eMissionState::Unsupported || mission.state == eMissionState::Fault)
        return;
    for (auto& thread : background)
        unwind(thread);
    mission.globals = globals;
    mission.globalStrings = strings;
}

bool CTheScripts::applyCoopOutcome(CRunningScript& mission, eMissionOutcome outcome, eMissionFailure failure,
                                   const std::string& key) {
    if (!mission.environment || (outcome != eMissionOutcome::Passed && outcome != eMissionOutcome::Failed) ||
        key.size() > 64 || unsigned(failure) > 3)
        return false;
    auto& world = *mission.environment;
    failure = outcome == eMissionOutcome::Passed ? eMissionFailure::None
              : failure == eMissionFailure::None ? eMissionFailure::Script
                                                 : failure;
    if (outcome == eMissionOutcome::Failed)
        mission.removeMissionMarkers();
    const bool alreadyPassed =
        world.missionResult.outcome == eMissionOutcome::Passed && world.missionResult.key == key;
    if (outcome == eMissionOutcome::Passed && !alreadyPassed && !key.empty() &&
        !world.passedMissions.count(key))
        mission.registerMissionPassed(key, false);
    if (mission.missionResultSequence != world.missionResult.sequence || mission.missionResultKey != key)
        mission.missionResultSequence = 0;
    mission.recordMissionOutcome(outcome, failure, key,
                                 outcome == eMissionOutcome::Passed ? "Mission passed." : "Mission failed.");
    const auto finish = [&](CRunningScript& thread) {
        if (!thread.isMissionThread)
            return;
        thread.missionOutcome = outcome;
        thread.missionFailure = failure;
        thread.missionResultKey = key;
        thread.missionResultSequence = world.missionResult.sequence;
        thread.state = eMissionState::Finished;
        thread.delayMilliseconds = 0;
        thread.vcsAbsoluteWait = false;
        thread.pendingLaunches.clear();
        thread.missionCleanupRequested = true;
    };
    const size_t completedBase = mission.missionBase;
    const bool selected = mission.isInternalMission && completedBase != 0;
    finish(mission);
    if (selected)
        for (auto& thread : background)
            if (thread.missionBase == completedBase)
                finish(thread);
    const int32_t flag = world.declaredMissionFlag;
    const auto clearFlag = [flag](auto& values) {
        if (flag >= 0 && size_t(flag) < values.size())
            values[size_t(flag)] = 0;
    };
    clearFlag(globals);
    clearFlag(main.globals);
    clearFlag(mission.globals);
    for (auto& thread : background)
        clearFlag(thread.globals);
    const int32_t stuntGuard = stuntSuppressionGlobal();
    if (stuntGuard >= 0) {
        globals[size_t(stuntGuard)] = 0;
        main.globals[size_t(stuntGuard)] = 0;
        mission.globals[size_t(stuntGuard)] = 0;
        for (auto& thread : background)
            thread.globals[size_t(stuntGuard)] = 0;
    }
    CleanupVcsMissionAttempt(world);
    ReleaseVcsCharacterAttachmentState(world, 0);
    world.control = true;
    world.cameraControlEnabled = true;
    world.camera.active = false;
    world.camera.cutsceneOwned = false;
    world.camera.restoreRequested = true;
    world.widescreen = false;
    world.timeFrozen = false;
    world.playerPositionFrozen = false;
    world.playerAttachedVehicle = -1;
    world.applyPlayerCarBrakes = false;
    world.playerVisible = true;
    world.playerCollisionEnabled = true;
    VcsClearScreenFade(world);
    world.failCurrentMission = 0;
    world.messageKey = outcome == eMissionOutcome::Passed ? "M_PASS" : "M_FAIL";
    world.messageStyle = 1;
    world.messageMilliseconds = 5000;
    world.messageNumbers.clear();
    world.messageStringKey.clear();
    missionIndex = -1;
    diagnostic = outcome == eMissionOutcome::Passed ? "Mission passed." : "Mission failed.";
    return true;
}
