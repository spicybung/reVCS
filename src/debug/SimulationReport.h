// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "FrameTrace.h"
#include <algorithm>
#include <iomanip>
#include <ostream>

struct CSimulationGroup {
    const char* name;
    double CSimulationStages::*time;
};

inline constexpr CSimulationGroup SimulationGroups[]{
    {"Session and input", &CSimulationStages::session},
    {"Mission host", &CSimulationStages::missionHost},
    {"Mission scripts", &CSimulationStages::scripts},
    {"Mission streaming and presentation", &CSimulationStages::streaming},
    {"Population and world", &CSimulationStages::population},
    {"Safehouse garages", &CSimulationStages::garages},
    {"Traffic and pedestrians", &CSimulationStages::traffic},
    {"Player and camera", &CSimulationStages::player},
    {"Ragdolls and psychic powers", &CSimulationStages::ragdolls},
    {"Death and restart", &CSimulationStages::restart},
    {"Audio", &CSimulationStages::audio}
};

template <typename Visitor>
inline void VisitSubsystems(const CSimulationStages& stages, Visitor visit) {
    visit("Script objects", stages.scriptedObjects);
    visit("Character ragdolls", stages.characterRagdolls);
    for (size_t i = 0; i < stages.subsystems.size(); ++i)
        visit(SubsystemNames[i], stages.subsystems[i]);
}

inline void VcsWriteSimulationReport(std::ostream& out, const CSimulationStages& stages, double total) {
    out << "Mission slot " << stages.mission << ", area " << stages.area << ", health " << stages.health
        << ", swimming " << (stages.swimming ? "yes" : "no")
        << ", cutscene " << (stages.cutscenePlaying ? "playing" : "idle") << '\n';
    double accounted = 0;
    for (const auto& group : SimulationGroups) {
        const double ms = stages.*group.time;
        accounted += ms;
        if (ms > 0) out << "  " << group.name << ": " << ms << " ms\n";
    }
    out << "  Other simulation: " << std::max(0.0, total - accounted) << " ms\n";
    out << "Subsystem measurements (inclusive of nested calls)\n";
    VisitSubsystems(stages, [&](const char* name, const CFrameTraceStage& sample) {
        if (sample.calls) out << "  " << name << ": " << sample.milliseconds << " ms / " << sample.calls << " calls\n";
    });
    out << "  Ragdoll bodies: " << stages.bodies << ", sleeping at entry: " << stages.sleepingBodies
        << ", active fixed steps: " << stages.solverSteps << ", sphere sweeps: " << stages.sphereSweeps << '\n'
        << "  Moving prop updates: " << stages.propUpdates << ", prop pair narrow-phase tests: " << stages.propPairTests << '\n'
        << "  SCM instructions: " << stages.instructions << '\n';
    if (stages.slowestProp.handle >= 0) {
        const auto& prop = stages.slowestProp;
        out << "  Slowest moving prop: model " << prop.model << ", handle " << prop.handle
            << ", start (" << prop.startPosition[0] << ", " << prop.startPosition[1] << ", "
            << prop.startPosition[2] << "), " << prop.milliseconds << " ms, " << prop.substeps
            << " substeps, " << prop.worldClearanceProbes << " world clearance probes\n";
    }
    if (stages.instructions) {
        out << "  Slowest single SCM instruction: " << stages.longestCommandMs << " ms in "
            << (stages.longestScript.empty() ? "(unnamed)" : stages.longestScript) << ", opcode 0x"
            << std::hex << stages.longestOpcode << " at 0x" << stages.longestOffset << std::dec << '\n';
    }
}

template <typename Quote>
inline void WriteSimulationJson(std::ostream& out, const CSimulationStages& stages, double ms, Quote quote) {
    out << "{\"ms\":" << ms << ",\"mission\":" << stages.mission << ",\"area\":" << stages.area
        << ",\"health\":" << stages.health << ",\"swimming\":" << (stages.swimming ? "true" : "false")
        << ",\"cutscene_playing\":" << (stages.cutscenePlaying ? "true" : "false") << ",\"groups_ms\":{";
    bool first = true;
    double accounted = 0;
    for (const auto& group : SimulationGroups) {
        if (!first) out << ',';
        first = false;
        accounted += stages.*group.time;
        out << '"' << group.name << "\":" << stages.*group.time;
    }
    out << ",\"Other simulation\":" << std::max(0.0, ms - accounted) << "},\"subsystems\":{";
    first = true;
    VisitSubsystems(stages, [&](const char* name, const CFrameTraceStage& sample) {
        if (!first) out << ',';
        first = false;
        out << '"' << name << "\":{\"ms\":" << sample.milliseconds << ",\"calls\":" << sample.calls << '}';
    });
    out << "},\"ragdoll_bodies\":" << stages.bodies << ",\"sleeping_bodies\":" << stages.sleepingBodies
        << ",\"active_fixed_steps\":" << stages.solverSteps << ",\"sphere_sweeps\":" << stages.sphereSweeps
        << ",\"prop_updates\":" << stages.propUpdates << ",\"prop_pair_tests\":" << stages.propPairTests
        << ",\"slowest_prop\":";
    if (stages.slowestProp.handle >= 0) {
        const auto& prop = stages.slowestProp;
        out << "{\"model\":" << prop.model << ",\"handle\":" << prop.handle << ",\"start_position\":["
            << prop.startPosition[0] << ',' << prop.startPosition[1] << ',' << prop.startPosition[2]
            << "],\"ms\":" << prop.milliseconds << ",\"substeps\":" << prop.substeps
            << ",\"world_clearance_probes\":" << prop.worldClearanceProbes << '}';
    } else out << "null";
    out << ",\"instructions\":" << stages.instructions << ",\"slowest_instruction\":";
    if (stages.instructions)
        out << "{\"ms\":" << stages.longestCommandMs << ",\"script\":" << quote(stages.longestScript)
            << ",\"opcode\":" << stages.longestOpcode << ",\"offset\":" << stages.longestOffset << '}';
    else out << "null";
    out << '}';
}
