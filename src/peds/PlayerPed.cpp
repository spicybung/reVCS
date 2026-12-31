// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "RageDirection.h"
#include "src/animation/GaitDistance.h"
#include "src/animation/RageIvIfp.h"
#include "src/animation/CivilianAnimations.h"
#include "src/debug/FrameTrace.h"
#include "PlayerPed.h"
#include "HDCharacters.h"
#include "src/core/ModelArchiveSelection.h"
#include "src/weapons/BulletImpact.h"
#include "src/weapons/DeathGround.h"
#include "WeaponAim.h"
#include "src/control/AmbientPlanes.h"
#include "src/renderer/Visibility.h"
#include "src/weapons/RetailMelee.h"
#include "src/weapons/Projectile.h"
#include "src/core/Game.h"
#include "src/animation/WeaponAnimationPolicy.h"
#include "src/animation/NpcRangedAnimation.h"
#include "src/modelinfo/ModelMaterials.h"
#include "src/renderer/Renderer.h"
#include "src/renderer/ActorNormalMap.h"
#include "src/renderer/HDCharacterNormals.h"
#include "src/vehicles/VehicleSuspension.h"
#include "src/vehicles/VCSBonusCars.h"
#include "src/animation/VehicleEntryPose.h"
#include "src/vehicles/HelicopterExit.h"
#include "src/vehicles/BoatEntry.h"
#include "src/animation/MobileAnim.h"
#include "src/animation/SkinBinding.h"
#include "src/weapons/WeaponAttachment.h"
#include "src/textures/NativeTexture.h"
#include "Population.h"
#include "src/core/FileMgr.h"
#include "src/modelinfo/NativeLayout.h"
#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <exception>
#include <iterator>
#include <new>
#include <set>
#include <map>
#include <filesystem>
#include <cwctype>
#include "src/control/scm/ScriptFile.h"

namespace {
bool fatalPs2PacketError(const std::string& error) {
    return error.rfind("PS2 DMA/VIF/VU/FIFO [", 0u) == 0u;
}
std::string clipLower(std::string value) {
    std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return char(std::tolower(c));});
    return value;
}
bool clipMatches(std::string_view value,std::string_view normalized) {
    return CAnimationGroups::matchesKey(value,normalized);
}
float authoredStrideLength(const CAnimFile& animation,float fallback) {
    for(const auto& track:animation.tracks()) {
        if(track.boneId!=0||!(track.channelFlags&2u)||track.keys.size()<2)continue;
        const auto& first=track.keys.front();
        const auto& last=track.keys.back();
        const float distance=std::hypot(last.tx-first.tx,last.ty-first.ty);
        if(std::isfinite(distance)&&distance>0&&distance<12)return distance;
    }
    return fallback;
}
bool decodedBankHasClips(CAnimFile& decoded,const std::string& bank,
    const std::vector<std::string>& required,std::string& error) {
    for(const auto& name:required) {
        const auto normalized=clipLower(name);
        const auto clip=std::find_if(decoded.clips().begin(),decoded.clips().end(),[&](const auto& value) {
            return clipMatches(value.name,normalized);
        });
        if(clip==decoded.clips().end()||!decoded.setActiveClipIndex(clip->index)||!decoded.hasDecodedMotion()) {
            error="Animation bank "+bank+" lacks decoded native clip "+name;
            return false;
        }
        if(std::any_of(std::next(clip),decoded.clips().end(),[&](const auto& value) {
            return clipMatches(value.name,normalized);
        })) {
            error="Animation bank "+bank+" contains ambiguous native clip "+name;
            return false;
        }
    }
    return true;
}
std::string clipKey(const std::string& value) {
    std::string result;
    for(unsigned char ch:value)if(std::isalnum(ch))result.push_back(char(std::tolower(ch)));
    return result;
}
bool clipKeyMatches(std::string_view value,std::string_view normalized) {
    size_t index=0;
    for(unsigned char ch:value)if(std::isalnum(ch)) {
        if(index==normalized.size()||char(std::tolower(ch))!=normalized[index])return false;
        ++index;
    }
    return index==normalized.size();
}
bool standingPedGesture(const std::string& clip) {
    const auto key=clipKey(clip);
    return key=="idlestance"||key=="idlehbhb"||key=="idletired"||key=="idlearmed"||
        key=="idlechat"||key=="idletaxi"||key=="fightidle"||key=="xpressscratch"||
        key=="roadcross"||key=="phonein"||key=="phoneout"||key=="phonetalk";
}
void preparePedFootContacts(const CModelFile& model,CAnimationBlendState& state,
    float seconds,float speed,CPedAimPose& pose) {
    const auto& frame=state.pedFrame;
    auto& contacts=state.footContacts;
    if(!(frame.height>0&&frame.width>0)||!std::isfinite(seconds)||
        !StandingPedWorldFrame(model,frame.position,frame.heading,frame.height,pose.standingFrame,frame.width)) {
        contacts={};
        return;
    }
    const float elapsed=seconds-contacts.clock;
    const float travel=std::hypot(frame.position.x-contacts.position[0],frame.position.y-contacts.position[1]);
    if(contacts.clock<0||elapsed<0||elapsed>.125f||travel>.05f+elapsed*(speed+1.f)||
        (contacts.speed>0)!=(speed>0)||std::fabs(frame.position.z-contacts.position[2])>.35f||
        std::fabs(std::remainder(frame.heading-contacts.heading,360.f))>40.f)
        contacts.feet={};
    contacts.clock=seconds;
    contacts.position={frame.position.x,frame.position.y,frame.position.z};
    contacts.heading=frame.heading;
    contacts.speed=speed;
    pose.contacts=&contacts;
}
bool isDeathClip(const std::string& name) {
    const auto key=clipKey(name);
    return key.find("koshot")!=std::string::npos || key.find("fallcollapse")!=std::string::npos ||
        key.find("death")!=std::string::npos || key.find("floorhit")!=std::string::npos ||
        key.find("dief")!=std::string::npos || key.find("dieback")!=std::string::npos;
}
uint32_t vehicleAssociationGroup(const std::string& action,const CVehicleAnimationOptions& options) {
    using Variant=eVehicleEntryVariant;
    if(options.vcsJetSki)return action=="align"?0u:VcsJetSkiAnimationGroup;
    if(options.quad&&action=="exit"&&options.variant==Variant::CrawlOut)return 0;
    if(options.twoWheels||options.quad) {
        if((action=="open"&&(options.variant==Variant::BikePickup||options.variant==Variant::BikePullup))||
            (action=="hijack"&&options.variant!=Variant::BikeFront))return 0;
        return uint32_t(options.animationGroup);
    }
    if(action=="exit"&&options.vcsHelicopter&&options.variant==Variant::MovingExit)
        return VcsHelicopterBailoutGroup;
    if(action=="exit"&&(options.variant==Variant::CrawlOut||options.variant==Variant::MovingExit))return 0;
    if(options.bus&&(action=="open"||action=="enter"||action=="exit"))return 2;
    if(options.van&&options.rearDoor&&
        (action=="open"||action=="enter"||action=="exit"||action=="close_inside"))return 1;
    return 0;
}
bool motorcycleBank(const std::string& bank) {
    return bank=="bikes"||bank=="bikev"||bank=="bikeh"||bank=="biked";
}
uint32_t vehicleAssociation(const std::string& action,const CVehicleAnimationOptions& options,
    const CAnimationGroups& groups) {
    using Variant=eVehicleEntryVariant;
    if(options.vcsOrdinaryBoat)return action=="sit"?(options.boat?110u:97u):UINT32_MAX;
    if(options.vcsJetSki)return VcsJetSkiAssociation(action,options.rightHandSide,
        options.passenger,options.strongWaterContact,options.highAlign);
    if(options.variant==Variant::QuickJack) {
        return UINT32_MAX;
    }
    if(options.quad&&action=="exit"&&options.variant==Variant::CrawlOut)return options.rightHandSide?128:129;
    if(options.twoWheels||options.quad) {
        if(action=="open"&&options.variant==Variant::BikePickup)return options.rightHandSide?114:115;
        if(action=="open"&&options.variant==Variant::BikePullup)return options.rightHandSide?116:117;
        const auto group=groups.groups.find(uint32_t(options.animationGroup));
        if(action=="bike_victim_hit") {
            if(group==groups.groups.end()||group->second.associations.empty())return UINT32_MAX;
            const auto& bank=group->second.bank;
            if(!motorcycleBank(bank))return UINT32_MAX;
            return group->second.associations.begin()->first+10u;
        }
        if(action=="hijack"&&options.variant!=Variant::BikeFront) {
            const bool motorcycle=group!=groups.groups.end()&&motorcycleBank(group->second.bank);
            if(motorcycle)return options.rightHandSide?119:118;
            return options.rightHandSide?118:119;
        }
        if(group==groups.groups.end()||group->second.associations.empty())return UINT32_MAX;
        const uint32_t first=group->second.associations.begin()->first;
        if(action=="sit")return first+(options.passenger?17u:0u);
        if((action=="enter"||action=="hijack")&&options.variant==Variant::BikeFront)return first+9u;
        if(action=="enter"||action=="exit") {
            const auto& bank=group->second.bank;
            if(motorcycleBank(bank)) {
                // Native LHS associations use the clips named jumponR/getoffRHS.
                // The association side, not the filename, selects the door.
                if(action=="enter")return first+(options.rightHandSide?8u:7u);
                return first+(options.rearExit||options.variant==Variant::MovingExit?13u:
                    options.rightHandSide?12u:11u);
            }
            const std::string suffix=action=="enter"?(options.rightHandSide?"jumponr":"jumponl"):
                options.rearExit||options.variant==Variant::MovingExit?"getoffback":
                options.rightHandSide?"getoffrhs":"getofflhs";
            for(const auto& association:group->second.associations) {
                const auto name=clipKey(association.second.name);
                if(name.size()>=suffix.size()&&name.compare(name.size()-suffix.size(),suffix.size(),suffix)==0)
                    return association.first;
            }
            return action=="enter"?first+(options.rightHandSide?7u:8u):
                first+(options.rearExit||options.variant==Variant::MovingExit?13u:options.rightHandSide?11u:12u);
        }
        return UINT32_MAX;
    }
    if(action=="exit"&&options.variant==Variant::CrawlOut)return options.rightHandSide?128:129;
    if(action=="exit"&&options.variant==Variant::MovingExit)return options.vcsHelicopter?
        VcsHelicopterBailoutAnimation:options.rightHandSide?131:130;
    if(action=="shuffle")return options.low?96:95;
    if(action=="enter"&&options.jumpIn)return options.rightHandSide?79:78;
    if(options.bus) {
        const uint32_t first=182u;
        if(action=="open")return first+(options.rightHandSide?1u:0u);
        if(action=="enter")return first+(options.rightHandSide?3u:2u);
        if(action=="exit")return first+4u;
    }
    if(options.van&&options.rearDoor) {
        const uint32_t first=(174u)+(options.rightHandSide?4u:0u);
        if(action=="open")return first;
        if(action=="enter")return first+1;
        if(action=="close_inside")return first+2;
        if(action=="exit")return first+3;
    }
    if(action=="sit")return options.boat?110:options.passenger?(options.low?100:99):(options.low?98:97);
    return VehicleAssociation(action,options.low,options.rightHandSide,groups.vcsLayout);
}
}

bool NativeModelAvailable(const CDtzArchive& archive, int32_t model) {
    const auto& bytes = archive.unpackedBytes();
    const auto word = [&](size_t offset) {
        uint32_t value = 0;
        if (offset <= bytes.size() && bytes.size() - offset >= sizeof(value)) {
            std::memcpy(&value, bytes.data() + offset, sizeof(value));
        }
        return value;
    };
    if (model < 0 || uint32_t(model) >= word(0x38)) {
        return false;
    }
    const uint32_t table = word(0x3C);
    const uint32_t record = table ? word(size_t(table) + size_t(model) * 4) : 0;
    return record >= 32 && uint64_t(record) + 0x24 <= bytes.size();
}

bool ValidateSpecialModelAsset(const CDtzArchive& archive, int32_t model,
    const std::string& name, std::string& error) {
    size_t entry = 0;
    const std::wstring stem(name.begin(), name.end());
    if (!NativeModelAvailable(archive, model) ||
        !archive.findDirEntryByStemAndExtension(stem, {L".mdl", L".dff"}, entry)) {
        error = "Special model needs an existing target IDE record and a named IMG model.";
        return false;
    }
    if (archive.dirEntries()[entry].sectorCount > 4096) {
        error = "Special model exceeds the native asset decoder limit.";
        return false;
    }
    std::vector<uint8_t> payload;
    CModelFile decoded;
    if (!archive.extractDirEntryBytes(entry, payload, error) ||
        !decoded.loadFromMemory(payload, stem + L".mdl", error)) {
        return false;
    }
    const auto& bytes = archive.unpackedBytes();
    uint32_t table = 0;
    uint32_t targetInfo = 0;
    std::memcpy(&table, bytes.data() + 0x3C, sizeof(table));
    std::memcpy(&targetInfo, bytes.data() + table + size_t(model) * 4, sizeof(targetInfo));
    const uint8_t type = bytes[targetInfo + 0x10];
    const bool compatible = (type == 7 && decoded.modelKind() == eModelKind::PedModel) ||
        ((type == 1 || type == 3) && decoded.modelKind() == eModelKind::SimpleModel);
    if (!compatible) {
        error = "Special model payload must match a native ped or simple-model target slot.";
        return false;
    }
    // Native 0x3C81B0 replaces the stream name and TXD association. The target
    // model's physical and collision records remain attached to that slot.
    return true;
}

bool PendingModelNeedsAnimation(const CDtzArchive& archive,
    const std::set<int32_t>& requested, const std::set<int32_t>& resident, const std::string& bank) {
    const auto& bytes = archive.unpackedBytes();
    const auto word = [&](size_t offset) {
        uint32_t value = 0;
        if (offset <= bytes.size() && bytes.size() - offset >= sizeof(value)) {
            std::memcpy(&value, bytes.data() + offset, sizeof(value));
        }
        return value;
    };
    CNativeAnimationLayout layout;
    if (!NativeAnimationLayout(bytes, archive.gameVariant() == eDtzGameVariant::Vcs, layout)) {
        return false;
    }
    const uint32_t blocks = layout.blocks;
    const uint32_t count = layout.blockCount;
    int32_t bankIndex = -1;
    for (uint32_t index = 0; index < count; ++index) {
        const size_t row = size_t(blocks) + size_t(index) * layout.blockStride;
        std::string name;
        for (size_t letter = 0; letter < 20 && bytes[row + letter]; ++letter) {
            name.push_back(char(bytes[row + letter]));
        }
        if (clipLower(name) == clipLower(bank)) {
            bankIndex = int32_t(index);
            break;
        }
    }
    if (bankIndex < 0) {
        return false;
    }
    const uint32_t table = word(0x3C);
    for (int32_t model : requested) {
        if (resident.count(model) || !NativeModelAvailable(archive, model)) {
            continue;
        }
        const uint32_t info = word(size_t(table) + size_t(model) * 4);
        size_t field = 0;
        switch (bytes[size_t(info) + 0x10]) {
        case 2:
        case 5:
        case 7:
        case 8:
            field = 0x2C;
            break;
        case 4:
            field = 0x40;
            break;
        case 6:
            field = 0x26C;
            break;
        default:
            continue;
        }
        if (uint64_t(info) + field + 4 <= bytes.size() && word(size_t(info) + field) == uint32_t(bankIndex)) {
            return true;
        }
    }
    return false;
}

bool CPedAnimations::load(const CDtzArchive& archive,bool player,std::string& error) {
    if(!loadFromDtzBytes(archive.unpackedBytes(),archive.gameVariant()==eDtzGameVariant::Vcs,player,error))return false;
    std::set<std::string> banks;
    for(uint32_t group=1;group<=24;++group) {
        const auto found=groups.groups.find(group);
        if(found!=groups.groups.end()&&found->second.bank!="ped")banks.insert(found->second.bank);
    }
    {
        const auto fight=groups.groups.find(63);
        if(fight!=groups.groups.end()&&fight->second.bank!="ped")banks.insert(fight->second.bank);
        if(player) {
            const auto driveBy=groups.groups.find(59);
            if(driveBy!=groups.groups.end()&&driveBy->second.bank!="ped")banks.insert(driveBy->second.bank);
        }
    }
    size_t loaded=0,recovered=0,totalBytes=0;
    std::string missing;
    for(const auto& bank:banks) {
        const std::wstring stem(bank.begin(),bank.end());
        size_t entry=0;std::vector<uint8_t> bytes;std::string message;
        bool ready=false;
        if(archive.findDirEntryByStemAndExtension(stem,{L".anim",L".ifp"},entry)&&
            archive.dirEntries()[entry].sectorCount<=4096&&
            archive.extractDirEntryBytes(entry,bytes,message)) {
            if(totalBytes+bytes.size()<=32u*1024u*1024u)ready=importWeaponBank(bytes,bank,message);
        }
        if(!ready) {
            std::vector<std::string> names;
            for(const auto& group:groups.groups)if(group.second.bank==bank)
                for(const auto& association:group.second.associations)names.push_back(association.second.name);
            const auto nativeBank=bankClips.find(bank);
            if(nativeBank!=bankClips.end())
                names.insert(names.end(),nativeBank->second.begin(),nativeBank->second.end());
            std::sort(names.begin(),names.end());names.erase(std::unique(names.begin(),names.end()),names.end());
            if(archive.extractNativeAnimationBank(names,bytes,message)&&
                totalBytes+bytes.size()<=32u*1024u*1024u&&importWeaponBank(bytes,bank,message)) {
                ready=true;++recovered;
            }
        }
        if(ready) {++loaded;totalBytes+=bytes.size();}
        else {if(!missing.empty())missing+=", ";missing+=bank;}
    }
    bankDiagnostic=std::to_string(loaded)+" decoded weapon banks; "+std::to_string(recovered)+" recovered by native clip names";
    if(!missing.empty())bankDiagnostic+="; unavailable: "+missing;
    // Rider banks are not part of the resident pedestrian bank. Load their
    // authored mount/ride/dismount clips once, before a vehicle can be entered.
    for(const auto& entry:groups.groups) {
        const auto& bank=entry.second.bank;
        const bool jetSki=entry.first==VcsJetSkiAnimationGroup;
        if(!jetSki&&!motorcycleBank(bank)&&bank!="bmx"&&bank!="quad")continue;
        std::string message;
        if(!loadAnimationGroup(archive,int32_t(entry.first),message))
            bankDiagnostic+="; rider bank "+bank+": "+message;
    }
    return true;
}

// # Streaming changes clip slots. Index the currently decoded banks once per change.
void CPedAnimations::indexDecodedClips() {
    decodedClips.clear();
    for(const auto& clip:animation.clips()) {
        if(!clip.name.empty())
            decodedClips[clipLower(clip.bankName)].emplace(clipLower(clip.name),clip.index);
    }
}

uint32_t CPedAnimations::decodedAssociation(uint32_t group,uint32_t animationId) const {
    const auto definition=groups.groups.find(group);
    if(definition==groups.groups.end())return UINT32_MAX;
    const auto association=definition->second.associations.find(animationId);
    if(association==definition->second.associations.end())return UINT32_MAX;
    const auto bank=decodedClips.find(definition->second.bank);
    if(bank==decodedClips.end())return UINT32_MAX;
    const auto clip=bank->second.find(association->second.name);
    return clip==bank->second.end()?UINT32_MAX:clip->second;
}

bool CPedAnimations::hasAnimationGroup(int32_t id) const {
    const auto group=groups.groups.find(uint32_t(id));
    if(id<0||group==groups.groups.end()||group->second.associations.empty())return false;
    const auto bank=decodedClips.find(group->second.bank);
    if(bank==decodedClips.end())return false;
    for(const auto& association:group->second.associations)
        if(!bank->second.count(association.second.name))return false;
    return true;
}

std::string CPedAnimations::animationGroupBank(int32_t id) const {
    const auto found = groups.groups.find(uint32_t(id));
    return found == groups.groups.end() ? std::string{} : found->second.bank;
}

bool CPedAnimations::knowsAnimationBank(const std::string& bank) const {
    return bankClips.count(clipLower(bank)) != 0;
}

bool CPedAnimations::hasAnimationBank(const std::string& bank) const {
    const auto name = clipLower(bank);
    const auto found = bankClips.find(name);
    if (found == bankClips.end() || found->second.empty()) {
        return false;
    }
    const auto decoded=decodedClips.find(name);
    if(decoded==decodedClips.end())return false;
    for(const auto& required:found->second)
        if(!decoded->second.count(required))return false;
    return true;
}

bool CPedAnimations::loadAnimationBank(const CDtzArchive& archive,
    const std::string& bank, std::string& error) {
    const auto name = clipLower(bank);
    if (hasAnimationBank(name)) {
        error.clear();
        return true;
    }
    const auto found = bankClips.find(name);
    if (found == bankClips.end() || found->second.empty()) {
        error = "The native animation table has no clips for bank " + name;
        return false;
    }
    const std::wstring stem(name.begin(), name.end());
    size_t entry = 0;
    std::vector<uint8_t> bytes;
    const bool extracted = archive.findDirEntryByStemAndExtension(stem, {L".anim", L".ifp"}, entry) &&
        archive.dirEntries()[entry].sectorCount <= 4096 && archive.extractDirEntryBytes(entry, bytes, error);
    const auto importBank = [&]() {
        if (bytes.size() > 8u * 1024u * 1024u) {
            error = "Animation bank exceeds the decoding limit.";
            return false;
        }
        CAnimFile decoded;
        if (!decoded.loadNativeBank(bytes, stem + L".anim", groups.vcsLayout, error) ||
            !decodedBankHasClips(decoded, name, found->second, error)) {
            return false;
        }
        if(animation.appendDecodedBank(decoded, name, found->second))indexDecodedClips();
        secondaryAnimation.appendDecodedBank(decoded, name, found->second);
        upperAnimation.appendDecodedBank(decoded, name, found->second);
        if (!hasAnimationBank(name)) {
            error = "Decoded animation bank is missing native clips: " + name;
            return false;
        }
        error.clear();
        return true;
    };
    if (extracted && importBank()) {
        return true;
    }
    // Recovered directory labels are only candidates. A readable payload
    // with different clips must still fall back to the native bank names.
    if (!archive.extractNativeAnimationBank(found->second, bytes, error)) {
        return false;
    }
    return importBank();
}

void CPedAnimations::removeAnimationBank(const std::string& bank) {
    locomotionTracks.clear();
    const auto name = clipLower(bank);
    if(name==animationGroupBank(CBrawnZombie::animationGroup)) {zombieMovementPrepared=false;locomotionGroup=-1;}
    // Explicit REMOVE_ANIMATION reaches the native unload path directly.
    // Unlike automatic reference release, it also invalidates live trees.
    animation.removeDecodedBank(name);
    decodedClips.erase(name);
    secondaryAnimation.removeDecodedBank(name);
    upperAnimation.removeDecodedBank(name);
}

bool CPedAnimations::loadAnimationGroup(const CDtzArchive& archive,int32_t id,std::string& error) {
    if(hasAnimationGroup(id)) {error.clear();return true;}
    const auto group=groups.groups.find(uint32_t(id));
    if(id<0||group==groups.groups.end()) {error="Unknown animation group "+std::to_string(id);return false;}
    if(id==CBrawnZombie::animationGroup)locomotionGroup=-1;
    const auto& bank=group->second.bank;
    std::vector<std::string> names;
    for(const auto& row:groups.groups)if(row.second.bank==bank)
        for(const auto& association:row.second.associations)names.push_back(association.second.name);
    // The streaming check refers to the complete native bank, including
    // clips that are not selected by an association group (for example,
    // motorcycle hijacks). Import them with the group so a ready bank is
    // also recognized by subsequent model-animation streaming requests.
    const auto nativeBank=bankClips.find(clipLower(bank));
    if(nativeBank!=bankClips.end())
        names.insert(names.end(),nativeBank->second.begin(),nativeBank->second.end());
    std::sort(names.begin(),names.end());names.erase(std::unique(names.begin(),names.end()),names.end());
    std::vector<uint8_t> bytes;size_t entry=0;
    const std::wstring stem(bank.begin(),bank.end());
    const bool extracted=archive.findDirEntryByStemAndExtension(stem,{L".anim",L".ifp"},entry)&&
        archive.dirEntries()[entry].sectorCount<=4096&&archive.extractDirEntryBytes(entry,bytes,error);
    const auto importBank=[&]() {
        if(bytes.size()>8u*1024u*1024u) {error="Animation bank exceeds the streaming limit.";return false;}
        CAnimFile decoded;
        if(!decoded.loadNativeBank(bytes,stem+L".anim",groups.vcsLayout,error)||
            !decodedBankHasClips(decoded,bank,names,error))return false;
        if(animation.appendDecodedBank(decoded,bank,names))indexDecodedClips();
        secondaryAnimation.appendDecodedBank(decoded,bank,names);
        upperAnimation.appendDecodedBank(decoded,bank,names);
        if(!hasAnimationGroup(id)) {error="Animation bank "+bank+" is missing required associations.";return false;}
        error.clear();return true;
    };
    if(extracted&&importBank())return true;
    // A recovered directory name can point at a readable bank containing
    // different clips. Verify its associations before accepting that entry;
    // the native clip names can still resolve the correct IMG payload.
    if(!archive.extractNativeAnimationBank(names,bytes,error))return false;
    return importBank();
}

bool CPedAnimations::importWeaponBank(const std::vector<uint8_t>& bytes,
    const std::string& bank,std::string& error) {
    if(bytes.size()<32||bytes.size()>8u*1024u*1024u) {error="Weapon bank size is invalid.";return false;}
    if(std::string(bytes.begin(),bytes.begin()+4)!="mina"&&std::string(bytes.begin(),bytes.begin()+4)!="ANPK") {
        error="Weapon bank does not begin with a native animation header.";return false;
    }
    std::vector<std::string> allowed;
    for(const auto& group:groups.groups)if(group.second.bank==clipLower(bank))
        for(const auto& association:group.second.associations)allowed.push_back(association.second.name);
    if(allowed.empty()) {error="The retail association table does not reference this bank.";return false;}
    const auto nativeBank=bankClips.find(clipLower(bank));
    if(nativeBank!=bankClips.end())
        allowed.insert(allowed.end(),nativeBank->second.begin(),nativeBank->second.end());
    std::sort(allowed.begin(),allowed.end());
    allowed.erase(std::unique(allowed.begin(),allowed.end()),allowed.end());
    CAnimFile decoded;
    if(!decoded.loadNativeBank(bytes,std::wstring(bank.begin(),bank.end())+L".anim",groups.vcsLayout,error)||
        !decodedBankHasClips(decoded,bank,allowed,error))return false;
    const bool upperAdded=upperAnimation.appendDecodedBank(decoded,clipLower(bank),allowed);
    const bool fullAdded=animation.appendDecodedBank(decoded,clipLower(bank),allowed);
    if(fullAdded)indexDecodedClips();
    const bool secondaryAdded=secondaryAnimation.appendDecodedBank(decoded,clipLower(bank),allowed);
    if(!upperAdded&&!fullAdded&&!secondaryAdded&&!hasNamedAnimationBank(bank,allowed)) {
        error="Weapon bank has no new decoded clips matching its retail associations.";return false;
    }
    error.clear();
    return true;
}

bool CPedAnimations::hasNamedAnimationBank(const std::string& bank,
    const std::vector<std::string>& clips) const {
    if(clips.empty())return false;
    const auto decoded=decodedClips.find(clipLower(bank));
    return decoded!=decodedClips.end()&&std::all_of(clips.begin(),clips.end(),[&](const auto& name) {
        return decoded->second.count(clipLower(name))!=0;
    });
}

bool CPedAnimations::loadNamedAnimationBank(const CDtzArchive& archive,
    const std::string& bank,const std::vector<std::string>& clips,std::string& error) {
    if(hasNamedAnimationBank(bank,clips)) {error.clear();return true;}
    if(bank.empty()||clips.empty()) {error="Named animation bank has no verified clip definitions.";return false;}
    const auto name=clipLower(bank);
    const std::wstring stem(name.begin(),name.end());
    std::vector<uint8_t> bytes;size_t entry=0;
    const bool extracted=archive.findDirEntryByStemAndExtension(stem,{L".anim",L".ifp"},entry)&&
        archive.dirEntries()[entry].sectorCount<=4096&&archive.extractDirEntryBytes(entry,bytes,error);
    if(extracted&&importNamedAnimationBank(bytes,name,clips,error))return true;
    if(!archive.extractNativeAnimationBank(clips,bytes,error))return false;
    return importNamedAnimationBank(bytes,name,clips,error);
}

bool CPedAnimations::importNamedAnimationBank(const std::vector<uint8_t>& bytes,
    const std::string& bank,const std::vector<std::string>& clips,std::string& error) {
    if(hasNamedAnimationBank(bank,clips)) {error.clear();return true;}
    if(bank.empty()||clips.empty()||bytes.size()<32||bytes.size()>8u*1024u*1024u) {
        error="Named animation bank has invalid definitions or exceeds the streaming limit.";return false;
    }
    const auto name=clipLower(bank);
    const std::wstring stem(name.begin(),name.end());
    CAnimFile decoded;
    if(!decoded.loadNativeBank(bytes,stem+L".anim",groups.vcsLayout,error)||
        !decodedBankHasClips(decoded,name,clips,error))return false;
    if(animation.appendDecodedBank(decoded,name,clips))indexDecodedClips();
    secondaryAnimation.appendDecodedBank(decoded,name,clips);
    upperAnimation.appendDecodedBank(decoded,name,clips);
    if(!hasNamedAnimationBank(name,clips)) {error="Animation bank "+name+" lacks a required decoded wait-state clip.";return false;}
    error.clear();
    return true;
}

void CPedAnimations::unloadNamedAnimationBank(const std::string& bank) {
    locomotionTracks.clear();
    animation.removeDecodedBank(bank);secondaryAnimation.removeDecodedBank(bank);upperAnimation.removeDecodedBank(bank);
    decodedClips.erase(clipLower(bank));
}

float CPedAnimations::bankClipDuration(const std::string& bank,const std::string& name) const {
    const auto requestedBank=clipLower(bank),requestedName=clipLower(name);
    for(const auto& clip:animation.clips())if(clipMatches(clip.bankName,requestedBank)&&clipMatches(clip.name,requestedName))
        return std::max(0.0f,clip.duration);
    return 0;
}

bool CPedAnimations::sampleBankClip(const CModelFile& model,const std::string& bank,
    const std::string& name,float seconds,bool repeat,std::vector<CModelPoint>& points,std::string& error,
    std::vector<std::array<float,16>>* frames,bool partial) {
    if(frames)frames->clear();
    if(!std::isfinite(seconds)) {error="Wait-state animation time must be finite.";return false;}
    const auto requestedBank=clipLower(bank),requestedName=clipLower(name);
    const auto found=std::find_if(animation.clips().begin(),animation.clips().end(),[&](const auto& clip) {
        return clipMatches(clip.bankName,requestedBank)&&clipMatches(clip.name,requestedName);
    });
    if(found==animation.clips().end()||!animation.setActiveClipIndex(found->index)||!animation.hasDecodedMotion()) {
        error="Wait-state animation has no decoded motion: "+bank+"/"+name;return false;
    }
    const float duration=std::max(0.001f,animation.durationSeconds());
    const float elapsed=std::max(0.0f,seconds);
    const float time=repeat?std::fmod(elapsed,duration):
        std::min(elapsed,duration-0.001f);
    std::vector<CModelPoint> bones;
    if(partial) {
        const auto upper=found->index;
        if(idle==UINT32_MAX||!upperAnimation.setActiveClipIndex(upper)||!upperAnimation.hasDecodedMotion()||
            !animation.setActiveClipIndex(idle)||!animation.hasDecodedMotion()) {
            error="Partial wait animation requires decoded standing and upper-body clips.";return false;
        }
        const float idleTime=std::fmod(elapsed,std::max(0.001f,animation.durationSeconds()));
        return SampleModelAnimationPartial(model,animation,idleTime,upperAnimation,time,
            true,model.previewPoints(),points,bones,error,frames);
    }
    return SampleModelAnimationLayered(model,animation,time,animation,time,0,
        nullptr,0,0,true,model.previewPoints(),points,bones,error,frames);
}

bool CPedAnimations::loadFromDtzBytes(const std::vector<uint8_t>& bytes,
    bool vcs,bool player,std::string& error) {
    bankDiagnostic.clear();
    idle=walk=run=sprint=upperAction=UINT32_MAX;
    playerAnimation=player;locomotionGroup=-1;fullBodyAction=false;zombieMovementPrepared=false;
    weaponUsesArmAim=weaponUsesMovingAim=weaponUsesRocketLocomotion=false;
    aimAction=UINT32_MAX;
    upperAssociationFlags=aimAssociationFlags=0;
    if(!groups.load(bytes,vcs)) {
        error=std::string("VCS")+" native animation association table is invalid.";return false;
    }
    constexpr const char* directionNames[][3] = {
        {"walk_back","walk_left","walk_right"},
        {"walk_rocket_back","walk_rocket_left","walk_rocket_right"},
        {"walk_csaw_back","walk_csaw_left","walk_csaw_right"}
    };
    for (auto& family : directionalLocomotionGroups) family.fill(-1);
    for (const auto& entry : groups.groups) {
        if (!clipMatches(entry.second.bank,"ped")) continue;
        const auto* step = groups.find(entry.first,2u);
        if (!step) continue;
        for (size_t family=0; family<directionalLocomotionGroups.size(); ++family)
            for (size_t direction=0; direction<3; ++direction)
                if (directionalLocomotionGroups[family][direction]<0 && clipMatches(step->name,directionNames[family][direction]))
                    directionalLocomotionGroups[family][direction]=int32_t(entry.first);
    }
    bankClips.clear();
    decodedClips.clear();
    vehicleAnimationGroups.clear();
    const auto word = [&](size_t offset) {
        uint32_t value = 0;
        if (offset <= bytes.size() && bytes.size() - offset >= sizeof(value)) {
            std::memcpy(&value, bytes.data() + offset, sizeof(value));
        }
        return value;
    };
    const auto label = [&](size_t offset, size_t count) {
        std::string value;
        if (offset > bytes.size() || count > bytes.size() - offset) {
            return value;
        }
        for (size_t index = 0; index < count && bytes[offset + index]; ++index) {
            value.push_back(char(bytes[offset + index]));
        }
        return clipLower(value);
    };
    CNativeAnimationLayout layout;
    if (!NativeAnimationLayout(bytes, vcs, layout)) {
        error = "The native animation block directory is invalid.";
        return false;
    }
    const uint32_t trees = layout.trees, blocks = layout.blocks;
    const uint32_t treeCount = layout.treeCount, blockCount = layout.blockCount;
    const uint32_t treeStride = layout.treeStride, blockStride = layout.blockStride;
    if (treeCount <= 50000 && blockCount <= 4096 &&
        uint64_t(trees) + uint64_t(treeCount) * treeStride <= bytes.size() &&
        uint64_t(blocks) + uint64_t(blockCount) * blockStride <= bytes.size()) {
        for (uint32_t index = 0; index < blockCount; ++index) {
            const size_t row = size_t(blocks) + size_t(index) * blockStride;
            const auto name = label(row, 20);
            const uint32_t first = word(row + layout.firstTreeOffset);
            const uint32_t count = word(row + layout.treeCountOffset);
            if (name.empty() || uint64_t(first) + count > treeCount) {
                continue;
            }
            auto& clips = bankClips[name];
            for (uint32_t clip = first; clip < first + count; ++clip) {
                const auto text = label(size_t(trees) + size_t(clip) * treeStride + 4, 24);
                if (!text.empty()) {
                    clips.push_back(text);
                }
            }
        }
    }
    if(blockCount<=4096&&uint64_t(blocks)+uint64_t(blockCount)*blockStride<=bytes.size()) {
        const uint32_t models=word(0x3C),count=word(0x38);
        if(models>=32&&count<=50000&&uint64_t(models)+uint64_t(count)*4<=bytes.size())
            for(uint32_t id=0;id<count;++id) {
                const uint32_t info=word(size_t(models)+size_t(id)*4);
                const size_t required=0x270u;
                if(info<32||uint64_t(info)+required>bytes.size()||bytes[size_t(info)+0x10]!=6)continue;
                const uint32_t type=word(size_t(info)+(0x54u));
                const uint32_t bankIndex=word(size_t(info)+(0x26Cu));
                if(((type!=6&&type!=8&&type!=9))||bankIndex>=blockCount)continue;
                const auto bank=label(size_t(blocks)+size_t(bankIndex)*blockStride,20);
                for(const auto& entry:groups.groups)if(entry.second.bank==bank) {
                    vehicleAnimationGroups.emplace(id,entry.first);break;
                }
            }
    }
    deathAnimationAvailable=false;
    lastDeathClipSampled=false;
    locomotionTracks.clear();
    if (!animation.loadFromDtz(bytes,vcs,error)) return false;
    indexDecodedClips();
    if (!secondaryAnimation.loadFromDtz(bytes,vcs,error)) return false;
    vcsJawTracks.clear();
    if(!player) {
        const auto jaw=decodedAssociation(0,1);
        if(jaw!=UINT32_MAX&&secondaryAnimation.setActiveClipIndex(jaw)&&secondaryAnimation.hasDecodedMotion())
            vcsJawTracks=secondaryAnimation.tracks();
    }
    nativeCrouchWalk.fill(UINT32_MAX);
    if(player)for(const auto& clip:animation.clips()) {
        if(!clipMatches(clip.bankName,"ped"))continue;
        const auto name=clipKey(clip.name);
        if(name=="guncrouchfwd")nativeCrouchWalk[0]=clip.index;
        if(name=="guncrouchbwd")nativeCrouchWalk[1]=clip.index;
    }
    const std::string walkName=player?"walk_player":"walk_civi";
    const std::string runName=player?"run_player":"run_civi";
    for (const auto& clip:animation.clips()) {
        const auto name=clipLower(clip.name);
        if(!clipMatches(clip.bankName,"ped"))continue;
        if(isDeathClip(name))deathAnimationAvailable=true;
        if (name=="idle_stance" && idle==UINT32_MAX) idle=clip.index;
        if (name==walkName && walk==UINT32_MAX) walk=clip.index;
        if (name==runName && run==UINT32_MAX) run=clip.index;
    }
    if (idle==UINT32_MAX || walk==UINT32_MAX || run==UINT32_MAX) {
        error="The current game's loaded animation bank is missing idle/walk/run clips."; return false;
    }
    for (uint32_t clip:{idle,walk,run}) {
        if (!animation.setActiveClipIndex(clip) || !animation.hasDecodedMotion()) {
            error="A locomotion clip has no decoded motion."; return false;
        }
    }
    directionalStrides={};
    const std::array<uint32_t,3> movementIds{2u,4u,5u};
    for(size_t family=0;family<directionalLocomotionGroups.size();++family) {
        for(size_t direction=0;direction<3;++direction) {
            const int32_t group=directionalLocomotionGroups[family][direction];
            if(group<0)continue;
            for(size_t step=0;step<movementIds.size();++step) {
                const auto clip=groups.resolve(uint32_t(group),movementIds[step],animation.clips());
                if(clip!=UINT32_MAX&&secondaryAnimation.setActiveClipIndex(clip)&&secondaryAnimation.hasDecodedMotion())
                    directionalStrides[family][direction][step]=authoredStrideLength(secondaryAnimation,0);
            }
        }
    }
    std::string upperError;
    if(!upperAnimation.loadFromDtz(bytes,
        vcs,upperError)) upperAction=UINT32_MAX;
    else if(upperAction!=UINT32_MAX&&(!upperAnimation.setActiveClipIndex(upperAction)||
        !upperAnimation.hasDecodedMotion())) upperAction=UINT32_MAX;
    if(!selectLocomotionGroup(player?(30):0,error))return false;
    for(unsigned variant=0;variant<2;++variant) {
        runStopRootKeys[variant].clear();
        const uint32_t clip=groups.resolve(0,(8u)+variant,animation.clips());
        if(clip==UINT32_MAX||!animation.setActiveClipIndex(clip)||!animation.hasDecodedMotion())continue;
        for(const auto& track:animation.tracks())if(track.boneId==0&&(track.channelFlags&2u)&&track.keys.size()>1) {
            runStopRootKeys[variant]=track.keys;break;
        }
    }
    return true;
}

void CPedAnimations::updateLocomotionMetrics() {
    const auto measure=[&](uint32_t clip,float fallback,float& duration) {
        if(clip==UINT32_MAX||!secondaryAnimation.setActiveClipIndex(clip))return fallback;
        duration=std::max(0.001f,secondaryAnimation.durationSeconds());
        return authoredStrideLength(secondaryAnimation,fallback);
    };
    walkStride=measure(walk,1.25f,walkDuration);
    runStride=measure(run,2.4f,runDuration);
    sprintStride=measure(sprint,runStride,sprintDuration);
}

bool CPedAnimations::validateNativeRunSprintGroup(int32_t group,std::string& error) {
    const uint32_t first=4u;
    if(group>=0) {
        std::array<float,2> strides{};
        bool valid=true;
        for(uint32_t id=first;id<=first+1;++id) {
            const auto clip=groups.resolve(uint32_t(group),id,animation.clips());
            if(!groups.find(uint32_t(group),id)||clip==UINT32_MAX||
                !secondaryAnimation.setActiveClipIndex(clip)||!secondaryAnimation.hasDecodedMotion()) {
                valid=false;
                break;
            }
            strides[id-first]=authoredStrideLength(secondaryAnimation,id==first?runStride:sprintStride);
        }
        if(valid) {
            measuredMilitaryGroup=group;
            militaryStrides=strides;
            error.clear();
            return true;
        }
    }
    error="Military run and sprint animations are unavailable in this game.";
    return false;
}

bool CPedAnimations::selectLocomotionGroup(int32_t group,std::string& error) {
    const bool zombieGroup=group==CBrawnZombie::animationGroup;
    if(zombieGroup&&!groups.groups.count(uint32_t(group)))return selectLocomotionGroup(0,error);
    const auto groupEntry=groups.groups.find(uint32_t(group));
    if(group<0||groupEntry==groups.groups.end()) {
        error="Unknown native locomotion animation group "+std::to_string(group)+".";return false;
    }
    const std::array<uint32_t,4> ids=std::array<uint32_t,4>{6,2,4,5};
    if(locomotionGroup==group) {
        const std::array<uint32_t,4> current{idle,walk,run,sprint};
        const auto& clips=animation.clips();
        bool unchanged=true;
        for(size_t index=0;index<ids.size();++index) {
            const auto association=groupEntry->second.associations.find(ids[index]);
            const uint32_t clip=current[index];
            const auto* fallback=group!=0?groups.find(0,ids[index]):nullptr;
            if(fallback&&clip<clips.size()&&clips[clip].index==clip&&
                CAnimationGroups::matchesKey(clips[clip].bankName,groups.groups.at(0).bank)&&
                CAnimationGroups::matchesKey(clips[clip].name,fallback->name))continue;
            if(association==groupEntry->second.associations.end()||clip>=clips.size()||
                clips[clip].index!=clip||
                !CAnimationGroups::matchesKey(clips[clip].bankName,groupEntry->second.bank)||
                !CAnimationGroups::matchesKey(clips[clip].name,association->second.name)) {
                unchanged=false;break;
            }
        }
        if(unchanged) {error.clear();return true;}
    }
    std::array<uint32_t,4> selected{};
    for(size_t index=0;index<ids.size();++index) {
        selected[index]=decodedAssociation(uint32_t(group),ids[index]);
        // # Retain the other three authored gaits when a bank lacks one association.
        if(group!=0&&selected[index]==UINT32_MAX)selected[index]=decodedAssociation(0,ids[index]);
        if(selected[index]==UINT32_MAX) {
            error="Native locomotion group "+std::to_string(group)+" lacks decoded movement association "+
                std::to_string(ids[index])+".";return false;
        }
    }
    if(!locomotionTracks.empty()&&idle==selected[0]&&walk==selected[1]&&run==selected[2]&&sprint==selected[3]) {
        locomotionGroup=group;
        error.clear();return true;
    }
    // Validate all clips before replacing the previous actor's selection. The
    // bank object is shared, while blend timing remains in each actor's state.
    for(size_t index=0;index<selected.size();++index) {
        auto& clip=selected[index];
        if(!secondaryAnimation.setActiveClipIndex(clip)||!secondaryAnimation.hasDecodedMotion()) {
            clip=decodedAssociation(0,ids[index]);
            if(clip==UINT32_MAX||!secondaryAnimation.setActiveClipIndex(clip)||!secondaryAnimation.hasDecodedMotion()) {
                error="Native locomotion group "+std::to_string(group)+" contains an undecoded movement clip.";return false;
            }
        }
        if(!locomotionTracks.count(clip))locomotionTracks.emplace(clip,secondaryAnimation.tracks());
    }
    idle=selected[0];walk=selected[1];run=selected[2];sprint=selected[3];
    updateLocomotionMetrics();
    locomotionGroup=group;error.clear();return true;
}

bool CPedAnimations::sampleCivilian(const CModelFile& model,const CPed& ped,
    const CCivilianAnimations& bank,bool stepping,float seconds,CAnimationBlendState& state,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry) {
    if(playerAnimation||!bank.available()||!std::isfinite(seconds)||ped.scriptHandle>=0||
        !ped.stats.valid||(ped.stats.pedType!=4&&ped.stats.pedType!=5)||
        (ped.state!=ePedState::Idle&&ped.state!=ePedState::Walk)||
        ped.health<=0||ped.water.active||ped.coughTime>0||ped.zombie.active||
        ped.hostile||ped.fleeActive||ped.melee.active||ped.ranged.active||ped.ragdoll.active)return false;
    const auto& pair=ped.partner;
    const auto& routine=ped.routine;
    const auto& end=bank.endings[ped.speechIdentity%bank.endings.size()];
    const bool farewell=!pair.paired()&&routine.chatting()&&!stepping&&routine.remaining>0&&
        routine.remaining<=end.duration;
    if(!farewell&&(!pair.paired()||routine.active()||!std::isfinite(pair.walkTime)))return false;
    if(!animation.setActiveClipIndex(idle)||!animation.hasDecodedMotion())return false;

    std::vector<CAnimationPoseLayer> layers;
    const float idleTime=std::fmod(std::max(0.f,seconds),std::max(.001f,animation.durationSeconds()));
    CAnimationPoseLayer base{&animation,idleTime};
    if(stepping) {
        const auto& walkClip=bank.walks[ped.stats.pedType==5?1:0];
        const float cycle=pair.walkTime/walkClip.stride;
        const float phase=cycle-std::floor(cycle);
        if(!locomotionLayer(ePedMotion::Walk,phase,1.f,base))return false;
        base.running=&walkClip;
        base.runningSeconds=walkClip.secondsAt(phase);
    }
    layers.push_back(base);
    if(farewell) {
        const float time=end.duration-routine.remaining;
        const float weight=std::min({1.f,6.f*time,6.f*routine.remaining});
        layers.push_back({&animation,time,weight,true,&end.tracks,false,true,true});
    } else if(pair.lookTime>0&&pair.grip>0) {
        // Keep the joined hand and both legs on the walking pose.
        const auto& freeArm=bank.freeArms[pair.rightHand?1:0];
        const float weight=.65f*std::clamp(pair.grip,0.f,1.f)*std::min(1.f,pair.lookTime*3.f);
        const float time=std::fmod(std::max(0.f,seconds),bank.chatDuration);
        layers.push_back({&animation,time,weight,true,&freeArm,false,true,true});
    }
    state.poseTransition.key=(uint64_t(12)<<60)|(farewell?2u:stepping?1u:0u);
    state.poseTransition.seconds=seconds;
    state.poseTransition.blendRate=7;
    CPedAimPose pose;
    pose.transition=&state.poseTransition;
    preparePedFootContacts(model,state,seconds,stepping?std::max(0.f,state.measuredSpeed):0.f,pose);
    std::vector<CModelPoint> bones,noGeometry;
    const auto& source=skinGeometry?model.previewPoints():noGeometry;
    return SampleNativeWeaponAssociations(model,layers,pose,source,points,bones,error,&state.boneFrames);
}

bool CPedAnimations::locomotionLayer(ePedMotion motion,float phase,float weight,
    CAnimationPoseLayer& layer) {
    const uint32_t clip=motion==ePedMotion::Sprint?sprint:motion==ePedMotion::Run?run:walk;
    if(clip>=animation.clips().size())return false;
    const auto selected=locomotionTracks.find(clip);
    if(selected!=locomotionTracks.end()) {
        layer={&animation,phase*animation.clips()[clip].duration,weight,false,&selected->second};
        return true;
    }
    if(!secondaryAnimation.setActiveClipIndex(clip)||!secondaryAnimation.hasDecodedMotion())return false;
    layer={&secondaryAnimation,phase*secondaryAnimation.durationSeconds(),weight,false};
    return true;
}

bool CPedAnimations::advanceLocomotionDistance(int32_t group,ePedMotion motion,
    float travelled,float seconds,CAnimationBlendState& state,std::string& error,bool matchGaitStride,float authoredStride) {
    if(!std::isfinite(travelled)||travelled<0||!std::isfinite(seconds)||seconds<0||
        !std::isfinite(state.locomotionPhase)||(seconds==0&&travelled>0)) {
        error="Locomotion requires a finite distance, elapsed time and animation phase.";return false;
    }
    const float measured=seconds>0?travelled/seconds:0;
    if(!std::isfinite(measured)) {error="Locomotion speed is not finite.";return false;}
    if(!selectLocomotionGroup(group,error))return false;
    const float stride=authoredStride>0?authoredStride:
        matchGaitStride?locomotionStride(motion):locomotionStrideAtSpeed(measured,state);
    if(!std::isfinite(stride)||stride<=0) {error="Native locomotion has no usable root-motion stride.";return false;}
    double phase=std::fmod(double(state.locomotionPhase)+double(travelled)/stride,1.0);
    if(phase<0)phase+=1;
    state.locomotionPhase=float(phase);
    state.measuredSpeed=measured;
    state.distanceDrivenPhase=true;
    state.infectedLocomotion=matchGaitStride;
    state.walkSpeed=locomotionSpeed(ePedMotion::Walk);
    state.runSpeed=locomotionSpeed(ePedMotion::Run);
    error.clear();return true;
}

bool CPedAnimations::selectWeaponAction(const CWeaponDefinition& weapon,
    const std::string& phase,bool moving,uint32_t serial,int pedGroup,bool fighting,bool police) {
    upperAction=aimAction=UINT32_MAX;
    upperAssociationFlags=aimAssociationFlags=0;
    fullBodyAction=false;
    reloadUsesAimHold=false;
    weaponIsMelee=weapon.fireType==0;
    vcsBarrel=!weaponIsMelee&&weapon.fireOffsetValid?
        VcsPspBarrelDirection(weapon.nativeId):std::array<float,3>{};
    vcsMuzzle=weapon.fireOffset;
    vcsAuthoredArmGrip=vcsBarrel[0]!=0&&weapon.animationGroup==18;
    weaponUsesArmAim=weapon.fireType!=0&&(weapon.nativeFlags&0x80u)!=0;
    weaponUsesMovingAim=WeaponSupportsAimedLocomotion(groups.vcsLayout,weapon.nativeId,
        weapon.fireType,weapon.nativeFlags);
    weaponUsesRocketLocomotion=weaponUsesMovingAim&&weapon.nativeId==(32);
    if(groups.groups.empty()||(phase!="aim"&&phase!="fire"&&phase!="reload"))return false;
    const uint32_t firstAttack=214;
    const int group=playerAnimation?
        NativePlayerWeaponLocomotionGroup(groups.vcsLayout,weapon.nativeId):
        NativePedWeaponLocomotionGroup(groups.vcsLayout,weapon.nativeId,pedGroup);
    std::string error;
    // Keep each actor's native forward group. Aimed movement selects the
    // authored backward and side-step associations when composing its gait.
    if(group!=locomotionGroup&&!selectLocomotionGroup(group,error))return false;
    const auto nativeIdle=groups.resolve(uint32_t(locomotionGroup),6,animation.clips());
    if(nativeIdle!=UINT32_MAX)idle=nativeIdle;
    if(weapon.fireType==0&&fighting&&
        !(!playerAnimation&&pedGroup==CBrawnZombie::animationGroup)) {
        for(const auto& clip:animation.clips())
            if(clipMatches(clip.bankName,"ped")&&clipMatches(clip.name,"fightidle")) {idle=clip.index;break;}
    }
    if(weapon.fireType==0&&phase=="aim")return false;
    uint32_t selected=UINT32_MAX;
    const CAnimationAssociation* selectedAssociation=nullptr;
    const bool policeThirdAction=!playerAnimation&&police&&phase!="reload"&&
        (weapon.nativeFlags&0x40000u)!=0;
    const auto& nativeFight=WeaponFightMove(weapon,serial,moving);
    if((weapon.fireType==0)&&phase=="fire"&&nativeFight.valid) {
        selected=groups.resolve(nativeFight.group,nativeFight.association,upperAnimation.clips());
        selectedAssociation=groups.find(nativeFight.group,nativeFight.association);
    } else if(weapon.nativeId<=0&&weapon.fireType==0&&phase=="fire") {
        const uint32_t moves[]={307u,306u,305u};
        const uint32_t move=moving?(319):moves[(serial?serial-1:0)%3];
        selected=groups.resolve(63,move,upperAnimation.clips());
        selectedAssociation=groups.find(63,move);
    } else if(weapon.animationGroup>=0) {
        // The native melee groups contain PART (impact) and IDLE clips
        // alongside the real swings. Match the selected swing to the current
        // attack sequence; firearms retain their original fire association.
        const uint32_t aimId=weapon.animationGroup==22?firstAttack+2:
            policeThirdAction?firstAttack+4:firstAttack;
        if (weapon.fireType != 0) {
            aimAction=groups.resolve(uint32_t(weapon.animationGroup),aimId,upperAnimation.clips());
            const auto* aimAssociation=groups.find(uint32_t(weapon.animationGroup),aimId);
            if(aimAssociation)aimAssociationFlags=aimAssociation->flags;
        }
        uint32_t id=phase=="reload"?firstAttack+2:phase=="aim"?aimId:firstAttack;
        if (weapon.fireType == 0 && phase == "fire")
            id=RetailMeleeSwingAssociation(groups,weapon.animationGroup,serial,moving);
        else if(policeThirdAction)id=firstAttack+4;
        selected=groups.resolve(uint32_t(weapon.animationGroup),id,upperAnimation.clips());
        selectedAssociation=groups.find(uint32_t(weapon.animationGroup),id);
        // Some retail weapons (such as the pump shotgun) have an ammunition
        // reload timer but no reload animation. Keep their authored aim pose
        // instead of dropping the weapon pose or replaying the fire clip.
        if (phase=="reload" && weapon.fireType!=0 && !(weapon.nativeFlags&0x8000u) &&
            !selectedAssociation && aimAction!=UINT32_MAX) {
            selected=aimAction;
            selectedAssociation=groups.find(uint32_t(weapon.animationGroup),aimId);
            reloadUsesAimHold=selectedAssociation!=nullptr;
        }
    }
    CNpcRangedTiming nativeTiming;
    const bool hasNativeTiming=VcsNpcRangedAnimation(groups.vcsLayout,policeThirdAction,weapon,
        [this](int32_t animationGroup,int32_t animationId) {
            return weaponAnimationDuration(animationGroup,animationId);
        },nativeTiming);
    const float nativeLoopStart=hasNativeTiming?nativeTiming.loopStart:weapon.animationLoopStart;
    // The hold clip may differ from the active reload/throw clip.
    aimPoseTime=0;
    if(aimAction<upperAnimation.clips().size()) {
        const float aimDuration=upperAnimation.clips()[aimAction].duration;
        aimPoseTime=weapon.animationGroup==22?aimDuration:std::clamp(nativeLoopStart,0.0f,aimDuration);
    }
    if(selected==UINT32_MAX||!selectedAssociation||!upperAnimation.setActiveClipIndex(selected)||
        !upperAnimation.hasDecodedMotion())return false;
    fullBodyAction=(selectedAssociation->flags&0x10u)==0;
    // For moving officers, the native fire/aim upper-body pose must not
    // replace the locomotion layer. Otherwise the world position advances
    // while the feet remain frozen in the gun-raise association.
    if(police&&moving&&weapon.fireType!=0)fullBodyAction=false;
    upperAction=selected;
    upperAssociationFlags=selectedAssociation->flags;
    const float duration=std::max(0.001f,upperAnimation.durationSeconds());
    // upperStartedAt is the consumed shot event, which corresponds to the
    // native fire frame, not the earlier aim/loop-start frame.
    const float fireTime=hasNativeTiming?nativeTiming.fireTime:weapon.animationFireTime;
    const float loopEnd=hasNativeTiming?nativeTiming.loopEnd:weapon.animationLoopEnd;
    firePoseStart=weapon.fireType?std::clamp(std::max(nativeLoopStart,fireTime),0.0f,duration):0;
    firePoseEnd=weapon.fireType&&loopEnd>firePoseStart?std::min(loopEnd,duration):duration;
    reloadDuration=std::max(0.1f,weapon.reloadSeconds);
    return true;
}

void CPedAnimations::configureCombatDefinitions(std::vector<CWeaponDefinition>& definitions,
    const CModelFile* model) {
    const uint32_t moves[]={307u,306u,305u};
    std::map<std::pair<uint32_t,uint32_t>,float> contacts;
    const auto contact=[&](uint32_t clip,uint32_t handId,float duration)->float {
        const auto key=std::make_pair(clip,handId);
        const auto previous=contacts.find(key);
        if(previous!=contacts.end())return previous->second;
        if(!model||!upperAnimation.setActiveClipIndex(clip)||!upperAnimation.hasDecodedMotion())return -1;
        size_t hand=SIZE_MAX,chest=SIZE_MAX;
        const auto& skeleton=model->armatureBones();
        for(size_t index=0;index<skeleton.size();++index) {
            if(skeleton[index].boneId==handId)hand=index;
            if(skeleton[index].boneId==3)chest=index;
        }
        if(hand==SIZE_MAX||chest==SIZE_MAX)return -1;
        const float forward=PedModelForwardAngle(*model)*0.0174532925199433f;
        float best=-1e20f,time=-1;
        std::vector<CModelPoint> points,bones;
        std::vector<std::array<float,16>> frames;
        std::string error;
        const int samples=std::clamp(int(std::ceil(duration*30)),3,150);
        for(int sample=1;sample<samples;++sample) {
            const float elapsed=duration*float(sample)/float(samples);
            if(!SampleModelAnimationLayered(*model,upperAnimation,elapsed,upperAnimation,elapsed,0,
                nullptr,0,0,true,{},points,bones,error,&frames)||frames.size()!=skeleton.size())continue;
            const float extension=(frames[hand][12]-frames[chest][12])*std::cos(forward)+
                (frames[hand][13]-frames[chest][13])*std::sin(forward);
            if(extension>best) {best=extension;time=elapsed;}
        }
        contacts.emplace(key,time);
        return time;
    };
    for(auto& weapon:definitions) {
        if(weapon.fireType!=0)continue;
        weapon.kickClip={};
        for(size_t index=0;index<3;++index) {
            auto& nativeMove=weapon.nativeFightMoves[index];
            if(nativeMove.valid&&groups.resolve(nativeMove.group,nativeMove.association,upperAnimation.clips())==UINT32_MAX)
                nativeMove.valid=false;
            const uint32_t clip=nativeMove.valid?groups.resolve(nativeMove.group,nativeMove.association,upperAnimation.clips()):
                groups.resolve(weapon.nativeId<=0?(63):uint32_t(std::max(0,weapon.animationGroup)),
                weapon.nativeId<=0?moves[index]:RetailMeleeSwingAssociation(
                    groups,weapon.animationGroup,uint32_t(index+1),false),upperAnimation.clips());
            if(clip==UINT32_MAX)continue;
            const float duration=std::max(0.1f,upperAnimation.clips()[clip].duration);
            weapon.meleeDurations[index]=duration;
            weapon.kickClip[index]=clipLower(upperAnimation.clips()[clip].name).find("kick")!=std::string::npos;
            const float time=contact(clip,weapon.nativeId<=0&&index!=1?34:24,duration);
            if(time>=0) {weapon.meleeContactTimes[index]=time;weapon.meleeTimingFromMotion=true;}
        }
        auto& nativeRunning=weapon.nativeRunningFightMove;
        if(nativeRunning.valid&&groups.resolve(nativeRunning.group,nativeRunning.association,upperAnimation.clips())==UINT32_MAX)
            nativeRunning.valid=false;
        const uint32_t running=nativeRunning.valid?groups.resolve(nativeRunning.group,nativeRunning.association,upperAnimation.clips()):
            groups.resolve(weapon.nativeId<=0?(63):uint32_t(std::max(0,weapon.animationGroup)),
            weapon.nativeId<=0?(319):RetailMeleeSwingAssociation(
                groups,weapon.animationGroup,1,true),upperAnimation.clips());
        if(running!=UINT32_MAX) {
            weapon.kickClip[3]=clipLower(upperAnimation.clips()[running].name).find("kick")!=std::string::npos;
            weapon.runningMeleeDuration=std::max(0.1f,upperAnimation.clips()[running].duration);
            const float time=contact(running,24,weapon.runningMeleeDuration);
            if(time>=0) {weapon.runningMeleeContactTime=time;weapon.meleeTimingFromMotion=true;}
        }
    }
}

std::string CPedAnimations::selectedActionBank() const {
    for(const auto& clip:upperAnimation.clips())if(clip.index==upperAction)return clip.bankName;
    return {};
}
std::string CPedAnimations::selectedActionName() const {
    for(const auto& clip:upperAnimation.clips())if(clip.index==upperAction)return clip.name;
    return {};
}

bool CPedAnimations::hasNamedClip(const std::string& name) const {
    const auto requested=clipLower(name);
    for(const auto& clip:animation.clips())
        if(clipMatches(clip.name,requested))return true;
    return false;
}

float CPedAnimations::namedClipDuration(const std::string& name) const {
    const auto requested=clipLower(name);
    for(const auto& clip:animation.clips())
        if(clipMatches(clip.name,requested))return clip.duration;
    return 0;
}

bool CPedAnimations::sampleNamedClip(const CModelFile& model,
    const std::string& name,float seconds,std::vector<CModelPoint>& points,std::string& error) {
    const auto requested=clipLower(name);
    for(const auto& clip:animation.clips()) {
        if(!clipMatches(clip.name,requested))continue;
        if(!animation.setActiveClipIndex(clip.index)||!animation.hasDecodedMotion()) {
            error="Named cutscene animation has no decoded skeleton: "+name;return false;
        }
        const float duration=std::max(0.001f,animation.durationSeconds());
        const float time=std::clamp(seconds,0.0f,duration-0.001f);
        std::vector<CModelPoint> bones;
        return SampleGameModelAnimation(model,animation,time,true,model.previewPoints(),points,bones,error);
    }
    error="Named cutscene animation was not found: "+name;
    return false;
}

bool CPedAnimations::retailAnimationLoops(int32_t animationId,int32_t group) const {
    if(animationId<0)return false;
    if(group<0) {
        return false;
        group=0;
    }
    const auto* association=groups.find(uint32_t(group),uint32_t(animationId));
    return association&&(association->flags&2)!=0;
}

float CPedAnimations::retailAnimationDuration(int32_t animationId,int32_t group) const {
    if(animationId<0)return 0;
    const uint32_t clipIndex=group>=0?decodedAssociation(uint32_t(group),uint32_t(animationId)):
        uint32_t(animationId);
    const auto& clips=animation.clips();
    if(clipIndex>=clips.size()||clips[clipIndex].index!=clipIndex)return 0;
    return std::max(0.0f,clips[clipIndex].duration);
}

float CPedAnimations::weaponAnimationDuration(int32_t group,int32_t animationId) const {
    if(group<0||animationId<0)return 0;
    const uint32_t clipIndex=groups.resolve(uint32_t(group),uint32_t(animationId),upperAnimation.clips());
    const auto found=std::find_if(upperAnimation.clips().begin(),upperAnimation.clips().end(),
        [&](const auto& clip){return clip.index==clipIndex;});
    return found==upperAnimation.clips().end()||!std::isfinite(found->duration)?0:std::max(0.0f,found->duration);
}

void CPedAnimations::addVcsJawLayer(const CAnimationBlendState& state,
    std::vector<CAnimationPoseLayer>& layers,std::vector<uint16_t>& flags) const {
    if(state.vcsJawSeconds<0||state.vcsJawWeight<=0||vcsJawTracks.empty()||layers.size()>=11)return;
    const auto* jaw=groups.find(0,1);
    if(!jaw)return;
    layers.push_back({&animation,state.vcsJawSeconds,state.vcsJawWeight,true,&vcsJawTracks});
    flags.push_back(jaw->flags);
}

bool CPedAnimations::sampleRetailAnimationId(const CModelFile& model,
    int32_t animationId,float seconds,std::vector<CModelPoint>& points,std::string& error,int32_t group,
    std::vector<std::array<float,16>>* frames,ePedMotion baseMotion,float basePhase,float associationWeight,
    bool skinGeometry,CAnimationTransition* transition,float blendRate,int32_t associationFlags,
    float transitionSeconds,bool retainAuthoredRoot,bool forceNativePartial,
    CAnimationBlendState* standingBlend) {
    const std::vector<CModelPoint> noGeometry;
    const auto& sourcePoints=skinGeometry?model.previewPoints():noGeometry;
    if(frames)frames->clear();
    if(animationId<0||!std::isfinite(seconds)||!std::isfinite(basePhase)) {
        error="Scripted animation ID or sample time is invalid.";return false;
    }
    if(!std::isfinite(associationWeight)||associationWeight<0||associationWeight>1) {
        error="Scripted animation weight must be finite and between zero and one.";return false;
    }
    if(associationFlags < -1 || associationFlags > UINT16_MAX) {
        error="Scripted animation association flags are outside the native16-bit range.";return false;
    }
    if(!std::isfinite(transitionSeconds)||transitionSeconds < -1) {
        error="Animation transition time is invalid.";return false;
    }
    const uint32_t clipIndex=group>=0?decodedAssociation(uint32_t(group),uint32_t(animationId)):
        uint32_t(animationId);
    if(clipIndex==UINT32_MAX) {
        error="Scripted animation association is unavailable: group "+std::to_string(group)+
            ", animation "+std::to_string(animationId);return false;
    }
    const auto& clips=animation.clips();
    if(clipIndex>=clips.size()||clips[clipIndex].index!=clipIndex||
        !animation.setActiveClipIndex(clipIndex)||!animation.hasDecodedMotion()) {
        error="Scripted animation clip has no decoded motion: group "+std::to_string(group)+
            ", animation "+std::to_string(animationId);return false;
    }
    if(transition) {
        // The water exit stages meet at authored joint poses. Preserve the
        // original entry blend across both the catch and the miss branch.
        const bool swimExit=(group==60)&&animationId>=257&&animationId<=261;
        transition->key=(uint64_t(2)<<60)|(uint64_t(uint32_t(group))<<28)|
            uint32_t(swimExit?257:animationId);
        transition->seconds=transitionSeconds>=0?transitionSeconds:seconds;
        transition->blendRate=blendRate;
    }
    const float duration=std::max(0.001f,animation.durationSeconds());
    const auto* association=group>=0?groups.find(uint32_t(group),uint32_t(animationId)):nullptr;
    uint16_t flags=associationFlags>=0?uint16_t(associationFlags):
        association?association->flags:uint16_t(0);
    if(forceNativePartial && model.hasNativePspSkinPalette()) flags|=0x10u;
    const float time=flags&2?std::fmod(std::max(0.0f,seconds),duration):
        std::clamp(seconds,0.0f,duration-0.001f);
    std::vector<CModelPoint> bones;
    const bool partial=(flags&0x10u)!=0;
    const bool mirrored=(flags&0x8000u)!=0;
    const bool jump=group==0&&(animationId==136||animationId==137||animationId==138||animationId==140);
    const bool shoved=group==63&&animationId==269;
    const bool landing=group==0&&baseMotion==ePedMotion::Land;
    const auto nativeRootPose=!retainAuthoredRoot?eNativeRootPose::Script:
        ((baseMotion==ePedMotion::Land||group==60)?eNativeRootPose::VcsRelativeRoot:
        eNativeRootPose::VcsPedestrian);
    CPedAimPose aim;
    aim.transition=transition;
    if(standingBlend) {
        if(group==0&&baseMotion==ePedMotion::Idle&&!retainAuthoredRoot&&
            standingBlend->measuredSpeed<=.001f&&
            standingPedGesture(clips[clipIndex].name)) {
            if(transition&&transition->appliedKey!=transition->key)standingBlend->footContacts={};
            preparePedFootContacts(model,*standingBlend,transitionSeconds>=0?transitionSeconds:seconds,0,aim);
        } else standingBlend->footContacts={};
    }
    const auto sampleRoot=[&](std::vector<CAnimationPoseLayer> layers,
        std::vector<uint16_t> rootFlags) {
        if(standingBlend)addVcsJawLayer(*standingBlend,layers,rootFlags);
        if(aim.contacts)return SampleNativeWeaponAssociations(model,layers,aim,
            sourcePoints,points,bones,error,frames,&rootFlags);
        return SampleNativeRootAssociations(model,layers,rootFlags,
            sourcePoints,points,bones,error,frames,transition,nativeRootPose);
    };
    if(partial||mirrored||associationWeight<1) {
        if(partial||associationWeight<1) {
            // # Palm gestures keep the actor's pose and its original loop time.
            const uint32_t pose=(group==121)&&partial&&standingBlend&&
                standingBlend->vcsStandingPose>=0&&baseMotion==ePedMotion::Idle?
                decodedAssociation(120,uint32_t(standingBlend->vcsStandingPose)):UINT32_MAX;
            const uint32_t baseClip=pose!=UINT32_MAX?pose:baseMotion==ePedMotion::Sprint?sprint:
                baseMotion==ePedMotion::Run?run:baseMotion==ePedMotion::Walk?walk:idle;
            if(baseClip==UINT32_MAX||!secondaryAnimation.setActiveClipIndex(baseClip)||!secondaryAnimation.hasDecodedMotion()) {
                error="Partial scripted animation requires the actor's decoded locomotion association.";return false;
            }
            const float baseDuration=std::max(0.001f,secondaryAnimation.durationSeconds());
            const float baseSeconds=pose!=UINT32_MAX?standingBlend->vcsPoseSeconds:seconds;
            const float baseTime=baseMotion!=ePedMotion::Idle&&basePhase>=0?
                std::fmod(basePhase,1.0f)*baseDuration:std::fmod(std::max(0.0f,baseSeconds),baseDuration);
            std::vector<CAnimationPoseLayer> layers{
                {&animation,time,associationWeight,partial,nullptr,mirrored},
                {&secondaryAnimation,baseTime,partial?1.0f:1.0f-associationWeight,false}};
            if((!mirrored)||retainAuthoredRoot) {
                const uint32_t baseId=(baseMotion==ePedMotion::Sprint?5u:
                        baseMotion==ePedMotion::Run?4u:baseMotion==ePedMotion::Walk?2u:6u);
                const auto* baseAssociation=pose!=UINT32_MAX?groups.find(120,uint32_t(standingBlend->vcsStandingPose)):
                    groups.find(uint32_t(std::max(0,locomotionGroup)),baseId);
                return sampleRoot(std::move(layers),{flags,baseAssociation?baseAssociation->flags:uint16_t(0)});
            }
            return SampleNativeWeaponAssociations(model,layers,aim,
                sourcePoints,points,bones,error,frames);
        }
        if(retainAuthoredRoot)
            return SampleNativeRootAssociations(model,{{&animation,time,1,false,nullptr,mirrored}},
                {flags},sourcePoints,points,bones,error,frames,transition,nativeRootPose);
        return SampleNativeWeaponAssociations(model,{{&animation,time,1,false,nullptr,mirrored}},aim,
            sourcePoints,points,bones,error,frames);
    }
    return sampleRoot({{&animation,time,1,false}},{flags});
}

bool CPedAnimations::sampleVcsBoatDriverPose(const CModelFile& model,
    const CVehicleDefinition& definition,std::vector<CNativePedBoneFrame>& frames,
    std::string& error) {
    frames.clear();
    if((definition.nativeType!=1)||
        !definition.hasNativeHandling||(definition.modelFlags&0x400u)==0) {
        error="Native boat-driver pose requires the original CAR_sit selector.";return false;
    }
    const auto* association=groups.find(0,97);
    const uint32_t clip=groups.resolve(0,97,animation.clips());
    if(!association||(association->flags&0x80D0u)!=0||clip==UINT32_MAX||
        !animation.setActiveClipIndex(clip)||!animation.hasDecodedMotion()) {
        error="Native boat-driver CAR_sit association is unavailable.";return false;
    }
    for(const auto& track:animation.tracks()) {
        if(track.keys.empty())continue;
        const auto& first=track.keys.front();
        for(const auto& key:track.keys) {
            if(key.qx!=first.qx||key.qy!=first.qy||key.qz!=first.qz||key.qw!=first.qw||
                ((track.channelFlags&2u)&&(key.tx!=first.tx||key.ty!=first.ty||key.tz!=first.tz))) {
                error="Native boat-driver CAR_sit requires its original constant pose.";return false;
            }
        }
    }
    return SampleVcsPedEntityPose(model,animation,0,frames,error);
}

bool CPedAnimations::sampleDeathAnimation(const CModelFile& model,
    int32_t animationId,float seconds,std::vector<CModelPoint>& points,std::string& error,
    std::vector<std::array<float,16>>* frames,bool skinGeometry,
    CAnimationTransition* transition,float blendRate,float speed,float presentationSeconds,
    const CDeathGround* ground) {
    lastDeathClipSampled=false;
    if(!std::isfinite(seconds)||!std::isfinite(blendRate)||!std::isfinite(speed)||
        !std::isfinite(presentationSeconds)||presentationSeconds < -1||blendRate<0||speed<=0) {
        error="Invalid native death association.";return false;
    }
    if(animationId<0)animationId=16;
    const float duration=retailAnimationDuration(animationId,0);
    if(duration<=0) {error="Native death association is unavailable.";return false;}
    const float elapsed=std::clamp(std::max(0.0f,seconds)*speed,0.0f,
        std::max(0.0f,duration-.001f));
    // UpdateBlend keeps advancing after UpdateTime stops at the last key.
    const float transitionTime=presentationSeconds>=0?presentationSeconds:std::max(0.0f,seconds);
    if(transition&&transition->initialized) {
        const uint64_t key=(uint64_t(2)<<60)|uint32_t(animationId);
        if(transition->appliedKey!=key||transitionTime+1e-5f<transition->lastSeconds)
            transition->sourceLocal=transition->previousLocal;
        transition->weight=std::clamp(std::max(0.0f,seconds)*blendRate,0.0f,1.0f);
        transition->appliedKey=key;
        transition->lastSeconds=transitionTime;
    }
    const bool supported=(ground&&ground->valid)&&model.hasNativePspSkinPalette()&&
        NativeDeathAnimation(true,animationId)&&animationId!=DrowningAnimationId;
    std::vector<std::array<float,16>> supportFrames;
    auto* sampledFrames=supported&&transition&&!frames?&supportFrames:frames;
    lastDeathClipSampled=sampleRetailAnimationId(model,animationId,elapsed,points,error,0,sampledFrames,
        ePedMotion::Idle,-1,1,skinGeometry||supported,transition,blendRate,-1,transitionTime,true);
    if(lastDeathClipSampled&&supported)
        lastDeathClipSampled=GroundPedPose(model,*ground,points,sampledFrames,transition,error);
    if(!skinGeometry)points.clear();
    return lastDeathClipSampled;
}

bool CPedAnimations::sampleScriptAnimation(const CModelFile& model,
    int32_t animationId,int32_t group,float seconds,float weight,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,bool forceNativePartial) {
    return sampleScriptAnimation(model,animationId,group,seconds,weight,blend,points,error,
        skinGeometry,ePedMotion::Idle,-1,forceNativePartial);
}

bool CPedAnimations::sampleScriptAnimation(const CModelFile& model,
    int32_t animationId,int32_t group,float seconds,float weight,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,
    ePedMotion baseMotion,float basePhase,bool forceNativePartial) {
    blend.boneFrames.clear();
    blend.poseTransition.key=(uint64_t(2)<<60)|(uint64_t(uint32_t(group))<<28)|uint32_t(animationId);
    blend.poseTransition.seconds=blend.presentationTime>=0?blend.presentationTime:seconds;
    blend.poseTransition.blendRate=8;
    if(animationId<0||!std::isfinite(seconds)||!std::isfinite(weight)||weight<0) {
        error="Scripted animation ID, sample time or blend weight is invalid.";return false;
    }
    return sampleRetailAnimationId(model,animationId,seconds,points,error,group,&blend.boneFrames,
        baseMotion,basePhase,std::min(weight,1.0f),skinGeometry,&blend.poseTransition,
        8,-1,blend.presentationTime,false,forceNativePartial,&blend);
}

bool CPedAnimations::layerHitReaction(const CModelFile& model,
    const CBulletReaction& reaction,float clock,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry) {
    if(reaction.knockdown||!reaction.active(clock))return true;
    const uint32_t clip=groups.resolve(0,uint32_t(reaction.animation),animation.clips());
    if(clip==UINT32_MAX||!animation.setActiveClipIndex(clip)||!animation.hasDecodedMotion()) {
        error="The pedestrian hit animation is unavailable.";return false;
    }
    const float elapsed=reaction.time(clock);
    const float end=animation.durationSeconds();
    const float weight=std::clamp(std::min(elapsed,reaction.duration-elapsed)*reaction.blendRate(),0.f,1.f);
    const auto* association=groups.find(0,uint32_t(reaction.animation));
    return LayerPedHit(model,animation,std::min(elapsed,end),end,weight,blend.boneFrames,
        points,error,skinGeometry,association&&(association->flags&0x8000u));
}

void CPedAnimations::setAimPose(const CModelFile& model,
    CAnimationBlendState& state,float delta,float weight,CPedAimPose& aim) const {
    aim.state=&state.weaponAimIk;
    aim.yaw=state.weaponAimYaw;aim.pitch=state.weaponAimPitch;aim.seconds=delta;
    aim.barrel=vcsBarrel;aim.muzzle=vcsMuzzle;
    aim.hasModelTarget=state.hasWeaponModelTarget;aim.modelTarget=state.weaponModelTarget;aim.authoredArmGrip=vcsAuthoredArmGrip;
    aim.arm=weaponUsesArmAim;aim.modelForwardAngle=PedModelForwardAngle(model);
    aim.aiming=state.weaponAiming&&state.weaponAimDirectionValid&&(!state.weaponReloading||reloadUsesAimHold);
    aim.weight=(!state.weaponReloading||reloadUsesAimHold)?weight:0;
}

bool CPedAnimations::sampleCrouchPose(const CModelFile& model,
    int32_t animationId,int32_t group,float seconds,float weight,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry) {
    const std::vector<CModelPoint> noGeometry;
    const auto& sourcePoints=skinGeometry?model.previewPoints():noGeometry;
    const uint32_t pose=groups.resolve(uint32_t(group),uint32_t(animationId),animation.clips());
    const bool stance=animationId==153||animationId==154||animationId==155;
    const uint32_t base=stance?idle:groups.resolve(0,155,secondaryAnimation.clips());
    if(pose==UINT32_MAX||base==UINT32_MAX||!animation.setActiveClipIndex(pose)||
        !secondaryAnimation.setActiveClipIndex(base)||!animation.hasDecodedMotion()||!secondaryAnimation.hasDecodedMotion()) {
        error="Native crouch association has not been decoded.";return false;
    }
    const float end=std::max(0.0f,animation.durationSeconds()-.001f);
    const float baseTime=stance?0:std::max(0.0f,secondaryAnimation.durationSeconds()-.001f);
    std::vector<CModelPoint> bones;
    const float clock=blend.presentationTime>=0?blend.presentationTime:seconds;
    const float delta=std::clamp(clock-blend.lastSampleTime,0.f,.1f);
    blend.lastSampleTime=clock;
    CPedAimPose aim;
    const bool directed=!stance&&animationId!=217&&blend.weaponAiming&&blend.weaponAimDirectionValid;
    if(directed)setAimPose(model,blend,delta,weight,aim);
    if(blend.pedFrame.height>0&&blend.measuredSpeed<=.001f)
        preparePedFootContacts(model,blend,clock,0,aim);
    else blend.footContacts={};
    return SampleModelAnimationRelativeRoot(model,secondaryAnimation,baseTime,
        animation,std::clamp(seconds,0.0f,end),std::clamp(weight,0.0f,1.0f),sourcePoints,
        points,bones,blend.boneFrames,error,!stance,nullptr,directed||aim.contacts?&aim:nullptr);
}

bool CPedAnimations::sampleExternalNamedClip(const CModelFile& model,
    CAnimFile& external,const std::string& clipName,float seconds,bool loop,
    std::vector<CModelPoint>& points,std::string& error,
    std::vector<std::array<float,16>>* frames,bool preserveRootVertical,
    CAnimationTransition* transition,float transitionTime) {
    if(!std::isfinite(seconds)||(transition&&!std::isfinite(transitionTime))) {
        error="External animation sample time is not finite.";return false;
    }
    for(const auto& clip:external.clips()) {
        if(clipKey(clip.name)!=clipKey(clipName))continue;
        if(!external.setActiveClipIndex(clip.index)||!external.hasDecodedMotion())break;
        if(transition) {
            transition->key=(uint64_t(11)<<60)|clip.index;
            transition->seconds=transitionTime;
            transition->blendRate=8.0f;
        }
        const float duration=std::max(0.001f,external.durationSeconds());
        const float elapsed=loop?std::fmod(std::max(0.0f,seconds),duration):
            std::clamp(seconds,0.0f,duration-0.0001f);
        std::vector<CModelPoint> bones;
        return SampleModelAnimationLayered(model,external,elapsed,external,elapsed,
            0.0f,nullptr,0.0f,0.0f,true,model.previewPoints(),points,bones,error,frames,
            transition,preserveRootVertical);
    }
    error="The requested external animation is not decoded: "+clipName;
    return false;
}

bool CPedAnimations::sampleExternalClimbPose(const CModelFile& model,
    CAnimFile& external,const std::string& clipName,float seconds,bool loop,float sampleTime,
    CAnimationBlendState& blend,std::vector<CModelPoint>& points,std::string& error) {
    if(!std::isfinite(seconds)||!std::isfinite(sampleTime)) {
        error="Climb animation time must be finite.";return false;
    }
    for(const auto& clip:external.clips()) {
        if(clipKey(clip.name)!=clipKey(clipName))continue;
        if(!external.setActiveClipIndex(clip.index)||!external.hasDecodedMotion())break;
        const float duration=std::max(.001f,external.durationSeconds());
        const float time=loop?std::fmod(std::max(0.0f,seconds),duration):
            std::clamp(seconds,0.0f,duration-.0001f);
        blend.poseTransition.key=(uint64_t(10)<<60)|clip.index;
        blend.poseTransition.seconds=sampleTime;
        blend.poseTransition.blendRate=8.0f;
        std::vector<CModelPoint> bones;
        return SampleModelAnimationLayered(model,external,time,external,time,0,
            nullptr,0,0,true,model.previewPoints(),points,bones,error,&blend.boneFrames,
            &blend.poseTransition,false);
    }
    error="The requested climb animation is not decoded: "+clipName;return false;
}

void CPedAnimations::crouchWeaponLayer(const CModelFile& model,
    CAnimationBlendState& state,float sampleTime,CAnimationPoseLayer& upper,
    CPedAimPose& aim) {
    upper={};upper.weight=0;upper.partial=true;upper.upperBodyOnly=true;
    const float delta=std::clamp(sampleTime-state.lastSampleTime,0.0f,0.1f);
    state.lastSampleTime=sampleTime;
    bool action=state.upperActive&&upperAction!=UINT32_MAX;
    if(action) {
        upper.seconds=state.weaponAnimationTime>=0?state.weaponAnimationTime:
            std::max(0.0f,sampleTime-state.upperStartedAt);
        if(!state.weaponReloading&&state.weaponAnimationTime<0)upper.seconds+=firePoseStart;
        const float end=state.weaponReloading?reloadDuration:firePoseEnd;
        if(state.weaponReloading&&reloadUsesAimHold) upper.seconds=aimPoseTime;
        else if(end<=0||upper.seconds>=end) {state.upperActive=false;action=false;}
    }
    const bool aiming=state.weaponAiming&&aimAction!=UINT32_MAX;
    const bool requested=aiming||action;
    if(requested&&!state.weaponAimWasActive&&state.weaponAimBlend==0)state.weaponAimTime=0;
    state.weaponAimWasActive=requested;
    state.weaponAimBlend=std::clamp(state.weaponAimBlend+(requested?8.0f:-8.0f)*delta,0.0f,1.0f);
    if(aiming)state.weaponAimTime=std::min(aimPoseTime,state.weaponAimTime+delta);
    const uint32_t selected=action?upperAction:aimAction;
    if(state.weaponAimBlend>0&&selected!=UINT32_MAX&&upperAnimation.setActiveClipIndex(selected)&&upperAnimation.hasDecodedMotion()) {
        upper.animation=&upperAnimation;
        if(!action)upper.seconds=std::min(state.weaponAimTime,aimPoseTime);
        upper.weight=state.weaponAimBlend;
    }
    setAimPose(model,state,delta,state.weaponAimBlend,aim);
}

static void applyRageWeapon(CAnimationPoseLayer& layer,const VcsRageIV::WeaponPose& pose,
    bool reload,bool crouch,float aimHold,float fireStart,float fireEnd) {
    if(!layer.animation||layer.weight<=0)return;
    const auto* clip=pose.action(reload,crouch);
    if(!clip)return;
    const float duration=std::max(.001f,layer.animation->durationSeconds());
    const float end=reload||pose.knife||fireEnd<=0?duration:fireEnd;
    const float time=std::clamp(layer.seconds,0.f,end);
    // Preserve the native shot loop and reload timer. The donor supplies only joint rotations.
    layer.running=clip;
    if(pose.rifle) {
        layer.upperBodyOnly=true;
        layer.partial=true;
    }
    if(!reload&&pose.rifle) {
        layer.runningSeconds=std::min(clip->duration,pose.rifleSeconds(time,aimHold,fireStart,end));
    } else layer.runningSeconds=clip->duration*time/end;
}

bool CPedAnimations::samplePlayerCrouch(const CModelFile& model,CAnimFile& basicCrouch,
    const CExtendedMovement& stance,bool advanced,float clock,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry) {
    return samplePlayerCrouch(model,basicCrouch,stance,advanced,clock,blend,points,error,skinGeometry,{});
}

bool CPedAnimations::samplePlayerCrouch(const CModelFile& model,CAnimFile& basicCrouch,
    const CExtendedMovement& stance,bool advanced,float clock,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,
    const VcsRageIV::WeaponPose& weaponPose) {
    const bool backward=stance.crouchMotionDirection<0;
    if(!advanced)return sampleExternalCrouchPose(model,basicCrouch,backward?"GunCrouchBwd":"GunCrouchFwd",
        stance.crouchAnimationTime,stance.crouchStanceBlend,stance.crouchMoveBlend,points,error,
        &blend.boneFrames,&blend,clock);
    if(!std::isfinite(clock)||!std::isfinite(stance.crouchStanceBlend)||
        !std::isfinite(stance.crouchMoveBlend)||!std::isfinite(stance.crouchTravelDistance))return false;
    uint32_t crouch=groups.resolve(0,155,animation.clips());
    if(crouch==UINT32_MAX)crouch=groups.resolve(0,154,animation.clips());
    if(crouch==UINT32_MAX)crouch=groups.resolve(0,153,animation.clips());
    if(crouch==UINT32_MAX||!animation.setActiveClipIndex(crouch)||!animation.hasDecodedMotion()) {
        error="The player's native crouch animation could not be loaded.";return false;
    }
    const float stanceWeight=std::clamp(stance.crouchStanceBlend,0.0f,1.0f);
    const float time=stanceWeight*animation.durationSeconds();
    std::vector<CAnimationPoseLayer> layers{{&animation,time,1,false,&animation.tracks()}};
    std::vector<CAnimTrack> steps;
    const float weight=stanceWeight*std::clamp(stance.crouchMoveBlend,0.0f,1.0f);
    const auto* hold=weaponPose.crouchIdle();
    if(hold&&stanceWeight>0) {
        // GunCrouchBwd contains a rolling root rotation. Reverse the stable
        // forward cycle through signed displacement instead.
        const auto* step=weaponPose.find("guncrouchfwd");
        // The donor walk has a different pelvis height and torso basis from the
        // crouch. Transfer only alternating limb motion around the held stance.
        const float stancePose=VcsMovement::ease(stanceWeight);
        layers.front().weight=1.f-stancePose;
        CAnimationPoseLayer base{&animation,time,stancePose,false,&animation.tracks()};
        base.running=hold;
        base.runningSeconds=weaponPose.rifle?0.f:std::fmod(std::max(clock,0.f),hold->duration);
        layers.push_back(base);
        if(step&&weight>.001f) {
            const auto* rootTrack=step->track(0);
            float cycle=1.35f;
            if(rootTrack&&rootTrack->keys.size()>1) {
                const auto& start=rootTrack->keys.front();
                const auto& end=rootTrack->keys.back();
                cycle=std::clamp(.5f*std::hypot(end.tx-start.tx,end.ty-start.ty),.95f,1.6f);
            }
            const float turns=stance.crouchTravelDistance/cycle;
            const float phase=turns-std::floor(turns);
            NativeCrouchSteps(hold->tracks,base.runningSeconds,step->tracks,phase,step->duration,steps);
            if(!steps.empty()) {
                const float strideWeight=VcsMovement::ease(weight)*.5f;
                layers.push_back({&animation,0,strideWeight,true,&steps,false,false,true});
            }
        }
    } else if(weight>0&&walkStride>0) {
        const uint32_t authored=nativeCrouchWalk[backward?1:0];
        const uint32_t gait=authored!=UINT32_MAX?authored:walk;
        auto tracks=locomotionTracks.find(gait);
        if(tracks==locomotionTracks.end()&&gait<secondaryAnimation.clips().size()&&
            secondaryAnimation.setActiveClipIndex(gait)&&secondaryAnimation.hasDecodedMotion())
            tracks=locomotionTracks.emplace(gait,secondaryAnimation.tracks()).first;
        if(tracks!=locomotionTracks.end()) {
            const float stride=authored!=UINT32_MAX?walkStride:walkStride*NativeCrouchStrideScale(groups.vcsLayout);
            float phase=std::fmod(std::max(0.0f,stance.crouchTravelDistance)/stride,1.0f);
            const float duration=animation.clips()[gait].duration;
            if(authored!=UINT32_MAX) {
                layers.front().weight=1-weight;
                layers.push_back({&secondaryAnimation,phase*duration,weight,false,&tracks->second});
            } else {
                if(backward&&phase>0)phase=1-phase;
                phase=NativeCrouchStepPhase(groups.vcsLayout,phase);
                NativeCrouchSteps(animation.tracks(),time,tracks->second,phase,duration,steps);
                if(!steps.empty())layers.push_back({&animation,0,weight,true,&steps,false,false,true});
            }
        }
    }
    CAnimationPoseLayer upper;
    CPedAimPose aim;
    crouchWeaponLayer(model,blend,clock,upper,aim);
    applyRageWeapon(upper,weaponPose,blend.weaponReloading,true,aimPoseTime,firePoseStart,firePoseEnd);
    if(upper.animation&&upper.weight>0)layers.push_back(upper);
    else if(hold&&weaponPose.rifle&&stanceWeight>0&&weight>0) {
        CAnimationPoseLayer grip{&animation,time,stanceWeight,true,&animation.tracks()};
        grip.upperBodyOnly=true;
        grip.running=weaponPose.action(false,true);
        if(grip.running)layers.push_back(grip);
    }
    blend.poseTransition.key=(uint64_t(15)<<60)|crouch;
    blend.poseTransition.seconds=clock;blend.poseTransition.blendRate=8;
    if(hold) {
        const unsigned stride=weight<=.01f?0u:backward?2u:1u;
        blend.poseTransition.key|=VcsMovement::poseKey(stride,weaponPose.rifle?1u:0u,
            upper.weight>0,blend.weaponReloading);
        blend.poseTransition.blendRate=5.5f;
    }
    aim.transition=&blend.poseTransition;
    std::vector<CModelPoint> bones;
    const std::vector<uint16_t> rootFlags(layers.size(),0xc0u);
    if(!SampleNativeWeaponAssociations(model,layers,aim,model.previewPoints(),points,
        bones,error,&blend.boneFrames,&rootFlags))return false;
    if(!GroundRetargetedLegs(model,points,&blend.boneFrames,error,hold!=nullptr))return false;
    if(!skinGeometry)points.clear();
    return true;
}

bool CPedAnimations::sampleExternalCrouchPose(const CModelFile& model,
    CAnimFile& external,const std::string& clipName,float seconds,float stanceWeight,
    float moveWeight,std::vector<CModelPoint>& points,std::string& error,
    std::vector<std::array<float,16>>* frames) {
    return sampleExternalCrouchPose(model,external,clipName,seconds,stanceWeight,moveWeight,
        points,error,frames,nullptr,0.0f);
}

bool CPedAnimations::sampleExternalCrouchPose(const CModelFile& model,
    CAnimFile& external,const std::string& clipName,float seconds,float stanceWeight,
    float moveWeight,std::vector<CModelPoint>& points,std::string& error,
    std::vector<std::array<float,16>>* frames,CAnimationBlendState* weaponState,float sampleTime) {
    if(!std::isfinite(seconds)||!std::isfinite(stanceWeight)||!std::isfinite(moveWeight)) {
        error="External crouch sample has a non-finite time or blend weight.";return false;
    }
    stanceWeight=std::clamp(stanceWeight,0.0f,1.0f);
    moveWeight=std::clamp(moveWeight,0.0f,1.0f);
    CAnimationPoseLayer layer;
    layer.weight=0;
    CPedAimPose aim;
    if(weaponState&&std::isfinite(sampleTime))crouchWeaponLayer(model,*weaponState,sampleTime,layer,aim);
    const auto* upper=layer.animation;
    const float upperTime=layer.seconds,upperWeight=layer.weight;
    const auto grounded=[&](bool sampled) {
        return sampled&&PlantRetargetedCrouchFeet(model,points,frames,error);
    };
    const auto stance=std::find_if(external.clips().begin(),external.clips().end(),
        [](const auto& clip){return clipKey(clip.name)==clipKey("WEAPON_crouch");});
    if(stance==external.clips().end()||!external.setActiveClipIndex(stance->index)||
        !external.hasDecodedMotion()) {
        error="External crouch stance clip is unavailable.";return false;
    }
    if(stanceWeight<1.0f) {
        if(!animation.setActiveClipIndex(idle)||!animation.hasDecodedMotion()) {
            error="Native standing association is unavailable for crouch transition.";return false;
        }
        return grounded(SampleRetargetedCrouchTransitionAim(model,animation,external,0,
            stanceWeight,model.previewPoints(),points,error,frames,upper,upperTime,upperWeight,
            weaponState?&aim:nullptr));
    }
    CAnimFile stanceAnimation=external;
    if(moveWeight<=0||clipKey(clipName)==clipKey("WEAPON_crouch")) {
        std::vector<CModelPoint> bones;
        return grounded(SampleModelAnimationLayeredAim(model,stanceAnimation,0,stanceAnimation,0,0,
            upper,upperTime,upperWeight,true,model.previewPoints(),points,bones,error,frames,nullptr,true,
            weaponState?&aim:nullptr));
    }
    const auto movement=std::find_if(external.clips().begin(),external.clips().end(),
        [&](const auto& clip){return clipKey(clip.name)==clipKey(clipName);});
    if(movement==external.clips().end()||!external.setActiveClipIndex(movement->index)||
        !external.hasDecodedMotion()) {
        error="External crouch movement clip is unavailable: "+clipName;return false;
    }
    const float duration=std::max(.001f,external.durationSeconds());
    const float elapsed=std::fmod(std::max(0.0f,seconds),duration);
    std::vector<CModelPoint> bones;
    return grounded(SampleModelAnimationLayeredAim(model,stanceAnimation,0,external,elapsed,
        moveWeight,upper,upperTime,upperWeight,true,model.previewPoints(),points,bones,error,frames,nullptr,true,
        weaponState?&aim:nullptr));
}

float CPedAnimations::selectedWeaponClipDuration() const {
    return upperAnimation.hasDecodedMotion()?upperAnimation.durationSeconds():0.0f;
}

bool CPedAnimations::sampleExternalClip(const CModelFile& model,
    CAnimFile& external,float seconds,std::vector<CModelPoint>& points,std::string& error) {
    if(external.clips().empty()) {error="The external mocap bank has no animation clips.";return false;}
    bool selected=false;
    for(const auto& clip:external.clips()) {
        const std::string key=clipKey(clip.name);
        if(key!="csplr"&&key!="player"&&key!="csplayer"&&key!="plr")continue;
        if(external.setActiveClipIndex(clip.index)&&external.hasDecodedMotion()) {
            selected=true;break;
        }
    }
    if(!selected) {
        for(const auto& clip:external.clips())
            if(external.setActiveClipIndex(clip.index)&&external.hasDecodedMotion()) {selected=true;break;}
        if(!selected) {error="The external mocap has no decoded motion tracks.";return false;}
    }
    const float duration=std::max(0.001f,external.durationSeconds());
    const float time=std::clamp(seconds,0.0f,duration-0.001f);
    std::vector<CModelPoint> bones;
    return SampleGameModelAnimation(model,external,time,true,model.previewPoints(),points,bones,error);
}

float CPedAnimations::vehicleActionDuration(const std::string& action,bool low,bool rightHandSide,bool requireNative) const {
    CVehicleAnimationOptions options;options.low=low;options.rightHandSide=rightHandSide;
    return vehicleActionDuration(action,options,requireNative);
}
float CPedAnimations::vehicleActionDuration(const std::string& action,
    const CVehicleAnimationOptions& options,bool requireNative) const {
    if(action=="close_inside"&&options.variant==eVehicleEntryVariant::PassengerSideDriver) {
        auto ordinary=options;ordinary.variant=eVehicleEntryVariant::Normal;
        return (options.doorMissing?0:vehicleActionDuration(action,ordinary,requireNative))+
            vehicleActionDuration("shuffle",ordinary,requireNative);
    }
    const uint32_t id=vehicleAssociation(action,options,groups);
    const auto index=groups.resolve(vehicleAssociationGroup(action,options),id,animation.clips());
    for(const auto& clip:animation.clips())if(clip.index==index&&std::isfinite(clip.duration)&&
        clip.duration>(action=="sit"?.001f:.05f)&&clip.duration<10)return clip.duration;
    // No invented animation length: an absent retail association is unavailable.
    return 0.0f;
}
CVehicleAnimationOptions CPedAnimations::vehicleAnimationOptions(
    const CVehicleDefinition& definition,const revcs_vcs_jetski_pose::Sample* jetSkiPose,
    std::string* liveVehicleError) const {
    CVehicleAnimationOptions options;
    options.low=definition.lowVehicle();options.boat=definition.domain==eVehicleDomain::Water;
    options.twoWheels=definition.twoWheels();
    options.vcsHelicopter=VcsHelicopter(definition);
    options.vcsHovercraft=definition.vcsHovercraft();
    options.vcsJetSki=definition.vcsJetSki();
    options.vcsOrdinaryBoat=VcsOrdinaryBoat(definition);
    if(options.vcsOrdinaryBoat)options.boat=(definition.modelFlags&0x400u)==0;
    options.jetSkiPose=jetSkiPose;options.liveVehicleError=liveVehicleError;
    if(options.vcsJetSki)options.animationGroup=int32_t(VcsJetSkiAnimationGroup);
    options.jumpIn=options.vcsHovercraft&&(definition.modelFlags&0x4000u)!=0&&
        (definition.modelFlags&0x200u)==0;
    options.quad=definition.nativeType==9;
    options.van=definition.vanVehicle();
    options.bus=definition.busVehicle();
    if(options.twoWheels||options.quad) {
        options.animationGroup=-1;
        const auto found=vehicleAnimationGroups.find(definition.modelId);
        if(found!=vehicleAnimationGroups.end())options.animationGroup=int32_t(found->second);
        else {
            const std::string bank=options.quad?"quad":definition.bicycle()?"bmx":"bikes";
            for(const auto& entry:groups.groups)if(entry.second.bank==bank) {
                options.animationGroup=int32_t(entry.first);break;
            }
        }
    }
    return options;
}
void CPedAnimations::alignMotorcycleDriver(CVehicleDefinition& definition,
    const CModelFile& vehicle,const CModelFile& rider) {
    definition.motorcycleDriverSeatAdvance=0;
    if(!definition.motorcycle()||!definition.hasNativeDummies)return;
    auto options=vehicleAnimationOptions(definition);
    options.skinGeometry=false;options.seatRelative=true;
    const auto previous=animation.activeClipIndex();
    std::vector<CModelPoint> unused;
    std::vector<std::array<float,16>> frames;
    std::string error;
    const bool sampled=sampleVehicleAction(rider,"sit",0,options,unused,error,nullptr,&frames);
    animation.setActiveClipIndex(previous);
    if(!sampled||frames.size()!=rider.armatureBones().size())return;

    // Locate the palms of the neutral ride clip along the hand-to-finger bones.
    const auto seat=definition.seatPosition();
    const float angle=(90-PedModelForwardAngle(rider))*.01745329252f;
    const float cosine=std::cos(angle),sine=std::sin(angle);
    std::array<std::array<float,3>,2> palms{};
    unsigned mask=0;
    for(size_t i=0;i<frames.size();++i) {
        const auto id=rider.armatureBones()[i].boneId;
        if(id!=24&&id!=25&&id!=34&&id!=35)continue;
        const size_t side=id>=30?1:0;
        const bool finger=id%10==5;
        const float weight=finger?.65f:.35f;
        auto& palm=palms[side];
        palm[0]+=weight*(frames[i][12]*cosine-frames[i][13]*sine+seat[0]);
        palm[1]+=weight*(frames[i][12]*sine+frames[i][13]*cosine+seat[1]);
        palm[2]+=weight*(frames[i][14]+seat[2]);
        mask|=1u<<(side*2+finger);
    }
    if(mask!=15)return;
    // The outer ring at palm height is the grip. A scooter mirror can extend
    // beyond it, so using the whole handlebar mesh bounds picks the wrong part.
    const auto& points=vehicle.previewPoints();
    std::array<std::vector<std::array<float,3>>,2> ends;
    std::array<float,2> widths{};
    const auto& triangles=vehicle.previewTriangles();
    const bool separateBars=std::any_of(triangles.begin(),triangles.end(),[](const auto& triangle) {
        return !triangle.damagedPart&&triangle.vehiclePart=="handlebars";
    });
    for(const auto& triangle:triangles) {
        if(triangle.damagedPart)continue;
        if(separateBars?triangle.vehiclePart!="handlebars":
            triangle.vehiclePart!="chassis_hi"&&triangle.vehiclePart!="object")continue;
        for(const auto vertex:{triangle.a,triangle.b,triangle.c}) {
            if(vertex>=points.size())continue;
            const auto& p=points[vertex];
            const auto q=VehicleInversePoint(definition.previewRoot,{p.x,p.y,p.z});
            const size_t side=q[0]<0?1:0;
            const auto& palm=palms[side];
            if(std::fabs(q[0]-palm[0])>.16f||std::fabs(q[2]-palm[2])>.13f||
                std::fabs(q[1]-palm[1])>.4f)continue;
            ends[side].push_back(q);
            widths[side]=std::max(widths[side],std::fabs(q[0]));
        }
    }
    std::array<float,2> grips{};
    for(size_t side=0;side<2;++side) {
        if(ends[side].empty())return;
        const float outer=widths[side]-.03f;
        float back=std::numeric_limits<float>::max();
        for(const auto& p:ends[side])if(std::fabs(p[0])>=outer)back=std::min(back,p[1]);
        float front=back;
        // Some one-piece clumps include a brake lever in front of the grip.
        // Keep the cap of the grip, roughly one grip diameter from its back edge.
        for(const auto& p:ends[side])if(std::fabs(p[0])>=outer&&p[1]<=back+.06f)
            front=std::max(front,p[1]);
        grips[side]=.5f*(front+back);
    }
    if(std::fabs(grips[0]-grips[1])>.06f||std::fabs(widths[0]-widths[1])>.06f)return;
    const float advance=.5f*(grips[0]-palms[0][1]+grips[1]-palms[1][1]);
    if(std::isfinite(advance))definition.motorcycleDriverSeatAdvance=advance;
}
void CPedAnimations::configureVehicleAnimations(CVehicleDefinition& definition) {
    configureVehicleAnimations(definition,nullptr);
}
void CPedAnimations::configureVehicleAnimations(CVehicleDefinition& definition,const CModelFile* pedestrian) {
    using Variant=eVehicleEntryVariant;
    const auto options=vehicleAnimationOptions(definition);
    if(pedestrian&&definition.nativeType==0) {
        const float yaw=(90.f-PedModelForwardAngle(*pedestrian))*.01745329251994329577f;
        const auto previous=animation.activeClipIndex();
        for(size_t slot=0;slot<definition.carjackLandingOffsets.size();++slot) {
            if(slot==2)continue;
            auto selected=options;
            selected.variant=slot==2?Variant::QuickJack:Variant::Normal;
            selected.rightHandSide=slot==1;
            selected.rootMotion=true;
            selected.skinGeometry=false;
            std::vector<CModelPoint> unused;
            CVehicleRootMotion attacker,victim;
            std::string error;
            if(!sampleVehicleAction(*pedestrian,"hijack",0,selected,unused,error,&attacker)||
                !sampleVehicleAction(*pedestrian,"jacked",1,selected,unused,error,&victim))continue;
            const float x=victim.end.x-attacker.start.x,y=victim.end.y-attacker.start.y;
            definition.carjackLandingOffsets[slot]={std::cos(yaw)*x-std::sin(yaw)*y,
                std::sin(yaw)*x+std::cos(yaw)*y};
        }
        animation.setActiveClipIndex(previous);
    }
    definition.carjackVictimHitSeconds=definition.motorcycle()?
        vehicleActionDuration("bike_victim_hit",options,true):0;
    const bool rider=options.twoWheels||options.quad;
    if(options.vcsOrdinaryBoat) {
        // 301C7C/302430 finish type1 transitions directly; 30AAC8 selects the real seated pose.
        definition.entrySeconds=definition.rightEntrySeconds=0;
        definition.exitSeconds=definition.rightExitSeconds=definition.rearExitSeconds=0;
        definition.jackSeconds=definition.frontEntrySeconds=definition.shuffleSeconds=0;
        definition.pickupSeconds={};definition.pullupSeconds={};definition.crawlExitSeconds={};
        definition.movingExitSeconds={};definition.movingExitAssociations={-1,-1};
        definition.movingExitGroups={-1,-1};
        definition.transitionTiming.seconds.fill(0);
        for(auto& timing:definition.sideTransitionTiming)timing.seconds.fill(0);
        definition.retailTransitions=VcsBoatEntryAvailable(definition)&&
            vehicleActionDuration("sit",options,true)>0&&retailAnimationDuration(6,0)>0;
        return;
    }
    definition.entrySeconds=vehicleActionDuration("enter",options,true);
    definition.exitSeconds=vehicleActionDuration("exit",options,true);
    definition.jackSeconds=vehicleActionDuration("hijack",options,true);
    auto right=options;right.rightHandSide=true;
    definition.rightEntrySeconds=vehicleActionDuration("enter",right,true);
    definition.rightExitSeconds=vehicleActionDuration("exit",right,true);
    auto rear=options;rear.rearExit=true;
    definition.rearExitSeconds=rider?vehicleActionDuration("exit",rear,true):0;
    auto special=options;special.variant=Variant::BikeFront;
    definition.frontEntrySeconds=options.twoWheels?vehicleActionDuration("enter",special,true):0;
    definition.shuffleSeconds=rider||options.vcsJetSki?0:vehicleActionDuration("shuffle",options,true);
    definition.vcsJetSkiHighAlignSeconds={};definition.vcsJetSkiWetExitSeconds={};
    for(unsigned side=0;side<2;++side) {
        special=options;special.rightHandSide=side!=0;
        special.variant=Variant::BikePickup;
        definition.pickupSeconds[side]=options.twoWheels?vehicleActionDuration("open",special,true):0;
        special.variant=Variant::BikePullup;
        definition.pullupSeconds[side]=options.twoWheels?vehicleActionDuration("open",special,true):0;
        special.variant=Variant::CrawlOut;
        definition.crawlExitSeconds[side]=options.twoWheels?0:vehicleActionDuration("exit",special,true);
        special.variant=Variant::MovingExit;
        definition.movingExitSeconds[side]=vehicleActionDuration("exit",special,true);
        definition.movingExitAssociations[side]=int32_t(vehicleAssociation("exit",special,groups));
        definition.movingExitGroups[side]=int32_t(vehicleAssociationGroup("exit",special));
    }
    definition.transitionTiming={};
    definition.sideTransitionTiming={};
    for(unsigned side=0;side<2;++side) {
        auto sided=options;sided.rightHandSide=side!=0;
        definition.sideTransitionTiming[side].seconds[unsigned(eVehiclePhase::PullOut)]=
            vehicleActionDuration("hijack",sided,true);
    }
    const bool vcsHelicopter=(definition.domain==eVehicleDomain::Air)&&definition.nativeType==4;
    const bool roadVehicle=definition.domain==eVehicleDomain::Road&&
        (definition.nativeType==0||rider);
    definition.retailTransitions=(roadVehicle||vcsHelicopter||options.vcsHovercraft||options.vcsJetSki)&&
        definition.entrySeconds>0&&definition.exitSeconds>0&&
        vehicleActionDuration("sit",options,true)>0;
    if(definition.retailTransitions&&!rider) {
        for(unsigned side=0;side<2;++side) {
            auto sided=options;sided.rightHandSide=side!=0;
            for(const auto phase:{eVehiclePhase::Align,eVehiclePhase::Open,
                eVehiclePhase::CloseInside,eVehiclePhase::CloseOutside}) {
                if((vcsHelicopter||options.vcsHovercraft)&&phase==eVehiclePhase::Align)continue;
                if(options.vcsJetSki&&phase!=eVehiclePhase::Align)continue;
                if(options.bus&&(phase==eVehiclePhase::CloseInside||phase==eVehiclePhase::CloseOutside))continue;
                definition.sideTransitionTiming[side].seconds[unsigned(phase)]=
                    vehicleActionDuration(VehiclePhaseAction(phase),sided,true);
            }
        }
        definition.transitionTiming=definition.sideTransitionTiming[0];
    }
    definition.vcsJetSkiAnimations={};
    if(options.vcsJetSki) {
        auto& metadata=definition.vcsJetSkiAnimations;
        metadata.available=true;
        for(size_t item=0;item<revcs_vcs_jetski_pose::Ids.size();++item) {
            const int32_t id=revcs_vcs_jetski_pose::Ids[item];
            uint16_t flags=0;
            const float duration=retailAnimationDuration(id,VcsJetSkiAnimationGroup);
            if(!retailAnimationAssociationFlags(id,VcsJetSkiAnimationGroup,flags)||
                !std::isfinite(duration)||duration<=0||duration>600)metadata.available=false;
            metadata.clips[item]={duration,flags};
        }
        definition.retailTransitions=definition.retailTransitions&&metadata.available&&definition.hasNativeDummies&&
            definition.hasVcsJetSkiEntryRoots&&definition.collision&&
            definition.rightEntrySeconds>0&&definition.rightExitSeconds>0;
        for(unsigned side=0;side<2;++side) {
            auto selected=options;selected.rightHandSide=side!=0;selected.highAlign=true;
            definition.vcsJetSkiHighAlignSeconds[side]=vehicleActionDuration("align",selected,true);
            selected.highAlign=false;selected.strongWaterContact=true;
            definition.vcsJetSkiWetExitSeconds[side]=vehicleActionDuration("exit",selected,true);
            definition.retailTransitions=definition.retailTransitions&&
                definition.sideTransitionTiming[side].seconds[unsigned(eVehiclePhase::Align)]>0&&
                definition.vcsJetSkiHighAlignSeconds[side]>0&&definition.vcsJetSkiWetExitSeconds[side]>0;
        }
    }
}
bool CPedAnimations::sampleVehicleAction(const CModelFile& model,
    const std::string& action,float fraction,std::vector<CModelPoint>& points,std::string& error) {
    return sampleVehicleAction(model,action,fraction,{},points,error);
}
bool CPedAnimations::sampleVehicleAction(const CModelFile& model,
    const std::string& action,float fraction,const CVehicleAnimationOptions& options,
    std::vector<CModelPoint>& points,std::string& error,CVehicleRootMotion* root,
    std::vector<std::array<float,16>>* frames) {
    if(frames)frames->clear();
    if(action=="close_inside"&&options.variant==eVehicleEntryVariant::PassengerSideDriver) {
        auto ordinary=options;ordinary.variant=eVehicleEntryVariant::Normal;
        const float shuffle=vehicleActionDuration("shuffle",ordinary,true);
        const float close=options.doorMissing?0:vehicleActionDuration("close_inside",ordinary,true);
        const auto sample=SampleVehicleCloseClip(fraction,close,shuffle);
        return sampleVehicleAction(model,sample.shuffle?"shuffle":"close_inside",sample.fraction,
            ordinary,points,error,root,frames);
    }
    const bool seated=action=="sit";
    const bool helicopterBailout=options.vcsHelicopter&&action=="exit"&&
        options.variant==eVehicleEntryVariant::MovingExit;
    const bool rootMotion=options.rootMotion||helicopterBailout;
    auto* transition=helicopterBailout?nullptr:options.transition;
    const uint32_t id=vehicleAssociation(action,options,groups);
    const uint32_t group=vehicleAssociationGroup(action,options);
    const auto* association=groups.find(group,id);
    uint32_t selected=groups.resolve(group,id,animation.clips());
    if(groups.groups.empty()&&!options.twoWheels&&!options.quad&&!options.vcsJetSki&&!helicopterBailout) {
        const std::string name=seated?(options.boat?"drive_boat":options.low?"car_lsit":"car_sit"):
            action=="enter"?(options.low?"car_getinl_rhs":"car_getin_rhs"):
            action=="exit"?(options.low?"car_getoutl_rhs":"car_getout_rhs"):
            action=="align"?"car_align_rhs":action=="open"?"car_open_rhs":
            action=="close_inside"?(options.low?"car_closedoorl_rhs":"car_closedoor_rhs"):
            action=="close_outside"?"car_close_rhs":action=="hijack"?(options.low?"car_pulloutl_rhs":"car_pullout_rhs"):
            action=="jacked"?(options.low?"car_ljackedrhs":"car_jackedrhs"):"";
        for(const auto& clip:animation.clips())if(clipMatches(clip.name,name)) {selected=clip.index;break;}
    }
    if(selected==UINT32_MAX||!animation.setActiveClipIndex(selected)||!animation.hasDecodedMotion()) {
        error="Retail vehicle association is missing: "+action;return false;
    }
    if(transition) {
        // Left and right associations can share the same hierarchy but have different mirror flags.
        transition->key=(uint64_t(3)<<60)|(uint64_t(group)<<40)|(uint64_t(id&0xffffu)<<24)|selected;
        transition->seconds=options.elapsedSeconds;
        transition->blendRate=8;
    }
    const float endTime=helicopterBailout?animation.durationSeconds():
        std::max(0.0f,animation.durationSeconds()-.001f);
    const float time=seated?0:std::clamp(fraction,0.0f,1.0f)*endTime;
    const std::vector<CModelPoint> noGeometry;
    const auto& sourcePoints=options.skinGeometry?model.previewPoints():noGeometry;
    std::vector<CModelPoint> bones;
    bool sampled=false;
    bool riderLeaning=false;
    if(seated&&options.vcsJetSki&&!options.passenger) {
        const auto fail=[&](const std::string& reason) {
            error="Native VCS JetSki driving pose: "+reason;
            if(options.liveVehicleError)*options.liveVehicleError=error;
            return false;
        };
        const auto* pose=options.jetSkiPose;
        if(!pose||!pose->available||pose->count==0||pose->count>pose->layers.size())
            return fail("the current physical association sample is unavailable.");
        std::vector<CAnimationPoseLayer> layers;
        layers.reserve(pose->count);
        for(size_t item=0;item<pose->count;++item) {
            const auto& layer=pose->layers[item];
            const uint32_t clip=groups.resolve(VcsJetSkiAnimationGroup,
                uint32_t(layer.animation),animation.clips());
            const auto* native=groups.find(VcsJetSkiAnimationGroup,uint32_t(layer.animation));
            if(!native||clip>=animation.clips().size()||!std::isfinite(layer.time)||
                !std::isfinite(layer.weight)||layer.time<0||layer.weight<0||layer.weight>1)
                return fail("an original association or its finite sample is unavailable.");
            auto tracks=locomotionTracks.find(clip);
            if(tracks==locomotionTracks.end()) {
                if(!secondaryAnimation.setActiveClipIndex(clip)||!secondaryAnimation.hasDecodedMotion())
                    return fail("an original driving clip has no decoded tracks.");
                tracks=locomotionTracks.emplace(clip,secondaryAnimation.tracks()).first;
            }
            layers.push_back({&animation,layer.time,layer.weight,(native->flags&0x10u)!=0,
                &tracks->second,(native->flags&0x8000u)!=0});
        }
        sampled=SampleAnimationAssociations(model,layers,!rootMotion,
            sourcePoints,points,bones,error,frames);
        if(!sampled)return fail(error);
    }
    // # The drive-by clips animate the upper body over the normal seat pose.
    if(seated&&options.driveBySide&&!options.boat&&!options.vcsJetSki) {
        const bool bike=options.twoWheels||options.quad;
        const uint32_t drive=bike?id-(options.passenger?17u:0u)+14u:
            options.low?107u:105u;
        const uint32_t aim=groups.resolve(group,drive+(options.driveBySide>0?1u:0u),secondaryAnimation.clips());
        if(aim!=UINT32_MAX&&secondaryAnimation.setActiveClipIndex(aim)&&secondaryAnimation.hasDecodedMotion()) {
            if(transition)transition->key^=uint64_t(aim)<<12;
            const float aimTime=secondaryAnimation.durationSeconds();
            sampled=SampleModelAnimationLayered(model,animation,0,secondaryAnimation,aimTime,
                1.f,nullptr,0,0,true,sourcePoints,points,bones,error,frames,transition);
        }
    }
    if(!sampled&&seated&&!options.passenger&&options.twoWheels&&!options.vcsJetSki) {
        const auto riderClip=[&](CAnimFile& file,uint32_t offset) {
            const uint32_t clip=groups.resolve(group,id+offset,file.clips());
            return clip!=UINT32_MAX&&file.setActiveClipIndex(clip)&&file.hasDecodedMotion();
        };
        if(transition)transition->blendRate=options.riderStill?2.f:4.f;
        if(options.riderStill||options.reversing) {
            const uint32_t offset=options.riderStill?1u:6u;
            if(riderClip(secondaryAnimation,offset)) {
                if(transition)transition->key|=uint64_t(offset)<<52;
                const float duration=std::max(.001f,secondaryAnimation.durationSeconds());
                const float phase=options.riderStill?0.f:
                    std::fmod(std::max(0.f,options.elapsedSeconds),duration);
                sampled=SampleModelAnimationLayered(model,animation,0,secondaryAnimation,phase,
                    1.f,nullptr,0,0,true,sourcePoints,points,bones,error,frames,transition);
            }
        } else {
            const bool motorcycle=motorcycleBank(animationGroupBank(options.animationGroup));
            const float turn=std::clamp(std::fabs(options.steering),0.f,1.f);
            float lean=std::clamp(std::fabs(options.riderLean),0.f,1.f);
            const bool turning=turn>.01f&&riderClip(secondaryAnimation,options.steering>0?2u:3u);
            // # Vic eases off leaning forwards or back as the turn gets tighter.
            if(motorcycle&&turning)lean*=std::clamp((.56f-turn)/(.56f-.30f),0.f,1.f);
            const bool leaning=lean>.01f&&riderClip(upperAnimation,options.riderLean>0?5u:4u);
            if(turning||leaning) {
                const auto& leftRight=turning?secondaryAnimation:animation;
                const auto& backForward=leaning?upperAnimation:animation;
                const float weight=turning&&leaning?lean/(turn+lean):leaning?1.f:0.f;
                const float turnTime=turn*leftRight.durationSeconds();
                const float leanTime=lean*backForward.durationSeconds();
                if(motorcycle) {
                    // # The hips move with the legs in each of the four lean animations.
                    std::vector<std::array<float,16>> unused;
                    sampled=SampleModelAnimationRelativeRoot(model,leftRight,turnTime,
                        backForward,leanTime,weight,sourcePoints,points,bones,frames?*frames:unused,
                        error,false,transition);
                    riderLeaning=sampled;
                } else {
                    sampled=SampleModelAnimationLayered(model,leftRight,turnTime,backForward,leanTime,
                        weight,nullptr,0,0,true,sourcePoints,points,bones,error,frames,transition);
                }
            }
        }
    }
    if(!sampled&&seated&&!options.passenger&&!options.twoWheels&&!options.vcsJetSki&&
        (std::fabs(options.steering)>.01f||options.reversing)) {
        const uint32_t drive=options.quad?id+(options.steering>0?2u:3u):
            options.reversing?(options.boat?113:109):
            options.boat?(options.steering>0?111:112):options.low?(options.steering>0?103:104):(options.steering>0?101:102);
        const uint32_t second=groups.resolve(group,drive,secondaryAnimation.clips());
        if(second!=UINT32_MAX&&secondaryAnimation.setActiveClipIndex(second)&&secondaryAnimation.hasDecodedMotion()) {
            if(transition)transition->key^=uint64_t(second)<<12;
            sampled=SampleModelAnimationLayered(model,animation,0,secondaryAnimation,0,
                options.reversing?1.0f:std::clamp(std::fabs(options.steering),0.0f,1.0f),nullptr,0,0,true,
                sourcePoints,points,bones,error,frames,transition);
        }
    }
    if(!sampled)sampled=association&&(association->flags&0x8000u)?
        SampleMirroredModelAnimation(model,animation,time,!rootMotion,sourcePoints,points,bones,error,frames,transition):
        SampleModelAnimationLayered(model,animation,time,animation,time,0,nullptr,0,0,
            !rootMotion,sourcePoints,points,bones,error,frames,transition);
    if(sampled&&!bones.empty()) {
        size_t pelvis=0;
        for(size_t i=0;i<model.armatureBones().size();++i)if(model.armatureBones()[i].boneId==1) {pelvis=i;break;}
        if(pelvis<bones.size()) {
            if(root) {
                root->current=bones[pelvis];
                std::vector<CModelPoint> ignored,endpoint;
                const auto endpointPose=[&](float at,CModelPoint& value,bool ground=false) {
                    const auto& source=ground?model.previewPoints():noGeometry;
                    const bool ok=association&&(association->flags&0x8000u)?
                        SampleMirroredModelAnimation(model,animation,at,!rootMotion,source,ignored,endpoint,error):
                        SampleGameModelAnimation(model,animation,at,!rootMotion,source,ignored,endpoint,error);
                    if(!ok||pelvis>=endpoint.size())return false;
                    value=endpoint[pelvis];
                    if(ground&&!ignored.empty()) {
                        float bottom=std::numeric_limits<float>::infinity();
                        for(const auto& point:ignored)if(std::isfinite(point.z))bottom=std::min(bottom,point.z);
                        if(std::isfinite(bottom))root->endGroundClearance=std::max(0.f,value.z-bottom);
                    }
                    return true;
                };
                // The mesh may blend from the previous association, but the
                // door/seat warp must compare three samples of this clip.
                // Mixing a blended current root with unblended endpoints
                // introduces a sideways jump each time the clip changes.
                if(rootMotion&&!seated&&transition&&!endpointPose(time,root->current))return false;
                const bool ground=options.seatRelative&&(action=="jacked"||
                    (action=="exit"&&options.variant==eVehicleEntryVariant::Normal));
                if(!endpointPose(0,root->start)||!endpointPose(endTime,root->end,ground))return false;
            }
            if(options.seatRelative&&!helicopterBailout) {
                // # Keep the seat where it was before Vic leaned.
                auto seat=bones[pelvis];
                if(riderLeaning&&!SampleGameModelBonePosition(model,animation,0,true,false,pelvis,seat,error))
                    return false;
                for(auto& point:points) {point.x-=seat.x;point.y-=seat.y;point.z-=seat.z;}
                if(frames)for(auto& frame:*frames) {
                    frame[12]-=seat.x;frame[13]-=seat.y;frame[14]-=seat.z;
                }
            }
        }
    }
    return sampled;
}

bool CPedAnimations::sampleSeatedDriveBy(const CModelFile& model,
    int32_t vehicle,int32_t seat,const CVector& localTarget,float seconds,
    CAnimationBlendState& blend,std::vector<CModelPoint>& points,std::string& error,
    bool skinGeometry) {
    auto& state=blend.seatedDriveBy;
    if((vehicle<0)||seat<0||!std::isfinite(seconds)||
        !std::isfinite(localTarget.x)||!std::isfinite(localTarget.y)||!std::isfinite(localTarget.z)) {
        state.ready=false;error="Native passenger drive-by pose has invalid inputs.";return false;
    }
    const bool left=seat==1||seat==3;
    if(state.vehicle!=vehicle||state.seat!=seat||state.association<0||seconds<state.startedAt) {
        state={};state.vehicle=vehicle;state.seat=seat;state.association=left?242:235;
        state.startedAt=seconds;state.targetLeft=left;
        blend.poseTransition={};
    }
    const auto moving=[](int32_t id) {
        return id==238||id==239||id==240||id==241||id==245||id==246||id==247||id==248;
    };
    float duration=retailAnimationDuration(state.association,59);
    if(!std::isfinite(duration)||duration<=0) {
        state.ready=false;error="Native drive-by association has no decoded duration.";return false;
    }
    bool beginning=state.association==235||state.association==242;
    float elapsed=std::max(0.0f,seconds-state.startedAt);
    if(beginning&&elapsed>=duration) {
        state.association=left?243:236;state.ready=true;state.startedAt=seconds;
        blend.poseTransition.blendRate=4;beginning=false;
    } else if(moving(state.association)&&elapsed*.6f>=duration) {
        switch(state.association) {
            case 238:case 240:state.association=237;break;
            case 239:case 241:state.association=236;break;
            case 245:case 247:state.association=244;break;
            case 246:case 248:state.association=243;break;
            default:break;
        }
        state.startedAt=seconds;blend.poseTransition.blendRate=1000;
    }
    const float magnitude=std::hypot(localTarget.x,localTarget.y,localTarget.z);
    const float directionX=magnitude>0?localTarget.x/magnitude:1;
    const float directionY=magnitude>0?localTarget.y/magnitude:0;
    if(!beginning) {
        const bool targetLeft=directionX<0,front=directionY>=0;
        if(state.targetLeft!=targetLeft) {
            state.association=left?(targetLeft?(front?248:246):(front?247:245)):
                targetLeft?(front?240:238):(front?241:239);
            state.startedAt=seconds;blend.poseTransition.blendRate=1000;
        }
        state.targetLeft=targetLeft;state.front=front;
    }
    duration=retailAnimationDuration(state.association,59);
    const uint32_t selected=groups.resolve(59,uint32_t(state.association),animation.clips());
    if(selected==UINT32_MAX||!std::isfinite(duration)||duration<=0||
        !animation.setActiveClipIndex(selected)||!animation.hasDecodedMotion()) {
        state.ready=false;error="Native drive-by association is unavailable.";return false;
    }
    elapsed=std::max(0.0f,seconds-state.startedAt);
    float sampleTime=beginning?elapsed:moving(state.association)?elapsed*.6f:0;
    if(!beginning&&!moving(state.association)) {
        const float lower=state.targetLeft?-1.2f:-1.4f;
        const float upper=state.targetLeft?1.2f:1.1f;
        sampleTime=duration*(1-(std::clamp(directionY,lower,upper)-lower)/(upper-lower));
    }
    sampleTime=std::clamp(sampleTime,0.0f,std::max(0.0f,duration-.001f));
    blend.poseTransition.key=(uint64_t(9)<<60)|(uint64_t(59)<<28)|uint32_t(state.association);
    blend.poseTransition.seconds=seconds;
    const std::vector<CModelPoint> noGeometry;
    const auto& sourcePoints=skinGeometry?model.previewPoints():noGeometry;
    std::vector<CModelPoint> bones;
    if(!SampleModelAnimationLayered(model,animation,sampleTime,animation,sampleTime,0,
        nullptr,0,0,true,sourcePoints,points,bones,error,&blend.boneFrames,&blend.poseTransition)) {
        state.ready=false;return false;
    }
    const auto& armature=model.armatureBones();
    const auto pelvis=std::find_if(armature.begin(),armature.end(),
        [](const auto& bone){return bone.boneId==1;});
    if(pelvis==armature.end()||size_t(pelvis-armature.begin())>=bones.size()) {
        state.ready=false;error="Native passenger pose has no decoded pelvis.";return false;
    }
    const auto& anchor=bones[size_t(pelvis-armature.begin())];
    for(auto& point:points) {point.x-=anchor.x;point.y-=anchor.y;point.z-=anchor.z;}
    for(auto& frame:blend.boneFrames) {
        frame[12]-=anchor.x;frame[13]-=anchor.y;frame[14]-=anchor.z;
    }
    return true;
}

bool CPedAnimations::hasUpperBodyAction() const { return upperAction != UINT32_MAX; }
bool CPedAnimations::hasDeathAnimation() const { return lastDeathClipSampled; }

float CPedAnimations::locomotionStride(ePedMotion motion) const {
    if(motion==ePedMotion::Sprint)return sprintStride;
    return motion == ePedMotion::Run ? runStride : walkStride;
}

float CPedAnimations::locomotionStrideAtSpeed(float speed) const {
    // Match the walk/run/sprint blend continuously. Selecting a sprint stride
    // from the input state made cadence jump while speed was still ramping.
    const float walkSpeed=locomotionSpeed(ePedMotion::Walk);
    const float runSpeed=std::max(walkSpeed+.01f,locomotionSpeed(ePedMotion::Run));
    const float sprintSpeed=std::max(runSpeed+.01f,locomotionSpeed(ePedMotion::Sprint));
    const auto weights=DistanceGaitWeights(speed,walkSpeed,runSpeed,sprintSpeed);
    return (weights[0]+weights[1])*walkStride+weights[2]*runStride+weights[3]*sprintStride;
}

CPedAnimations::GaitDirection CPedAnimations::gaitDirection(
    const std::array<float,4>& gait,float forward,float right,const CPlayerRunBank* gaitBank) const {
    GaitDirection result;
    result.groups.fill(locomotionGroup);
    const auto strideFor=[&](size_t gaitIndex,size_t direction,float fallback) {
        if(!gaitBank)return fallback;
        const auto* clip=gaitIndex==1?gaitBank->walkFor(unsigned(direction)):
            &gaitBank->clips[(gaitIndex==3?4:0)+direction];
        return clip&&clip->stride>0?clip->stride:fallback;
    };
    result.stride=gait[0]*walkStride+gait[1]*strideFor(1,0,walkStride)+
        gait[2]*strideFor(2,0,runStride)+gait[3]*strideFor(3,0,sprintStride);
    const float speed=std::hypot(forward,right);
    if(!std::isfinite(speed)||speed<=.001f||walk>=animation.clips().size())return result;
    if(std::fabs(right)<speed*.01f)right=0;
    if(std::fabs(forward)<speed*.01f)forward=0;
    if(forward>=0&&right==0)return result;

    const auto& name=animation.clips()[walk].name;
    const unsigned family=clipMatches(name,"walk_rocket")||(playerAnimation&&weaponUsesRocketLocomotion)?
        1u:clipMatches(name,"walk_csaw")?2u:0u;
    const auto select=[&](size_t axis,unsigned direction) {
        unsigned bank=family;
        if(directionalLocomotionGroups[bank][direction]<0)bank=0;
        const int32_t group=directionalLocomotionGroups[bank][direction];
        if(group<0&&(!gaitBank||!gaitBank->rageGait))return result.stride;
        const auto& steps=directionalStrides[bank][direction];
        const std::array<float,3> fallback{walkStride,runStride,sprintStride};
        float stride=0;
        for(size_t step=0;step<steps.size();++step)
            stride+=gait[step+1]*strideFor(step+1,direction+1,steps[step]>0?steps[step]:fallback[step]);
        if(!(stride>0))return result.stride;
        if(group>=0)result.groups[axis]=group;
        return stride;
    };
    const float lengthwise=forward<0?select(0,0):result.stride;
    const float sideways=right!=0?select(1,right<0?1:2):result.stride;
    if(gaitBank&&gaitBank->rageGait) {
        const auto step=VcsMovement::rageDirectionalStep(forward,right,lengthwise,sideways);
        result.weights=step.weights;
        result.stride=step.stride;
        return result;
    }
    // A blended step must cover both components of the actual displacement.
    // A short backward step contributes more cycles than a long forward step.
    const float longitudinalRate=std::fabs(forward)/lengthwise;
    const float lateralRate=std::fabs(right)/sideways;
    const float cycles=longitudinalRate+lateralRate;
    if(cycles>0&&std::isfinite(cycles)) {
        result.weights={longitudinalRate/cycles,lateralRate/cycles};
        result.stride=speed/cycles;
    }
    return result;
}

float CPedAnimations::locomotionStrideAtSpeed(float speed,
    const CAnimationBlendState& state,const CPlayerRunBank* gaitBank) const {
    const float walkSpeed=locomotionSpeed(ePedMotion::Walk);
    const float runSpeed=locomotionSpeed(ePedMotion::Run);
    const float sprintSpeed=locomotionSpeed(ePedMotion::Sprint);
    auto gait=DistanceGaitWeights(speed,walkSpeed,runSpeed,sprintSpeed);
    if(playerAnimation&&speed>.001f&&state.nativeMoveRatio>=0&&state.nativeSprintWeight>=0)
        gait=StepNativeGaitWeights({0,1,0,0},1,true,state.nativeMoveRatio,state.nativeSprintWeight,0);
    if(playerAnimation&&state.nativeRunSprintGroup>=0&&state.nativeRunSprintGroup==measuredMilitaryGroup) {
        const float travel=gait[2]*militaryStrides[0]+gait[3]*militaryStrides[1];
        gait[2]=gait[3]=0;
        if(gait[0]+gait[1]<=0.f)return travel;
        return travel+gaitDirection(gait,state.movementForward,state.movementRight,nullptr).stride;
    }
    return gaitDirection(gait,state.movementForward,state.movementRight,gaitBank).stride;
}

float CPedAnimations::locomotionSpeed(ePedMotion motion) const {
    if(motion==ePedMotion::Sprint)return sprintStride/sprintDuration;
    return motion==ePedMotion::Run?runStride/runDuration:walkStride/walkDuration;
}

float CPedAnimations::locomotionDuration(ePedMotion motion) const {
    return motion == ePedMotion::Sprint ? sprintDuration :
        motion == ePedMotion::Run ? runDuration : walkDuration;
}

std::string CPedAnimations::clipName(ePedMotion motion) const {
    const uint32_t clip=motion==ePedMotion::Idle?idle:motion==ePedMotion::Sprint?sprint:(motion==ePedMotion::Run?run:walk);
    return clip<animation.clips().size()?animation.clips()[clip].name:std::string{};
}

bool CPedAnimations::sample(const CModelFile& model, ePedMotion motion,
    float seconds, std::vector<CModelPoint>& points, std::string& error) {
    const uint32_t clip=motion==ePedMotion::Idle?idle:
        motion==ePedMotion::Sprint?sprint:
        (motion==ePedMotion::Run?run:walk);
    if (clip>=animation.clips().size() || !std::isfinite(seconds) || !animation.setActiveClipIndex(clip)) {
        error="Locomotion animation is unavailable."; return false;
    }
    const float duration=animation.durationSeconds();
    const float time=duration>0?std::fmod(std::max(0.0f,seconds),duration):0;
    std::vector<CModelPoint> bones;
    if (model.hasNativePspSkinPalette())
        return SampleAnimationAssociations(model,
            {{&animation, time, 1.0f, false}}, true, model.previewPoints(), points, bones, error);
    return SampleGameModelAnimation(model,animation,time,true,model.previewPoints(),points,bones,error);
}

bool CPedAnimations::sampleBlended(const CModelFile& model,
    ePedMotion motion, float seconds, CAnimationBlendState& state,
    std::vector<CModelPoint>& points, std::string& error) {
    if (!std::isfinite(seconds)) { error="Invalid animation time."; return false; }
    if (!state.initialized) {
        state.from=motion;
        state.to=motion;
        state.startedAt=seconds;
        state.initialized=true;
    }
    if (motion!=state.to) {
        state.from=state.to;
        state.to=motion;
        state.startedAt=seconds;
    }
    const float blend=std::clamp((seconds-state.startedAt)/std::max(0.01f,state.duration),0.0f,1.0f);
    if (state.from==state.to || blend>=1.0f) {
        state.from=state.to;
        return sample(model,state.to,seconds,points,error);
    }
    const auto index=[&](ePedMotion selected) {
        return selected==ePedMotion::Idle?idle:
            selected==ePedMotion::Sprint?sprint:
            (selected==ePedMotion::Run?run:walk);
    };
    if (!animation.setActiveClipIndex(index(state.from)) ||
        !secondaryAnimation.setActiveClipIndex(index(state.to))) {
        error="Could not select the source or destination animation clip.";
        return false;
    }
    const float firstDuration=animation.durationSeconds();
    const float secondDuration=secondaryAnimation.durationSeconds();
    const float firstTime=firstDuration>0?std::fmod(std::max(0.0f,seconds),firstDuration):0;
    const float secondTime=secondDuration>0?std::fmod(std::max(0.0f,seconds),secondDuration):0;
    std::vector<CModelPoint> bones;
    if(model.hasNativePspSkinPalette())return SampleAnimationAssociations(model,
        {{&secondaryAnimation,secondTime,blend,false},{&animation,firstTime,1.0f-blend,false}},true,
        model.previewPoints(),points,bones,error);
    return SampleModelAnimationBlended(model,animation,firstTime,
        secondaryAnimation,secondTime,blend,true,model.previewPoints(),points,bones,error);
}

std::string CPedAnimations::runStopClipName(unsigned variant) const {
    if(variant>=2)return {};
    const uint32_t clip=groups.resolve(0,(8u)+variant,animation.clips());
    return clip<animation.clips().size()?animation.clips()[clip].name:std::string{};
}
float CPedAnimations::runStopDuration(unsigned variant) const {
    if(variant>=2)return 0;
    const uint32_t clip=groups.resolve(0,(8u)+variant,animation.clips());
    return clip<animation.clips().size()?std::max(0.0f,animation.clips()[clip].duration):0;
}
float CPedAnimations::runStopDistance(unsigned variant,float fromSeconds,float toSeconds) const {
    if(variant>=2||!std::isfinite(fromSeconds)||!std::isfinite(toSeconds))return 0;
    const auto& keys=runStopRootKeys[variant];
    if(keys.size()<2)return 0;
    const float x=keys.back().tx-keys.front().tx,y=keys.back().ty-keys.front().ty;
    const float length=std::hypot(x,y);
    if(!std::isfinite(length)||length<1e-6f)return 0;
    const auto position=[&](float seconds) {
        seconds=std::clamp(seconds,keys.front().time,keys.back().time);
        auto upper=std::upper_bound(keys.begin(),keys.end(),seconds,
            [](float time,const CAnimKey& key){return time<key.time;});
        if(upper==keys.begin())return std::array<float,2>{upper->tx,upper->ty};
        if(upper==keys.end())return std::array<float,2>{keys.back().tx,keys.back().ty};
        const auto& a=*(upper-1);const auto& b=*upper;
        const float amount=b.time>a.time?(seconds-a.time)/(b.time-a.time):0;
        return std::array<float,2>{a.tx+(b.tx-a.tx)*amount,a.ty+(b.ty-a.ty)*amount};
    };
    const auto from=position(fromSeconds),to=position(toSeconds);
    // The native clip is sampled without inventing a braking curve. Project
    // its authored horizontal trajectory onto this actor's facing direction.
    return ((to[0]-from[0])*x+(to[1]-from[1])*y)/length;
}

CVector CPedAnimations::retailAnimationRootDelta(const CModelFile& model,
    int32_t animationId,int32_t group,float fromSeconds,float toSeconds) {
    // FIGHT 0x48 clips keep lateral motion in the skeleton. Moving the capsule by
    // the pelvis delta as well would apply the lateral sway twice.
    if(group==63)return retailAnimationExtractedRootDelta(animationId,group,fromSeconds,toSeconds);
    if(animationId<0||!std::isfinite(fromSeconds)||!std::isfinite(toSeconds))return {};
    const uint32_t clip=group<0?uint32_t(animationId):
        groups.resolve(uint32_t(group),uint32_t(animationId),secondaryAnimation.clips());
    if(clip==UINT32_MAX||!secondaryAnimation.setActiveClipIndex(clip)||!secondaryAnimation.hasDecodedMotion())return {};
    const auto* association=group>=0?groups.find(uint32_t(group),uint32_t(animationId)):nullptr;
    const bool mirrored=association&&(association->flags&0x8000u);
    size_t pelvis=SIZE_MAX;
    for(size_t i=0;i<model.armatureBones().size();++i)
        if(model.armatureBones()[i].boneId==1) {pelvis=i;break;}
    if(pelvis==SIZE_MAX)return {};
    CModelPoint first,last;
    std::string error;
    const auto sample=[&](float time,CModelPoint& position) {
        const float elapsed=std::clamp(time,0.0f,std::max(0.0f,secondaryAnimation.durationSeconds()));
        return SampleGameModelBonePosition(model,secondaryAnimation,elapsed,false,mirrored,pelvis,position,error);
    };
    if(!sample(fromSeconds,first)||!sample(toSeconds,last))return {};
    const float forward=PedModelForwardAngle(model)*.01745329251994329577f;
    const float x=last.x-first.x,y=last.y-first.y;
    return {x*std::cos(forward)+y*std::sin(forward),x*std::sin(forward)-y*std::cos(forward),
        last.z-first.z};
}

CVector CPedAnimations::retailAnimationExtractedRootDelta(
    int32_t animationId,int32_t group,float fromSeconds,float toSeconds) {
    if(animationId<0||group<0||!std::isfinite(fromSeconds)||!std::isfinite(toSeconds))return {};
    const auto* association=groups.find(uint32_t(group),uint32_t(animationId));
    if(!association)return {};
    const uint32_t clip=groups.resolve(uint32_t(group),uint32_t(animationId),secondaryAnimation.clips());
    if(clip==UINT32_MAX||!secondaryAnimation.setActiveClipIndex(clip)||!secondaryAnimation.hasDecodedMotion())return {};
    const auto native=NativeAnimationRootDelta(secondaryAnimation,association->flags,
        fromSeconds,toSeconds,(association->flags&0x8000u));
    // Native animation +Y is forward; runtime motion is forward/right.
    return {native[1],native[0],0};
}

float FrontGripDistance(CPedAnimations& animation,
    const CModelFile& player,const CModelFile& victim) {
    // The standing transform centres each skin on its own bounds. Sample the
    // actual hold once at acquisition so different builds meet at the collar.
    struct Surface {
        std::vector<CModelPoint> points;
        std::vector<uint32_t> tags;
    };
    const auto sample=[&](const CModelFile& model,int id,float heading,Surface& surface) {
        CSkinBoneBinding binding;
        CAnimationBlendState blend;
        std::array<float,16> frame;
        std::string error;
        if(!ResolveSkinBoneBinding(model,binding,error)||
            !StandingPedWorldFrame(model,{},heading,1.8f,frame)||
            !animation.sampleScriptAnimation(model,id,63,0,1,blend,surface.points,error))return false;
        const auto& skin=model.previewSkinWeights();
        if(surface.points.size()!=skin.size())return false;
        surface.tags.resize(skin.size());
        for(size_t i=0;i<skin.size();++i) {
            auto& point=surface.points[i];
            const float x=point.x,y=point.y;
            point.x=frame[12]+frame[0]*x+frame[4]*y;
            point.y=frame[13]+frame[1]*x+frame[5]*y;
            point.z=frame[14]+frame[10]*point.z;
            float strongest=0;
            for(unsigned j=0;j<skin[i].influenceCount&&j<CModelSkinWeights::MaxInfluences;++j) {
                const auto& influence=skin[i].influences[j];
                const auto bone=binding.boneIndex(influence);
                if(bone<model.armatureBones().size()&&influence.weight>strongest) {
                    surface.tags[i]=model.armatureBones()[bone].boneId;
                    strongest=influence.weight;
                }
            }
        }
        return true;
    };
    Surface hands,torso;
    if(!sample(player,264,90,hands)||!sample(victim,267,270,torso))return 0;
    std::vector<CModelPoint> fingers;
    for(size_t i=0;i<hands.tags.size();++i) {
        const auto tag=hands.tags[i];
        if(tag==24||tag==25||tag==34||tag==35)fingers.push_back(hands.points[i]);
    }
    const auto chest=[&](uint32_t index) {
        const auto tag=torso.tags[index];
        return tag==2||tag==3||tag==4||tag==21||tag==31;
    };
    // Project along +Y. The largest separation is the first contact with
    // the chest or clavicles, ignoring the victim's raised arms and hands.
    float separation=0;
    for(const auto& face:victim.previewTriangles()) {
        if(std::max({face.a,face.b,face.c})>=torso.points.size()||
            chest(face.a)+chest(face.b)+chest(face.c)<2)continue;
        const auto& a=torso.points[face.a];
        const auto& b=torso.points[face.b];
        const auto& c=torso.points[face.c];
        const float determinant=(b.x-a.x)*(c.z-a.z)-(c.x-a.x)*(b.z-a.z);
        if(std::abs(determinant)<1.e-9f)continue;
        for(const auto& point:fingers) {
            const float u=((point.x-a.x)*(c.z-a.z)-(c.x-a.x)*(point.z-a.z))/determinant;
            const float v=((b.x-a.x)*(point.z-a.z)-(point.x-a.x)*(b.z-a.z))/determinant;
            if(u<0||v<0||u+v>1)continue;
            const float surface=a.y+u*(b.y-a.y)+v*(c.y-a.y);
            separation=std::max(separation,point.y-surface);
        }
    }
    return separation;
}

float CPedAnimations::retailAnimationContactTime(const CModelFile& model,
    int32_t animationId,int32_t group,uint32_t boneId) {
    if(animationId<0)return -1;
    const uint32_t clip=group<0?uint32_t(animationId):
        groups.resolve(uint32_t(group),uint32_t(animationId),upperAnimation.clips());
    if(clip==UINT32_MAX||!upperAnimation.setActiveClipIndex(clip)||!upperAnimation.hasDecodedMotion())return -1;
    const auto& skeleton=model.armatureBones();
    size_t contact=SIZE_MAX,chest=SIZE_MAX;
    for(size_t i=0;i<skeleton.size();++i) {
        if(skeleton[i].boneId==boneId)contact=i;
        if(skeleton[i].boneId==3)chest=i;
    }
    if(contact==SIZE_MAX||chest==SIZE_MAX)return -1;
    const auto* association=group>=0?groups.find(uint32_t(group),uint32_t(animationId)):nullptr;
    const bool mirrored=association&&(association->flags&0x8000u);
    const float duration=upperAnimation.durationSeconds();
    if(!std::isfinite(duration)||duration<=0)return -1;
    const float facing=PedModelForwardAngle(model)*.01745329251994329577f;
    const int samples=std::clamp(int(std::ceil(duration*30)),3,150);
    float best=-INFINITY,time=-1;
    std::vector<CModelPoint> points,bones;
    std::vector<std::array<float,16>> frames;
    std::string error;
    for(int i=1;i<samples;++i) {
        const float elapsed=duration*float(i)/samples;
        const bool ready=mirrored?
            SampleMirroredModelAnimation(model,upperAnimation,elapsed,true,{},points,bones,error,&frames):
            SampleModelAnimationLayered(model,upperAnimation,elapsed,upperAnimation,elapsed,0,
                nullptr,0,0,true,{},points,bones,error,&frames);
        if(!ready||frames.size()!=skeleton.size())continue;
        const float extension=(frames[contact][12]-frames[chest][12])*std::cos(facing)+
            (frames[contact][13]-frames[chest][13])*std::sin(facing);
        if(extension>best) {best=extension;time=elapsed;}
    }
    return time;
}

float CPedAnimations::movementActionDuration(ePedMotion motion) const {
    const char* name=motion==ePedMotion::Jump?"jumplaunch":
        motion==ePedMotion::Land?"jumpland":motion==ePedMotion::Fall?"jumpglide":
        motion==ePedMotion::Swim?"swim":motion==ePedMotion::SwimFast?"swimfast":nullptr;
    if(!name)return 0;
    const bool swimming=motion==ePedMotion::Swim||motion==ePedMotion::SwimFast;
    for(const auto& clip:animation.clips())
        if((clipMatches(clip.bankName,"ped")||(swimming&&clipMatches(clip.bankName,"swim")))&&
            clipKeyMatches(clip.name,name)&&
            std::isfinite(clip.duration)&&clip.duration>0)return clip.duration;
    return 0;
}

bool CPedAnimations::sampleMovementAction(const CModelFile& model,
    ePedMotion motion, float seconds, std::vector<CModelPoint>& points,
    std::string& error,float locomotionPhase,std::vector<std::array<float,16>>* frames,bool skinGeometry,
    CAnimationTransition* transition,float presentationSeconds) {
    if(motion==ePedMotion::Jump) {
        const float launch=movementActionDuration(ePedMotion::Jump);
        const bool launching=launch>0&&seconds<launch;
        return sampleRetailAnimationId(model,launching?136:137,
            launching?seconds:std::max(0.0f,seconds-launch),points,error,0,frames,
            ePedMotion::Idle,-1,1,skinGeometry,transition,8,-1,presentationSeconds);
    }
    const std::vector<CModelPoint> noGeometry;
    const auto& sourcePoints=skinGeometry?model.previewPoints():noGeometry;
    if(motion==ePedMotion::Dead)lastDeathClipSampled=false;
    if(transition)transition->seconds=presentationSeconds>=0?presentationSeconds:seconds;
    std::vector<std::string> names;
    switch (motion) {
    case ePedMotion::Sprint: names=sprint!=UINT32_MAX?std::vector<std::string>{animation.clips()[sprint].name}:std::vector<std::string>{"sprint_civi","sprint_panic"}; break;
    case ePedMotion::Jump: {
        const float launch=movementActionDuration(ePedMotion::Jump);
        if(launch>0&&seconds>=launch) {names={"jump_glide","fall_glide"};seconds-=launch;}
        else names={"jump_launch","jump_glide"};
        break;
    }
    // FALL_fall is the native head-first tumble (association 139), not the
    // ordinary airborne pose used while stepping down or leaving a vehicle.
    case ePedMotion::Fall: names={"fall_glide","jump_glide"}; break;
    case ePedMotion::Land: names={"jump_land","fall_land","fall_collapse"}; break;
    case ePedMotion::SwimIdle: names={"swim_idle"}; break;
    case ePedMotion::Swim: names={"swim"}; break;
    case ePedMotion::SwimFast: names={"swim_fast"}; break;
    case ePedMotion::Drown: names={"drown"}; break;
    case ePedMotion::Cough: names={"gas_cwr","gas_cower","cower"}; break;
    case ePedMotion::Dead: names={"ko_shot_front","ko_shot_face","ko_shot_stom","ko_shot_arml","ko_shot_armr","ko_shot_legl","ko_shot_legr","ko_skid_front","ko_spin_r","ko_spin_l","fall_collapse","death","floor_hit","die_front","die_back"}; break;
    default: return false;
    }
    const bool waterMotion=motion==ePedMotion::SwimIdle||motion==ePedMotion::Swim||
        motion==ePedMotion::SwimFast||motion==ePedMotion::Drown;
    for (const auto& name : names) {
        const auto normalizedName=clipKey(name);
        for (const auto& clip : animation.clips()) {
            if(!clipMatches(clip.bankName,"ped")&&!(waterMotion&&clipMatches(clip.bankName,"swim")))continue;
            if (motion==ePedMotion::Sprint&&sprint!=UINT32_MAX&&clip.index!=sprint)continue;
            if (!clipKeyMatches(clip.name,normalizedName) || !animation.setActiveClipIndex(clip.index) || !animation.hasDecodedMotion()) continue;
            if(transition)transition->key=(uint64_t(4)<<60)|clip.index;
            const float duration=std::max(0.001f,animation.durationSeconds());
            const float elapsed=std::max(0.0f,seconds);
            const bool repeat=motion==ePedMotion::Sprint||motion==ePedMotion::Fall||
                (motion==ePedMotion::Jump&&normalizedName!="jumplaunch")||
                (waterMotion);
            const float time=repeat?
                (locomotionPhase>=0?std::fmod(locomotionPhase,1.0f)*duration:std::fmod(elapsed,duration)) :
                std::min(elapsed,duration-0.001f);
            std::vector<CModelPoint> bones;
            if(SampleModelAnimationLayered(model,animation,time,animation,time,0,nullptr,0,0,true,sourcePoints,points,bones,error,frames,transition)) {
                if(motion==ePedMotion::Dead)lastDeathClipSampled=true;
                return true;
            }
        }
    }
    if(motion==ePedMotion::Dead) {
        for(const auto& clip:animation.clips()) {
            if(!clipMatches(clip.bankName,"ped")||!isDeathClip(clip.name)||!animation.setActiveClipIndex(clip.index)||!animation.hasDecodedMotion())continue;
            if(transition)transition->key=(uint64_t(4)<<60)|clip.index;
            const float duration=std::max(0.001f,animation.durationSeconds());
            const float time=std::min(std::max(0.0f,seconds),duration-0.001f);
            std::vector<CModelPoint> bones;
            if(SampleModelAnimationLayered(model,animation,time,animation,time,0,nullptr,0,0,true,sourcePoints,points,bones,error,frames,transition)) {
                lastDeathClipSampled=true;
                return true;
            }
        }
    }
    // A missing optional clip must not stop the player model from rendering.
    const uint32_t fallback=motion==ePedMotion::Sprint?run:idle;
    if(fallback==UINT32_MAX||!animation.setActiveClipIndex(fallback)||!animation.hasDecodedMotion())return false;
    if(transition)transition->key=(uint64_t(4)<<60)|fallback;
    std::vector<CModelPoint> bones;
    const float duration=animation.durationSeconds();
    const float time=duration>0?std::fmod(std::max(0.0f,seconds),duration):0;
    return SampleModelAnimationLayered(model,animation,time,animation,time,0,nullptr,0,0,true,
        sourcePoints,points,bones,error,frames,transition);
}

bool CPedAnimations::sampleTree(const CModelFile& model,
    ePedMotion motion,float seconds,CAnimationBlendState& state,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,
    const CPlayerRunBank* runBank,bool keepWeaponPose,CTorsoTurn torsoTurn,bool directionalTurning) {
    return sampleTree(model,motion,seconds,state,points,error,skinGeometry,runBank,keepWeaponPose,torsoTurn,directionalTurning,{});
}

bool CPedAnimations::sampleTree(const CModelFile& model,
    ePedMotion motion,float seconds,CAnimationBlendState& state,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,
    const CPlayerRunBank* runBank,bool keepWeaponPose,CTorsoTurn torsoTurn,bool directionalTurning,
    const VcsRageIV::WeaponPose& weaponPose) {
    CFrameTraceScope timing(VcsSubsystem(eSubsystem::PoseTree));
    const std::vector<CModelPoint> noGeometry;
    const auto& sourcePoints=skinGeometry?model.previewPoints():noGeometry;
    if(!std::isfinite(seconds)||!std::isfinite(state.measuredSpeed)||!std::isfinite(state.speed)||
        !std::isfinite(state.locomotionPhase)||!std::isfinite(state.walkSpeed)||state.walkSpeed<=0||
        !std::isfinite(state.runSpeed)||state.runSpeed<=0||!std::isfinite(state.weaponAnimationTime)||
        !std::isfinite(state.weaponAnimationWeight)||state.weaponAnimationWeight<0||state.weaponAnimationWeight>1||
        !std::isfinite(state.movementForward)||!std::isfinite(state.movementRight)||
        !std::isfinite(state.weaponLocomotionForward)||!std::isfinite(state.weaponLocomotionRight)||
        !std::isfinite(state.weaponAimBlend)||!std::isfinite(state.weaponAimTime)||
        !std::isfinite(state.nativeMoveRatio)||!std::isfinite(state.nativeSprintWeight)||
        !std::isfinite(state.nativeStopTime)||!std::isfinite(state.sprintAssociationWeight)) {
        error="Animation time, movement or weapon association weight is invalid.";return false;
    }
    const bool nativeWeaponTime=state.weaponAnimationTime>=0&&motion!=ePedMotion::Sprint;
    if(!state.initialized||seconds<state.lastSampleTime) {
        state.initialized=true;
        state.from=state.to=ePedMotion::Idle;
        state.lastSampleTime=state.actionStartedAt=seconds;
        state.pedestrianWalkStartedAt=-1;
        state.speed=0;
        state.runStopVariant=-1;
        state.sprintAssociationWeight=state.sprintAssociationDelta=0;
        state.gaitWeights={1,0,0,0};
        state.poseTransition={};
        state.footContacts={};
        state.weaponAimBlend=state.weaponAimTime=0;
        state.weaponAimWasActive=false;
        if(state.upperStartedAt>seconds)state.upperActive=false;
    }
    state.poseTransition.key=(uint64_t(1)<<60)|
        (motion<=ePedMotion::Sprint?0u:uint32_t(motion));
    state.poseTransition.seconds=seconds;
    state.poseTransition.blendRate=8;
    const ePedMotion previous=state.to;
    if(!playerAnimation) {
        if(motion!=ePedMotion::Walk||state.infectedLocomotion||state.upperActive||
            state.weaponAiming||state.movementForward<=0||!state.distanceDrivenPhase)
            state.pedestrianWalkStartedAt=-1;
        else if(previous==ePedMotion::Idle)
            state.pedestrianWalkStartedAt=seconds;
    }
    const auto movingSwim=[](ePedMotion value) {
        return value==ePedMotion::Swim||value==ePedMotion::SwimFast;
    };
    if(previous!=motion) {
        float inheritedTime=0;
        if(movingSwim(previous)&&movingSwim(motion)&&
            seconds>=state.lastSampleTime&&seconds-state.lastSampleTime<=.1f) {
            const float previousDuration=movementActionDuration(previous);
            const float duration=movementActionDuration(motion);
            if(previousDuration>0&&duration>0) {
                // VCS AddAnimation/SyncAnimation (0x225028/0x18EC48) transfers
                // normalized movement time; changing sprint input is not Start(0).
                const float phase=std::fmod(std::max(0.0f,seconds-state.actionStartedAt)/previousDuration,1.0f);
                inheritedTime=phase*duration;
            }
        }
        state.actionStartedAt=seconds-inheritedTime;
    }
    state.to=motion;
    const float delta=std::clamp(seconds-state.lastSampleTime,0.0f,0.1f);
    state.lastSampleTime=seconds;
    if(motion>ePedMotion::Sprint||state.pedFrame.height<=0||state.nativeStopVariant>=0||
        (state.poseTransition.appliedKey>>60)!=1)state.footContacts={};
    if(motion==ePedMotion::Jump||
        motion==ePedMotion::Fall||motion==ePedMotion::Land||
        motion==ePedMotion::Cough||motion==ePedMotion::Dead||
        motion==ePedMotion::SwimIdle||motion==ePedMotion::Swim||
        motion==ePedMotion::SwimFast||motion==ePedMotion::Drown) {
        state.weaponAimBlend=state.weaponAimTime=0;
        state.weaponAimWasActive=false;
        state.runStopVariant=-1;
        state.sprintAssociationWeight=state.sprintAssociationDelta=0;
        state.boneFrames.clear();
        return sampleMovementAction(model,motion,seconds-state.actionStartedAt,points,error,
            -1.0f,&state.boneFrames,skinGeometry,&state.poseTransition,seconds);
    }
    const float sprintSpeed=std::max(state.runSpeed+.01f,locomotionSpeed(ePedMotion::Sprint));
    const float desired=state.measuredSpeed>=0.0f?std::clamp(state.measuredSpeed,0.0f,sprintSpeed):
        motion==ePedMotion::Idle?0.0f:motion==ePedMotion::Walk?state.walkSpeed:
        motion==ePedMotion::Sprint?sprintSpeed:state.runSpeed;
    if(motion==ePedMotion::Sprint) {
        state.weaponAimBlend=state.weaponAimTime=0;state.weaponAimWasActive=false;
        state.weaponAiming=false;state.upperActive=false;
    }
    state.speed=desired;
    const float inferredRatio=desired<=state.walkSpeed?desired/state.walkSpeed:
        1+(desired-state.walkSpeed)/std::max(.01f,state.runSpeed-state.walkSpeed);
    const float ratio=state.nativeMoveRatio>=0?state.nativeMoveRatio:std::clamp(inferredRatio,0.0f,2.0f);
    const bool sprinting=motion==ePedMotion::Sprint;
    const auto sampleStop=[&](unsigned variant,float elapsed) {
        const uint32_t clip=groups.resolve(0,(8u)+variant,animation.clips());
        if(clip==UINT32_MAX||!animation.setActiveClipIndex(clip)||!animation.hasDecodedMotion())return false;
        const float time=std::clamp(elapsed,0.0f,std::max(0.0f,animation.durationSeconds()-.001f));
        state.gaitWeights={0,0,0,0};
        state.sprintAssociationWeight=0;state.sprintAssociationDelta=-1000;
        state.footContacts={};
        state.poseTransition.key=(uint64_t(5)<<60)|clip;
        state.poseTransition.seconds=seconds;
        state.poseTransition.blendRate=weaponPose.clips?5.f:1000.f;
        if(weaponPose.clips)state.poseTransition.key|=VcsMovement::rageTransition;
        std::vector<CModelPoint> bones;
        return SampleModelAnimationLayered(model,animation,time,animation,time,0,nullptr,0,0,true,
            sourcePoints,points,bones,error,&state.boneFrames,&state.poseTransition);
    };
    // Preserve the previous bones for blending, but do not let a stale
    // visual run-stop association override an admitted vehicle approach.
    if(state.vehicleApproachOwnsLocomotion) {
        state.nativeStopVariant=-1;
        state.nativeStopTime=0;
        state.runStopVariant=-1;
    }
    if(playerAnimation&&!state.vehicleApproachOwnsLocomotion&&state.nativeStopVariant>=0&&state.nativeStopVariant<2) {
        state.runStopVariant=-1;
        if(sampleStop(unsigned(state.nativeStopVariant),state.nativeStopTime))return true;
    }
    if(playerAnimation&&!state.vehicleApproachOwnsLocomotion&&state.runStopVariant<0) {
        const int variant=NativeSprintStopVariant(state.sprintAssociationWeight,
            state.sprintAssociationDelta<0,ratio,state.locomotionPhase,sprinting);
        if(variant>=0&&runStopDuration(unsigned(variant))>0) {
            state.runStopVariant=variant;state.runStopStartedAt=seconds;
        }
    }
    if(state.runStopVariant>=0) {
        const float elapsed=std::max(0.0f,seconds-state.runStopStartedAt);
        if(ratio<.4f&&elapsed<runStopDuration(unsigned(state.runStopVariant))) {
            if(sampleStop(unsigned(state.runStopVariant),elapsed))return true;
        }
        state.runStopVariant=-1;
        state.gaitWeights={1,0,0,0};
    }
    float sprintDelta=sprinting?2.0f:-1.0f;
    if((!sprinting||ratio<.4f)&&state.sprintAssociationDelta<0&&state.sprintAssociationWeight<.8f&&ratio<1)
        sprintDelta=-8;
    float sprintWeight=state.nativeSprintWeight;
    if(sprintWeight<0)sprintWeight=std::clamp(state.sprintAssociationWeight+sprintDelta*delta,0.0f,1.0f);
    state.sprintAssociationWeight=sprintWeight;state.sprintAssociationDelta=sprintDelta;
    if(!playerAnimation&&state.distanceDrivenPhase&&motion<=ePedMotion::Sprint) {
        if(state.infectedLocomotion) {
            state.gaitWeights={};
            state.gaitWeights[desired>.001f?unsigned(motion):0u]=1;
        } else {
            state.gaitWeights=DistanceGaitWeights(desired,state.walkSpeed,state.runSpeed,sprintSpeed);
        }
        if(state.pspPoliceCombatPose) {
            if(desired>.001f)state.poseTransition.key|=uint64_t(1)<<57;
            if(nativeWeaponTime&&state.upperActive&&upperAction!=UINT32_MAX)
                state.poseTransition.key|=(uint64_t(1)<<56)|(uint64_t(upperAction)<<16);
        }
    } else if(playerAnimation&&state.distanceDrivenPhase&&state.measuredSpeed>=0&&
        motion<=ePedMotion::Sprint) {
        // Keep native run and sprint transitions, but never carry idle weight into a moving step.
        if(desired<=.001f)
            state.gaitWeights={1,0,0,0};
        else
            state.gaitWeights=StepNativeGaitWeights({0,1,0,0},std::max(1u,unsigned(motion)),
                true,ratio,sprintWeight,delta);
    } else {
        state.gaitWeights=StepNativeGaitWeights(state.gaitWeights,unsigned(motion),
            playerAnimation,ratio,sprintWeight,delta);
    }
    if(sprint==UINT32_MAX) {state.gaitWeights[2]+=state.gaitWeights[3];state.gaitWeights[3]=0;}
    if(!animation.setActiveClipIndex(idle)||!animation.hasDecodedMotion()) {
        error="The locomotion tree could not select its idle animation.";return false;
    }
    // # Use the movement recorded in the animation. An idle actor has
    // no stride to advance, and a slower actor does not keep a full-speed walk.
    if(!state.distanceDrivenPhase) {
        const float stride=locomotionStrideAtSpeed(desired);
        if(stride>0&&desired>0)
            state.locomotionPhase=std::fmod(state.locomotionPhase+delta*desired/stride,1.0f);
    }
    const CAnimFile* upper=nullptr;
    float upperTime=0,upperWeight=0;
    bool partial=!fullBodyAction||weaponPose.rifle;
    if((nativeWeaponTime||state.upperActive)&&upperAction!=UINT32_MAX&&
        upperAnimation.activeClipIndex()!=upperAction) {
        if(!upperAnimation.setActiveClipIndex(upperAction)||!upperAnimation.hasDecodedMotion()) {
            error="Could not restore the selected upper-body animation.";
            return false;
        }
    }
    if(nativeWeaponTime&&upperAction!=UINT32_MAX) {
        upper=&upperAnimation;
        upperTime=state.weaponReloading&&reloadUsesAimHold?aimPoseTime:
            std::clamp(state.weaponAnimationTime,0.0f,upperAnimation.durationSeconds());
        upperWeight=state.weaponAnimationWeight;
        if(!weaponIsMelee) {
            state.weaponAimBlend=upperWeight;
            state.weaponAimTime=std::min(aimPoseTime,upperTime);
            state.weaponAimWasActive=true;
        }
    } else {
        if(upperAction==UINT32_MAX)state.upperActive=false;
        bool action=state.upperActive;
        if(action) {
            const float elapsed=std::max(0.0f,seconds-state.upperStartedAt);
            const float duration=upperAnimation.durationSeconds();
            // The reload association plays at its authored speed. The weapon's
            // reload timer is not the animation duration (Uzi/Beretta differ).
            upperTime=state.weaponReloading?(reloadUsesAimHold?aimPoseTime:elapsed):elapsed+firePoseStart;
            const float end=state.weaponReloading?duration:firePoseEnd;
            if(!state.weaponReloading)state.weaponAimTime=aimPoseTime;
            if(!(state.weaponReloading&&reloadUsesAimHold)&&(end<=0||upperTime>=end)) {
                state.upperActive=false;action=false;
            }
        }
        const bool aiming=state.weaponAiming&&aimAction!=UINT32_MAX;
        const bool requested=aiming||action;
        if(requested&&!state.weaponAimWasActive&&state.weaponAimBlend==0)state.weaponAimTime=0;
        state.weaponAimWasActive=requested;
        // Native association blend deltas are amounts per second, rather than
        // a mask inferred from bone names. Play the raise segment, then hold
        // at CWeaponInfo's loop start until the next actual shot.
        state.weaponAimBlend=std::clamp(state.weaponAimBlend+(requested?8.0f:-8.0f)*delta,0.0f,1.0f);
        if(aiming)state.weaponAimTime=std::min(aimPoseTime,state.weaponAimTime+delta);
        if(action)upper=&upperAnimation;
        else if(state.weaponAimBlend>0&&aimAction!=UINT32_MAX&&upperAnimation.setActiveClipIndex(aimAction)) {
            upper=&upperAnimation;upperTime=std::min(state.weaponAimTime,aimPoseTime);partial=true;
        }
        if(upper)upperWeight=state.weaponAimBlend;
    }
    const float movingGaitWeight=state.gaitWeights[1]+state.gaitWeights[2]+state.gaitWeights[3];
    const bool movingWeapon=state.allowAimedLocomotion&&weaponUsesMovingAim&&upper&&
        (desired>0.0001f||movingGaitWeight>0.0001f);
    const float movementLength=std::hypot(state.movementForward,state.movementRight);
    if(movementLength>0.0001f) {
        state.weaponLocomotionForward=state.movementForward/movementLength;
        state.weaponLocomotionRight=state.movementRight/movementLength;
    }
    const bool movingPedestrian=state.distanceDrivenPhase&&desired>.001f&&movingGaitWeight>.0001f;
    const bool movingStrike=weaponPose.knife&&state.upperActive&&desired>.001f;
    if(movingPedestrian||movingStrike)partial=true;
    if(movingWeapon) {
        partial=true;
        state.poseTransition.key|=uint64_t(1)<<59;
    }
    std::vector<CModelPoint> bones;
    std::vector<CAnimationPoseLayer> associations;
    std::vector<uint16_t> nativeRootFlags;
    const float baseWeight=upper&&!partial?1.0f-upperWeight:1.0f;
    if(upper&&upperWeight>0) {
        CAnimationPoseLayer weaponLayer{upper,upperTime,upperWeight,partial};
        weaponLayer.upperBodyOnly=movingWeapon||movingPedestrian||movingStrike;
        if(!weaponPose.knife||state.upperActive)
            applyRageWeapon(weaponLayer,weaponPose,state.weaponReloading,false,aimPoseTime,firePoseStart,firePoseEnd);
        associations.push_back(weaponLayer);
        nativeRootFlags.push_back(upper->activeClipIndex()==aimAction?aimAssociationFlags:upperAssociationFlags);
    }
    {
        const uint32_t clips[]{idle,walk,run,sprint};
        const uint32_t movementIds[]{6u,2u,
            4u,5u};
        std::array<int32_t,2> directionGroups{locomotionGroup,locomotionGroup};
        std::array<float,2> directionWeights{1,0};
        const bool turning = (movingPedestrian||directionalTurning)&&!state.infectedLocomotion&&
            movementLength>.001f&&movingGaitWeight>.0001f&&
            (state.movementForward<0||std::abs(state.movementRight)>.01f*movementLength);
        const float forward = turning ? state.movementForward : state.weaponLocomotionForward;
        const float right = turning ? state.movementRight : state.weaponLocomotionRight;
        const bool militaryRun=playerAnimation&&state.nativeRunSprintGroup>=0;
        const bool customRun=playerAnimation&&runBank&&runBank->available()&&!militaryRun;
        if(movingWeapon||turning) {
            const auto direction=gaitDirection(state.gaitWeights,forward,right,customRun?runBank:nullptr);
            directionGroups=direction.groups;
            directionWeights=direction.weights;
        } else if(customRun) {
            const float total=std::abs(forward)+std::abs(right);
            if(total>0.0001f)directionWeights={std::abs(forward)/total,std::abs(right)/total};
        }
        const auto attachCarry=[&](CAnimationPoseLayer& layer,size_t index) {
            if(!runBank||!keepWeaponPose)return;
            const auto* carry=weaponPose.carry(index);
            if(!carry)return;
            layer.carry=carry;
            layer.carrySeconds=index?carry->secondsAt(state.locomotionPhase):
                std::fmod(std::max(0.f,seconds),carry->duration);
        };
        // # Blend the first forward step into the distance-driven walk cycle.
        float startWeight=0;
        if(!playerAnimation&&state.pedestrianWalkStartedAt>=0&&!turning&&!upper&&state.gaitWeights[1]>0) {
            const uint32_t id=7u;
            uint32_t group=uint32_t(locomotionGroup);
            uint32_t clip=groups.resolve(group,id,animation.clips());
            if(clip==UINT32_MAX) {group=0;clip=groups.resolve(group,id,animation.clips());}
            const float time=seconds-state.pedestrianWalkStartedAt;
            if(clip<animation.clips().size()&&time>=0&&time<animation.clips()[clip].duration) {
                auto tracks=locomotionTracks.find(clip);
                if(tracks==locomotionTracks.end()&&secondaryAnimation.setActiveClipIndex(clip)&&secondaryAnimation.hasDecodedMotion())
                    tracks=locomotionTracks.emplace(clip,secondaryAnimation.tracks()).first;
                if(tracks!=locomotionTracks.end()) {
                    startWeight=std::min(1.f,(animation.clips()[clip].duration-time)*8.f);
                    associations.push_back({&animation,time,startWeight*state.gaitWeights[1]*baseWeight,false,&tracks->second});
                    const auto* start=groups.find(group,id);
                    nativeRootFlags.push_back(start?start->flags:uint16_t(0));
                }
            } else state.pedestrianWalkStartedAt=-1;
        }
        bool retainNativeGrip=false;
        for(size_t index=0;index<4;++index) {
            const float weight=state.gaitWeights[index]*baseWeight*(index==1?1.f-startWeight:1.f);
            if(weight<=0||clips[index]==UINT32_MAX)continue;
            const bool militaryStride=militaryRun&&index>=2;
            const bool useRunning=customRun&&index>=2;
            const size_t directionCount=index>0&&!militaryStride&&(movingWeapon||turning||useRunning)?
                directionGroups.size():1u;
            for(size_t direction=0;direction<directionCount;++direction) {
                const float layerWeight=weight*(directionCount==1?1.0f:directionWeights[direction]);
                if(layerWeight<=0)continue;
                const unsigned walkDirection=direction==0?(forward<0?1u:0u):(right<0?2u:3u);
                const auto* donor=customRun&&index==1?runBank->walkFor(walkDirection):
                    useRunning?runBank->select(index==3,direction!=0,direction==0?forward:right):nullptr;
                // A custom armed stride gets its upper body from the actor's selected native weapon gait.
                uint32_t group=uint32_t(index==0||(donor&&keepWeaponPose&&!movingWeapon)?
                    locomotionGroup:directionGroups[direction]);
                if(militaryStride)group=uint32_t(state.nativeRunSprintGroup);
                uint32_t clip=group==uint32_t(locomotionGroup)?clips[index]:
                    groups.resolve(group,movementIds[index],animation.clips());
                auto tracks=locomotionTracks.find(clip);
                if(tracks==locomotionTracks.end()) {
                    if(clip!=UINT32_MAX&&secondaryAnimation.setActiveClipIndex(clip)&&secondaryAnimation.hasDecodedMotion())
                        tracks=locomotionTracks.emplace(clip,secondaryAnimation.tracks()).first;
                    else {
                        // Scripts or incomplete banks may lack one direction. Carry its weight on the actor's usual gait.
                        group=uint32_t(locomotionGroup);clip=clips[index];
                        tracks=locomotionTracks.find(clip);
                        if(tracks==locomotionTracks.end()) {
                            if(!secondaryAnimation.setActiveClipIndex(clip)||!secondaryAnimation.hasDecodedMotion()) {
                                error="The native locomotion association has no decoded motion.";return false;
                            }
                            tracks=locomotionTracks.emplace(clip,secondaryAnimation.tracks()).first;
                        }
                    }
                }
                const float duration=std::max(.001f,animation.clips()[clip].duration);
                // Align the planted leg of the PED side and reverse clips with
                // the forward gait before combining them on diagonals.
                float phase=state.locomotionPhase;
                if(group!=uint32_t(locomotionGroup)&&!donor&&!militaryStride) {
                    if(direction==0)phase+=index>=2?2.f/3.f:7.f/12.f;
                    else {
                        if(right<0)phase+=.5f;
                        if(index>=2)phase+=11.f/12.f;
                    }
                    phase=std::fmod(phase,1.f);
                }
                const float time=index==0?std::fmod(std::max(0.0f,seconds),duration):phase*duration;
                associations.push_back({&animation,time,layerWeight,false,&tracks->second});
                if(donor) {
                    auto& layer=associations.back();
                    layer.running=donor;
                    layer.runningSeconds=donor->secondsAt(state.locomotionPhase);
                    layer.keepWeaponPose=keepWeaponPose;
                }
                // Keep the same grip underneath partial aim/recoil and through
                // side steps. Only the leg donor changes with stick direction.
                if(!militaryStride)attachCarry(associations.back(),index);
                retainNativeGrip |= !militaryRun && turning && !upper && (keepWeaponPose||!playerAnimation) &&
                    group!=uint32_t(locomotionGroup);
                const auto* association=groups.find(group,movementIds[index]);
                if(!association)association=groups.find(0,movementIds[index]);
                nativeRootFlags.push_back(association?association->flags:uint16_t(0));
            }
        }
        if(retainNativeGrip) {
            // Native side-steps share the same relaxed arms for several weapon groups.
            // Reapply the selected armed gait above the hips while the feet follow the stick.
            for(auto& layer:associations)layer.lowerBodyOnly=true;
            for(size_t index=0;index<4;++index) {
                const float weight=state.gaitWeights[index];
                const auto tracks=locomotionTracks.find(clips[index]);
                if(weight<=0||tracks==locomotionTracks.end())continue;
                const float duration=std::max(.001f,animation.clips()[clips[index]].duration);
                const float time=index?state.locomotionPhase*duration:std::fmod(std::max(0.f,seconds),duration);
                associations.push_back({&animation,time,weight,false,&tracks->second,false,true});
                if(!militaryRun||index<2)attachCarry(associations.back(),index);
                nativeRootFlags.push_back(0);
            }
        }
    }
    // Native thighs descend from spine (tag 2). Keep that shared hip frame
    // on the gait; torso (tag 3) and its children retain the weapon action.
    CPedAimPose aim;
    aim.torsoTurn=torsoTurn;
    aim.torsoTurn.weight*=1.0f-upperWeight;
    setAimPose(model,state,delta,state.weaponAimBlend,aim);
    if(weaponPose.rifle&&upper&&!state.weaponReloading&&!aim.aiming) {
        aim.aiming=true;
        aim.weight=upperWeight;
        if(!state.weaponAimDirectionValid) {
            aim.pitch=0;
            aim.yaw=0;
            aim.hasModelTarget=false;
        }
    }
    if(weaponPose.clips&&motion<=ePedMotion::Sprint) {
        const unsigned stride=desired<=.03f?0u:unsigned(motion);
        const unsigned weapon=weaponPose.transitionGroup();
        state.poseTransition.key|=VcsMovement::poseKey(stride,weapon,upper!=nullptr,state.weaponReloading);
        state.poseTransition.blendRate=state.weaponReloading||upper?6.25f:4.8f;
    }
    aim.transition=&state.poseTransition;
    // Standing clips use the root to counterbalance the legs. Keep this sway
    // and correct the ankle after blending instead of freezing the pelvis.
    const bool standing=motion==ePedMotion::Idle&&desired<=.001f&&movingGaitWeight<=.0001f&&
        (!upper||!weaponIsMelee)&&!state.infectedLocomotion;
    if(movingPedestrian||standing)preparePedFootContacts(model,state,seconds,standing?0:state.measuredSpeed,aim);
    else state.footContacts={};
    // VCS encodes weight transfer in the gait's vertical root channel.
    // A different skin palette still needs that motion to reach the ground.
    const bool nativeRoot=model.hasNativePspSkinPalette()||
        (movingPedestrian&&model.modelKind()==eModelKind::PedModel&&!model.isDesktopRwDff());
    addVcsJawLayer(state,associations,nativeRootFlags);
    return SampleNativeWeaponAssociations(model,associations,aim,
        sourcePoints,points,bones,error,&state.boneFrames,nativeRoot?&nativeRootFlags:nullptr);
}

CPedMovement MoveGamePlayer(float x,float y,float heading,float cameraYaw,
    const CPadState& input,float seconds) {
    CPedMovement result{x,y,heading,ePedMotion::Idle};
    if (!std::isfinite(seconds) || seconds<=0 || !std::isfinite(cameraYaw)) return result;
    const float forward=input.forwardAmount();
    const float left=-input.horizontal();
    const float magnitude=std::sqrt(forward*forward+left*left);
    if (magnitude==0) return result;
    constexpr float radians=0.01745329251994329577f;
    const float yaw=cameraYaw*radians;
    const float dx=(std::cos(yaw)*forward-std::sin(yaw)*left)/magnitude;
    const float dy=(std::sin(yaw)*forward+std::cos(yaw)*left)/magnitude;
    const float distance=(input.sprinting?5.5f:input.running?3.8f:1.25f)*input.movementAmount()*std::min(seconds,0.1f);
    result.x+=dx*distance; result.y+=dy*distance;
    result.heading=std::atan2(dy,dx)/radians;
    result.motion=input.sprinting?ePedMotion::Sprint:input.running?ePedMotion::Run:ePedMotion::Walk;
    return result;
}

bool LoadGamePedestrian(const CDtzArchive& archive, const std::string& playerName,
    CModelFile& model, std::vector<RgbaImage>& images, std::vector<std::string>& textureNames,
    std::string& modelName, std::string& error) {
    images.clear(); textureNames.clear(); modelName.clear();
    const auto normalize=[](std::string name) {
        name=clipLower(name);
        const auto slash=name.find_last_of("/\\"); if(slash!=std::string::npos) name.erase(0,slash+1);
        const auto dot=name.find_last_of('.'); if(dot!=std::string::npos) name.resize(dot);
        return name;
    };
    const auto& entries=archive.dirEntries();
    for (size_t index=0;index<entries.size();++index) {
        const auto& entry=entries[index];
        if (entry.detectedExtension!=".mdl" || entry.name==playerName) continue;
        std::vector<uint8_t> bytes;
        CModelFile candidate;
        if (!archive.extractDirEntryBytes(index,bytes,error) ||
            !candidate.loadFromMemory(bytes,std::wstring(entry.name.begin(),entry.name.end()),error)) {
            if (fatalPs2PacketError(error)) return false;
            continue;
        }
        if (candidate.modelKind()!=eModelKind::PedModel || candidate.armatureBones().empty() ||
            candidate.previewPoints().empty() || candidate.previewTriangles().empty()) continue;
        std::vector<std::string> required;
        for (const auto& name:candidate.previewMaterialTextureNames()) if(!name.empty()) required.push_back(normalize(name));
        for (const auto& name:candidate.previewMaterialEnvironmentNames()) if(!name.empty()) required.push_back(normalize(name));
        for (const auto& name:candidate.textureNameHints()) if(!name.empty()) required.push_back(normalize(name));
        for (size_t textureIndex=0;textureIndex<entries.size();++textureIndex) {
            const auto& textureEntry=entries[textureIndex];
            if (textureEntry.detectedExtension!=".chk" && textureEntry.detectedExtension!=".xtx") continue;
            LeedsTextureArchive textures;
            if (!archive.extractDirEntryBytes(textureIndex,bytes,error) ||
                !textures.loadFromMemory(bytes,LeedsPlatform::Auto,error,std::wstring(textureEntry.name.begin(),textureEntry.name.end()))) continue;
            bool matches=false;
            for (const auto& raster:textures.textures())
                if (std::find(required.begin(),required.end(),normalize(raster.name))!=required.end()) matches=true;
            if (!matches && !(required.empty() && normalize(entry.name)==normalize(textureEntry.name))) continue;
            for (size_t raster=0;raster<textures.textures().size();++raster) {
                RgbaImage image;
                if (!textures.decodeTexture(raster,image,error) || image.rgba.empty()) continue;
                textureNames.push_back(clipLower(textures.textures()[raster].name));
                images.push_back(std::move(image));
            }
            if (images.empty()) continue;
            model=std::move(candidate);modelName=entry.name;error.clear();return true;
        }
    }
    error="No other readable pedestrian model with matching textures was found.";return false;
}

float PedModelForwardAngle(const CModelFile& model) {
    float nativeForward=90.0f;
    if(NativeAnimationForwardAngle(model,nativeForward))return nativeForward;
    const CModelBone* left = nullptr;
    const CModelBone* right = nullptr;
    auto normalize = [](std::string name) {
        name = clipLower(name);
        const auto prefix = name.find("bip01_");
        if (prefix != std::string::npos) name.erase(prefix, 6);
        return name;
    };
    for (const auto& bone : model.armatureBones()) {
        if (!bone.hasPreviewPosition) continue;
        const auto name = normalize(bone.name);
        if ((name == "l_clavicle" || name == "l_upperarm") && !left) left = &bone;
        if ((name == "r_clavicle" || name == "r_upperarm") && !right) right = &bone;
    }
    if (left && right) {
        const float sideX = right->previewPosition.x - left->previewPosition.x;
        const float sideY = right->previewPosition.y - left->previewPosition.y;
        if (std::isfinite(sideX) && std::isfinite(sideY) && std::hypot(sideX, sideY) > 0.001f)
            return std::atan2(sideX, -sideY) * 57.295779513f;
    }
    return 90.0f;
}

CGameCamera MoveGameCamera(float yaw, float pitch, float playerHeading,
    const CCameraInput& input, float seconds) {
    CGameCamera result{yaw, pitch};
    if (!std::isfinite(yaw) || !std::isfinite(pitch) || !std::isfinite(seconds) || seconds <= 0)
        return result;
    const float dt = std::min(seconds, 0.1f);
    const float horizontal = float(input.right) - float(input.left);
    const float vertical = float(input.up) - float(input.down);
    result.yaw -= horizontal * 105.0f * dt;
    result.pitch -= vertical * 63.0f * dt;
    if (std::isfinite(input.yawDelta)) result.yaw += std::clamp(input.yawDelta, -360.0f, 360.0f);
    if (std::isfinite(input.pitchDelta)) result.pitch += std::clamp(input.pitchDelta, -180.0f, 180.0f);
    if (input.refocus && horizontal == 0 && vertical == 0 &&
        input.yawDelta == 0 && input.pitchDelta == 0 && std::isfinite(playerHeading)) {
        const float blend = 1.0f - std::exp(-10.0f * dt);
        result.yaw += std::remainder(playerHeading - result.yaw, 360.0f) * blend;
        result.pitch += (15.0f - result.pitch) * blend;
    }
    result.yaw = std::remainder(result.yaw, 360.0f);
    result.pitch = std::max(-45.0f, std::min(89.5f, result.pitch));
    return result;
}

namespace {
std::string populationTextureName(std::string name) {
    name=clipLower(name);
    const auto slash=name.find_last_of("/\\");
    if(slash!=std::string::npos) name.erase(0,slash+1);
    const auto dot=name.find_last_of('.');
    if (dot != std::string::npos) {
        const auto extension=name.substr(dot);
        if (extension==".mdl" || extension==".dff" || extension==".xtx" ||
            extension==".chk" || extension==".txd" || extension==".png" ||
            extension==".bmp" || extension==".tga" || extension==".dds" ||
            extension==".jpg" || extension==".jpeg") name.resize(dot);
    }
    return name;
}
uint64_t populationGeometryIdentity(const CModelFile& model) {
    uint64_t hash=1469598103934665603ull;
    const auto add=[&](const void* data,size_t size) {
        const auto* bytes=static_cast<const uint8_t*>(data);
        for(size_t index=0;index<size;++index) { hash^=bytes[index]; hash*=1099511628211ull; }
    };
    for(const auto& point:model.previewPoints()) {
        add(&point.x,sizeof(point.x));add(&point.y,sizeof(point.y));add(&point.z,sizeof(point.z));
    }
    for(const auto& triangle:model.previewTriangles()) {
        add(&triangle.a,sizeof(triangle.a));add(&triangle.b,sizeof(triangle.b));add(&triangle.c,sizeof(triangle.c));
    }
    return hash;
}
}

static bool ApplyHdCharacterTextures(CGameModel& asset,
    const std::filesystem::path& root,bool psp) {
    const auto stem=HdCharacterStem(asset.name);
    if(root.empty()||stem.empty()||asset.images.size()!=asset.textureNames.size())return false;
    const auto path=root/"materials"/(psp?"PSP":"PS2")/(stem+".xtx");
    LeedsTextureArchive dictionary;
    std::string error;
    if(!dictionary.loadFromFile(path.wstring(),psp?LeedsPlatform::Psp:LeedsPlatform::Ps2,error))return false;

    std::map<std::string,size_t> rasters;
    for(size_t index=0;index<dictionary.textures().size();++index)
        rasters.emplace(ActorTextureName(dictionary.textures()[index].name),index);

    std::map<std::string,size_t> slots;
    for(size_t index=0;index<asset.textureNames.size();++index)
        slots.emplace(ActorTextureName(asset.textureNames[index]),index);
    const auto install=[&](const std::string& name,RgbaImage image) {
        const auto slot=slots.find(name);
        if(slot==slots.end()) {
            asset.textureNames.push_back(name);
            asset.images.push_back(std::move(image));
        } else {
            asset.images[slot->second]=std::move(image);
        }
    };

    std::set<std::string> materials;
    for(size_t index=0;index<asset.model.previewMaterialTextureNames().size();++index) {
        const auto name=ActorTextureName(MaterialTextureName(asset.model,index));
        if(!name.empty()&&ActorDiffuseTextureAllowed(name,true))materials.insert(name);
    }
    bool changed=false;
    for(const auto& name:materials) {
        const auto diffuse=rasters.find(name);
        const auto normal=rasters.find(name+"_n");
        if(diffuse==rasters.end()||normal==rasters.end())continue;
        RgbaImage colorImage,normalImage;
        if(!dictionary.decodeTexture(diffuse->second,colorImage,error)||
            !dictionary.decodeTexture(normal->second,normalImage,error)||
            colorImage.rgba.empty()||normalImage.rgba.empty()||
            colorImage.width!=normalImage.width||colorImage.height!=normalImage.height)continue;
        HdNormals::enhance(normal->first,normalImage);
        install(diffuse->first,std::move(colorImage));
        install(normal->first,std::move(normalImage));
        changed=true;
    }
    return changed;
}

bool SetHdCharacter(CGameModel& asset,eDtzGameVariant game,bool psp,
    const std::filesystem::path& root,bool enabled,bool hdTextures) {
    if(game!=eDtzGameVariant::Vcs||asset.model.modelKind()!=eModelKind::PedModel)return false;
    if(!enabled&&!hdTextures) {
        if(!asset.standardCharacter)return false;
        const auto original=asset.standardCharacter;
        asset=*original;
        return true;
    }
    if(asset.standardCharacter)return false;
    CGameModel replacement;
    const bool hdModel=enabled&&ReadHdCharacter(root,game,psp,asset.name,replacement);
    if(hdModel) {
        replacement.pedStats=asset.pedStats;
        replacement.geometryIdentity=populationGeometryIdentity(replacement.model);
    } else {
        if(!hdTextures)return false;
        replacement=asset;
    }
    const bool upgraded=hdTextures&&ApplyHdCharacterTextures(replacement,root,psp);
    if(!hdModel&&!upgraded)return false;
    replacement.standardCharacter=std::make_shared<CGameModel>(std::move(asset));
    asset=std::move(replacement);
    return true;
}

static void LoadGameAssetTextures(const CDtzArchive& archive,
    std::vector<CGameModel>& candidates,std::string& error) {
    const auto& entries=archive.dirEntries();
    constexpr uint64_t maximumTextureArchiveBytes=16u*1024u*1024u;
    std::map<std::string,std::vector<size_t>> required;
    std::map<std::string,std::vector<size_t>> optionalNormalMaps;
    std::map<std::string,std::vector<size_t>> modelStems;
    for(size_t index=0;index<candidates.size();++index) {
        modelStems[populationTextureName(candidates[index].name)].push_back(index);
        const auto& model=candidates[index].model;
        for(size_t material=0;material<model.previewMaterialTextureNames().size();++material) {
            const auto name=MaterialTextureName(model,material);
            if(!name.empty()&&name.front()!='<') {
                const auto normalized = populationTextureName(name);
                required[normalized].push_back(index);
                if(!normalized.empty()&&ActorDiffuseTextureAllowed(normalized,true)) {
                    optionalNormalMaps[normalized+"_n"].push_back(index);
                    optionalNormalMaps[normalized+"_bump"].push_back(index);
                    optionalNormalMaps[normalized+"_height"].push_back(index);
                    if(model.modelKind()==eModelKind::PedModel||model.modelKind()==eModelKind::CutsceneModel)
                        optionalNormalMaps[normalized+"_micro_n"].push_back(index);
                }
            }
        }
        for(const auto& name:candidates[index].model.previewMaterialEnvironmentNames())
            if(!name.empty()) required[populationTextureName(name)].push_back(index);
        for(const auto& name:candidates[index].model.textureNameHints())
            if(!name.empty()&&name.front()!='<') required[populationTextureName(name)].push_back(index);
    }
    std::vector<size_t> textureBytes(candidates.size(),0);
    std::vector<std::map<std::string,unsigned>> texturePriority(candidates.size());
    constexpr size_t maximumModelTextureBytes=24u*1024u*1024u;
    constexpr size_t maximumPopulationTextureBytes=256u*1024u*1024u;
    size_t totalTextureBytes=0;
    const auto assignRaster=[&](const std::string& sourceName,const std::string& rasterName,
        const RgbaImage& image) {
        if(image.width<=0||image.height<=0||
            image.rgba.size()!=size_t(image.width)*size_t(image.height)*4u)return;
        const size_t imageBytes=rgbaImageDecodedBytes(image);
        const std::string name=populationTextureName(rasterName);
        if(name.empty())return;
        std::set<size_t> recipients;
        const auto companion=modelStems.find(populationTextureName(sourceName));
        if(companion!=modelStems.end())recipients.insert(companion->second.begin(),companion->second.end());
        const auto named=required.find(name);
        if(named!=required.end())recipients.insert(named->second.begin(),named->second.end());
        const auto normal=optionalNormalMaps.find(name);
        if(normal!=optionalNormalMaps.end())recipients.insert(normal->second.begin(),normal->second.end());
        for(const size_t assetIndex:recipients) {
            auto& asset=candidates[assetIndex];
            const bool owner=companion!=modelStems.end()&&
                std::find(companion->second.begin(),companion->second.end(),assetIndex)!=companion->second.end();
            const unsigned priority=owner?2:1;
            if(texturePriority[assetIndex][name]>=priority)continue;
            const auto existing=std::find(asset.textureNames.begin(),asset.textureNames.end(),name);
            const size_t raster=size_t(existing-asset.textureNames.begin());
            const size_t previous=existing==asset.textureNames.end()?0:rgbaImageDecodedBytes(asset.images[raster]);
            const size_t assetBytes=textureBytes[assetIndex]-previous;
            const size_t populationBytes=totalTextureBytes-previous;
            if(imageBytes>maximumModelTextureBytes||
                assetBytes>maximumModelTextureBytes-imageBytes||
                imageBytes>maximumPopulationTextureBytes-populationBytes)continue;
            textureBytes[assetIndex]=assetBytes+imageBytes;
            totalTextureBytes=populationBytes+imageBytes;
            texturePriority[assetIndex][name]=priority;
            if(existing==asset.textureNames.end()) {asset.images.push_back(image);asset.textureNames.push_back(name);}
            else asset.images[raster]=image;
        }
    };
    std::vector<size_t> textureOrder;
    std::vector<size_t> sharedTextureOrder;
    textureOrder.reserve(entries.size());
    sharedTextureOrder.reserve(entries.size());
    for(size_t index=0;index<entries.size();++index) {
        const auto& entry=entries[index];
        if(entry.detectedExtension!=".chk"&&entry.detectedExtension!=".xtx"&&
            entry.detectedExtension!=".txd")continue;
        if(entry.byteLength>maximumTextureArchiveBytes)continue;
        if(modelStems.count(populationTextureName(entry.name)))
            textureOrder.push_back(index);
        else sharedTextureOrder.push_back(index);
    }
    textureOrder.insert(textureOrder.end(),sharedTextureOrder.begin(),sharedTextureOrder.end());
    const auto missingRequiredRaster=[&]() {
        for(const auto& request:required) {
            for(const size_t owner:request.second) {
                const auto& names=candidates[owner].textureNames;
                if(std::find(names.begin(),names.end(),request.first)==names.end())
                    return true;
            }
        }
        return false;
    };
    for(size_t index:textureOrder) {
        const auto& entry=entries[index];
        const auto fileModels=modelStems.find(populationTextureName(entry.name));
        // Model-owned dictionaries are consumed first. Once every referenced
        // material has been resolved, opening unrelated CHK/XTX archives adds
        // no usable rasters and needlessly decompresses large IMG segments.
        if(fileModels==modelStems.end()&&!missingRequiredRaster())break;
        std::string_view view;
        if (!archive.viewDirEntryBytes(index, view, error)) continue;
        if (fileModels == modelStems.end() && !LeedsTextureArchive::mayContainRaster(view, [&](std::string_view name) {
            const auto normalized = populationTextureName(std::string(name));
            return required.count(normalized) || optionalNormalMaps.count(normalized);
        })) continue;
        const auto* first = reinterpret_cast<const uint8_t*>(view.data());
        const std::vector<uint8_t> bytes(first, first + view.size());
        LeedsTextureArchive textures;
        if (!textures.loadFromMemory(bytes, LeedsPlatform::Auto, error)) continue;
        for(size_t raster=0;raster<textures.textures().size();++raster) {
            const auto& source=textures.textures()[raster];
            const std::string name=populationTextureName(source.name);
            const auto found=required.find(name);
            if(found==required.end()&&optionalNormalMaps.count(name)==0&&fileModels==modelStems.end()) continue;
            if(source.width<=0||source.height<=0||source.width>2048||source.height>2048||
                uint64_t(source.width)*uint64_t(source.height)*4u>16u*1024u*1024u)continue;
            RgbaImage image;
            if(!textures.decodeTexture(raster,image,error)||image.rgba.empty()) continue;
            assignRaster(entry.name,name,image);
        }
    }
    // Retail PS2 can keep vehicle rasters in GAME.DTZ's native RslTexture
    // dictionaries rather than exposing a companion CHK/XTX in the IMG.
    // Resolve those dictionaries by their material names as well as their
    // model/dictionary name; carcols RGBA values are not raster textures.
    const auto& dtz=archive.unpackedBytes();
    const auto word=[&](size_t offset)->uint32_t {
        if(offset>dtz.size()||dtz.size()-offset<4)return 0;
        return uint32_t(dtz[offset])|(uint32_t(dtz[offset+1])<<8)|
            (uint32_t(dtz[offset+2])<<16)|(uint32_t(dtz[offset+3])<<24);
    };
    const uint32_t textureTable=word(0x60);
    if(textureTable&&uint64_t(textureTable)+12<=dtz.size()) {
        const uint32_t rows=word(textureTable);
        const uint32_t count=word(size_t(textureTable)+8);
        if(rows&&count&&count<=4096&&uint64_t(rows)+uint64_t(count)*28<=dtz.size()) {
            std::set<std::string> wantedNames;
            for(const auto& item:required)wantedNames.insert(item.first);
            for(const auto& item:optionalNormalMaps)wantedNames.insert(item.first);
            unsigned dictionariesDecoded=0;
            for(uint32_t index=0;index<count&&dictionariesDecoded<512;++index) {
                const size_t row=size_t(rows)+size_t(index)*28;
                std::string dictionaryName;
                for(size_t letter=0;letter<20&&dtz[row+8+letter];++letter) {
                    const unsigned char character=dtz[row+8+letter];
                    if(character<32||character>126) {dictionaryName.clear();break;}
                    dictionaryName.push_back(char(character));
                }
                const uint32_t dictionary=word(row);
                if(!dictionary||dictionaryName.empty())continue;
                ++dictionariesDecoded;
                const bool matchingModel=modelStems.count(populationTextureName(dictionaryName))!=0;
                // An unrelated RslTexture dictionary may hold hundreds of
                // rasters. Inspect every name, but decode only material names
                // actually required by a loaded actor or vehicle.
                const auto* filter=matchingModel?nullptr:&wantedNames;
                for(const auto& native:DecodeNativeTextureDictionary(
                    dtz,dictionary,archive.gameVariant()==eDtzGameVariant::Vcs,
                    filter,matchingModel?24u*1024u*1024u:16u*1024u*1024u)) {
                    if(required.count(populationTextureName(native.name))||
                       optionalNormalMaps.count(populationTextureName(native.name))||
                       modelStems.count(populationTextureName(dictionaryName)))
                        assignRaster(dictionaryName,native.name,native.image);
                }
            }
        }
    }
}

// Resolve only authored wheel IDs. Shared ownership follows loaded vehicle assets.
static bool LoadSharedVehicleWheels(const CDtzArchive& archive,
    std::vector<CGameModel>& vehicles, std::string& error) {
    const bool vcs=archive.gameVariant()==eDtzGameVariant::Vcs;
    std::map<int,std::shared_ptr<CGameModel>> loaded;
    for(auto& vehicle:vehicles) {
        auto& definition=vehicle.vehicleDefinition;
        // TOPFUN has a null COL pointer on both VCS discs. Its handling row,
        // wheel scales and lamp, seat and exhaust dummies match the Rumpo.
        if((definition.modelId==242)&&!definition.collision) {
            const auto rumpo=DecodeVehicleDefinition(archive.unpackedBytes(),224,true);
            if(rumpo.wheelScale==definition.wheelScale&&rumpo.rearWheelScale==definition.rearWheelScale&&
                rumpo.dummyPositions==definition.dummyPositions)definition.collision=rumpo.collision;
        }
        const int id=definition.wheelModelId;
        if(id<=0||!definition.hasNativeSuspension)continue;
        auto found=loaded.find(id);
        if(found==loaded.end()) {
            CGameModel wheel;std::string diagnostic;
            if(!wheel.model.loadNativeSimpleModel(archive.unpackedBytes(),uint32_t(id),diagnostic,vcs)) {
                if (fatalPs2PacketError(diagnostic)) { error = diagnostic; return false; }
                loaded[id]=nullptr;continue;
            }
            wheel.name="wheel_"+std::to_string(id);wheel.materialColors=wheel.model.previewMaterialColors();
            std::vector<CGameModel> textures;textures.push_back(std::move(wheel));
            LoadGameAssetTextures(archive,textures,diagnostic);
            loaded[id]=std::make_shared<CGameModel>(std::move(textures.front()));
            found=loaded.find(id);
        }
        vehicle.sharedWheel=found->second;
        if(vehicle.sharedWheel)
            SetupVehicleTyreGeometry(vehicle.vehicleDefinition,vehicle.sharedWheel->model,true);
    }
    return true;
}

static void ApplyNativePspDefaultVehiclePaint(const CDtzArchive& archive,
    CGameModel& asset) {
    if (!archive.isPsp() ||
        !asset.vehicleDefinition.colors.empty()) return;
    // Native ChooseVehicleColour 0x29DCC8 supplies this RGBA when the set count is zero.
    const auto& slots = asset.vehicleDefinition.materialPaintSlots;
    for (size_t material = 0; material < slots.size() && material < asset.materialColors.size(); ++material)
        if (slots[material] >= 0) asset.materialColors[material] = 0xFF050505u;
}

namespace {
bool setupVcsJetSkiChassis(CVehicleDefinition&,const CModelFile&,std::string&);

bool readBonusCarFile(const std::string& name,std::vector<uint8_t>& bytes,std::string& error) {
    const auto relative=std::filesystem::path("vcs")/"extended_cars"/name;
    const auto read=[&](const std::filesystem::path& root) {
        const auto path=(root/relative).u8string();
        std::unique_ptr<SDL_RWops,decltype(&SDL_RWclose)> file(SDL_RWFromFile(path.c_str(),"rb"),SDL_RWclose);
        if(!file)return false;
        const auto size=SDL_RWsize(file.get());
        if(size<=0||size>8*1024*1024)return false;
        bytes.resize(size_t(size));
        return SDL_RWread(file.get(),bytes.data(),1,bytes.size())==bytes.size();
    };
#if defined(__ANDROID__)
    if(read({}))return true;
#else
    std::unique_ptr<char,decltype(&SDL_free)> base(SDL_GetBasePath(),SDL_free);
    if((base&&read(std::filesystem::u8path(base.get())/"assets"))||read("assets"))return true;
#endif
    error="Missing or unreadable Extended + SA vehicle asset: "+name;
    return false;
}

bool loadBonusCar(const CDtzArchive& archive,const CVcsBonusCar& car,
    CGameModel& asset,std::string& error) {
    const std::string stem=car.stem;
    std::vector<uint8_t> bytes;
    if(!readBonusCarFile(stem+".dat",bytes,error))return false;
    // Each converted model-info table holds one VCS row with local COL and
    // handling offsets. Only references into the active game's banks are shared.
    auto& definition=asset.vehicleDefinition;
    definition=DecodeVehicleDefinition(bytes,0,true);
    if(definition.modelNameHash!=car.nameHash||definition.domain!=eVehicleDomain::Road||
        definition.nativeType!=0||!definition.hasNativeHandling||!definition.hasNativeDummies||
        !definition.collision||definition.colors.empty()||definition.wheelModelId<=0) {
        error="Invalid Extended + SA vehicle definition: "+stem;
        return false;
    }
    const auto platform=DecodeVehicleDefinition(archive.unpackedBytes(),car.audioModel,true);
    definition.modelId=car.modelId;
    definition.handlingPointer=0;
    definition.pspCollision=archive.isPsp();
    definition.tyreAdhesion=platform.tyreAdhesion;
    definition.surfaceAdhesion=platform.surfaceAdhesion;
    definition.hasNativeSurfaceAdhesion=platform.hasNativeSurfaceAdhesion;
    definition.nativeDoorRoots=platform.nativeDoorRoots;
    definition.hasNativeDoorRoots=platform.hasNativeDoorRoots;
    definition.hasNativeAudio=platform.hasNativeAudio;
    definition.audioBank=platform.audioBank;
    definition.accelerationSample=platform.accelerationSample;
    definition.hornSample=platform.hornSample;
    definition.hornFrequency=platform.hornFrequency;
    definition.doorSoundType=platform.doorSoundType;
    asset.vehicleDomain=definition.domain;
    asset.name=stem+".mdl";
    if(!readBonusCarFile(asset.name,bytes,error)||
        !asset.model.loadNativeVehicleFromMemory(bytes,std::filesystem::path(asset.name).wstring(),error))return false;
    if(asset.model.modelKind()!=eModelKind::VehicleModel||asset.model.previewTriangles().empty()||
        !SetupVehicleSuspension(definition,asset.model)) {
        error="Invalid Extended + SA vehicle geometry or wheel frames: "+asset.name;
        return false;
    }
    asset.materialColors=asset.model.previewMaterialColors();
    definition.extraComponentCount=int8_t(NativeVehicleExtraCount(asset.model.rawBytes()));
    definition.materialPaintSlots=asset.model.vehicleMaterialPaintSlots(true);
    asset.geometryIdentity=populationGeometryIdentity(asset.model);

    // Use the paired dictionary exclusively. A VCS namesake in the IMG must
    // never replace this car's paint, stripes or glass.
    const std::string dictionary=stem+(archive.isPsp()?".psp.xtx":".ps2.xtx");
    LeedsTextureArchive textures;
    if(!readBonusCarFile(dictionary,bytes,error)||!textures.loadFromMemory(bytes,
        archive.isPsp()?LeedsPlatform::Psp:LeedsPlatform::Ps2,error,std::filesystem::path(dictionary).wstring()))return false;
    size_t remaining=24u*1024u*1024u;
    for(size_t index=0;index<textures.textures().size();++index) {
        const auto& raster=textures.textures()[index];
        if(raster.width<=0||raster.height<=0||uint64_t(raster.width)*raster.height>remaining/4) {
            error="Invalid Extended + SA vehicle texture dimensions: "+dictionary;
            return false;
        }
        RgbaImage image;
        if(!textures.decodeTexture(index,image,error)||image.rgba.empty())return false;
        const auto size=rgbaImageDecodedBytes(image);
        if(size>remaining) {error="Vehicle textures exceed the model allocation budget.";return false;}
        remaining-=size;
        asset.textureNames.push_back(populationTextureName(raster.name));
        asset.images.push_back(std::move(image));
    }
    if(asset.images.empty()) {error="Empty Extended + SA vehicle dictionary: "+dictionary;return false;}
    return true;
}
}

bool LoadGamePopulation(const CDtzArchive& archive,
    const CModelFile& player,const std::string& playerName,
    std::vector<CGameModel>& pedestrians,
    std::vector<CGameModel>& vehicles,std::string& error,bool extendedAndSaFeatures) {
    pedestrians.clear();vehicles.clear();
    std::vector<CGameModel> candidates;
    std::set<uint64_t> identities{populationGeometryIdentity(player)};
    const auto& entries=archive.dirEntries();
    // Residency is limited by bytes. Population counts come from native zones
    // and pools rather than requiring a demonstration cast of fixed size.
    constexpr uint64_t maximumModelArchiveBytes=8u*1024u*1024u;
    constexpr size_t maximumGeometryBytes=128u*1024u*1024u;
    size_t geometryBytes=0;
    std::vector<size_t> order(entries.size());
    for(size_t index=0;index<order.size();++index) order[index]=index;
    std::stable_sort(order.begin(),order.end(),[&](size_t left,size_t right) {
        return entries[left].streamingIndex<entries[right].streamingIndex;
    });
    std::vector<std::array<uint32_t,16>> groups;
    std::string groupError;
    const bool authoredGroups=DecodePedestrianGroups(archive.unpackedBytes(),
        archive.gameVariant()==eDtzGameVariant::Vcs,groups,groupError);
    std::set<uint32_t> ambientModels;
    for(const auto& group:groups)ambientModels.insert(group.begin(),group.end());
    const auto ambientCivilian=[&](const CDtzDirEntry& entry) {
        const auto& data=archive.unpackedBytes();
        const auto word=[&](size_t offset) -> uint32_t {
            if(offset>data.size()||data.size()-offset<4) return UINT32_MAX;
            return uint32_t(data[offset])|(uint32_t(data[offset+1])<<8)|(uint32_t(data[offset+2])<<16)|(uint32_t(data[offset+3])<<24);
        };
        const uint32_t table=word(0x3C);
        if(table==UINT32_MAX||entry.streamingIndex==UINT32_MAX||uint64_t(table)+uint64_t(entry.streamingIndex)*4+4>data.size()) return false;
        const uint32_t info=word(size_t(table)+size_t(entry.streamingIndex)*4);
        if(info==UINT32_MAX) return false;
        const uint32_t type=word(size_t(info)+0x34);
        if(type!=4&&type!=5) return false;
        if(authoredGroups)return ambientModels.count(entry.streamingIndex)!=0;
        const auto name=populationTextureName(entry.name);
        static const std::set<std::string> special={"army","soldier","military","cop","swat","fbi","player","plr",
            "vic","victor","vance","lance","louise","phil","jerry","marty","diaz","ricardo","reni","bryan",
            "forbes","gonzales","armando","diego","mendez","biker"};
        return !special.count(name)&&name.compare(0,3,"cs_")!=0&&name.compare(0,4,"cut_")!=0;
    };
    for(size_t index:order) {
        const auto& entry=entries[index];
        if(entry.detectedExtension!=".mdl" ||
            entry.byteLength>maximumModelArchiveBytes||
            populationTextureName(entry.name)==populationTextureName(playerName)) continue;
        const auto& native = archive.unpackedBytes();
        const auto nativeWord = [&](size_t offset) -> uint32_t {
            if (offset > native.size() || native.size() - offset < 4) return 0;
            return uint32_t(native[offset]) | (uint32_t(native[offset + 1]) << 8) |
                (uint32_t(native[offset + 2]) << 16) | (uint32_t(native[offset + 3]) << 24);
        };
        const uint32_t table = nativeWord(0x3C);
        if (table && entry.streamingIndex < nativeWord(0x38) &&
            uint64_t(table) + uint64_t(entry.streamingIndex) * 4 + 4 <= native.size()) {
            const uint32_t info = nativeWord(size_t(table) + size_t(entry.streamingIndex) * 4);
            if (info && uint64_t(info) + 0x11 <= native.size()) {
                const uint8_t kind = native[info + 0x10];
                if (kind != 6 && kind != 7) continue;
                if (kind == 7 && !ambientCivilian(entry)) continue;
            }
        }
        std::vector<uint8_t> bytes;
        CGameModel asset;
        try {
            if(!archive.extractDirEntryBytes(index,bytes,error) ||
                !asset.model.loadFromMemory(bytes,std::wstring(entry.name.begin(),entry.name.end()),error)) {
                if (fatalPs2PacketError(error)) return false;
                continue;
            }
        } catch(const std::bad_alloc&) {
            error="Out of memory while loading a retail pedestrian/vehicle MDL.";
            return false;
        } catch(const std::exception&) {
            // An unsupported retail model must not terminate the Win32 UI.
            continue;
        }
        const bool ped=asset.model.modelKind()==eModelKind::PedModel;
        const bool vehicle=asset.model.modelKind()==eModelKind::VehicleModel;
        if(ped)asset.pedStats=DecodePedStats(archive.unpackedBytes(),entry.streamingIndex,
            archive.gameVariant()==eDtzGameVariant::Vcs);
        if((!ped&&!vehicle)||(ped&&!ambientCivilian(entry))||
            asset.model.previewPoints().empty()||asset.model.previewTriangles().empty()||
            (ped&&asset.model.armatureBones().empty())) continue;
        if(vehicle) {
            asset.vehicleDefinition=DecodeVehicleDefinition(archive.unpackedBytes(),entry.streamingIndex,
                archive.gameVariant()==eDtzGameVariant::Vcs);
            asset.vehicleDefinition.pspCollision=archive.isPsp();
            asset.vehicleDefinition.extraComponentCount=int8_t(NativeVehicleExtraCount(asset.model.rawBytes()));
            asset.vehicleDefinition.previewRoot=asset.model.vehiclePreviewRootMatrix();
            asset.vehicleDefinition.materialPaintSlots=asset.model.vehicleMaterialPaintSlots(
                archive.gameVariant()==eDtzGameVariant::Vcs);
            if(!asset.model.previewPoints().empty()) {
                asset.vehicleDefinition.previewMinimumZ=asset.vehicleDefinition.previewMaximumZ=asset.model.previewPoints().front().z;
                for(const auto& point:asset.model.previewPoints()) {
                    asset.vehicleDefinition.previewMinimumZ=std::min(asset.vehicleDefinition.previewMinimumZ,point.z);
                    asset.vehicleDefinition.previewMaximumZ=std::max(asset.vehicleDefinition.previewMaximumZ,point.z);
                }
            }
            SetupVehicleSuspension(asset.vehicleDefinition,asset.model);
            if(!setupVcsJetSkiChassis(asset.vehicleDefinition,asset.model,error))return false;
            asset.vehicleDomain=VehicleDomain(archive.unpackedBytes(),entry.streamingIndex,
                archive.gameVariant()==eDtzGameVariant::Vcs);
            if(asset.vehicleDomain!=eVehicleDomain::Road &&
               asset.vehicleDomain!=eVehicleDomain::Water) continue;
        }
        const size_t bytesNeeded=asset.model.rawBytes().size()+
            asset.model.previewPoints().size()*sizeof(CModelPoint)+
            asset.model.previewTriangles().size()*sizeof(CModelTriangle)+
            asset.model.previewSkinWeights().size()*sizeof(CModelSkinWeights);
        if(bytesNeeded>maximumGeometryBytes-geometryBytes)continue;
        asset.materialColors=asset.model.previewMaterialColors();
        if (vehicle) ApplyNativePspDefaultVehiclePaint(archive, asset);
        asset.geometryIdentity=populationGeometryIdentity(asset.model);
        const bool nativeIdentity=(ped&&asset.pedStats.valid)||
            (vehicle&&asset.vehicleDefinition.modelId!=UINT32_MAX);
        if(!nativeIdentity&&!identities.insert(asset.geometryIdentity).second)continue;
        asset.name=entry.name;
        geometryBytes+=bytesNeeded;
        candidates.push_back(std::move(asset));
    }
    LoadGameAssetTextures(archive,candidates,error);
    for(auto& asset:candidates) {
        if(asset.images.empty()) continue;
        if(asset.model.modelKind()==eModelKind::PedModel)
            pedestrians.push_back(std::move(asset));
        else if(asset.model.modelKind()==eModelKind::VehicleModel)
            vehicles.push_back(std::move(asset));
    }
    if(pedestrians.empty()&&vehicles.empty()) {
        error="No textured native ambient pedestrian or vehicle models were found.";
        return false;
    }
    const bool viceCity = archive.gameVariant()==eDtzGameVariant::Vcs;
    if(extendedAndSaFeatures)for(const auto& car:VcsBonusCars) {
        CGameModel extra;
        std::string diagnostic;
        if(loadBonusCar(archive,car,extra,diagnostic))vehicles.push_back(std::move(extra));
    }
    if (!LoadSharedVehicleWheels(archive,vehicles,error)) return false;
    if(extendedAndSaFeatures)
        vehicles.erase(std::remove_if(vehicles.begin(),vehicles.end(),[](const auto& asset) {
            return VcsBonusCar(asset.vehicleDefinition.modelId)&&!asset.sharedWheel;
        }),vehicles.end());
    // Police aircraft are streamed separately from the random road population.
    const auto loadHelicopter = [&](const char* name) {
        uint32_t modelId=UINT32_MAX;
        if (!archive.findModelIdByName(name,modelId) ||
            std::any_of(vehicles.begin(),vehicles.end(),[&](const auto& asset) {
                return asset.vehicleDefinition.modelId==modelId;
            })) return;
        CGameModel aircraft;
        std::string detail;
        if (!LoadGameVehicle(archive,modelId,aircraft,detail)) return;
        const auto& definition=aircraft.vehicleDefinition;
        if (definition.domain==eVehicleDomain::Air && definition.hasNativeFlyingHandling &&
            definition.collision && (definition.nativeType==4))
            vehicles.push_back(std::move(aircraft));
    };
    {
        loadHelicopter("maverick");
        loadHelicopter("polmav");
    }
    error.clear();return true;
}

namespace {
bool setupVcsJetSkiChassis(CVehicleDefinition& definition,
    const CModelFile& model,std::string& error) {
    if(!definition.vcsJetSki())return true;
    CVcsJetSkiChassis chassis;std::string name;
    if(!model.vehicleComponentFrame(1,chassis.local,name,&chassis.parent,&chassis.pointMask)||
        !VcsJetSkiInverse(VcsJetSkiMatrixProduct(chassis.parent,chassis.local),
            chassis.inverseBind)) {
        error="Original VCS JetSki component1 hierarchy or geometry is unavailable.";return false;
    }
    chassis.available=true;definition.vcsJetSkiChassis=std::move(chassis);return true;
}
}

bool LoadGameVehicle(const CDtzArchive& archive,uint32_t modelId,
    CGameModel& asset,std::string& error,bool extendedAndSaFeatures) {
    CFrameTraceScope timing(VcsSubsystem(eSubsystem::AssetDecode));
    if(const auto* car=VcsBonusCar(modelId)) {
        if(!extendedAndSaFeatures) {
            error="This vehicle requires VCS Extended + SA.";
            return false;
        }
        std::vector<CGameModel> candidates(1);
        if(!loadBonusCar(archive,*car,candidates.front(),error)||
            !LoadSharedVehicleWheels(archive,candidates,error))return false;
        if(!candidates.front().sharedWheel) {error="Missing VCS shared wheel model.";return false;}
        asset=std::move(candidates.front());
        error.clear();
        return true;
    }
    size_t index=0;std::string name;
    if(!archive.findModelDirEntryByModelId(modelId,index,name)) {error="Requested retail vehicle model is absent.";return false;}
    const auto& entry=archive.dirEntries()[index];
    if(entry.byteLength>8u*1024u*1024u) {error="Requested vehicle exceeds the model allocation budget.";return false;}
    std::vector<uint8_t> bytes;CGameModel candidate;
    if(!archive.extractDirEntryBytes(index,bytes,error))return false;
    const bool vcs=archive.gameVariant()==eDtzGameVariant::Vcs;
    candidate.vehicleDefinition=DecodeVehicleDefinition(archive.unpackedBytes(),modelId,vcs);
            candidate.vehicleDefinition.pspCollision=archive.isPsp();
    // Native boat model-info selects the full vehicle clump, independent of
    // frame-name hints or whichever atomic happens to occur first in the file.
    const bool nativeBoat=candidate.vehicleDefinition.domain==eVehicleDomain::Water&&
        (candidate.vehicleDefinition.nativeType==1||(candidate.vehicleDefinition.nativeType==2))&&
        bytes.size()>=4&&bytes[0]=='l'&&bytes[1]=='d'&&bytes[2]=='m'&&bytes[3]==0;
    const auto displayName=std::wstring(name.begin(),name.end());
    if(!(nativeBoat?candidate.model.loadNativeVehicleFromMemory(bytes,displayName,error):
        candidate.model.loadFromMemory(bytes,displayName,error)))return false;
    if(candidate.model.modelKind()!=eModelKind::VehicleModel||
        candidate.model.previewPoints().empty()||candidate.model.previewTriangles().empty()) {
        error="Requested model is not a decoded vehicle.";return false;
    }
    candidate.name=name;
    candidate.vehicleDefinition.extraComponentCount=int8_t(NativeVehicleExtraCount(candidate.model.rawBytes()));
    candidate.vehicleDefinition.previewRoot=candidate.model.vehiclePreviewRootMatrix();
    if(candidate.vehicleDefinition.domain==eVehicleDomain::Air &&
       candidate.vehicleDefinition.appearanceClass()==3) {
        const auto& points=candidate.model.previewPoints();
        const auto bounds=std::minmax_element(points.begin(),points.end(),
            [](const auto& a,const auto& b){return a.z<b.z;});
        candidate.vehicleDefinition.previewMinimumZ=bounds.first->z;
        candidate.vehicleDefinition.previewMaximumZ=bounds.second->z;
    }
    candidate.vehicleDefinition.materialPaintSlots=candidate.model.vehicleMaterialPaintSlots(
        archive.gameVariant()==eDtzGameVariant::Vcs);
    candidate.vehicleDomain=candidate.vehicleDefinition.domain;
    SetupVehicleSuspension(candidate.vehicleDefinition,candidate.model);
    if(!setupVcsJetSkiChassis(candidate.vehicleDefinition,candidate.model,error))return false;
    candidate.materialColors=candidate.model.previewMaterialColors();
    ApplyNativePspDefaultVehiclePaint(archive, candidate);
    candidate.geometryIdentity=populationGeometryIdentity(candidate.model);
    std::vector<CGameModel> candidates;candidates.push_back(std::move(candidate));
    LoadGameAssetTextures(archive,candidates,error);
    if(candidates.front().images.empty()) {error="Requested vehicle has no resolved retail textures.";return false;}
    if (!LoadSharedVehicleWheels(archive,candidates,error)) return false;
    asset=std::move(candidates.front());error.clear();return true;
}

namespace {
std::wstring retailLower(std::wstring value) {
    std::transform(value.begin(),value.end(),value.begin(),[](wchar_t character) {
        return wchar_t(std::towlower(character));
    });
    return value;
}
bool retailAssetFolder(const std::filesystem::path& path) {
    static const std::set<std::wstring> names={
        L"audio",L"chk",L"configs",L"frontend",L"icons",L"mall",L"mc0",L"mc1",L"modules",
        L"movies",L"ps2",L"psp",L"psphr",L"txd",L"splash",L"scripts",L"data",L"models",
        L"usrdir",L"psp_game",L"rundata",L"beach",L"mainla",L"game",L"music",L"sfx",
        L"radio",L"speech",L"streams",L"effects",L"anim",L"animations",
        L"text",L"textures",L"cutscene",L"cutscenes",L"lvz",L"img",
        L"assets",L"files",L"maps",L"map",L"levels",L"level",
        L"interiors",L"areas",L"ipl",L"placements"
    };
    return names.count(retailLower(path.filename().wstring()))!=0;
}
std::filesystem::path retailGameRoot(const std::wstring& dtzPath,
    const std::wstring& worldPath,const std::wstring& scmPath=L"") {
    const auto& source=!dtzPath.empty()?dtzPath:!worldPath.empty()?worldPath:scmPath;
    if(source.empty())return {};
    std::error_code error;
    auto root=std::filesystem::absolute(std::filesystem::path(source),error).parent_path();
    if(error)return {};
    root=root.lexically_normal();
    for(unsigned level=0;level<6&&retailAssetFolder(root)&&retailLower(root.filename().wstring())!=L"game";++level) {
        const auto parent=root.parent_path();
        if(parent.empty()||parent==root||parent==parent.root_path())break;
        root=parent;
    }
    return root;
}
std::filesystem::path retailSubdirectory(std::filesystem::path root,
    const std::filesystem::path& suffix) {
    for(const auto& component:suffix) {
        if(component.empty()||component==L".")continue;
        std::error_code error;
        std::filesystem::directory_iterator cursor(root,
            std::filesystem::directory_options::skip_permission_denied,error),end;
        bool found=false;
        for(;!error&&cursor!=end;cursor.increment(error)) {
            if(retailLower(cursor->path().filename().wstring())!=retailLower(component.wstring())||
                !cursor->is_directory(error)||cursor->is_symlink(error))continue;
            root=cursor->path();found=true;break;
        }
        if(!found)return {};
    }
    return root;
}
}

bool FindRequiredGameScm(const std::wstring& dtzPath,const std::wstring& worldPath,
    bool vcs,std::wstring& result,std::string& error) {
    result.clear();
    const std::vector<std::filesystem::path> suffixes = std::vector<std::filesystem::path>{L"SCRIPTS",L"DATA",L"PSP_GAME/USRDIR/SCRIPTS",
            L"PSP_GAME/USRDIR/DATA",L"PSP_GAME/USRDIR",L""};
    std::vector<std::filesystem::path> roots;
    std::set<std::filesystem::path> visited;
    for(const auto& source:{dtzPath,worldPath}) {
        if(source.empty())continue;
        for(const auto& folder:NativeGameFolders(std::filesystem::path(source)))
            if(visited.insert(folder).second)roots.push_back(folder);
    }
    const auto gameRoot=retailGameRoot(dtzPath,worldPath);
    if(!gameRoot.empty())for(const auto& suffix:suffixes) {
        const auto candidate=retailSubdirectory(gameRoot,suffix);
        if(!candidate.empty()&&visited.insert(candidate).second)roots.push_back(candidate);
    }
    std::string firstRejected;
    for(const auto& root:roots) {
        std::error_code ec;
        std::filesystem::directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,ec),end;
        for(;!ec&&it!=end;it.increment(ec)) {
            const auto entry=*it;
            if(clipLower(entry.path().filename().string())!="main.scm"||!entry.is_regular_file(ec))continue;
            const auto effective = entry.path();
            CScriptFile script;
            std::string scriptError;
            if(!script.loadFromFile(effective.wstring(),scriptError,false)) {
                if(firstRejected.empty())firstRejected=effective.u8string()+": "+scriptError;
                continue;
            }
            if(!script.header().valid) {
                if(firstRejected.empty())firstRejected=effective.u8string()+": unrecognized retail SCM header";
                continue;
            }
            result=effective.wstring();error.clear();return true;
        }
    }
    error="Could not find MAIN.SCM in the game folders.";
    if(!firstRejected.empty())error+=" Rejected candidate: "+firstRejected;
    return false;
}

CRetailAssetIndex DiscoverRetailAssets(
    const std::wstring& dtzPath, const std::wstring& worldPath,
    const std::wstring& scmPath) {
    CRetailAssetIndex index;
    std::set<std::filesystem::path> directories;
    std::set<std::filesystem::path> inspected;
    constexpr size_t maximumFiles = 12000;
    for(const auto& source:{dtzPath,worldPath,scmPath}) {
        if(source.empty())continue;
        const auto root=retailGameRoot(source,L"");
        if(!root.empty())directories.insert(root);
    }
    if(directories.empty())return index;
    const auto lowercase=[](std::wstring value) {return retailLower(std::move(value));};
    const auto appendAsset = [&](const std::filesystem::path& logical,
        const std::filesystem::path& effective) {
        if(effective.empty())return false;
        const auto extension = lowercase(logical.extension().wstring());
        std::string group;
        if (extension == L".pmf" || extension == L".pss" || extension == L".mpg" || extension == L".mpeg") group = "Movie";
        else if (extension == L".vb" || extension == L".sdt" || extension == L".wav" ||
                 extension == L".at3" || extension == L".adx" || extension == L".vag" ||
                 extension == L".mp3" || extension == L".ogg" || extension == L".aa3" ||
                 extension == L".oma" || extension == L".raw" || extension == L".aac" ||
                 extension == L".m4a" || extension == L".wma" || extension == L".flac") group = "Audio";
        else if (extension == L".scm" || extension == L".gxt") group = "Script";
        else if (extension == L".dir" || extension == L".anim" || extension == L".cut" ||
                 extension == L".cam" || extension == L".ifp") group = "Animation";
        else if (extension == L".mdl" || extension == L".chk" || extension == L".xtx" ||
                 extension == L".img" || extension == L".lvz" || extension == L".dtz" ||
                 extension == L".dff" || extension == L".txd" || extension == L".ipl" || extension == L".enex") group = "World";
        if(group.empty())return false;
        if(!inspected.insert(effective.lexically_normal()).second)return false;
        std::error_code error;
        const auto bytes = std::filesystem::file_size(effective,error);
        if(error)return false;
        index.files.push_back({effective.wstring(),group,uint64_t(bytes)});
        if(group == "Movie")++index.movieCount;
        else if(group == "Audio")++index.audioCount;
        else if(group == "Script")++index.scriptCount;
        else ++index.modelCount;
        if(index.files.size() < maximumFiles)return false;
        index.truncated = true;
        return true;
    };
    for (const auto& directory : directories) {
        std::error_code ec;
        std::filesystem::recursive_directory_iterator cursor(directory,
            std::filesystem::directory_options::skip_permission_denied, ec), end;
        for (; !ec && cursor != end; cursor.increment(ec)) {
            if (cursor.depth() > 5) { cursor.disable_recursion_pending(); continue; }
            if (cursor.depth()==0&&cursor->is_directory(ec)&&!retailAssetFolder(cursor->path())) {
                cursor.disable_recursion_pending();continue;
            }
            if (cursor->is_symlink(ec)) { cursor.disable_recursion_pending(); continue; }
            if (!cursor->is_regular_file(ec)) continue;
            const auto original = cursor->path().lexically_normal();
            if(appendAsset(original,original))return index;
        }
    }
    std::sort(index.files.begin(), index.files.end(), [](const auto& first, const auto& second) {
        return first.path < second.path;
    });
    return index;
}

bool LoadGameWeapons(const CDtzArchive& archive,
    std::vector<CWeaponDefinition>& definitions,std::vector<CGameModel>& assets,
    std::string& diagnostic) {
    definitions={CWeaponDefinition{}};assets.clear();
    if ((archive.isPsp())) {
        // Keep the fists target action working when a native weapon table is
        // absent. The separate melee reach is not changed.
        definitions[0].nativeId=0;
        definitions[0].targetRange=5.0f;
    }
    const auto& bytes=archive.unpackedBytes();
    const auto word=[&](size_t offset) -> uint32_t {
        if(offset>bytes.size()||bytes.size()-offset<4) return 0;
        return uint32_t(bytes[offset])|(uint32_t(bytes[offset+1])<<8)|
            (uint32_t(bytes[offset+2])<<16)|(uint32_t(bytes[offset+3])<<24);
    };
    const auto real=[&](size_t offset) {
        const uint32_t bits=word(offset);float result=0;std::memcpy(&result,&bits,4);return result;
    };
    size_t table=0,stride=0,count=0;
    for(const auto& block:archive.dataBlocks()) {
        if(block.parser=="vcs-weapon-0x70-records"&&block.rowSize==0x70&&block.rowCount<=64) {
            table=block.offset;stride=block.rowSize;count=block.rowCount;break;
        }
    }
    if(!table) {diagnostic="No validated native weapon table; fists are available.";return false;}
    for(size_t row=0;row<count;++row) {
        const size_t base=table+row*stride;
        if(base>bytes.size()||bytes.size()-base<stride) break;
        const size_t shift=4;
        const int fireType=int32_t(word(base+shift));
        const bool nativeCamera=fireType==4&&((row==38u||row==39u));
        if(fireType<0||(fireType>3&&!nativeCamera)) continue;
        const float range=real(base+shift+4);
        if(!std::isfinite(range)||range<=0)continue;
        const size_t fireOffsetField=0x30;
        const std::array<float,3> fireOffset{real(base+fireOffsetField),
            real(base+fireOffsetField+4),real(base+fireOffsetField+8)};
        const bool fireOffsetValid=std::all_of(fireOffset.begin(),fireOffset.end(),
            [](float value){return std::isfinite(value);});
        if(row==0) {
            definitions[0].nativeId=0;
            definitions[0].targetRange=range;
            definitions[0].fireOffset=fireOffset;definitions[0].fireOffsetValid=fireOffsetValid;
            definitions[0].nativeFlags=word(base);
            definitions[0].animationGroup=int32_t(word(base+0x40));
            definitions[0].damage=float(std::clamp(int32_t(word(base+shift+0x14)),1,1000));
            definitions[0].interval=std::clamp(float(word(base+shift+8))/1000.0f,0.05f,5.0f);
        }
        const int modelId=int32_t(word(base+0x60));
        size_t entry=0;std::string name;
        if(row==0) continue;
        CGameModel asset;
        bool hasVisual=false;
        if(modelId>=0&&archive.findModelDirEntryByModelId(uint32_t(modelId),entry,name)) {
            std::vector<uint8_t> modelBytes;std::string error;
            hasVisual=archive.extractDirEntryBytes(entry,modelBytes,error)&&
                asset.model.loadFromMemory(modelBytes,std::wstring(name.begin(),name.end()),error)&&
                !asset.model.previewPoints().empty()&&!asset.model.previewTriangles().empty();
            if (fatalPs2PacketError(error)) { diagnostic = error; return false; }
            if(hasVisual) {
                asset.name=name;
                asset.materialColors=asset.model.previewMaterialColors();
            }
        }
        CWeaponDefinition definition;
        {
            definition.nativeFlags=word(base);
            const size_t animation=0x40;
            definition.animationGroup=int32_t(word(base+animation));
            const float start=real(base+animation+4),end=real(base+animation+8),fire=real(base+animation+12);
            {
                definition.crouchLoopStart=real(base+0x50);
                definition.crouchLoopEnd=real(base+0x54);
                definition.crouchFireTime=real(base+0x58);
            }
            if(std::isfinite(start)&&std::isfinite(end)&&std::isfinite(fire)&&
                start>=0&&end>start&&end<30&&fire>=start&&fire<=end) {
                definition.animationLoopStart=start;definition.animationLoopEnd=end;definition.animationFireTime=fire;
            }
        }
        definition.nativeId=int(row);definition.modelId=modelId;definition.fireType=fireType;
        definition.vcsPsp=archive.isPsp();
        definition.fireOffset=fireOffset;definition.fireOffsetValid=fireOffsetValid;
        definition.name=name.empty()?"Weapon "+std::to_string(row):std::filesystem::path(name).stem().string();
        definition.slot=int32_t(word(base+0x68));
        definition.targetRange=range;
        definition.range=fireType?range:std::clamp(range,0.5f,3.0f);
        definition.damage=float(std::clamp(int32_t(word(base+shift+0x14)),nativeCamera?0:1,1000));
        definition.interval=std::clamp(float(word(base+shift+8))/1000.0f,0.05f,5.0f);
        definition.reloadSeconds=std::clamp(float(word(base+shift+0x0C))/1000.0f,0.2f,10.0f);
        definition.clipSize=nativeCamera?0:std::clamp(int32_t(word(base+shift+0x10)),1,500);
        const float speed=real(base+shift+0x18),radius=real(base+shift+0x1C);
        if(std::isfinite(speed)&&speed>0) definition.speed=speed;
        if(std::isfinite(radius)&&radius>0) definition.radius=radius;
        definition.gravity=(definition.nativeFlags&1)!=0;
        const float lifetime=real(base+shift+0x20);
        if((fireType==2)&&VcsUsesGrenadeFuse(definition.nativeId))
            definition.lifetime=float(VcsGrenadeFuseMilliseconds)*.001f;
        else if(std::isfinite(lifetime)&&lifetime>0) definition.lifetime=std::clamp(lifetime,0.2f,30.0f);
        if(hasVisual) {
            definition.visual=assets.size();
            assets.push_back(std::move(asset));
        }
        definitions.push_back(std::move(definition));
    }
    for(auto& weapon:definitions)if(weapon.fireType==0) {
        for(uint32_t sequence=1;sequence<=3;++sequence)
            weapon.nativeFightMoves[sequence-1]=VcsFightMove(bytes,weapon.nativeId,sequence,false);
        weapon.nativeRunningFightMove=VcsFightMove(bytes,weapon.nativeId,1,true);
        if(weapon.nativeId==11&&weapon.animationGroup>=0) {
            // Generic fight rows can resolve to a punch when no chainsaw row is present.
            for(auto& move:weapon.nativeFightMoves)
                if(move.group!=weapon.animationGroup)move.valid=false;
        }
        if(weapon.nativeId==0) {
            weapon.nativePairedMoves.resize(104);
            for(uint32_t entry=36;entry<weapon.nativePairedMoves.size();++entry)
                weapon.nativePairedMoves[entry]=VcsFightMoveEntry(bytes,0,entry);
        }
    }
    size_t missileEntry=0;
    bool missileFound=archive.findDirEntryByStemAndExtension(L"missile",{L".mdl",L".dff"},missileEntry);
    if(!missileFound)missileFound=archive.findDirEntryByStemAndExtension(L"rocket",{L".mdl",L".dff"},missileEntry);
    if(missileFound && missileEntry<archive.dirEntries().size()) {
        CGameModel missile;std::vector<uint8_t> payload;std::string error;
        missile.name=archive.dirEntries()[missileEntry].name;
        if(archive.extractDirEntryBytes(missileEntry,payload,error) &&
            missile.model.loadFromMemory(payload,std::wstring(missile.name.begin(),missile.name.end()),error) &&
            !missile.model.previewPoints().empty() && !missile.model.previewTriangles().empty()) {
            missile.materialColors=missile.model.previewMaterialColors();
            for(auto& definition:definitions) {
                const auto name=clipLower(definition.name);
                if((definition.nativeId==18)||name.find("rocket")!=std::string::npos||
                    name=="rlaunch"||name=="rpg")definition.projectileVisual=assets.size();
            }
            assets.push_back(std::move(missile));
        }
        if (fatalPs2PacketError(error)) { diagnostic = error; return false; }
    }
    {
        // Native 180BA4 creates weapon15's projectile using the hardcoded
        // model-index table +0x82, independently of its pickup model.
        const size_t modelIndices=word(0x5C);
        if(modelIndices<=bytes.size()&&bytes.size()-modelIndices>=0x84) {
            const uint32_t modelId=uint32_t(bytes[modelIndices+0x82])|
                (uint32_t(bytes[modelIndices+0x83])<<8);
            size_t entry=0;std::string name;
            if(archive.findModelDirEntryByModelId(modelId,entry,name)) {
                std::vector<CGameModel> mineAssets;std::string error;
                if(revcsLoadModels(archive,{name},mineAssets,error)&&mineAssets.size()==1) {
                    for(auto& definition:definitions)
                        if(definition.nativeId==15)definition.projectileVisual=assets.size();
                    assets.push_back(std::move(mineAssets.front()));
                }
                if(fatalPs2PacketError(error)) {diagnostic=error;return false;}
            }
        }
    }
    // Model texture dictionaries may be per-weapon or shared by the weapon set.
    const auto& entries=archive.dirEntries();
    for(size_t index=0;index<entries.size();++index) {
        const auto& entry=entries[index];
        if(entry.detectedExtension!=".chk"&&entry.detectedExtension!=".xtx") continue;
        const auto stem=populationTextureName(entry.name);
        const bool shared=stem=="weapons"||stem=="weapon"||stem=="generic";
        if(!shared&&std::none_of(assets.begin(),assets.end(),[&](const auto& asset){return populationTextureName(asset.name)==stem;})) continue;
        std::vector<uint8_t> textureBytes;std::string error;LeedsTextureArchive textures;
        if(!archive.extractDirEntryBytes(index,textureBytes,error)||!textures.loadFromMemory(textureBytes,LeedsPlatform::Auto,error)) continue;
        for(size_t raster=0;raster<textures.textures().size();++raster) {
            const auto textureName=populationTextureName(textures.textures()[raster].name);
            RgbaImage image;
            if(!textures.decodeTexture(raster,image,error)) continue;
            for(auto& asset:assets) {
                if(std::find(asset.textureNames.begin(),asset.textureNames.end(),textureName)!=asset.textureNames.end()) continue;
                const auto& names=asset.model.previewMaterialTextureNames();
                const auto& environmentNames=asset.model.previewMaterialEnvironmentNames();
                const bool materialRequired=std::any_of(names.begin(),names.end(),
                    [&](const auto& name){return populationTextureName(name)==textureName;});
                const bool environmentRequired=std::any_of(environmentNames.begin(),environmentNames.end(),
                    [&](const auto& name){return populationTextureName(name)==textureName;});
                if(populationTextureName(asset.name)!=stem&&!materialRequired&&!environmentRequired) continue;
                asset.images.push_back(image);asset.textureNames.push_back(textureName);
            }
        }
    }
    diagnostic=std::to_string(definitions.size()-1)+" native weapon definitions and model assets loaded.";
    return definitions.size()>1;
}


bool LoadGameWaterTexture(const CDtzArchive& archive,RgbaImage& image,std::string& error) {
    image={};
    auto textures=VcsFindNativeDictionaryTextures(archive.unpackedBytes(),
        archive.gameVariant()==eDtzGameVariant::Vcs,"particle",{"waterclear256"});
    if(!textures.empty()) {image=std::move(textures.front().image);error.clear();return true;}
    error="Native waterclear256 was not found; using the packaged water texture.";return false;
}


bool revcsLoadModels(const CDtzArchive& archive,const std::vector<std::string>& names,
    std::vector<CGameModel>& assets,std::string& error,const std::vector<size_t>& cutsceneEntries) {
    CFrameTraceScope timing(VcsSubsystem(eSubsystem::AssetDecode));
    assets.clear();
    if(names.empty()||names.size()>128) {error="Mission model request exceeds the native actor capacity.";return false;}
    std::vector<CGameModel> candidates;
    if(!cutsceneEntries.empty()&&cutsceneEntries.size()!=names.size()) {
        error="Cutscene model selection does not match the scene.";return false;
    }
    for(size_t request=0;request<names.size();++request) {
        const auto& requested=names[request];
        const auto pinned=cutsceneEntries.empty()?SIZE_MAX:cutsceneEntries[request];
        size_t index=SIZE_MAX;
        const auto status=SelectArchiveModel(archive.dirEntries(),requested,pinned,
            !cutsceneEntries.empty(),index);
        if(status==eArchiveModelSelection::Ambiguous) {
            error="Cutscene model name matches multiple archive entries: "+requested;return false;
        }
        if(status!=eArchiveModelSelection::Found) {
            error="Mission model was not found in the retail archive: "+requested;return false;
        }
        const auto& entry=archive.dirEntries()[index];
        if(entry.byteLength>8u*1024u*1024u) {error="Mission model exceeds the allocation limit: "+requested;return false;}
        std::vector<uint8_t> bytes;CGameModel asset;
        if(!archive.extractDirEntryBytes(index,bytes,error)||
            !asset.model.loadFromMemory(bytes,std::wstring(entry.name.begin(),entry.name.end()),error))return false;
        if(asset.model.previewPoints().empty()||asset.model.previewTriangles().empty()) {
            error="Mission model has no decoded geometry: "+requested;return false;
        }
        asset.name=entry.name;asset.materialColors=asset.model.previewMaterialColors();
        if(asset.model.modelKind()==eModelKind::PedModel)
            asset.pedStats=DecodePedStats(archive.unpackedBytes(),entry.streamingIndex,
                archive.gameVariant()==eDtzGameVariant::Vcs);
        asset.geometryIdentity=populationGeometryIdentity(asset.model);
        candidates.push_back(std::move(asset));
    }
    LoadGameAssetTextures(archive,candidates,error);
    assets=std::move(candidates);error.clear();return true;
}

bool LoadAmbientPlaneAssets(const CDtzArchive& archive,
    std::vector<CGameModel>& assets, std::string& error) {
    assets.clear();
    const bool vcs = archive.gameVariant() == eDtzGameVariant::Vcs;
    const std::vector<const char*> names = std::vector<const char*>{"skimmer", "biplane"};
    std::string failure;
    for (const auto* name : names) {
        uint32_t modelId = UINT32_MAX;
        if (!archive.findModelIdByName(name, modelId)) continue;
        CGameModel asset;
        size_t entry = 0;
        std::string entryName, detail;
        std::vector<uint8_t> bytes;
        asset.vehicleDefinition = DecodeVehicleDefinition(archive.unpackedBytes(), modelId, vcs);
        bool decoded = false;
        if (archive.findModelDirEntryByModelId(modelId, entry, entryName) &&
            archive.dirEntries()[entry].byteLength <= 8u * 1024u * 1024u &&
            archive.extractDirEntryBytes(entry, bytes, detail)) {
            const auto displayName = std::wstring(entryName.begin(), entryName.end());
            const bool nativeVehicle = asset.vehicleDefinition.domain != eVehicleDomain::Unknown &&
                bytes.size() >= 4 && bytes[0] == 'l' && bytes[1] == 'd' && bytes[2] == 'm' && bytes[3] == 0;
            decoded = nativeVehicle ? asset.model.loadNativeVehicleFromMemory(bytes, displayName, detail) :
                asset.model.loadFromMemory(bytes, displayName, detail);
        }
        const bool streamed = decoded;
        if (!decoded) decoded = asset.model.loadNativeSimpleModel(archive.unpackedBytes(), modelId, detail, vcs);
        if (!decoded) { failure = std::string(name) + ": " + detail; continue; }
        const auto kind = asset.model.modelKind();
        if (kind == eModelKind::SimpleModel) {
            if (streamed && !asset.model.selectSimpleModelAtomic(0, detail)) {
                failure = std::string(name) + ": " + detail;
                continue;
            }
        } else if (kind != eModelKind::VehicleModel) continue;
        asset.name = std::string(name) + ".mdl";
        asset.vehicleDefinition.modelId = modelId;
        asset.vehicleDefinition.vcsModelLayout = vcs;
        asset.vehicleDefinition.pspCollision = archive.isPsp();
        asset.vehicleDefinition.extraComponentCount=int8_t(NativeVehicleExtraCount(asset.model.rawBytes()));
        asset.vehicleDefinition.previewRoot = asset.model.vehiclePreviewRootMatrix();
        asset.vehicleDefinition.materialPaintSlots = asset.model.vehicleMaterialPaintSlots(vcs);
        asset.vehicleDefinition.domain = eVehicleDomain::Air;
        asset.vehicleDomain = eVehicleDomain::Air;
        asset.materialColors = asset.model.previewMaterialColors();
        asset.geometryIdentity = populationGeometryIdentity(asset.model);
        VcsAmbientPlanes::Model planeModel;
        if (!AmbientPlaneModel(asset, planeModel)) {
            failure = std::string(name) + " has no usable small aircraft geometry.";
            continue;
        }
        std::vector<CGameModel> textured;
        textured.push_back(std::move(asset));
        LoadGameAssetTextures(archive, textured, detail);
        auto& candidate = textured.front();
        bool completeTextures = !candidate.images.empty();
        for (const auto& material : candidate.model.previewMaterialTextureNames()) {
            if (material.empty() || material.front() == '<') continue;
            const auto texture = populationTextureName(material);
            if (std::find(candidate.textureNames.begin(), candidate.textureNames.end(), texture) ==
                candidate.textureNames.end()) completeTextures = false;
        }
        if (!completeTextures) {
            failure = std::string(name) + " is missing its native aircraft textures.";
            continue;
        }
        assets.push_back(std::move(candidate));
    }
    if (assets.empty()) {
        error = "Ambient planes: " + (failure.empty() ?
            std::string("no supported small aircraft is available in this game archive.") : failure);
        return false;
    }
    error.clear();
    return true;
}

bool LoadGameCharacterSkin(const CDtzArchive& archive,int32_t model,
    const std::string& name,CGameModel& asset,std::string& error) {
    if(name.empty()||name.size()>8||!std::all_of(name.begin(),name.end(),[](unsigned char value) {
        return (value>='a'&&value<='z')||(value>='A'&&value<='Z')||
            (value>='0'&&value<='9')||value=='_';
    })) {
        error="Character skin requires its native eight-byte IMG name.";
        return false;
    }
    if(!ValidateSpecialModelAsset(archive,model,name,error))return false;
    std::vector<CGameModel> candidates;
    if(!revcsLoadModels(archive,{name},candidates,error)||candidates.size()!=1)return false;
    auto& candidate=candidates.front();
    if(candidate.model.modelKind()!=eModelKind::PedModel||
        candidate.model.armatureBones().empty()||candidate.images.empty()) {
        error="Character skin requires decoded native pedestrian geometry, bones and textures.";
        return false;
    }
    asset=std::move(candidate);
    error.clear();return true;
}

bool LoadGameEscalatorStep(const CDtzArchive& archive,uint32_t model,
    CGameModel& asset,std::string& error) {
    uint32_t namedModel=UINT32_MAX;
    if(!archive.findModelIdByName("esc_step",namedModel)||namedModel!=model) {
        error="The native escalator step model does not match esc_step.";return false;
    }
    std::vector<CGameModel> assets;
    if(revcsLoadModels(archive,{"esc_step"},assets,error)&&!assets.empty()) {
        asset=std::move(assets.front());return true;
    }
    if (fatalPs2PacketError(error)) return false;
    CGameModel resident;
    if(!resident.model.loadNativeSimpleModel(archive.unpackedBytes(),model,error,
        archive.gameVariant()==eDtzGameVariant::Vcs)||
        resident.model.previewPoints().empty()||resident.model.previewTriangles().empty()) {
        error="Native esc_step geometry is unavailable: "+error;return false;
    }
    resident.name="esc_step";resident.materialColors=resident.model.previewMaterialColors();
    resident.geometryIdentity=populationGeometryIdentity(resident.model);
    assets.push_back(std::move(resident));
    LoadGameAssetTextures(archive,assets,error);
    asset=std::move(assets.front());error.clear();return true;
}
