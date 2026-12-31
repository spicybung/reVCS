// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/control/RunningScript.h"
#include "src/control/TheScripts.h"
#include "src/control/MissionGlobals.h"
#include "src/control/scm/ScriptFile.h"
#include <algorithm>
#include <cctype>
#include <memory>
#include <string>

// Execute the authored world-placement scripts in an isolated VM.
// The optional program runs the original world services without MAIN's story startup.
inline bool InitializeFreeplayScm(const CScriptFile& script,bool vcs,
    CScriptWorld& world,std::string& error,
    eVcsOpcodePlatform platform=eVcsOpcodePlatform::Ps2,
    CTheScripts* program=nullptr,CRunningScript* foreground=nullptr) {
    error.clear();
    if(!world.pickups.empty() || !world.carGenerators.empty()) {
        error="Freeplay world placements are already initialized.";
        return false;
    }
    auto candidate=std::make_unique<CScriptWorld>();
    candidate->area=world.area;
    candidate->gameMilliseconds=world.gameMilliseconds;
    candidate->nextPickupHandle=world.nextPickupHandle;
    candidate->nextCarGeneratorHandle=world.nextCarGeneratorHandle;
    candidate->progressMade=world.progressMade;
    candidate->progressTotal=world.progressTotal;
    {
        candidate->vcsCharacterHandleBridge=world.vcsCharacterHandleBridge;
        candidate->objects=world.objects;
        candidate->garages=world.garages;
        candidate->importedGarageHandles=world.importedGarageHandles;
        candidate->missionCleanupObjects=world.missionCleanupObjects;
        candidate->nextObjectHandle=world.nextObjectHandle;
        candidate->nextGarageHandle=world.nextGarageHandle;
        candidate->resolveObjectModel=world.resolveObjectModel;
        candidate->nativeObjectProperties=world.nativeObjectProperties;
        candidate->objectWorld=world.objectWorld;
        candidate->groundHeightAt=world.groundHeightAt;
        candidate->activeCameraMode=[&world]() {return world.activeCameraMode?world.activeCameraMode():0;};
        // # INITPLA applies its outfit to the isolated player before creating it. Only the resulting script globals cross into the live test session.
        candidate->replaceCharacterSkin=[](int32_t handle,const std::string& name,bool dressed,std::string&) {
            return handle==0&&dressed&&!name.empty();
        };
    }
    auto bytes=std::make_shared<const std::vector<uint8_t>>(script.rawBytes());
    std::vector<int32_t> globals;
    std::map<size_t,std::string> strings;
    std::vector<const char*> requiredScripts=std::vector<const char*>{"INITPU","INITCG","INITGA","INITOB","INITPLA"};
    if(platform == eVcsOpcodePlatform::Psp)
        requiredScripts.push_back("INITUSJ");
    bool initializedPspJumps = false;
    for(const char* required:requiredScripts) {
        const std::string name=required;
        const bool jumpInitializer=name=="INITUSJ";
        const bool garageInitializer=name=="INITGA";
        const bool objectInitializer=name=="INITOB";
        const bool playerInitializer=name=="INITPLA";
        const auto row=std::find_if(script.missions().begin(),script.missions().end(),
            [required](const auto& entry) {
                auto name=entry.scriptName;
                for(char& character:name)character=char(std::toupper(static_cast<unsigned char>(character)));
                return name==required;
            });
        // # Additional retail initializers are optional for custom mission tables.
        if(row==script.missions().end()&&(garageInitializer||objectInitializer||playerInitializer||jumpInitializer))continue;
        if(row==script.missions().end() || !row->hasBinaryRange || row->binarySize==0 ||
            uint64_t(row->binaryOffset)+row->binarySize>bytes->size()) {
            error=std::string("The native ")+required+" initializer was not found.";
            return false;
        }
        CRunningScript initializer;
        initializer.environment=candidate.get();
        initializer.vcsOpcodePlatform=platform;
        initializer.startRetailShared(bytes,row->binaryOffset,vcs,false);
        initializer.isMissionThread=false;
        if(!globals.empty()) {
            initializer.globals=globals;
            initializer.globalStrings=strings;
            if(!ClearRetailMissionGlobals(*bytes,vcs,initializer.globals,initializer.globalStrings,error))return false;
        }
        for(unsigned frame=0;frame<32&&initializer.state==eMissionState::Running;++frame) {
            const size_t previousInstructions=initializer.instructions;
            initializer.executionTrace.clear();
            initializer.tick(0,false,512);
            if(initializer.instructions-previousInstructions!=initializer.executionTrace.size()) {
                error=std::string("The native ")+required+" initializer exceeded the auditable instruction limit.";
                return false;
            }
            for(const auto& instruction:initializer.executionTrace) {
                const auto opcode=instruction.opcode&0x7fff;
                const bool insideMain=instruction.offset>=script.header().mainScriptOffset&&
                    instruction.offset<script.header().mainScriptSize;
                const bool insidePlayerSubroutine=playerInitializer&&insideMain&&
                    (opcode==0x037b||opcode==0x0037||opcode==0x0026||opcode==0x0045||opcode==0x0022||
                        opcode==0x00a5||opcode==0x001b||opcode==0x007e||opcode==0x020f||opcode==0x0002||
                        opcode==0x03f8||opcode==0x0035);
                const bool allowed=insidePlayerSubroutine||opcode==0x0238||opcode==0x0023||opcode==0x0004||
                    opcode==0x013f||opcode==0x01f9||opcode==0x00a9||opcode==0x00aa||
                    (jumpInitializer&&(opcode==0x0002||opcode==0x0005||opcode==0x0007||
                        opcode==0x0015||opcode==0x001b||opcode==0x0022||opcode==0x01e7||opcode==0x03ac))||
                    (garageInitializer&&(opcode==0x001b||opcode==0x0022||
                        opcode==0x0145||opcode==0x0247||opcode==0x0353))||
                    (objectInitializer&&(opcode==0x01aa||opcode==0x00d3||opcode==0x0117))||
                    (playerInitializer&&(opcode==0x001b||opcode==0x0022||opcode==0x037b||
                        opcode==0x0028||opcode==0x00cf||opcode==0x03b7||opcode==0x00cc||
                        opcode==0x00cb||opcode==0x0363));
                const bool insideInitializer=instruction.offset>=row->binaryOffset&&
                    instruction.offset<uint64_t(row->binaryOffset)+row->binarySize;
                // # INITPU calls a shared MAIN routine selecting its pickup building state.
                const bool insidePickupSubroutine=false;
                if(!allowed||(!insideInitializer&&!insidePickupSubroutine&&!insidePlayerSubroutine)) {
                    error=std::string("The native ")+required+" initializer has an unsupported instruction.";
                    return false;
                }
            }
        }
        if(initializer.state!=eMissionState::Finished) {
            error=std::string("The native ")+required+" initializer could not finish: "+initializer.diagnostic;
            return false;
        }
        if(jumpInitializer)initializedPspJumps=true;
        globals=initializer.globals;
        strings=initializer.globalStrings;
    }
    {
        if(initializedPspJumps) {
            world.totalUniqueJumps=candidate->totalUniqueJumps;
            world.uniqueJumpsFound=candidate->uniqueJumpsFound;
            world.statistics["TotalNumberOfUniqueJumps"]=world.totalUniqueJumps;
            world.statistics["NumberOfUniqueJumpsFound"]=world.uniqueJumpsFound;
        }
        world.vcsCharacterHandleBridge=candidate->vcsCharacterHandleBridge;
        world.objects=std::move(candidate->objects);
        world.garages=std::move(candidate->garages);
        world.importedGarageHandles=std::move(candidate->importedGarageHandles);
        world.missionCleanupObjects=std::move(candidate->missionCleanupObjects);
        world.nextObjectHandle=candidate->nextObjectHandle;
        world.nextGarageHandle=candidate->nextGarageHandle;
    }
    world.pickups=std::move(candidate->pickups);
    world.nextPickupHandle=candidate->nextPickupHandle;
    world.carGenerators=std::move(candidate->carGenerators);
    world.nextCarGeneratorHandle=candidate->nextCarGeneratorHandle;
    if(program&&foreground&&!program->startWorldServices(script,*foreground,world,vcs,globals,strings,platform)) {
        error=program->status();return false;
    }
    return true;
}
