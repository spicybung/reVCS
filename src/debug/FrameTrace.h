// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <chrono>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

struct CFrameTraceStage {
    double milliseconds = 0.0;
    std::uint32_t calls = 0;
};

enum class eSubsystem {
    ScriptDispatch, MissionCharacters, ScriptPresentation, PropWorld, PropPairs,
    RagdollRegion, RagdollContacts, RagdollRecovery, SceneCollision, BuildingSwaps,
    PopulationSpawn, TrafficUpdate, PoliceDispatch, PlayerMovement, Weapons, Cutscene, TrafficVehicle, TrafficPedestrian, VehiclePairs, ModelRequests, AssetDecode, SceneryLoad, PoseTree, Count
};

inline constexpr std::array<const char*, size_t(eSubsystem::Count)> SubsystemNames{
    "SCM instruction dispatch", "Mission entity tasks", "Script presentation",
    "Prop native contact", "Prop pair search and response", "Ragdoll collision selection",
    "Ragdoll contact projection", "Ragdoll recovery clearance", "Scene collision streaming",
    "Building swap application", "Pedestrian population refresh", "Traffic simulation",
    "Police dispatch", "Player movement", "Weapons and combat", "Cutscene update",
    "Vehicle update", "Pedestrian update", "Vehicle pair separation",
    "Mission model requests", "Model asset loading", "Native scenery rebuild", "Animation tree sampling"
};

struct CPropTraceSample {
    int32_t model = -1, handle = -1;
    std::array<float, 3> startPosition{};
    double milliseconds = 0;
    unsigned substeps = 0, worldClearanceProbes = 0;
};

struct CSimulationStages {
    double session = 0, missionHost = 0, scripts = 0, streaming = 0;
    double population = 0, garages = 0, traffic = 0, player = 0;
    double ragdolls = 0, restart = 0, audio = 0;
    CFrameTraceStage scriptedObjects, characterRagdolls;
    std::array<CFrameTraceStage, size_t(eSubsystem::Count)> subsystems{};
    uint64_t instructions = 0, bodies = 0, sleepingBodies = 0, solverSteps = 0, sphereSweeps = 0;
    uint64_t propUpdates = 0, propPairTests = 0;
    CPropTraceSample slowestProp;
    double longestCommandMs = 0;
    uint16_t longestOpcode = 0;
    size_t longestOffset = 0;
    std::string longestScript;
    int mission = -1, area = 0;
    float health = 0;
    bool swimming = false, cutscenePlaying = false;
};

inline thread_local CSimulationStages* TracedSimulation = nullptr;

template<class Clock = std::chrono::steady_clock>
class CPropTraceScope {
public:
    CPropTraceScope(CSimulationStages* stages, int32_t model, int32_t handle,
        float x, float y, float z) : stages_(stages) {
        if (!stages_) return;
        ++stages_->propUpdates;
        sample_.model = model;
        sample_.handle = handle;
        sample_.startPosition = {x, y, z};
        start_ = Clock::now();
    }

    CPropTraceSample* sample() { return stages_ ? &sample_ : nullptr; }

    ~CPropTraceScope() {
        if (!stages_) return;
        sample_.milliseconds = std::chrono::duration<double, std::milli>(Clock::now() - start_).count();
        if (stages_->slowestProp.handle < 0 || sample_.milliseconds > stages_->slowestProp.milliseconds)
            stages_->slowestProp = sample_;
    }
    CPropTraceScope(const CPropTraceScope&) = delete;
    CPropTraceScope& operator=(const CPropTraceScope&) = delete;
private:
    CSimulationStages* stages_;
    CPropTraceSample sample_;
    typename Clock::time_point start_{};
};

class CSimulationTimer {
public:
    CSimulationTimer(bool enabled, double& first, CSimulationStages* stages = nullptr)
        : previous_(TracedSimulation), active_(enabled ? &first : nullptr) {
        TracedSimulation = enabled ? stages : nullptr;
        if (active_) start_ = Clock::now();
    }

    explicit CSimulationTimer(CSimulationStages* stages)
        : previous_(TracedSimulation), active_(stages ? &stages->session : nullptr) {
        if (active_) start_ = Clock::now();
    }

    void switchTo(double CSimulationStages::*member) {
        if (active_) switchTo(TracedSimulation->*member);
    }

    void switchTo(double& next) {
        if (!active_) return;
        finishStage();
        active_ = &next;
    }

    ~CSimulationTimer() {
        if (active_) finishStage();
        TracedSimulation = previous_;
    }

    CSimulationTimer(const CSimulationTimer&) = delete;
    CSimulationTimer& operator=(const CSimulationTimer&) = delete;

private:
    using Clock = std::chrono::steady_clock;
    void finishStage() {
        const auto end = Clock::now();
        *active_ += std::chrono::duration<double, std::milli>(end - start_).count();
        start_ = end;
    }
    CSimulationStages* previous_;
    double* active_;
    Clock::time_point start_{};
};

struct CWorldGpuTiming {
    std::array<double,3> milliseconds{};
    std::uint64_t framesAgo = 0;
    bool supported = false;
};

struct CFrameTraceStages {
    CSimulationStages simulation;
    double simulationMs = -1, renderMs = -1;
    bool graphicsAvailable = false;
    std::string backend, glVendor, glRenderer, glVersion, shaderMode;
    int consoleProfile = -1, renderMode = -1;
    bool aeroEnabled = false;
    double frameBudgetMilliseconds = 0.0;
    int viewportWidth = 0, viewportHeight = 0;
    std::uint64_t worldInstances = 0, worldTriangles = 0, worldTexturedTriangles = 0;
    std::uint64_t worldDrawCommands = 0;
    CFrameTraceStage grassPreparation;
    CFrameTraceStage worldDraw, worldOpaque, worldResolve, worldForward;
    CWorldGpuTiming worldGpu;
    CFrameTraceStage actors;
    CFrameTraceStage actorShadows;
    CFrameTraceStage actorSelfShadows, actorSubdivision;
    CFrameTraceStage scriptShadows;
    CFrameTraceStage scriptCoronas;
    CFrameTraceStage environmentComposition;
    CFrameTraceStage nativeProps;
    CFrameTraceStage nativeOwnerBuild;
    CFrameTraceStage nativeSelection;
    CFrameTraceStage nativeStreamIndex;
    CFrameTraceStage nativeRepresentation;
    CFrameTraceStage nativeModelResolve;
    CFrameTraceStage nativeCompiledEnsure;
    CFrameTraceStage nativeActorDraw;
    CFrameTraceStage nativeCompiledDraw;
    std::uint64_t nativeCandidates = 0, nativeModels = 0;
    std::uint64_t nativeRepresentationChecks = 0, nativeRepresented = 0;
    std::uint64_t nativeMissingSkips = 0, nativeAssetHits = 0, nativeAssetAttempts = 0;
    std::uint64_t nativeNameFailures = 0, nativeLoadAttempts = 0, nativeLoadFailures = 0;
    std::uint64_t nativeEnsureAttempts = 0, nativeEnsureKnown = 0, nativeEnsureFailures = 0;
    std::uint64_t nativeActorDrawn = 0, nativeCompiledQueued = 0;
    CFrameTraceStage present;
    CFrameTraceStage traceIo;
};

template<class Clock = std::chrono::steady_clock>
class CFrameTraceScope {
public:
    CFrameTraceScope(bool enabled, CFrameTraceStage& stage)
        : CFrameTraceScope(enabled ? &stage : nullptr) {}

    explicit CFrameTraceScope(CFrameTraceStage* stage) : stage_(stage) {
        if (stage_) {
            ++stage_->calls;
            start_ = Clock::now();
        }
    }

    void finish() {
        if (!stage_) return;
        stage_->milliseconds += std::chrono::duration<double, std::milli>(Clock::now() - start_).count();
        stage_ = nullptr;
    }
    ~CFrameTraceScope() { finish(); }

    CFrameTraceScope(const CFrameTraceScope&) = delete;
    CFrameTraceScope& operator=(const CFrameTraceScope&) = delete;

private:
    CFrameTraceStage* stage_;
    typename Clock::time_point start_{};
};

inline CFrameTraceStage* VcsSubsystem(eSubsystem subsystem) {
    return TracedSimulation ? &TracedSimulation->subsystems[size_t(subsystem)] : nullptr;
}

// # The portable hosts may present a frame without running a simulation tick.
class CSimulationCapture {
public:
    CSimulationCapture(CSimulationStages* stages, CFrameTraceStage& tick)
        : previous_(TracedSimulation), timer_(stages ? &tick : nullptr) {
        TracedSimulation = stages;
    }
    ~CSimulationCapture() { TracedSimulation = previous_; }
    CSimulationCapture(const CSimulationCapture&) = delete;
    CSimulationCapture& operator=(const CSimulationCapture&) = delete;
private:
    CSimulationStages* previous_;
    CFrameTraceScope<> timer_;
};

class CScriptInstructionTimer {
public:
    CScriptInstructionTimer(const std::string& script, uint16_t opcode, size_t offset)
        : stages_(TracedSimulation), script_(script), opcode_(opcode), offset_(offset) {
        if (stages_) start_ = Clock::now();
    }
    ~CScriptInstructionTimer() {
        if (!stages_) return;
        ++stages_->instructions;
        const double elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start_).count();
        if (elapsed <= stages_->longestCommandMs) return;
        stages_->longestCommandMs = elapsed;
        stages_->longestOpcode = opcode_;
        stages_->longestOffset = offset_;
        stages_->longestScript = script_;
    }
    CScriptInstructionTimer(const CScriptInstructionTimer&) = delete;
    CScriptInstructionTimer& operator=(const CScriptInstructionTimer&) = delete;
private:
    using Clock = std::chrono::steady_clock;
    CSimulationStages* stages_;
    const std::string& script_;
    uint16_t opcode_;
    size_t offset_;
    Clock::time_point start_{};
};
