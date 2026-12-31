// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/core/Game.h"
#include "Sdt.h"
#include "VagBank.h"
#include "VehicleAudio.h"
#include "VCSPSPAudio.h"
#include "VCSPS2WeaponAudio.h"
#include "WeaponLoopAudio.h"
#include "AudioRandom.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>

struct CNativeSoundSample {
    std::wstring bankPath;
    size_t slot = 0;
    std::string label;
    std::string key;
    uint32_t frequency = 0;
    int nativeVcsBank = -1;
    bool psp = false;
    uint32_t missionNameHash = 0;
    bool hasMissionNameHash = false;
};

struct CMeleeSwingMix {
    float pitch = 1;
    float gain = 1;
};

inline CMeleeSwingMix MeleeSwingMix(int weapon, uint32_t frequency,
    float distance, CVcsAudioRandom& random, int authoredEvent = -1) {
    // # Swing sound, PSP 0xD3580.
    if (authoredEvent == 0x35 || authoredEvent == 0x36) {
        const float playbackHz = authoredEvent == 0x35 ? 27000.f : 22000.f + random.displacement(500);
        return {frequency ? playbackHz / float(frequency) : 1.f,
            float(RetailSoundVolume(100, 60.f, distance)) / 127.f};
    }
    const bool authored = authoredEvent == 0xE8 || authoredEvent == 0xEB;
    const bool unarmed = weapon == 0 || weapon == 1;
    const uint8_t volume = authored ? 127 : unarmed ? uint8_t(35 + random.words[0] % 10) :
        uint8_t(70 + random.words[1] % 20);
    const float pitch = frequency && !authored ?
        1.f + float(random.displacement(frequency / 16)) / float(frequency) : 1.f;
    const float playbackPitch = authoredEvent == 0xE8 && frequency ? 18500.f / float(frequency) : pitch;
    return {playbackPitch, float(RetailSoundVolume(volume, 30.f, distance)) / 127.f};
}

inline std::string SoundKey(const std::string& text) {
    std::string result;
    for (unsigned char character : text) {
        if (std::isalnum(character)) result.push_back(char(std::tolower(character)));
    }
    return result;
}

inline uint32_t MissionAudioNameHash(const std::string& name) {
    uint32_t hash = 0xFFFFFFFFu;
    for (unsigned char character : name) {
        hash ^= uint32_t(std::toupper(character));
        for (unsigned bit = 0; bit < 8; ++bit)
            hash = (hash >> 1) ^ ((hash & 1u) ? 0xEDB88320u : 0u);
    }
    return hash;
}

inline bool ReadMissionAudioLookup(const std::filesystem::path& bankPath,
    size_t sampleCount, std::vector<uint32_t>& hashes, std::string& error) {
    hashes.clear();
    std::filesystem::path lookup;
    auto folder = bankPath.parent_path();
    for (unsigned level = 0; level < 2 && !folder.empty() && lookup.empty(); ++level) {
        std::error_code filesystemError;
        std::filesystem::directory_iterator cursor(folder,
            std::filesystem::directory_options::skip_permission_denied, filesystemError), end;
        for (; !filesystemError && cursor != end; cursor.increment(filesystemError)) {
            std::error_code entryError;
            auto filename = cursor->path().filename().string();
            std::transform(filename.begin(), filename.end(), filename.begin(),
                [](unsigned char character) { return char(std::tolower(character)); });
            if (cursor->is_regular_file(entryError) && !entryError &&
                filename == "m_lookup.bin") {
                lookup = cursor->path();
                break;
            }
        }
        const auto parent = folder.parent_path();
        if (parent == folder) break;
        folder = parent;
    }
    if (lookup.empty()) {
        error = "The VCS mission audio bank requires its original M_LOOKUP.BIN.";
        return false;
    }
    std::ifstream input(lookup, std::ios::binary | std::ios::ate);
    const auto length = input ? input.tellg() : std::streampos(-1);
    if (!sampleCount || sampleCount > 100000 || length < 0 ||
        uint64_t(length) != uint64_t(sampleCount) * 4u) {
        error = "The VCS M_LOOKUP.BIN entry count does not match the mission audio bank.";
        return false;
    }
    std::vector<uint8_t> bytes(sampleCount * 4u);
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()))) {
        error = "The VCS mission audio lookup could not be read.";
        return false;
    }
    std::vector<uint32_t> decoded;
    decoded.reserve(sampleCount);
    std::set<uint32_t> identities;
    for (size_t slot = 0; slot < sampleCount; ++slot) {
        const size_t offset = slot * 4u;
        const uint32_t hash = uint32_t(bytes[offset]) | (uint32_t(bytes[offset + 1]) << 8) |
            (uint32_t(bytes[offset + 2]) << 16) | (uint32_t(bytes[offset + 3]) << 24);
        if (!identities.insert(hash).second) {
            error = "The VCS mission audio lookup contains an ambiguous name hash.";
            return false;
        }
        decoded.push_back(hash);
    }
    hashes = std::move(decoded);
    error.clear();
    return true;
}

inline std::string WeaponSoundFamily(const std::string& name) {
    const auto key = SoundKey(name);
    if (key == "pistol") return "colt45";
    if (key == "revolver") return "python";
    if (key == "m4" || key == "m16") return "ruger";
    if (key == "rocketlauncher" || key == "rlaunch" || key == "rpg") return "rocket";
    if (key == "mp5lng") return "mp5";
    if (key == "tec9" || key == "ingram" || key == "mac10") return "tec";
    if (key == "stubby" || key == "sawnoff" || key == "chromegun") return "shotgun";
    if (key == "laserscope" || key == "laser") return "sniper";
    return key;
}

inline VcsPspWeaponSound VcsPspWeaponEvent(eSound type,
    int nativeWeapon) {
    if (type == eSound::WeaponShot) return VcsPspWeaponShot(nativeWeapon);
    if (type == eSound::WeaponReload) return VcsPspWeaponReload(nativeWeapon);
    return {};
}

inline CVcsWeaponSound VcsWeaponEvent(eSound type,
    int nativeWeapon, bool psp) {
    if (psp) return VcsPspWeaponEvent(type, nativeWeapon);
    if (type == eSound::WeaponShot) return VcsPs2WeaponShot(nativeWeapon);
    if (type == eSound::WeaponReload) return VcsPs2WeaponReload(nativeWeapon);
    return {};
}

inline float VcsWeaponPitch(eSound type, int nativeWeapon, bool psp,
    const CNativeSoundSample& sample) {
    const auto native = VcsWeaponEvent(type, nativeWeapon, psp);
    if (sample.psp != psp || sample.nativeVcsBank != 0 || sample.slot != native.sample ||
        !native.frequency || !sample.frequency) return 1.0f;
    return float(native.frequency) / float(sample.frequency);
}

inline float VcsPspWeaponPitch(eSound type, int nativeWeapon,
    const CNativeSoundSample& sample) {
    const auto native = VcsPspWeaponEvent(type, nativeWeapon);
    if (!sample.psp || sample.nativeVcsBank != 0 || sample.slot != native.sample ||
        !native.frequency || !sample.frequency) return 1.0f;
    return float(native.frequency) / float(sample.frequency);
}

class CNativeAudioCatalog {
public:
    std::vector<CNativeSoundSample> samples;

    void clear() { samples.clear(); }

    size_t addBank(const std::wstring& path, const CSdtIndex& index,bool vcs=false) {
        if (index.stride != 12) return 0;
        auto raw = std::filesystem::path(path);
        raw.replace_extension(L".RAW");
        if (!std::filesystem::is_regular_file(raw)) raw.replace_extension(L".raw");
        std::ifstream input(raw, std::ios::binary | std::ios::ate);
        if (!input || input.tellg() < 0) return 0;
        const uint64_t rawBytes = uint64_t(input.tellg());
        int nativeBank=-1,vcsBankNumber=-1;
        const std::string stem=SoundKey(std::filesystem::path(path).stem().string());
        if((stem.size()>5)&&stem.compare(0,3,"sfx")==0&&stem.compare(stem.size()-2,2,"ps")==0) {
            unsigned number=0;bool valid=true;
            for(size_t i=3;i<stem.size()-2;++i) {
                if(stem[i]<'0'||stem[i]>'9'||number>67) {valid=false;break;}
                number=number*10+unsigned(stem[i]-'0');
            }
            if(valid&&number<=67) {
                vcsBankNumber=int(number);
                if((number<40||(number>=61&&number<=66))&&
                    index.samples.size()==VcsBankSampleCount(number))
                    nativeBank=int(number);
            }
        }
        std::vector<uint32_t> missionHashes;
        std::string lookupError;
        if(vcsBankNumber==67&&!ReadMissionAudioLookup(std::filesystem::path(path),
            index.samples.size(),missionHashes,lookupError))return 0;
        const size_t before = samples.size();
        for (size_t slot = 0; slot < index.samples.size(); ++slot) {
            const auto& sample = index.samples[slot];
            if (sample.length < 48) continue;
            CVagBankSample decoded;
            std::string sampleError;
            if (!ReadVagBankHeader(input, rawBytes, sample.offset, decoded, sampleError) ||
                decoded.length > sample.length) continue;
            const auto& label = decoded.name;
            if (!label.empty()||nativeBank>=0||!missionHashes.empty()) {
                samples.push_back({path,slot,label,SoundKey(label),sample.frequency,nativeBank});
                if(!missionHashes.empty()) {
                    samples.back().missionNameHash=missionHashes[slot];
                    samples.back().hasMissionNameHash=true;
                }
            }
        }
        return samples.size() - before;
    }

    size_t addPspBank(const std::wstring& path, std::string& error, bool vcs=true) {
        error.clear();
        const int bank = PspVagBankNumber(std::filesystem::path(path));
        if (bank < 0) return 0;
        std::vector<CVagBankSample> decoded;
        if (!VcsReadVagBankIndex(std::filesystem::path(path), decoded, error)) return 0;
        std::vector<uint32_t> missionHashes;
        if (bank == 67 && !ReadMissionAudioLookup(std::filesystem::path(path),
            decoded.size(), missionHashes, error)) return 0;
        const int nativeBank = (decoded.size() == VcsPspBankSampleCount(unsigned(bank))) ? bank : -1;
        const size_t before = samples.size();
        for (size_t slot = 0; slot < decoded.size(); ++slot) {
            const auto& sample = decoded[slot];
            samples.push_back({path, slot, sample.name, SoundKey(sample.name),
                sample.frequency, nativeBank, true});
            if (!missionHashes.empty()) {
                samples.back().missionNameHash = missionHashes[slot];
                samples.back().hasMissionNameHash = true;
            }
        }
        error.clear();
        return samples.size() - before;
    }

    const CNativeSoundSample* missionSample(const std::string& name, bool psp = false) const {
        const auto key = SoundKey(name);
        if (key.empty() || name.find_first_of("/\\:") != std::string::npos) return nullptr;
        const uint32_t hash = MissionAudioNameHash(name);
        const uint32_t fallbackHash = MissionAudioNameHash("RENC1AA");
        const CNativeSoundSample* fallback = nullptr;
        bool nativeMissionLookup = false;
        for (const auto& sample : samples) {
            if (!sample.hasMissionNameHash || sample.psp != psp) continue;
            nativeMissionLookup = true;
            if (sample.missionNameHash == hash) return &sample;
            if (!fallback && sample.missionNameHash == fallbackHash) fallback = &sample;
        }
        // # VCS PSP 0xC1B6C and PS2 0x1C65F0 retry RENC1AA in their own lookup.
        if (nativeMissionLookup) return fallback;
        for (const auto& sample : samples) {
            if (sample.hasMissionNameHash || sample.psp != psp || sample.key != key) continue;
            if (sample.label.find_first_of("/\\:") != std::string::npos) return nullptr;
            return &sample;
        }
        return nullptr;
    }

    std::vector<const CNativeSoundSample*> matching(const std::vector<std::string>& prefixes,int platform=-1) const {
        std::vector<const CNativeSoundSample*> result;
        for (const auto& sample : samples) {
            if(platform>=0&&sample.psp!=bool(platform))continue;
            for (const auto& prefix : prefixes) {
                if (sample.key.compare(0, prefix.size(), prefix) == 0) {
                    result.push_back(&sample);
                    break;
                }
            }
        }
        return result;
    }

    const CNativeSoundSample* vehicleDoorSound(const CVehicleDefinition& vehicle,
        bool opening,bool psp=false) const {
        if(vehicle.twoWheels()||(vehicle.nativeType==9))return nullptr;
        uint8_t type=vehicle.doorSoundType;
        {
            if(!vehicle.hasNativeAudio)return nullptr;
            const uint32_t slot=psp?VcsPspVehicleDoorSample(type,opening):
                VcsVehicleDoorSample(type,opening);
            if(const auto* sample=vcsSample(0,slot,psp))return sample;
        }
        const char* names[][2]={
            {"sfxoldcardooropen","sfxoldcardoorclose"},
            {"sfxnewcardooropen","sfxnewcardoorclose"},
            {"sfxtruckdooropen","sfxtruckdoorclose"},
            {"sfxairbrakes","sfxairbrakes"}
        };
        if(type>=4)return nullptr;
        const auto* sample=namedVehicleSample(names[type][opening?0:1],psp);
        return sample&&sample->psp==psp?sample:nullptr;
    }

    const CNativeSoundSample* vehicleStartSound(const CVehicleDefinition& vehicle,int platform=-1) const {
        if (platform == 1) {
            // # PSP 0xCCCBC accepts native automobile appearance1 only.
            if (vehicle.appearanceClass() != 1 || vehicle.modelId == uint32_t(-1000)) return nullptr;
            return vcsSample(0, 106, true);
        }
        if (vehicle.bicycle()) return nullptr;
        if (vehicle.motorcycle()) {
            for (const char* name : {"sfxbikestarter", "sfxmotorcyclestart", "sfxmopedstarter"}) {
                if (const auto* sample = namedVehicleSample(name,platform)) return sample;
            }
            return nullptr;
        }
        return namedVehicleSample("sfxcarstarter",platform);
    }

    std::vector<const CNativeSoundSample*> event(eSound type,
        const std::string& weapon = {}, const std::string& material = {},int platform=-1,
        int nativeWeaponId=-1, int authoredEvent=-1) const {
        if (nativeWeaponId >= 0 && (platform == 1 ||
            (platform == 0 && nativeWeaponId >= 18 && nativeWeaponId < 38 && vcsSample(0, 1, false))) &&
            (type == eSound::WeaponShot || type == eSound::WeaponReload)) {
            const bool psp = platform == 1;
            const auto native = VcsWeaponEvent(type, nativeWeaponId, psp);
            if (native.sample != UINT32_MAX)
                if (const auto* sample = vcsSample(0, native.sample, psp)) return {sample};
            return {};
        }
        const auto family = WeaponSoundFamily(weapon);
        const auto nativeWeapon=SoundKey(weapon);
        if(!nativeWeapon.empty()&&type==eSound::WeaponShot) {
            auto exact=matching({"sfx"+nativeWeapon+"left","sfx"+nativeWeapon+"right","sfx"+nativeWeapon+"fire"},platform);
            if(!exact.empty())return exact;
        }
        if(!nativeWeapon.empty()&&type==eSound::WeaponReload) {
            auto exact=matching({"sfx"+nativeWeapon+"reload"},platform);
            if(!exact.empty())return exact;
        }
        switch (type) {
        case eSound::PenanceFlame: {
            if(platform<0)return {};
            // # Play the native flamethrower once without triggering weapon speech or a firing loop.
            const bool psp=platform==1;
            const auto flame=VcsWeaponEvent(eSound::WeaponShot,33,psp);
            if(const auto* sample=vcsSample(0,flame.sample,psp))return {sample};
            return {};
        }
        case eSound::Footstep:
            if (material == "water") return matching({"sfxfootstepwat", "footstepwat"},platform);
            if (material == "wood") return matching({"sfxfootstepwoo", "footstepwoo"},platform);
            if (material == "metal") return matching({"sfxfootstepmet", "footstepmet"},platform);
            if (material == "sand") return matching({"sfxfootstepsan", "footstepsan"},platform);
            if (material == "grass" || material == "gravel") {
                // # Two footsteps share the same name. Check the bank number.
                const std::string bank = material == "grass" ? "sfx61ps" : "sfx62ps";
                std::vector<const CNativeSoundSample*> result;
                for (const auto& sample : samples) {
                    if(platform>=0&&sample.psp!=bool(platform))continue;
                    const auto stem=SoundKey(std::filesystem::path(sample.bankPath).stem().string());
                    if ((stem==bank||stem==bank+"p") &&
                        sample.key.compare(0, 14, "sfxfootstepgra") == 0)
                        result.push_back(&sample);
                }
                if (!result.empty()) return result;
                return matching({material == "grass" ? "sfxfootstepgrass" : "sfxfootstepgravel"},platform);
            }
            if (material == "hedge") return matching({"sfxcolveg"},platform);
            if (material == "granular") return matching({"sfxfootstepgra", "footstepgra"},platform);
            return matching({"sfxfootstepcon", "footstepcon"},platform);
        case eSound::Land:
            if(const auto* sample=namedVehicleSample("sfxbodyland",platform))return {sample};
            return {};
        case eSound::VehicleEnter:
        case eSound::VehicleExit:
        case eSound::VehicleDoorOpen:
        case eSound::VehicleDoorClose:
            // # The caller must supply the actual vehicle's door sound type.
            return {};
        case eSound::Damage: return matching({"malepain"},platform);
        case eSound::WaterSplash: return matching({"sfxsplash", "sfxboatsplash"},platform);
        case eSound::Melee:
        case eSound::MeleeSwing: {
            // # VCS weapon dispatch 0x3779B0 groups both knives, the gaff, machete and katana.
            const bool vcs = platform >= 0;
            const bool blade = nativeWeaponId >= 0 ?
                nativeWeaponId == 2 || nativeWeaponId == 5 || (nativeWeaponId >= 8 && nativeWeaponId <= 10) :
                nativeWeapon.find("knife") != std::string::npos || nativeWeapon.find("blade") != std::string::npos ||
                nativeWeapon == "katana" || nativeWeapon == "machete" || nativeWeapon == "gaff" ||
                nativeWeapon == "cleaver" || nativeWeapon == "chisel";
            if (type == eSound::MeleeSwing) {
                // # Weapon sounds for event BD.
                {
                    if (authoredEvent == 0x35) {
                        if (const auto* saw = vcsSample(16, 1, platform == 1)) return {saw};
                        return {};
                    }
                    const size_t slot = authoredEvent == 0xE8 ? 287u :
                        (authoredEvent == 0xEB || blade) ? 194u : 171u;
                    if (const auto* sample = vcsSharedSample(0, slot, platform == 1)) return {sample};
                }
                return matching({blade ? "sfxknifeswing" : "sfxgolfclubsw"}, platform);
            }
            if (blade) {
                auto contacts = matching({"sfxknifeslash", "sfxknifestab"}, platform);
                if (!contacts.empty()) return contacts;
            }
            if ((nativeWeaponId == 7) || nativeWeapon == "handaxe" || nativeWeapon == "hammer") {
                auto contacts = matching({"sfxhammerhit"}, platform);
                if (!contacts.empty()) return contacts;
            }
            if (((nativeWeaponId == 3 || nativeWeaponId == 4 || nativeWeaponId == 6)) ||
                nativeWeapon.find("bat") != std::string::npos || nativeWeapon.find("golf") != std::string::npos ||
                nativeWeapon == "nitestick" || nativeWeapon == "nightstick") {
                auto contacts = matching({"sfxbathit", "bathit"}, platform);
                if (!contacts.empty()) return contacts;
            }
            return matching({"punch13", "punch14", "kickbody", "dynhitsbody"}, platform);
        }
        case eSound::WeaponPickup: return matching({"sfxweaponleft", "sfxweaponcentr", "sfxweaponright"},platform);
        case eSound::Explosion: return matching({"sfxexplosion"},platform);
        case eSound::VehicleImpact: return matching({"sfxcolcar"},platform);
        case eSound::VehicleStarter: return {};
        case eSound::RadioSwitch: {
            // # The dial samples contain the brief tuning noise; the click on its own is too short to represent changing stations.
            auto dial = matching({"sfxradiodial"},platform);
            return dial.empty() ? matching({"sfxradioclick"},platform) : dial;
        }
        case eSound::WeaponShot:
            if (family.empty()) return {};
            return matching({"sfx" + family + "left", "sfx" + family + "right", "sfx" + family + "fire"},platform);
        case eSound::WeaponReload:
            if (family == "ak47") return matching({"sfxak47reload"},platform);
            if (family == "rocket") return matching({"sfxrocketreloa"},platform);
            if (family == "ruger" || family == "sniper" || family == "m60") return matching({"sfxriflereload"},platform);
            if (family == "colt45" || family == "python" || family == "mp5" || family == "tec" || family == "uzi")
                return matching({"sfxpistolreloa"},platform);
            return {};
        default: return {};
        }
    }

    std::vector<const CNativeSoundSample*> characterReaction(bool female,bool fatal,int platform=-1) const {
        const std::string prefix=std::string(female?"female":"male")+(fatal?"death":"pain");
        return matching({prefix},platform);
    }

    bool verifiesVcsSpeechBank(const std::wstring& path) const {
        // # addBank/addPspBank assign this ID only after matching the bank number and retail slot count. Stripped PSP VAG headers have no sound labels.
        return std::any_of(samples.begin(), samples.end(), [&](const auto& sample) {
            return sample.bankPath == path && sample.nativeVcsBank == 2;
        });
    }

    const CNativeSoundSample* vcsSample(unsigned bank, size_t slot, bool psp) const {
        for (const auto& sample : samples)
            if (sample.nativeVcsBank == int(bank) && sample.psp == psp && sample.slot == slot) return &sample;
        return nullptr;
    }

    const CNativeSoundSample* penanceVoice(bool psp) const {
        // # Both VCS banks store Vic’s Penance line at the same bank-local index.
        return vcsSample(2,3676,psp);
    }

    const CNativeSoundSample* vcsSharedSample(unsigned bank, size_t ps2Slot, bool psp) const {
        const size_t slot = psp && bank == 0 ? VcsPspSharedBankZeroSlot(ps2Slot) : ps2Slot;
        return slot == UINT32_MAX ? nullptr : vcsSample(bank, slot, psp);
    }

    const CNativeSoundSample* vcsSample(unsigned bank, size_t ps2Slot) const {
        if (const auto* sample = vcsSharedSample(bank, ps2Slot, false)) return sample;
        return vcsSharedSample(bank, ps2Slot, true);
    }

    const CNativeSoundSample* vcsVehicleSample(size_t slot) const {
        for (const auto& sample : samples)
            if (sample.nativeVcsBank == 0 && sample.psp && sample.slot == slot) return &sample;
        return vcsSample(0, slot);
    }

    const CNativeSoundSample* vcsVehicleSample(size_t slot, bool psp) const {
        for (const auto& sample : samples)
            if (sample.nativeVcsBank == 0 && sample.psp == psp && sample.slot == slot) return &sample;
        return nullptr;
    }

    std::array<const CNativeSoundSample*,2> pspVehicleEnginePair(
        const CVehicleDefinition& vehicle, bool playerVehicle = true) const {
        uint32_t idle = 0, rev = 0;
        if (!VcsPspEngineSamples(vehicle.audioBank, idle, rev)) return {nullptr, nullptr};
        return {vcsSample(0, idle, true),
            vcsSample(0, playerVehicle ? rev : vehicle.accelerationSample, true)};
    }

    std::array<const CNativeSoundSample*,2> enginePair(
        const CVehicleDefinition& vehicle,bool water,bool playerVehicle=true,bool psp=false) const {
        const int platform=int(psp);
        if(water)return enginePair(true,false,platform);
        if(vehicle.hasNativeAudio) {
            if (psp) return pspVehicleEnginePair(vehicle,playerVehicle);
            uint32_t idle=0,rev=0;
            if(VcsEngineSamples(vehicle.audioBank,idle,rev))
                return {vcsSample(0,idle,false),vcsSample(0,playerVehicle?rev:vehicle.accelerationSample,false)};
            // # Special vehicle engines use separate processing, never a random car bank.
            return {nullptr,nullptr};
        }
        return enginePair(water,vehicle.motorcycle(),vehicle.vcsModelLayout,vehicle.modelId,platform);
    }

    const CNativeSoundSample* namedVehicleSample(const std::string& key,int platform=-1) const {
        const CNativeSoundSample* truncated = nullptr;
        bool ambiguous = false;
        for (const auto& sample : samples) {
            if(platform>=0&&sample.psp!=bool(platform))continue;
            if (sample.key == key) return &sample;
            if ((sample.label.size() == 16 || (sample.psp && sample.label.size() >= 12)) &&
                sample.key.size() >= 10 && sample.key.size() < key.size() &&
                key.compare(0, sample.key.size(), sample.key) == 0) {
                if (truncated) ambiguous = true;
                else truncated = &sample;
            }
        }
        return ambiguous ? nullptr : truncated;
    }

    const CNativeSoundSample* vehicleSirenSample(const CVehicleDefinition& vehicle,
        bool psp) const {
        return vehicle.hasNativeAudio?vcsVehicleSample(vehicle.sirenSample,psp):nullptr;
    }

    std::array<const CNativeSoundSample*,2> enginePair(bool water,bool motorcycle,
        bool vcs,uint32_t modelId,int platform=-1) const {
        return enginePair(water,motorcycle,platform);
    }

    std::array<const CNativeSoundSample*,2> enginePair(bool water,bool motorcycle,int platform=-1) const {
        std::array<const CNativeSoundSample*,2> result{engine(water,motorcycle,false,platform),nullptr};
        if(!result[0]) {result[1]=engine(water,motorcycle,true,platform);return result;}
        const std::string& idle=result[0]->key;
        const size_t marker=idle.find("idle");
        if(marker!=std::string::npos) {
            const std::string expected=idle.substr(0,marker)+"rev"+idle.substr(marker+4);
            for(const auto& sample:samples) {
                if(sample.bankPath!=result[0]->bankPath)continue;
                // # VAG names are limited to sixteen characters; accept a shared truncated suffix.
                const size_t length=std::min(expected.size(),sample.key.size());
                if(length>=10&&expected.compare(0,length,sample.key,0,length)==0) {
                    result[1]=&sample;break;
                }
            }
        }
        if(!result[1])result[1]=engine(water,motorcycle,true,platform);
        return result;
    }

    const CNativeSoundSample* vehicleNoise(bool horn,int platform=-1) const {
        const auto found=horn?matching({"sfxcarhorn","sfxhorn","carhorn"},platform):
            matching({"sfxskid","sfxcarskid","sfxroadski","tyreskid","tireskid"},platform);
        return found.empty()?nullptr:found.front();
    }

    const CNativeSoundSample* engine(bool water, bool motorcycle, bool revving,int platform=-1) const {
        std::vector<std::string> prefixes;
        if (water) prefixes = revving ? std::vector<std::string>{"sfxboatv12loo"} :
            std::vector<std::string>{"sfxboatcruiser", "sfxfishingboat"};
        else if (motorcycle) prefixes = revving ? std::vector<std::string>{"sfxmopedrev", "sfxcarrevvtwi"} :
            std::vector<std::string>{"sfxmopedidle", "sfxcaridlevtw"};
        else prefixes = revving ? std::vector<std::string>{"sfxcarrev"} : std::vector<std::string>{"sfxcaridle"};
        const auto found = matching(prefixes,platform);
        return found.empty() ? nullptr : found.front();
    }
};
