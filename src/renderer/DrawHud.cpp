// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/frontend/ExtendedTutorialText.h"
#include "src/extras/debugmenu.h"
#include "src/vehicles/VehicleDriverAim.h"
#include "src/streaming/DTZArtwork.h"
#include "UIGlow.h"
#include "HUDFadeImgui.h"
#include "GPSOverlay.h"
#include "MissionGPS.h"
#include "Radar.h"
#include "RadarTile.h"
#include "src/frontend/PauseMap.h"
#include "src/control/Restart.h"
#include "DrawHud.h"
#include "ParticleTextures.h"
#include "InvertedMap.h"
#include "src/core/Camera.h"
#include "src/core/HostQueries.h"
#include "src/weapons/Weapon.h"
#include "src/textures/NativeTexture.h"
#include "HUDGeometry.h"
#include "HUDClusterLayout.h"
#include "Hud.h"
#include "HUDNames.h"
#include "src/control/ScriptCorona.h"
#include "src/text/Text.h"
#include "src/core/ClockEvent.h"
#include "HUDComponents.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <filesystem>
#include <optional>
#include <set>
#include <zlib.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include "DirectX.h"
#elif defined(__ANDROID__)
#include <SDL.h>
#include <GLES3/gl3.h>
#elif defined(__linux__)
#include <SDL.h>
#include <GL/gl.h>
#endif

#if defined(_WIN32) || defined(__linux__) || defined(__ANDROID__)
#define REVCS_NATIVE_HUD_OPENGL 1
#include "TextureUpload.h"
#endif

namespace {
bool properScaling = false;
bool fixRadar = false;
bool fixSprites = false;
}

void ResetHudOptions() {
    properScaling = fixRadar = fixSprites = false;
}

void AddHudOptions(CDebugMenu& menu) {
    menu.AddToggle("Render", "Proper Scaling", properScaling);
    menu.AddToggle("Render", "Fix Radar", fixRadar);
    menu.AddToggle("Render", "Fix Sprites", fixSprites);
}

namespace {
#ifdef _WIN32
using HudContext=HGLRC;
HudContext CurrentHudContext() {return wglGetCurrentContext();}
#elif defined(REVCS_NATIVE_HUD_OPENGL)
using HudContext=SDL_GLContext;
HudContext CurrentHudContext() {return SDL_GL_GetCurrentContext();}
#endif
}

namespace {
ImTextureID scriptHudTexture(const CRetailHudAssets* assets,const std::string& name,
    eWeaponIconColor color=eWeaponIconColor::Original);

std::string lowerHudName(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return value;
}
std::filesystem::path findHudDirectoryEntry(const std::filesystem::path& folder,
    const std::string& name,bool directory) {
    std::error_code error;
    std::filesystem::directory_iterator cursor(folder,
        std::filesystem::directory_options::skip_permission_denied,error),end;
    for(;!error&&cursor!=end;cursor.increment(error)) {
        if(lowerHudName(cursor->path().filename().string())!=name)continue;
        std::error_code entryError;
        const bool matches=directory?cursor->is_directory(entryError):cursor->is_regular_file(entryError);
        if(matches&&!entryError)return cursor->path();
    }
    return {};
}
std::string hudSpriteRole(const std::string& name) {
    const std::string lower = lowerHudName(name);
    for(int type=0;type<9;++type)if(lower==CoronaTextureName(type))return {};
    if (lower.find("armour") != std::string::npos || lower.find("armor") != std::string::npos || lower.find("shield") != std::string::npos) return "armour";
    if (lower.find("heart") != std::string::npos || lower.find("health") != std::string::npos) return "health";
    if (lower.find("star") != std::string::npos || lower.find("wanted") != std::string::npos) return "star";
    if (lower.find("clock") != std::string::npos || lower.find("watch") != std::string::npos) return "clock";
    if (lower.find("fist") != std::string::npos || lower.find("unarmed") != std::string::npos) return "fist";
    if (lower == "font1" || lower == "font2" || lower == "font3") return lower;
    if (lower == "gametext" || lower == "fancytext" || lower == "bigtext" || lower == "pagertext" || lower == "hudnumbers") return lower;
    if (lower == "radardisc" || lower == "radar_disc") return "radardisc";
    if (lower == "radardiscback") return "radardiscback";
    if (lower == "radar_balloon") return "radar_balloon";
    if (lower == "radar_centre" || lower == "radar_north" || lower == "mp_player") return lower;
    if (lower == "mp_car") return "mp_car";
    if(lower=="bar_inside1")return "bar_inside1dark";
    if(lower=="bar_inside2")return "bar_inside2dark";
    if (lower == "bar_inside1dark" || lower == "bar_outline" || lower == "bar_inside2dark") return lower;
    if (lower == "gun") return "gun";
    const auto key=HudKey(name);
    const auto station=RadioLogoKey(name);
    if(!station.empty())return "radio:"+station;
    if(key.size()>4&&key.compare(key.size()-4,4,"icon")==0)
        return "weapon:"+WeaponHudKey(key.substr(0,key.size()-4));
    if(key.compare(0,6,"weapon")==0&&key.size()>6)return "weapon:"+WeaponHudKey(key.substr(6));
    return {};
}
std::string nativeHudSpriteRole(const std::string& name,const char* dictionary) {
    if(!dictionary||(std::strcmp(dictionary,"hud")!=0&&
        std::strcmp(dictionary,"fsfonts")!=0&&std::strcmp(dictionary,"fonts")!=0))return {};
    return std::string(dictionary)+":"+name;
}
uint32_t hudU32(const std::vector<uint8_t>& bytes, size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 4) return 0;
    return uint32_t(bytes[offset]) | (uint32_t(bytes[offset + 1]) << 8) |
        (uint32_t(bytes[offset + 2]) << 16) | (uint32_t(bytes[offset + 3]) << 24);
}
uint32_t hudNativeTextureHash(const std::string& name) {
    std::string upper=name;
    for(char& character:upper)
        character=char(std::toupper(static_cast<unsigned char>(character)));
    return uint32_t(crc32(0,reinterpret_cast<const Bytef*>(upper.data()),
        uInt(upper.size())))^0xFFFFFFFFu;
}
bool inflateHudResource(const std::vector<uint8_t>& data, size_t offset,
    std::vector<uint8_t>& output) {
    output.clear();
    if (offset >= data.size() || data.size() - offset < 8 ||
        data[offset] != 0x78u) return false;
    z_stream stream{};
    if (inflateInit(&stream) != Z_OK) return false;
    std::unique_ptr<z_stream,decltype(&inflateEnd)> cleanup(&stream,inflateEnd);
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(data.data() + offset));
    stream.avail_in = uInt(std::min(size_t(16u * 1024u * 1024u), data.size() - offset));
    std::vector<uint8_t> chunk(65536);
    bool valid = false;
    while (output.size() < 16u * 1024u * 1024u) {
        stream.next_out = chunk.data();
        stream.avail_out = uInt(chunk.size());
        const int result = inflate(&stream, Z_NO_FLUSH);
        const size_t produced = chunk.size() - stream.avail_out;
        if (produced > 16u * 1024u * 1024u - output.size()) break;
        output.insert(output.end(), chunk.begin(), chunk.begin() + produced);
        if (result == Z_STREAM_END) { valid = true; break; }
        if (result != Z_OK || produced == 0) break;
    }
    if (!valid || output.size() < 0x40u) output.clear();
    return valid && !output.empty();
}
}

std::string CRetailHudAssets::radioSpriteName(const std::string& station,
        bool vcs,bool preferRetail) const {
    return RadioHudSpriteName(station,vcs,preferRetail,[&](const std::string& role) {
        const auto found=sprites.find(role);
        return found!=sprites.end()&&found->second&&found->second->width>0&&found->second->height>0;
    });
}

void CRetailHudAssets::load(const CDtzArchive& archive,
    const std::vector<std::wstring>& looseCandidates) {
    const bool vcs=archive.gameVariant()==eDtzGameVariant::Vcs;
    auto hudCandidates=looseCandidates;
    if(!archive.sourcePath().empty()) {
        auto folder=std::filesystem::path(archive.sourcePath()).parent_path();
        const auto addCandidate=[&](const std::filesystem::path& directory) {
            if(directory.empty())return;
            const auto file=findHudDirectoryEntry(directory,"emphud.xtx",false);
            if(!file.empty()&&std::find(hudCandidates.begin(),hudCandidates.end(),file.wstring())==hudCandidates.end())
                hudCandidates.push_back(file.wstring());
        };
        // GAME.DTZ can reside in RUNDATA itself or in RUNDATA/PSP. In both
        // layouts EMPHUD.XTX is a sibling of the platform directory.
        for(unsigned level=0;level<3&&!folder.empty();++level) {
            addCandidate(folder);
            addCandidate(findHudDirectoryEntry(folder,"rundata",true));
            const auto parent=folder.parent_path();
            if(parent==folder)break;
            folder=parent;
        }
    }
    // A new run can reuse the decoded HUD when every contributing source matches.
    uint64_t fingerprint=1469598103934665603ull;
    const auto hashByte=[&](uint8_t value){fingerprint=(fingerprint^value)*1099511628211ull;};
    const auto revision=archive.contentRevision();
    for(unsigned byte=0;byte<8;++byte)hashByte(uint8_t(revision>>(8*byte)));
    const auto hashFile=[&](const std::filesystem::path& file) {
        for(auto value:file.native()) {const auto bits=uint32_t(value);for(unsigned byte=0;byte<4;++byte)hashByte(uint8_t(bits>>(8*byte)));}
        std::error_code error;
        const auto time=std::filesystem::last_write_time(file,error);
        const uint64_t stamp=error?0:uint64_t(time.time_since_epoch().count());
        const auto size=std::filesystem::file_size(file,error);
        const uint64_t length=error?0:uint64_t(size);
        for(unsigned byte=0;byte<8;++byte) {hashByte(uint8_t(stamp>>(8*byte)));hashByte(uint8_t(length>>(8*byte)));}
    };
    hashFile(archive.sourcePath());
    hashFile(archive.companionImgPath());
    for(const auto& file:hudCandidates)hashFile(file);
    fingerprint|=1;
    if(loadedFingerprint==fingerprint&&!sprites.empty())return;
    const bool requestedPcMode=pcMode;
    pcMode=false;
    pcSpriteBindings.clear();
    pcFontBindings.clear();
    loadedFingerprint=0;
    sprites.clear();radarTiles.clear();radarAtlas=false;radarGrid=8;radarTileSize=500;radarWorldMinimum=-2000;source.clear();++generation;
    fontSprites=menuSprites=splashSprites=0;
    const auto& data=archive.unpackedBytes();
    std::set<std::string> weaponDictionaries;
    std::map<uint32_t,std::vector<int32_t>> weaponHashes;
    std::map<int32_t,std::string> weaponOwners;
    {
        const uint32_t modelCount=hudU32(data,0x38),models=hudU32(data,0x3C);
        const uint32_t textureOwner=hudU32(data,0x60);
        const uint32_t textureRows=hudU32(data,textureOwner);
        const uint32_t textureCount=hudU32(data,size_t(textureOwner)+8);
        uint32_t weaponTable=0,weaponCount=0;
        {
            for(const auto& block:archive.dataBlocks()) {
                if(block.parser!="vcs-weapon-0x70-records"||block.rowSize!=0x70||block.rowCount>64)continue;
                weaponTable=block.offset;weaponCount=block.rowCount;break;
            }
        }
        if(weaponTable>=0x20&&uint64_t(weaponTable)+uint64_t(weaponCount)*0x70u<=data.size()) {
            for(uint32_t weapon=1;weapon<weaponCount;++weapon) {
                const int32_t model=int32_t(hudU32(data,size_t(weaponTable)+weapon*0x70u+0x60u));
                if(model<0||uint32_t(model)>=modelCount||modelCount>200000||models<0x20||
                    uint64_t(models)+uint64_t(modelCount)*4>data.size())continue;
                const uint32_t info=hudU32(data,size_t(models)+uint32_t(model)*4u);
                if(info<0x20||uint64_t(info)+0x20>data.size())continue;
                weaponHashes[hudU32(data,size_t(info)+8)].push_back(int32_t(weapon));
                const int16_t dictionary=int16_t(uint16_t(data[size_t(info)+0x1E])|
                    uint16_t(data[size_t(info)+0x1F])<<8);
                if(dictionary<0||uint32_t(dictionary)>=textureCount||textureCount>4096||
                    textureRows<0x20||uint64_t(textureRows)+uint64_t(textureCount)*28>data.size())continue;
                std::string name;
                const size_t first=size_t(textureRows)+size_t(dictionary)*28+8;
                for(size_t index=0;index<20&&data[first+index];++index)
                    name.push_back(char(data[first+index]));
                if(!name.empty()) {
                    const auto dictionaryName=lowerHudName(name);
                    weaponDictionaries.insert(dictionaryName);
                    weaponOwners[int32_t(weapon)]=dictionaryName;
                }
            }
        }
    }
    auto store=[&](const std::string& textureName,RgbaImage image,const std::string& origin,
        const char* nativeDictionary=nullptr) {
        if(image.width<4||image.height<4||image.width>2048||image.height>2048||
            image.rgba.size()!=size_t(image.width)*size_t(image.height)*4)return;
        const auto role=hudSpriteRole(textureName);
        const auto name=lowerHudName(textureName);
        const auto stem=lowerHudName(std::filesystem::path(origin).stem().string());
        const auto textureKey=HudKey(textureName);
        auto pixels=std::make_shared<const RgbaImage>(std::move(image));
        const auto nativeRole=nativeHudSpriteRole(name,nativeDictionary);
        if(!nativeRole.empty())sprites.emplace(nativeRole,pixels);
        if(stem.find("font")!=std::string::npos||role=="font1"||role=="font2"||role=="font3"||
            role=="fancytext"||role=="gametext"||name=="bigtext"||name=="pagertext")++fontSprites;
        if(stem.find("menu")!=std::string::npos||stem=="emphud")++menuSprites;
        if(stem.find("loadsc")==0||stem.find("splash")==0) {sprites.emplace("splash:"+stem,pixels);++splashSprites;}
        if(origin=="GAME.DTZ:particle")sprites.emplace("particle:"+name,pixels);
        const bool existingRole=sprites.count(role)!=0;
        sprites.emplace(name,pixels);
        if(!weaponHashes.empty()) {
            const auto weapons=weaponHashes.find(hudNativeTextureHash(textureName));
            if(weapons!=weaponHashes.end())for(int32_t weapon:weapons->second) {
                const auto owner=weaponOwners.find(weapon);
                if(owner!=weaponOwners.end()&&owner->second==stem)
                    sprites.emplace("weapon:native:"+std::to_string(weapon),pixels);
            }
        }
        if(name=="bar_inside1"||name=="bar_inside2"||
            name=="bar_inside1dark"||name=="bar_inside2dark") {
            sprites[name]=pixels;
        } else if(!role.empty()&&(!existingRole||role=="bar_inside1dark"||role=="bar_inside2dark")) {
            if(role=="bar_inside1dark"||role=="bar_inside2dark") {
                auto mask=std::make_shared<RgbaImage>(*pixels);
                for(size_t pixel=0;pixel<mask->rgba.size();pixel+=4) {
                    const int intensity=std::max({int(mask->rgba[pixel]),int(mask->rgba[pixel+1]),int(mask->rgba[pixel+2])});
                    mask->rgba[pixel+3]=uint8_t(int(mask->rgba[pixel+3])*intensity/255);
                    mask->rgba[pixel]=mask->rgba[pixel+1]=mask->rgba[pixel+2]=255;
                }
                sprites[role]=std::move(mask);
            } else sprites.emplace(role,pixels);
        }
        int tile=RadarTileIndex(textureName);
        if(tile<0)tile=RadarTileIndex(stem);
        if(tile<0&&(textureKey=="radar"||textureKey=="radarmap")&&pixels->width>=512&&pixels->height>=512&&radarTiles.empty()) {
            sprites.emplace("radar:full",pixels);radarTiles[0]="radar:full";
            radarAtlas=true;radarGrid=1;radarTileSize=4000;radarWorldMinimum=-2000;
        }
        if(tile>=0) {
            if(radarAtlas) {radarTiles.clear();radarAtlas=false;radarGrid=8;radarTileSize=500;}
            const std::string key="radar:"+std::to_string(tile);
            sprites.emplace(key,pixels);radarTiles[tile]=key;
            radarGrid=std::max(8,int(std::ceil(std::sqrt(float(tile+1)))));
            radarWorldMinimum=-float(radarGrid)*radarTileSize*0.5f;
        }
        source=origin;
    };
    auto absorb = [&](LeedsTextureArchive& textures,const std::string& origin,bool fallback=false,
        const char* nativeDictionary=nullptr) {
        const auto& entries=textures.textures();
        const auto dictionary=lowerHudName(std::filesystem::path(origin).stem().string());
        for(size_t index=0;index<entries.size()&&index<512;++index) {
            const auto name=lowerHudName(entries[index].name);
            const auto role=hudSpriteRole(name);
            const auto nativeRole=nativeHudSpriteRole(name,nativeDictionary);
            const bool nativeRoleMissing=!nativeRole.empty()&&!sprites.count(nativeRole);
            const int tile=RadarTileIndex(name);
            if(fallback&&role.empty()&&tile<0&&name!="radar"&&name!="radarmap"&&
                name!="bigtext"&&name!="pagertext"&&name!="frontend_background")continue;
            bool nativeWeaponMissing=false;
            const auto weapons=weaponHashes.find(hudNativeTextureHash(entries[index].name));
            if(weapons!=weaponHashes.end())for(int32_t weapon:weapons->second) {
                const auto owner=weaponOwners.find(weapon);
                if(owner!=weaponOwners.end()&&owner->second==dictionary&&
                    !sprites.count("weapon:native:"+std::to_string(weapon))) {
                    nativeWeaponMissing=true;
                    break;
                }
            }
            if(role!="bar_inside1dark"&&role!="bar_inside2dark"&&sprites.count(name)&&(role.empty()||sprites.count(role))&&
                (tile<0||radarTiles.count(tile))&&!nativeWeaponMissing&&!nativeRoleMissing&&
                ((dictionary.find("loadsc")!=0&&dictionary.find("splash")!=0)||sprites.count("splash:"+dictionary)))continue;
            // Check before decode allocates its RGBA output.
            if(entries[index].width<4||entries[index].height<4||entries[index].width>2048||entries[index].height>2048)continue;
            RgbaImage image;std::string error;
            if(textures.decodeTexture(index,image,error))
                store(entries[index].name,std::move(image),origin,nativeDictionary);
        }
    };
    for (const auto& candidate : hudCandidates) {
        const auto path = std::filesystem::path(candidate);
        const auto name = lowerHudName(path.stem().string());
        if(!HudDictionaryWanted(name)&&!weaponDictionaries.count(name)&&name.find("loadsc")!=0&&
            name.find("splash")!=0&&name!="emphud")continue;
        LeedsTextureArchive textures; std::string error;
        if (textures.loadFromFile(candidate, LeedsPlatform::Auto, error))
            absorb(textures, path.filename().string());
    }
    const auto& directory=archive.dirEntries();
    for(size_t index=0;index<directory.size();++index) {
        const auto& entry=directory[index];
        const auto stem=lowerHudName(std::filesystem::path(entry.name).stem().string());
        if(!HudDictionaryWanted(stem)&&!weaponDictionaries.count(stem))continue;
        if(entry.detectedExtension!=".chk"&&entry.detectedExtension!=".xtx"&&entry.detectedExtension!=".txd") continue;
        std::vector<uint8_t> bytes;std::string error;
        LeedsTextureArchive textures;
        if(archive.extractDirEntryBytes(index,bytes,error)&&
           textures.loadFromMemory(bytes,LeedsPlatform::Auto,error)) absorb(textures,entry.name);
    }
    // Retail VCS: +0xE0 points to the compressed menu TXD (33 textures),
    // +0xFC points to the four font atlases (fancy/game/big/pager text).
    // The previous +0xD4/+0xDC fields are null in the shipped GAME.DTZ.
    std::set<std::string> coronaNames;
    for (int type = 0; type < 9; ++type) coronaNames.insert(CoronaTextureName(type));
    for (const auto& effect : archive.leeds2dfxEffects())
        if (effect.isLight && !effect.coronaTextureName.empty()) coronaNames.insert(effect.coronaTextureName);
    for (const auto& name : coronaNames) {
        RgbaImage image;
        if (VcsFindNativeTexture(data, vcs, name, image))
            store(name, std::move(image), "GAME.DTZ:corona");
    }
    fonts=DecodeRetailFonts(data,vcs);
    {
        auto particleNames = ParticleTextureNames(vcs, archive.isPsp());
        particleNames.insert({
            "triangle16", "muzzleflashback", "coronaring", "coronaringa",
            "shad_exp", "shad_car", "shad_bike", "shad_ped", "headlight_single",
            "footprint", "skid", "particleskid", "newspaper01_64", "newspaper02_64",
            "firehose", "zonewhite64", "xv_white_sl", "ringborderblur"
        });
        for(auto& texture:VcsFindNativeDictionaryTextures(data,vcs,"particle",particleNames))
            store(texture.name,std::move(texture.image),"GAME.DTZ:particle");
        // The shipped particle dictionary calls this raster particleskid;
        // the road-mark renderer and PC artwork use the skid role.
        const auto skid=sprites.find("particle:particleskid");
        if(skid!=sprites.end()) {
            sprites.emplace("particle:skid",skid->second);
            sprites.emplace("skid",skid->second);
        }
        for(const auto* name:{"zonewhite64","xv_white_sl","ringborderblur"}) {
            if(sprites.count(name))continue;
            RgbaImage image;
            if(VcsFindNativeTexture(data,vcs,name,image))
                store(name,std::move(image),"GAME.DTZ:marker");
        }
    }
    std::set<size_t> compressedOffsets;
    std::set<uint32_t> nativeDictionaries;
    const auto artworkHeaders = DtzArtworkHeaders(archive);
    for (const uint32_t header : {artworkHeaders.menu, artworkHeaders.fonts}) {
        const uint32_t pointer=hudU32(data,header);
        if(!pointer || pointer>=data.size()||!compressedOffsets.insert(pointer).second)continue;
        std::vector<uint8_t> unpacked;
        if(!inflateHudResource(data,pointer,unpacked))continue;
        LeedsTextureArchive textures;std::string error;
        const auto platform=archive.isPsp()?LeedsPlatform::Psp:LeedsPlatform::Ps2;
        if(textures.loadFromMemory(unpacked,platform,error,L"GAME.DTZ:CHK")) {
            const bool fontDictionary=header==artworkHeaders.fonts;
            absorb(textures,fontDictionary?"GAME.DTZ:fonts.chk":"GAME.DTZ:menu.chk",false,
                fontDictionary?("fsfonts"):nullptr);
        }
    }
    const uint32_t texList = hudU32(data, 0x60u);
    if (texList && size_t(texList) + 12u <= data.size()) {
        const uint32_t rows = hudU32(data, texList);
        const uint32_t count = hudU32(data, size_t(texList) + 8u);
        if (count > 0 && count < 100000 && rows &&
            uint64_t(rows) + uint64_t(count) * 28ull <= data.size()) {
            for (uint32_t index = 0; index < count; ++index) {
                const size_t row = size_t(rows) + size_t(index) * 28u;
                std::string resourceName;
                for (size_t character = 0; character < 20 && data[row + 8u + character]; ++character)
                    resourceName.push_back(char(data[row + 8u + character]));
                resourceName = lowerHudName(resourceName);
                if(!HudDictionaryWanted(resourceName)&&!weaponDictionaries.count(resourceName))continue;
                const uint32_t dictionary = hudU32(data, row);
                if (dictionary&&nativeDictionaries.insert(dictionary).second) {
                    const bool vcs = archive.gameVariant()==eDtzGameVariant::Vcs;
                    for (auto& native : DecodeNativeTextureDictionary(data, dictionary, vcs)) {
                        store(native.name,std::move(native.image),resourceName,resourceName.c_str());
                    }
                }
                for (size_t field : {size_t(0), size_t(4)}) {
                    const uint32_t offset = hudU32(data, row + field);
                    if (!offset || offset >= data.size()||!compressedOffsets.insert(offset).second) continue;
                    std::vector<uint8_t> inflated;
                    if (!inflateHudResource(data, offset, inflated)) continue;
                    LeedsTextureArchive textures; std::string error;
                    const auto platform=archive.isPsp()?LeedsPlatform::Psp:LeedsPlatform::Ps2;
                    if (textures.loadFromMemory(inflated, platform, error, L"GAME.DTZ:HUD"))
                        absorb(textures,resourceName,false,resourceName.c_str());
                }
            }
        }
    }
    for(const auto* name:{"fancytext","gametext","bigtext","pagertext"}) {
        const auto found=sprites.find(std::string("fsfonts:")+name);
        if(found!=sprites.end()&&found->second)sprites[name]=found->second;
    }
    {
        std::set<std::string> names;
        for(int32_t sprite=1;sprite<(55);++sprite) {
            const std::string name=RadarSpriteName(vcs,sprite);
            if(name.empty())continue;
            if(!sprites.count(name))names.insert(name);
        }
        for(const auto* name:{"fist","gren_rem","hudnumbers","bar_inside1","bar_inside2",
            "bar_inside1dark","bar_inside2dark","bar_outline"})
            if(!sprites.count(name))names.insert(name);
        for(auto& texture:VcsFindNativeTextures(data,vcs,names))
            store(texture.name,std::move(texture.image),"GAME.DTZ:native HUD");
    }
    auto bindNumbers=[&]() {
        const auto numbers=sprites.find("hudnumbers");
        if(numbers!=sprites.end()&&numbers->second) {
            const auto& image=*numbers->second;
            fonts["hudnumbers"]=VcsHudNumberFont(uint16_t(image.width),uint16_t(image.height),false);
            fonts["hudmoney"]=VcsHudNumberFont(uint16_t(image.width),uint16_t(image.height),true);
            sprites["hudmoney"]=numbers->second;
        }
    };
    bindNumbers();
    if(sprites.count("fist")&&sprites.count("star")&&sprites.count("bar_outline")&&sprites.count("radardisc")) {
        loadPcAssets(vcs);
        setPcMode(requestedPcMode);
        loadedFingerprint=fingerprint;
        return;
    }
    size_t candidates = 0;
    const size_t limit = std::min(data.size(), size_t(192u * 1024u * 1024u));
    for (size_t offset = 0; offset + 0x40u < limit && candidates < 48; offset += 4) {
        if (data[offset] != 'x' || data[offset + 1] != 'e' || data[offset + 2] != 't') continue;
        const uint32_t length = hudU32(data, offset + 8);
        if (length < 0x40u || length > 16u * 1024u * 1024u || length > data.size() - offset) continue;
        ++candidates;
        std::vector<uint8_t> bytes(data.begin() + offset, data.begin() + offset + length);
        LeedsTextureArchive textures; std::string error;
        const auto platform=archive.isPsp()?LeedsPlatform::Psp:LeedsPlatform::Ps2;
        if (textures.loadFromMemory(bytes, platform, error, L"GAME.DTZ:HUD"))
            absorb(textures, "GAME.DTZ",true);
    }
    bindNumbers();
    loadPcAssets(vcs);
    setPcMode(requestedPcMode);
    loadedFingerprint=fingerprint;
}

static void drawScriptFrameText(ImDrawList* draw, const CRetailHudAssets* assets,
    const CScriptWorld& mission, ImVec2 displaySize, bool late);
namespace {
std::string scriptTextUtf8(const std::u16string& value);
uint32_t readRetailUtf8(const unsigned char*& cursor);
void drawScriptTextLayout(ImDrawList* draw,const CRetailHudAssets* assets,const char* fontName,
    const CScriptTextLayout& layout,ImVec2 scale,ImVec2 offset);
}

static void drawVcsMissionRadarTrace(ImDrawList* draw,ImVec2 point,uint8_t extent,
    eRadarHeight height,const std::array<uint8_t,4>& color,ImVec2 scale,bool alternate) {
    const uint8_t nativeHeight=height==eRadarHeight::Above?0:
        height==eRadarHeight::Below?1:2;
    const auto primitives=VcsRadarTrace(0,0,extent,nativeHeight,color,alternate);
    const auto flags=draw->Flags;
    draw->Flags&=~ImDrawListFlags_AntiAliasedFill;
    for(const auto& primitive:primitives) {
        std::array<ImVec2,4> vertices;
        for(size_t i=0;i<vertices.size();++i)
            vertices[i]=ImVec2(point.x+primitive.points[i][0]*scale.x,
                point.y+primitive.points[i][1]*scale.y);
        const auto& rgba=primitive.color;
        const ImU32 tint=IM_COL32(rgba[0],rgba[1],rgba[2],rgba[3]);
        if(primitive.points[0]==primitive.points[1])
            draw->AddTriangleFilled(vertices[0],vertices[2],vertices[3],tint);
        else if(primitive.points[2]==primitive.points[3])
            draw->AddTriangleFilled(vertices[0],vertices[1],vertices[2],tint);
        else draw->AddQuadFilled(vertices[0],vertices[1],vertices[2],vertices[3],tint);
    }
    draw->Flags=flags;
}

static std::vector<const CScriptWorld::RadarBlip*> OrderedHudBlips(
        const CScriptWorld* mission,bool vcs) {
    std::vector<const CScriptWorld::RadarBlip*> radarBlips;
    if(mission) {
        radarBlips.reserve(mission->radarBlips.size());
        for(const auto& blip:mission->radarBlips)radarBlips.push_back(&blip);
    }
    return radarBlips;
}

void VcsDrawPauseMap(ImDrawList* draw,CGame& runtime,
        const CPathFind& paths,
    const CVector& player,float heading,bool vcs,
        const CRetailHudAssets* retailHud,CScriptWorld* mission,bool invertedMap,
        ImVec2 first,ImVec2 last,bool showPlayer,bool allowPointer,bool authorBounds) {
    if(!draw || !mission || !retailHud || last.x <= first.x || last.y <= first.y) return;
    const auto& io = ImGui::GetIO();
    const auto size = io.DisplaySize;
    if (size.x <= 0 || size.y <= 0) return;
    const bool wide = size.x > size.y * 1.5f;
    const ImVec2 scale((last.x - first.x) / 480.f, (last.y - first.y) / 224.f);
    const auto screen = [&](float x, float y) {
        return ImVec2(first.x + x * scale.x, first.y + y * scale.y);
    };
    auto& waypoint = runtime.pauseMapWaypoint;
    auto& zoom = runtime.pauseMapZoom;
    auto& panX = runtime.pauseMapPanX;
    auto& panY = runtime.pauseMapPanY;
    auto mapPlayer = player;
    if (!RadarFinitePoint(mapPlayer)) mapPlayer = {mission->x, mission->y, mission->z};
    const auto& anchor = mission->radarMapAnchor;
    const auto& local = mission->radarLocalOrigin;
    if (anchor != std::array<float,3>{}) {
        if (local == std::array<float,3>{})
            mapPlayer = {anchor[0],anchor[1],anchor[2]};
        else
            mapPlayer = {anchor[0] + mapPlayer.x - local[0], anchor[1] + mapPlayer.y - local[1],
                         anchor[2] + mapPlayer.z - local[2]};
    }

    // # Start with all of Vice City, then zoom in on Vic over 1.2 seconds.
    const double now = ImGui::GetTime();
    const int frame = ImGui::GetFrameCount();
    auto* state = ImGui::GetStateStorage();
    const auto frameKey = ImGui::GetID("VCS map frame");
    const auto timeKey = ImGui::GetID("VCS map opening");
    const int previous = state->GetInt(frameKey, -2);
    state->SetInt(frameKey, frame);
    if (previous < frame - 1 || previous > frame || ImGui::IsKeyPressed(ImGuiKey_Home, false)) {
        state->SetFloat(timeKey, float(now));
        waypoint.cursorX = waypoint.cursorY = 0;
        waypoint.legend = false;
    }
    const bool moving = io.MouseWheel != 0 || ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
        ImGui::IsKeyPressed(ImGuiKey_P) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft) ||
        ImGui::IsKeyDown(ImGuiKey_Equal) || ImGui::IsKeyDown(ImGuiKey_Minus) ||
        ImGui::IsKeyDown(ImGuiKey_GamepadL1) || ImGui::IsKeyDown(ImGuiKey_GamepadR1) ||
        ImGui::IsKeyDown(ImGuiKey_LeftArrow) || ImGui::IsKeyDown(ImGuiKey_RightArrow) ||
        ImGui::IsKeyDown(ImGuiKey_UpArrow) || ImGui::IsKeyDown(ImGuiKey_DownArrow) ||
        ImGui::IsKeyDown(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyDown(ImGuiKey_GamepadDpadRight) ||
        ImGui::IsKeyDown(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyDown(ImGuiKey_GamepadDpadDown) ||
        ImGui::IsKeyDown(ImGuiKey_A) || ImGui::IsKeyDown(ImGuiKey_D) ||
        ImGui::IsKeyDown(ImGuiKey_W) || ImGui::IsKeyDown(ImGuiKey_S) ||
        ImGui::IsKeyDown(ImGuiKey_GamepadRStickLeft) || ImGui::IsKeyDown(ImGuiKey_GamepadRStickRight) ||
        ImGui::IsKeyDown(ImGuiKey_GamepadRStickUp) || ImGui::IsKeyDown(ImGuiKey_GamepadRStickDown);
    if (moving && previous == frame - 1) state->SetFloat(timeKey, -2.f);
    const float opened = state->GetFloat(timeKey,-2.f);
    if (opened >= 0 && showPlayer && RadarFinitePoint(mapPlayer)) {
        const float t = std::clamp(float(now - opened) / 1.2f, 0.f, 1.f);
        const float progress = t*t*(3.f - 2.f*t);
        zoom = (110.f + progress * 290.f) / 110.f;
        const CPauseMap view(zoom, 0, 0, invertedMap, wide);
        const float maxX = std::max(0.f, 1.f - 240.f / view.width) * CPauseMap::Radius;
        const float maxY = std::max(0.f, 1.f - 112.f / view.height) * CPauseMap::Radius;
        const float x = (mapPlayer.x - CPauseMap::West) * progress;
        const float y = (mapPlayer.y - CPauseMap::South) * progress;
        panX = std::clamp(x,-maxX,maxX);
        panY = std::clamp(y,-maxY,maxY);
        waypoint.cursorX = std::clamp((x-panX) * view.width * view.direction / CPauseMap::Radius / 240.f,-1.f,1.f);
        waypoint.cursorY = std::clamp((3.f - (y-panY) * view.height / CPauseMap::Radius) / 112.f,-1.f,1.f);
        if (t >= 1.f) state->SetFloat(timeKey, -2.f);
    }
    const CPauseMap map(zoom,panX,panY,invertedMap,wide);
    const auto project = [&](const CVector& point) {
        const auto xy = map.screen(point.x, point.y);
        return screen(xy[0],xy[1]);
    };
    const auto inside = [&](ImVec2 point) {
        return point.x >= first.x && point.x <= last.x && point.y >= first.y && point.y <= last.y;
    };
    const auto sprite = [&](const std::string& name, ImVec2 pos, ImVec2 extent,
            ImVec2 uv0=ImVec2(0,0), ImVec2 uv1=ImVec2(1,1), ImU32 tint=IM_COL32_WHITE) {
        const auto texture=RetailSpriteTexture(retailHud,name);
        if (!texture) return false;
        draw->AddImage(texture,pos,ImVec2(pos.x+extent.x,pos.y+extent.y),uv0,uv1,tint);
        return true;
    };
    const bool stadiumRadar=mission->playerInStadium;
    const auto radarBlips=OrderedHudBlips(mission,vcs);
    if (allowPointer && !stadiumRadar && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && inside(io.MousePos)) {
        const float x = (io.MousePos.x - first.x) / scale.x;
        const float y = (io.MousePos.y - first.y) / scale.y;
        const auto point = map.world(x,y);
        if (std::abs(point[0]-CPauseMap::West) <= CPauseMap::Radius &&
            std::abs(point[1]-CPauseMap::South) <= CPauseMap::Radius) {
            waypoint.cursorX=x/240.f-1.f;
            waypoint.cursorY=y/112.f-1.f;
            map.target(waypoint);
        }
    }
    draw->PushClipRect(first,last,true);
    const float side = last.y - first.y;
    const auto left = project({CPauseMap::West-map.direction*CPauseMap::Radius,
                               CPauseMap::South+CPauseMap::Radius,0});
    if (stadiumRadar) {
        draw->AddRectFilled(first,last,IM_COL32(204,204,204,255));
    } else if (!sprite("gta3_pause_map",left,{2*map.width*scale.x,2*map.height*scale.y},
                       invertedMap?ImVec2(1,0):ImVec2(0,0),invertedMap?ImVec2(0,1):ImVec2(1,1))) {
        const int grid = retailHud->radarGrid;
        const float minimum = retailHud->radarWorldMinimum;
        const float tileSize = retailHud->radarTileSize;
        if (grid > 0 && tileSize > 0) for (const auto& tile : retailHud->radarTiles) {
            const float west = minimum + float(tile.first%grid)*tileSize;
            const float north = minimum + float(grid-tile.first/grid)*tileSize;
            const auto pos = project({invertedMap ? west+tileSize : west,north,0});
            sprite(tile.second,pos,{tileSize*map.width*scale.x/CPauseMap::Radius,
                tileSize*map.height*scale.y/CPauseMap::Radius},
                invertedMap?ImVec2(1,0):ImVec2(0,0),invertedMap?ImVec2(0,1):ImVec2(1,1));
        }
    }
    const bool gpsEnabled=runtime.extendedAndSaFeatures&&showPlayer;
    const bool gpsVisible=GpsVehicleVisible(runtime.occupiedVehicle,runtime.vehicleAction,
        runtime.transitionVehicle,runtime.vehicleTransitionPrepared,runtime.vehiclePhase.phase);
    const auto gpsDestination=ResolveMissionGpsDestination(runtime.pauseMapWaypoint,
        mission,player,runtime.missionRoutesEnabled,vcs);
    runtime.gpsRoute.update(paths, player, gpsDestination, gpsEnabled,
        mission ? &mission->roadChanges : nullptr);
    if(gpsEnabled && gpsVisible && gpsDestination.active && !stadiumRadar) {
        const auto& points=runtime.gpsRoute.points();
        const float width=std::clamp(side/280.0f,1.0f,3.0f);
        for(size_t index=1;index<points.size();++index) {
            const auto first=project(points[index-1]);
            const auto second=project(points[index]);
            if(!std::isfinite(first.x)||!std::isfinite(first.y)||
               !std::isfinite(second.x)||!std::isfinite(second.y))continue;
            draw->AddLine(first,second,GpsOutlineColor(vcs),width+2.0f);
            draw->AddLine(first,second,GpsRouteColor(vcs),width);
        }
    }
    for(const auto* item:radarBlips) {
        const auto& blip=*item;
        if(!MissionRadarTraceDisplayed(*mission,blip,vcs,true))continue;
        CVector position;
        if(!MissionBlipPosition(*mission,blip,position,vcs))continue;
        const auto point=project(RadarBlipPoint(*mission,blip,position,true));
        if(!inside(point))continue;
        auto rgba=MissionRadarTint(blip,vcs);
        const ImU32 tint=IM_COL32(rgba[0],rgba[1],rgba[2],rgba[3]);
        const char* name=RadarSpriteName(vcs,blip.sprite);
        const ImVec2 extent((12*scale.x),
            (12*scale.y));
        const bool drawn=blip.sprite>0&&*name&&sprite(name,
            ImVec2(point.x-extent.x*.5f,point.y-extent.y*.5f),extent,
            ImVec2(0,0),ImVec2(1,1),tint);
        if(drawn||blip.sprite>0)continue;
        rgba=MissionBlipColor(blip.color,blip.bright,vcs);
        rgba[3]=255;
        const auto height=RadarHeight(position.z,mapPlayer.z);
        drawVcsMissionRadarTrace(draw,point,uint8_t(blip.scale),height,rgba,
            scale,wide);
    }
    if(runtime.mapCollectibleLayer>=0&&runtime.mapCollectibleLayer<3) {
        const int layer=runtime.mapCollectibleLayer;
        // Retail MAIN registers completed jumps/rampages/balloons in
        // layers0/1/2; the pause-map selector displays one layer.
        const char* name=VcsRadarSpriteName(48+layer);
        for(const auto& position:mission->toggleableRadarBlips[size_t(layer)]) {
            const auto point=project({position[0],position[1],0});
            if(!inside(point))continue;
            if(!sprite(name,ImVec2(point.x-8*scale.x,point.y-8*scale.y),ImVec2(16*scale.x,16*scale.y)))
                draw->AddCircleFilled(point,4,IM_COL32_WHITE,12);
        }
    }
    if(runtime.pauseMapWaypoint.active) {
        const auto target=project({runtime.pauseMapWaypoint.x,runtime.pauseMapWaypoint.y,0});
        if(inside(target)) {
            const float marker=std::max(4.0f,side*.018f);
            draw->AddCircleFilled(target,marker+2.0f,IM_COL32(90,10,55,255),16);
            draw->AddCircleFilled(target,marker,IM_COL32(255,199,55,255),16);
        }
    }
    const auto point = project(mapPlayer);
    const int arrow = CPauseMap::arrow(heading, invertedMap);
    if (!stadiumRadar && allowPointer) {
        const float x = 240.f + waypoint.cursorX * 240.f;
        const float y = 112.f + waypoint.cursorY * 112.f;
        const auto pink = IM_COL32(255,139,194,180);
        draw->AddRectFilled(screen(x-1,0),screen(x+1,224),pink);
        draw->AddRectFilled(screen(0,y-1),screen(480,y+1),pink);
    }
    // # Put the tip of the flashing arrow on Vic.
    if (showPlayer && inside(point) && CPauseMap::flash(uint64_t(now*1000))) {
        static constexpr float offset[8][2] = {
            {0,14},{-8.88f,8.88f},{-14,0},{-8.88f,-8.88f},
            {0,-14},{8.88f,-8.88f},{14,0},{8.88f,8.88f}
        };
        const auto name = VcsRadarSpriteName(21+arrow);
        const ImVec2 pos(point.x+(offset[arrow][0]-16)*scale.x,point.y+(offset[arrow][1]-16)*scale.y);
        const ImVec2 extent(32*scale.x,32*scale.y);
        sprite(name,{pos.x+scale.x,pos.y+scale.y},extent,{0,0},{1,1},IM_COL32_BLACK);
        if (!sprite(name,pos,extent))
            sprite("radar_centre",{point.x-6*scale.x,point.y-6*scale.y},{12*scale.x,12*scale.y});
    }
    const auto translate = [&](const std::string& key,const char* fallback) {
        const auto value = scriptTextUtf8(MissionFormattedText(*mission,key));
        return value.empty() || value == key ? std::string(fallback) : value;
    };
    const auto caption = [&](float x,float y,const std::string& label,float height,float width,
                            ImU32 color,const char* font) {
        revcsDrawText(draw,retailHud,screen(x+1,y+1),IM_COL32_BLACK,label.c_str(),
            height*scale.y,width*scale.x,font);
        revcsDrawText(draw,retailHud,screen(x,y),color,label.c_str(),
            height*scale.y,width*scale.x,font);
    };
    const auto cursor = map.cursor(waypoint);
    const auto area = [&]() -> std::string {
        if (std::hypot(cursor[0]-mapPlayer.x,cursor[1]-mapPlayer.y) < 1.f && mission->areaNameForced)
            return mission->areaNameKey;
        if (mission->zones) {
            const CVector location{cursor[0],cursor[1],25.f};
            const auto& zones = mission->zones->navigation;
            for (uint32_t type : {1u,0u}) {
                for (auto zone = zones.rbegin(); zone != zones.rend(); ++zone) {
                    if (zone->type == type && zone->contains(location)) return zone->name;
                }
            }
        }
        return "VICE_C";
    };
    if (!authorBounds)
        caption(20,10,translate("FEB_MAP","Map"),24,215,IM_COL32(237,130,180,255),"fancytext");
    if (!stadiumRadar)
        caption(20,201,translate(area(),"Vice City"),20,430,IM_COL32(30,255,255,255),"fancytext");
    if (waypoint.legend) {
        draw->AddRectFilled(screen(28,44),screen(452,198),IM_COL32(42,38,47,205));
        int row = 0;
        const auto entry = [&](int icon, const std::string& label) {
            if (row >= 18 || label.empty()) return;
            const float x = row < 9 ? 43.f : 240.f;
            const float y = 49.f + (row % 9) * 16.f;
            if (icon > 0)
                sprite(VcsRadarSpriteName(icon),screen(x,y),{14*scale.x,14*scale.y});
            else
                draw->AddCircleFilled(screen(x+7,y+7),4*scale.y,
                    icon<0?IM_COL32(255,199,55,255):IM_COL32_WHITE,16);
            caption(x+20,y,label,13,172,IM_COL32_WHITE,"gametext");
            ++row;
        };
        if (showPlayer) entry(21+arrow,translate("LG_02","You Are Here"));
        if (waypoint.active) entry(-1,translate("LG_16","Player Target"));
        std::set<int> seen;
        for (const auto* item : radarBlips) {
            if (!MissionRadarTraceDisplayed(*mission,*item,vcs,true)) continue;
            const int icon = item->sprite;
            if (!seen.insert(icon).second) continue;
            if (icon == 0) entry(0,translate("LG_50","Destination"));
            if ((icon >= 4 && icon <= 12 && icon != 7) || (icon >= 35 && icon <= 47)) {
                const int key = icon >= 35 ? icon-1 : icon;
                entry(icon,translate((key<10 ? "LG_0" : "LG_")+std::to_string(key),""));
            }
        }
        if (runtime.mapCollectibleLayer == 0) entry(48,translate("MO_USJ","Unique Stunts"));
        if (runtime.mapCollectibleLayer == 1) entry(49,translate("MO_RAMP","Rampages"));
        if (runtime.mapCollectibleLayer == 2) entry(50,translate("MO_HP","Red Balloons"));
    }
    draw->PopClipRect();
}

void revcsDrawHud(CGame& runtime,const CPathFind& paths,
    const std::vector<CTrafficActor>& pedestrians,
    const CVector& player,float heading,float cameraYaw,bool vcs,bool debugMenuOpen,bool cutsceneActive,
    const CRetailHudAssets* retailHud,CScriptWorld* mission,const CCamera* camera,float cinematicViewportTop,
    bool invertedMap,RadarOverlay radarOverlay,const CPcHelpBindings* helpBindings,int activeMission,bool psp,
    eWeaponIconColor weaponIconColor,bool betaFeatures) {
    const auto size=ImGui::GetIO().DisplaySize;
    if(size.x<240||size.y<180) return;
    auto* draw=ImGui::GetForegroundDrawList();
    const bool gpsEnabled = runtime.extendedAndSaFeatures;
    const bool gpsVisible = GpsVehicleVisible(runtime.occupiedVehicle, runtime.vehicleAction,
        runtime.transitionVehicle, runtime.vehicleTransitionPrepared, runtime.vehiclePhase.phase);
    const bool scriptedCamera=mission&&(mission->camera.active||mission->camera.cutsceneOwned||
        mission->camera.transitioning||mission->camera.transitionPending||mission->cutscene.playing);
    const float cameraHudOpacity=runtime.missionHudCameraFade.update(runtime.extendedAndSaFeatures,
        activeMission,scriptedCamera,runtime.elapsed);
    const ImU32 accent=IM_COL32(244,112,196,255);
    const float left=22;
    const bool retailCutsceneHudSuppressed = cutsceneActive ||
        (mission && (mission->widescreen || mission->cutscene.playing));
    if(!runtime.pauseMenu && runtime.playerRestart.active() && !runtime.playerRestart.controlReleased) {
        const auto presentation=PlayerRestartPresentation(runtime.playerRestart,vcs);
        if(mission&&!retailCutsceneHudSuppressed) {
            VcsDrawMissionPresentation(draw,retailHud,*mission,size,camera,&runtime,vcs);
            drawScriptFrameText(draw,retailHud,*mission,size,true);
        }
        if(presentation.showMessage) {
            const auto label=mission?scriptTextUtf8(MissionFormattedText(*mission,presentation.messageKey)):std::string{};
            VcsDrawRestartTitle(draw,retailHud,size,vcs,
                runtime.playerRestart.cause==eRestartCause::Arrest,label);
            if(*presentation.noticeKey && size.x > 60.0f) {
                const bool arrested=runtime.playerRestart.cause==eRestartCause::Arrest;
                std::string notice=mission?scriptTextUtf8(MissionFormattedText(*mission,presentation.noticeKey)):std::string{};
                if(notice.empty() || notice==presentation.noticeKey) notice=arrested?
                    "When you get busted, you're taken to the nearest police station.":
                    "When you get wasted, you're taken to the nearest hospital.";
                const float width=std::min(460.0f,size.x-40.0f);
                const float textHeight=std::clamp(size.y*.027f,13.0f,21.0f);
                const auto textSize=revcsMeasureText(retailHud,notice.c_str(),textHeight,width-20,"gametext");
                const float top=size.y*.43f+std::clamp(size.y*.075f,30.f,64.f)+12.f;
                const ImVec2 left((size.x-width)*.5f,top);
                draw->AddRectFilled(left,ImVec2(left.x+width,top+textSize.y+16),IM_COL32(0,0,0,205),3);
                revcsDrawText(draw,retailHud,ImVec2(left.x+10,top+8),IM_COL32_WHITE,
                    notice.c_str(),textHeight,width-20,"gametext");
            }
        }
        return;
    }
    if(!runtime.pauseMenu && !retailCutsceneHudSuppressed && !runtime.playerRestart.active() && runtime.respawnFade>0) {
        draw->AddRectFilled(ImVec2(0,0),size,IM_COL32(0,0,0,int(255*std::clamp(runtime.respawnFade,0.0f,1.0f))));
        return;
    }
    if(!runtime.pauseMenu && !runtime.missionText.empty()) {
        const float width=std::min(680.0f,size.x-80.0f);
        float height=std::clamp(size.y/28.0f,18.0f,30.0f);
        auto extent=revcsMeasureText(retailHud,runtime.missionText.c_str(),height,width);
        const bool cinematic=mission&&(mission->widescreen||mission->cutscene.playing);
        const float panelHeight=std::max(0.0f,size.y-cinematicViewportTop)*0.12f;
        const float panelTop=size.y-panelHeight;
        if(cinematic) {
            const float available=std::max(1.0f,panelHeight-8.0f);
            for(unsigned attempt=0;attempt<8&&extent.y>available;++attempt) {
                height*=std::min(0.95f,available/extent.y);
                extent=revcsMeasureText(retailHud,runtime.missionText.c_str(),height,width);
            }
            draw->PushClipRect(ImVec2(0,panelTop),size,true);
        }
        const ImVec2 origin(size.x*0.5f,cinematic?panelTop+(panelHeight-extent.y)*0.5f:
            size.y-std::max(28.0f,size.y*0.06f)-extent.y);
        for(const ImVec2 offset:{ImVec2(-1,0),ImVec2(1,0),ImVec2(0,-1),ImVec2(0,1)})
            revcsDrawText(draw,retailHud,ImVec2(origin.x+offset.x,origin.y+offset.y),
                IM_COL32(0,0,0,255),runtime.missionText.c_str(),height,width,"gametext",true);
        revcsDrawText(draw,retailHud,origin,IM_COL32_WHITE,
            runtime.missionText.c_str(),height,width,"gametext",true);
        if(cinematic)draw->PopClipRect();
    }
    if(mission&&!runtime.pauseMenu)VcsDrawMissionPresentation(draw,retailHud,*mission,size,camera,&runtime,vcs);
    if ((!runtime.pauseMenu && retailCutsceneHudSuppressed) ||
        (!runtime.pauseMenu && (!runtime.hud || (mission && !mission->wantsHud)))) {
        if (mission) {
            drawScriptFrameText(draw, retailHud, *mission, size, true);
        }
        return;
    }
    const float missionHudOpacity=runtime.pauseMenu?1.0f:std::min(cameraHudOpacity,MissionHudFadeOpacity(runtime.extendedAndSaFeatures,
        runtime.pauseMenu,mission!=nullptr,mission?mission->fadeAlpha:0.0f,
        eHudFadeDirection::AgainstScreenOverlay));
    CHudFadeVertices missionHudFade(draw,missionHudOpacity);
    if(mission&&!debugMenuOpen&&!runtime.pauseMenu&&!runtime.paused) {
        VcsDrawVcsAreaCaption(draw,retailHud,*mission,size);
        VcsDrawVcsVehicleCaption(draw,retailHud,*mission,size);
    }
    const auto text=[&](ImVec2 at,ImU32 color,const char* value) {
        revcsDrawText(draw,retailHud,ImVec2(at.x+1,at.y+1),IM_COL32(0,0,0,255),value,ImGui::GetFontSize());
        revcsDrawText(draw,retailHud,at,color,value,ImGui::GetFontSize());
    };
    const auto textureFor = [&](const std::string& role)->ImTextureID {
        return RetailSpriteTexture(retailHud,role);
    };
    const auto pcSpriteBound = [&](const char* role,const char* pcSource) {
        if(!retailHud||!retailHud->pcMode)return false;
        const auto current=retailHud->sprites.find(role);
        const auto replacement=retailHud->sprites.find(pcSource);
        return current!=retailHud->sprites.end()&&replacement!=retailHud->sprites.end()&&
            current->second&&current->second==replacement->second;
    };
    if(camera&&!debugMenuOpen&&!runtime.pauseMenu)
        VcsDrawTargetIndicator(draw,textureFor("triangle16"),textureFor("sitem16"),runtime,pedestrians,*camera,size,
            mission?mission->cameraNearClip:.1f);
    const auto sprite = [&](const std::string& role,ImVec2 pos,ImVec2 dimensions,
        ImVec2 uv0=ImVec2(0,0),ImVec2 uv1=ImVec2(1,1),ImU32 tint=IM_COL32_WHITE,
        eWeaponIconColor color=eWeaponIconColor::Original) {
        const auto texture=scriptHudTexture(retailHud,role,color);if(!texture)return false;
        draw->AddImage(texture,pos,ImVec2(pos.x+dimensions.x,pos.y+dimensions.y),uv0,uv1,tint);
        return true;
    };
    const bool stadiumRadar=mission&&(mission->playerInStadium);
    if(runtime.pauseMenu) {
        if (runtime.pauseMap && mission && retailHud) {
            VcsDrawPauseMap(draw,runtime,paths,player,heading,vcs,retailHud,mission,
                invertedMap,ImVec2(0,0),ImVec2(size.x,size.y*224.f/272.f),true,true);
        }
        return;
    }
    const auto radarBlips=OrderedHudBlips(mission,vcs);
    if(!runtime.suppressLevelSplash&&!runtime.splashScreen.empty()&&runtime.elapsed-runtime.splashStartedAt<3.5f) {
        std::string splash=lowerHudName(runtime.splashScreen);
        const auto extension=splash.find('.');
        if(extension!=std::string::npos)splash.resize(extension);
        const auto key="splash:"+splash;
        if(retailHud) {
            const auto found=retailHud->sprites.find(key);
            if(found!=retailHud->sprites.end()&&found->second&&found->second->pspRaster) {
                const float scale=std::min(size.x/480.0f,(size.y-cinematicViewportTop)/272.0f);
                const ImVec2 extent(480*scale,272*scale);
                const ImVec2 origin((size.x-extent.x)*.5f,(size.y+cinematicViewportTop-extent.y)*.5f);
                draw->AddRectFilled(ImVec2(0,cinematicViewportTop),size,IM_COL32_BLACK);
                if(sprite(key,origin,extent))return;
            }
        }
        if(sprite(key,ImVec2(0,0),size))return;
    }
    const bool grabbedByInfected=runtime.playerInfectedEncounter.held();
    const bool disabledTutorial = !runtime.extendedAndSaFeatures && mission &&
        VcsTutorial::isExtendedHelp(mission->helpMessage);
    if(grabbedByInfected||(!disabledTutorial&&!runtime.missionHelp.empty())) {
        const float width=std::min(430.0f,size.x-44.0f);
        CTextLayout helpLayout;
        if(helpBindings&&helpBindings->keyboard)helpLayout.pcHelpBindings=helpBindings;
        const bool movementHelp = mission && VcsTutorial::isMovementHelp(mission->helpMessage);
        std::string deviceHelp;
        const char* helpText = runtime.missionHelp.c_str();
        if(grabbedByInfected) {
            helpText=helpBindings&&(helpBindings->touch||!helpBindings->keyboard)?
                "Tap Jump rapidly to shake the zombie off!":"Tap SPACE rapidly to shake the zombie off!";
        } else if (runtime.extendedAndSaFeatures && mission && mission->helpMessage == "CLOTHA" && helpBindings) {
            deviceHelp = ExpandPcHelpControlText(runtime.missionHelp, *helpBindings, true, psp);
            helpText = deviceHelp.c_str();
        } else if (movementHelp && helpBindings && !helpBindings->keyboard) {
            deviceHelp = VcsMovementHelpForDevice(runtime.missionHelp, helpBindings->touch);
            helpText = deviceHelp.c_str();
        }
        const auto measured=revcsMeasureText(retailHud,helpText,17,width-20,"gametext",&helpLayout);
        draw->AddRectFilled(ImVec2(22,25),ImVec2(22+width,45+measured.y),IM_COL32(0,0,0,190),3);
        revcsDrawText(draw,retailHud,ImVec2(32,35),IM_COL32_WHITE,
            helpText,17,width-20,"gametext",false,&helpLayout);
    }
    if(mission&&retailHud&&mission->pager.displayed()&&
        std::isfinite(mission->pager.displayOffset)) {
        const auto texture=RetailSpriteTexture(retailHud,"hud:pager");
        if(texture) {
            // # VCS PSP 0x1B89E4 draws the pager with the game font.
            constexpr float pspCorrection=272.0f/(480.0f*.75f);
            const bool widescreen=!psp&&size.x/size.y>1.5f;
            const ImVec2 scale(size.x/480.0f,size.y/272.0f);
            const float offset=mission->pager.displayOffset;
            const auto point=[&](float x,float y) {return ImVec2(x*scale.x,y*scale.y);};
            if(psp) {
                draw->AddImage(texture,point(26.0f-offset,27.0f*pspCorrection),
                    point(186.0f-offset,107.0f*pspCorrection),
                    ImVec2(.015f,0),ImVec2(1,.995f),IM_COL32_WHITE);
            } else {
                draw->AddImage(texture,point(26.0f-offset,18.66666603088379f),
                    point((widescreen?122.0f:154.0f)-offset,63.578941345214844f),
                    ImVec2(.001f,0),ImVec2(1,.999f),IM_COL32_WHITE);
            }
            // # The PC game font is too tall for the PSP LCD.
            const char* pagerFont=psp?"gametext":"pagertext";
            if(psp&&pcSpriteBound("gametext","pc:gametext")&&
                retailHud->fonts.count("retail:gametext")&&retailHud->sprites.count("retail:gametext"))
                pagerFont="retail:gametext";
            const auto font=retailHud->fonts.find(pagerFont);
            if(font!=retailHud->fonts.end()) {
                std::u16string text;
                const auto* cursor=reinterpret_cast<const unsigned char*>(runtime.pagerText.c_str());
                while(*cursor) {
                    const uint32_t code=readRetailUtf8(cursor);
                    if(code<=0xFFFFu)text.push_back(char16_t(code));
                    else {
                        text.push_back(char16_t(0xD800u+((code-0x10000u)>>10)));
                        text.push_back(char16_t(0xDC00u+((code-0x10000u)&0x3FFu)));
                    }
                }
                const ImVec4 clip=psp?ImVec4(39.0f-offset,31,169.0f-offset,52):
                    ImVec4((widescreen?34.0f:38.0f)-offset,28,(widescreen?113.0f:142.0f)-offset,56);
                const auto layout=LayoutScriptText(font->second,text,
                    psp?.8f*pspCorrection:.4f,widescreen,true,
                    int32_t((psp?40.0f:34.0f)-offset),psp?int32_t(41.0f*pspCorrection):28,
                    clip,0,psp?IM_COL32(72,77,71,255):IM_COL32(50,50,50,255),false,false,true);
                draw->PushClipRect(point(clip.x,clip.y),point(clip.z,clip.w),true);
                drawScriptTextLayout(draw,retailHud,psp?pagerFont:"fsfonts:pagertext",layout,scale,{});
                draw->PopClipRect();
            }
        }
    }
    // Gameplay HUD stays anchored to the screen, even when the Game
    // controls are open. Sliding it left put the money/bars beneath the panel.
    (void)debugMenuOpen;
    const auto componentVisible = [&](uint8_t component) {
        return !mission || VcsHudComponentVisible(*mission,component);
    };
    const auto cluster=HudClusterLayout(size.x,size.y,runtime.armour>0,cinematicViewportTop);
    // HOOK_WIDESCREEN_MODE is native preference14; 2AF658 reads that flag.
    const bool scaleHud = properScaling && size.y > cinematicViewportTop;
    const bool nativeWide=scaleHud || (size.y>cinematicViewportTop&&size.x/(size.y-cinematicViewportTop)>1.5f);
    auto vcsHud=VcsHudLayout(size.x,size.y,cinematicViewportTop,nativeWide);
    // # Keep the bars and numbers against the right edge.
    if (scaleHud) vcsHud.scaleX = vcsHud.scaleY;
    const float hudOffset = scaleHud ? size.x - vcsHud.x(480) : 0.f;
    const auto hudRight = [&](float x) { return hudOffset + vcsHud.x(x); };
    const auto placeBar = [&](CVcsHudBarLayout bar) {
        bar.left += hudOffset;
        bar.fillRight += hudOffset;
        bar.right += hudOffset;
        return bar;
    };
    const uint32_t hudFrame=mission?mission->nativeFrameCounter:runtime.trafficClockMilliseconds*30u/1000u;
    const uint32_t hudTime=mission?mission->gameMilliseconds:runtime.trafficClockMilliseconds;
    const auto numberUv=[&](unsigned char code,std::array<float,4>& uv) {
        if(!retailHud)return false;
        const auto advanced=retailHud->sprites.find("advanced:hudnumbers");
        const auto active=retailHud->sprites.find("hudnumbers");
        const bool advancedAtlas=advanced!=retailHud->sprites.end()&&
            active!=retailHud->sprites.end()&&advanced->second&&active->second==advanced->second;
        if(!advancedAtlas&&!pcSpriteBound("hudnumbers","pc:hudnumbers"))return false;
        const auto image=retailHud->sprites.find("hudnumbers");
        const auto font=retailHud->fonts.find("hudnumbers");
        if(image==retailHud->sprites.end()||!image->second||font==retailHud->fonts.end())return false;
        const auto* glyph=RetailTextGlyph(font->second,code==0x16?'*':code);
        if(!glyph||!glyph->atlasWidth||!glyph->atlasHeight)return false;
        const float width=float(image->second->width),height=float(image->second->height);
        uv={(glyph->u+.5f)/width,(glyph->v+.5f)/height,
            (glyph->u+glyph->atlasWidth-.5f)/width,(glyph->v+glyph->atlasHeight-.5f)/height};
        return true;
    };
    const auto vcsNumericText=[&](float nativeX,float nativeY,ImU32 colour,
        const char* value,const char* fontName) {
        const uint8_t alpha=uint8_t(((colour>>IM_COL32_A_SHIFT)&255u)*209u/255u);
        const bool money=std::strcmp(fontName,"hudmoney")==0;
        const auto glyphs=VcsHudNumbers(value,nativeX,nativeY,money,nativeWide,alpha);
        size_t character=0;
        for(const auto& glyph:glyphs) {
            const auto& rectangle=glyph.rectangle;
            auto uv=glyph.uv;
            const auto code=static_cast<unsigned char>(value[character++]);
            const bool monochrome=numberUv(code,uv);
            auto rgba=glyph.color;
            // Native hudnumbers contains these ink colors; the PC atlas is white.
            if(monochrome&&code!='*')rgba=money?std::array<uint8_t,4>{32,110,32,alpha}:
                std::array<uint8_t,4>{193,140,44,alpha};
            sprite("hudnumbers",ImVec2(hudRight(rectangle[0]),vcsHud.y(rectangle[1])),
                ImVec2(vcsHud.x(rectangle[2]-rectangle[0]),(rectangle[3]-rectangle[1])*vcsHud.scaleY),
                ImVec2(uv[0],uv[1]),ImVec2(uv[2],uv[3]),IM_COL32(rgba[0],rgba[1],rgba[2],rgba[3]));
        }
    };
    char hudValue[64];
    const auto clock=ClockParts(runtime.clockHour);
    std::snprintf(hudValue,sizeof(hudValue),"%02d:%02d",
        int(clock.hour),int(clock.minute));
    if(componentVisible(1)&&(!mission||(VcsClockEventVisible(*mission,runtime.clockHour)))) {
        vcsNumericText(vcsHud.moneyLeft(),17.0f,IM_COL32_WHITE,hudValue,"hudnumbers");
    }
    const auto iconColor=EffectiveWeaponIconColor(weaponIconColor,vcs,betaFeatures);
    if(componentVisible(0)) {
        const auto* weapon=runtime.equippedWeapon<runtime.weapons.size()?
            &runtime.weapons[runtime.equippedWeapon]:nullptr;
        const auto* inventory=runtime.equippedWeapon<runtime.inventory.size()?
            &runtime.heldWeaponInventory():nullptr;
        const auto native=VcsWeaponHud(weapon?std::max(0,weapon->nativeId):0,
            weapon?weapon->slot:0,weapon?weapon->clipSize:0,
            inventory?inventory->ammunition:0,inventory?inventory->magazine:0,nativeWide,
            true,(!mission||mission->vcsAmmoHudVisible)&&inventory,runtime.killFrenzy.active());
        const auto& rectangle=native.icon;
        const auto tint=IM_COL32(255,255,255,native.alpha);
        ImVec2 iconPosition(hudRight(rectangle.left),vcsHud.y(rectangle.top));
        ImVec2 iconSize(vcsHud.x(rectangle.right-rectangle.left),
            (rectangle.bottom-rectangle.top)*vcsHud.scaleY);
        if (fixSprites) {
            const float side = std::min(iconSize.x, iconSize.y);
            iconPosition.x += (iconSize.x-side)*.5f;
            iconPosition.y += (iconSize.y-side)*.5f;
            iconSize = ImVec2(side, side);
        }
        sprite(VcsWeaponIconKey(native.nativeWeapon),iconPosition,iconSize,
            ImVec2(0,0),ImVec2(1,1),tint,iconColor);
        if(retailHud) {
            const auto font=retailHud->fonts.find("pagertext");
            if(font!=retailHud->fonts.end())for(size_t index=0;index<native.textCount;++index) {
                const auto& part=native.ammunition[index];
                const auto& box=part.clip;
                const ImVec4 clip(box.left,box.top,box.right,box.bottom);
                const std::u16string text(part.text.begin(),part.text.end());
                const auto layout=LayoutScriptText(font->second,text,native.fontScale,
                    nativeWide,true,0,0,clip,part.alignment,tint);
                draw->PushClipRect(ImVec2(hudRight(box.left),vcsHud.y(box.top)),
                    ImVec2(hudRight(box.right),vcsHud.y(box.bottom)),true);
                drawScriptTextLayout(draw,retailHud,"pagertext",layout,
                    ImVec2(vcsHud.scaleX,vcsHud.scaleY),
                    ImVec2(hudOffset/vcsHud.scaleX,vcsHud.scaleY>0?vcsHud.top/vcsHud.scaleY:0));
                draw->PopClipRect();
            }
        }
    } else {}
    const auto visibleHudItem=[&](int16_t item) {
        return true;
    };
    const bool healthVisible=componentVisible(4)&&visibleHudItem(4)&&
        (!mission||HudObjectVisible(*mission,4,runtime.health));
    const bool armourVisible=componentVisible(3)&&visibleHudItem(3);
    {
        const auto vcsBar=[&](float level,float maximum,bool armour) {
            const auto bar=placeBar(vcsHud.bar(level,maximum,armour));
            const float height=bar.bottom-bar.top;
            const char* fill=armour?"bar_inside1":"bar_inside2";
            const char* empty=armour?"bar_inside1dark":"bar_inside2dark";
            const ImU32 tint=IM_COL32(255,255,255,209);
            if(bar.fillRight>bar.left&&!sprite(fill,ImVec2(bar.left,bar.top),
                ImVec2(bar.fillRight-bar.left,height),ImVec2(0,0),ImVec2(bar.fillU,1),tint))
                draw->AddRectFilled(ImVec2(bar.left,bar.top),ImVec2(bar.fillRight,bar.bottom),
                    armour?IM_COL32(180,200,235,255):IM_COL32(244,112,196,255));
            if(bar.right>bar.fillRight&&!sprite(empty,ImVec2(bar.fillRight,bar.top),
                ImVec2(bar.right-bar.fillRight,height),ImVec2(bar.fillU,0),ImVec2(1,1),tint))
                draw->AddRectFilled(ImVec2(bar.fillRight,bar.top),ImVec2(bar.right,bar.bottom),
                    IM_COL32(25,20,27,220));
            if(!sprite("bar_outline",ImVec2(bar.left,bar.top),ImVec2(bar.right-bar.left,height),
                ImVec2(0,0),ImVec2(1,1),tint))
                draw->AddRect(ImVec2(bar.left,bar.top),ImVec2(bar.right,bar.bottom),IM_COL32_WHITE);
        };
        if(healthVisible)vcsBar(runtime.health,runtime.maximumHealth(),false);
        bool reserveVisible=false;
        const auto vcsMeter=[&](float fraction,const CVcsHudMeter& meter,bool oxygen) {
            reserveVisible=true;
            if(meter.alpha==0)return;
            const auto bar=placeBar(vcsHud.meter(fraction));
            const float height=bar.bottom-bar.top;
            const uint8_t alpha=uint8_t(unsigned(meter.alpha)*209u/255u);
            const ImU32 tint=oxygen?IM_COL32(31,31,127,alpha):IM_COL32(31,127,31,alpha);
            if(bar.fillRight>bar.left&&!sprite("bar_inside1",ImVec2(bar.left,bar.top),
                ImVec2(bar.fillRight-bar.left,height),ImVec2(0,0),ImVec2(bar.fillU,1),tint))
                draw->AddRectFilled(ImVec2(bar.left,bar.top),ImVec2(bar.fillRight,bar.bottom),tint);
            if(bar.right>bar.fillRight&&!sprite("bar_inside1dark",ImVec2(bar.fillRight,bar.top),
                ImVec2(bar.right-bar.fillRight,height),ImVec2(bar.fillU,0),ImVec2(1,1),tint))
                draw->AddRectFilled(ImVec2(bar.fillRight,bar.top),ImVec2(bar.right,bar.bottom),
                    IM_COL32(8,8,16,alpha));
            if(!sprite("bar_outline",ImVec2(bar.left,bar.top),ImVec2(bar.right-bar.left,height),
                ImVec2(0,0),ImVec2(1,1),tint))
                draw->AddRect(ImVec2(bar.left,bar.top),ImVec2(bar.right,bar.bottom),tint);
        };
        if(mission) {
            auto& meters=mission->vcsHudMeters;
            if(!runtime.paused&&!runtime.pauseMenu)
                meters.advance(runtime.playerWater.active,mission->nativeScriptTimeStep,
                    mission->nativeFrameCounter);
            if(meters.oxygenVisible())vcsMeter(runtime.playerWater.air/30.0f,meters.oxygen,true);
            if(meters.sprintVisible())vcsMeter(mission->playerSprintMaximum>0?
                mission->playerSprintEnergy/mission->playerSprintMaximum:0,meters.sprint,false);
        } else if(runtime.playerWater.active) {
            CVcsHudMeter meter;
            meter.alpha=255;
            meter.phase=CVcsHudMeter::Phase::Visible;
            vcsMeter(runtime.playerWater.air/30.0f,meter,true);
        }
        // # SLUS_215.90 0x31E4C4. Armour flashes for two seconds after a hit.
        if(!reserveVisible&&armourVisible&&
            ArmourBarVisible(runtime.armour,-1,hudFrame,runtime.moneyCounter.armourLostAt,hudTime)&&
            (!mission||HudObjectVisible(*mission,3,runtime.armour)))
            vcsBar(runtime.armour,runtime.maximumArmour(),true);
        const int visibleMoney=runtime.moneyCounter.moneyInitialized?runtime.moneyCounter.visibleMoney:runtime.money;
        std::snprintf(hudValue,sizeof(hudValue),"$%08d",visibleMoney);
        if(componentVisible(2))vcsNumericText(vcsHud.moneyLeft(),
            mission&&mission->vcsCashHudRaised?16.0f:53.0f,IM_COL32_WHITE,hudValue,"hudmoney");
    }
    const int suspendedWanted=mission?mission->scriptState.minSuspendedWanted:0;
    const int displayedWanted=std::max(runtime.wanted,suspendedWanted);
    if (componentVisible(5) && displayedWanted > 0) {
        for(int star=0;star<std::min(displayedWanted,6);++star) {
            const bool probation = star >= runtime.wanted;
            if (mission && probation && !(mission->nativeFrameCounter & 4u)) continue;
            if(mission&&!probation&&!VcsActiveWantedStarVisible(
                runtime.crime.vcsWantedChangeKnown,runtime.crime.vcsWantedChangedAt,
                runtime.crime.milliseconds,mission->nativeFrameCounter))continue;
            const ImVec2 pos(hudRight(441.0f-float(star)*vcsHud.wantedStep()),vcsHud.y(63.0f));
            const ImU32 starColor = probation ? IM_COL32(62,141,188,255) : IM_COL32(241,170,57,255);
            if(retailHud&&retailHud->fonts.count("hudnumbers"))
                vcsNumericText(441.0f-float(star)*vcsHud.wantedStep(),63.0f,
                    starColor,"*","hudnumbers");
            else if(!sprite("star",pos,ImVec2(22*cluster.scale,22*cluster.scale),ImVec2(0,0),ImVec2(1,1),starColor))
                text(pos,starColor,"*");
        }
    }
    if(!debugMenuOpen&&!runtime.pauseMenu&&!runtime.paused&&
        (!mission||(!mission->widescreen&&!mission->cutscene.playing))) {
        const float scale=std::clamp(size.y/720.0f,.6f,1.5f),height=18.0f*scale;
        float top=std::max(214.0f,size.y*.30f);
        const auto status=[&](const char* value,ImU32 color) {
            const auto extent=revcsMeasureText(retailHud,value,height,0,"gametext");
            const ImVec2 origin(size.x-28.0f-extent.x,top);
            revcsDrawText(draw,retailHud,ImVec2(origin.x+scale,origin.y+scale),
                IM_COL32_BLACK,value,height,0,"gametext");
            revcsDrawText(draw,retailHud,origin,color,value,height,0,"gametext");
            top+=height*1.5f;
        };
        char value[96]{};
        const auto adrenaline=AdrenalineRemainingMilliseconds(runtime);
        if(adrenaline) {
            std::snprintf(value,sizeof(value),"Adrenaline: %u s",unsigned((adrenaline+999u)/1000u));
            status(value,accent);
        }
        if(runtime.killFrenzy.active()) {
            const auto& frenzy=runtime.killFrenzy;
            std::snprintf(value,sizeof(value),"%s: %d / %d",
                frenzy.onlyHeadshots?"Headshot kills":"Rampage kills",frenzy.kills,frenzy.targetKills);
            status(value,accent);
            const int32_t remaining=KillFrenzyRemainingMilliseconds(runtime);
            if(remaining>=0) {
                const uint32_t seconds=(uint32_t(remaining)+999u)/1000u;
                std::snprintf(value,sizeof(value),"Time: %u:%02u",unsigned(seconds/60u),unsigned(seconds%60u));
                status(value,remaining<=10000?IM_COL32(255,170,110,255):IM_COL32_WHITE);
            }
        }
    }
    const auto nativeRadar=VcsRadarLayout(nativeWide);
    ImVec2 center=ImVec2(vcsHud.x(nativeRadar.centerX()),vcsHud.y(nativeRadar.centerY()));
    ImVec2 radarRadius=ImVec2(vcsHud.x(nativeRadar.width*.5f),nativeRadar.height*.5f*vcsHud.scaleY);
    if (fixRadar && radarRadius.y > 0.f) {
        // # Keep the left edge in place when making the radar round.
        center.x += radarRadius.y - radarRadius.x;
        radarRadius.x = radarRadius.y;
    }
    const ImVec2 radarIcon(fixSprites ? 12*vcsHud.scaleY : vcsHud.x(12),12*vcsHud.scaleY);
    constexpr float radius=78,radians=0.01745329251994329577f;
    const bool radarInVehicle=runtime.occupiedVehicle>=0&&size_t(runtime.occupiedVehicle)<runtime.vehicles.size();
    float radarSpeed=0;
    if(radarInVehicle) {
        const auto& vehicle=runtime.vehicles[size_t(runtime.occupiedVehicle)];
        radarSpeed=std::hypot(vehicle.speed,vehicle.lateralSpeed,vehicle.verticalSpeed);
    }
    const float range=NativeRadarRange(radarInVehicle,radarSpeed,
        mission&&mission->radarPositionFrozen,mission?mission->radarRange:0);
    const CVector radarOrigin=mission&&mission->radarPositionFrozen?
        CVector{mission->radarPosition[0],mission->radarPosition[1],mission->radarPosition[2]}:player;
    const bool radarVisible=visibleHudItem(8)&&(!mission||(mission->radarVisible&&mission->radarDisplayMode!=(3)&&
        (HudObjectVisible(*mission,8))));
    if(radarVisible) {
    const ImVec2 radarTop(center.x-radarRadius.x,center.y-radarRadius.y);
    const ImVec2 radarSize(radarRadius.x*2.0f,radarRadius.y*2.0f);
    {
        draw->AddEllipseFilled(center,radarRadius,IM_COL32(0,0,0,245),0,96);
        const bool retailRadarBackdrop=sprite("radardiscback",radarTop,radarSize,
            ImVec2(5.0f/64,5.0f/64),ImVec2(59.0f/64,59.0f/64));
        if(!retailRadarBackdrop)draw->AddEllipseFilled(center,radarRadius,IM_COL32(22,28,35,225),0,64);
    }
    if(stadiumRadar&&mission->radarDisplayMode!=1)
        draw->AddEllipseFilled(center,ImVec2(radarRadius.x-2,radarRadius.y-2),
            IM_COL32(204,204,204,255),0,96);
    const float angle=cameraYaw*radians;
    const auto radar=[&](CVector position) {
        const float dx=position.x-radarOrigin.x,dy=position.y-radarOrigin.y;
        return ImVec2(center.x+InvertedMapHorizontal(
            (std::sin(angle)*dx-std::cos(angle)*dy)*radarRadius.x/range,invertedMap),
            center.y-(std::cos(angle)*dx+std::sin(angle)*dy)*radarRadius.y/range);
    };
    const auto inside=[&](ImVec2 point) {return std::hypot((point.x-center.x)/radarRadius.x,
        (point.y-center.y)/radarRadius.y)<1-3/radius;};
    if(retailHud&&!stadiumRadar&&(!mission||mission->radarDisplayMode!=1))for(const auto& tile:retailHud->radarTiles) {
        const auto bounds=VcsRadarTileBounds(tile.first,retailHud->radarGrid,
            retailHud->radarTileSize,retailHud->radarWorldMinimum);
        if(radarOrigin.x+range<bounds.west||radarOrigin.x-range>bounds.east||
           radarOrigin.y+range<bounds.south||radarOrigin.y-range>bounds.north)continue;
        const auto a=radar({bounds.west,bounds.north,0}),b=radar({bounds.east,bounds.north,0});
        const auto c=radar({bounds.east,bounds.south,0}),d=radar({bounds.west,bounds.south,0});
        const float uv0=bounds.firstUV,uv1=bounds.lastUV;
        const std::array<CRadarVertex,4> corners{{
            {(a.x-center.x)/radarRadius.x,(a.y-center.y)/radarRadius.y,uv0,uv0},
            {(b.x-center.x)/radarRadius.x,(b.y-center.y)/radarRadius.y,uv1,uv0},
            {(c.x-center.x)/radarRadius.x,(c.y-center.y)/radarRadius.y,uv1,uv1},
            {(d.x-center.x)/radarRadius.x,(d.y-center.y)/radarRadius.y,uv0,uv1}}};
        auto polygon=ClipRadarTile(corners,0,0,(1-2/radius),48);
        for(auto& vertex:polygon) {
            vertex.x=center.x+vertex.x*radarRadius.x;
            vertex.y=center.y+vertex.y*radarRadius.y;
        }
        if(polygon.size()<3)continue;
        const auto texture=textureFor(tile.second);if(!texture)continue;
        for(size_t vertex=1;vertex+1<polygon.size();++vertex) {
            const auto& first=polygon[0];const auto& second=polygon[vertex];const auto& third=polygon[vertex+1];
            draw->AddImageQuad(texture,ImVec2(first.x,first.y),ImVec2(second.x,second.y),ImVec2(third.x,third.y),ImVec2(third.x,third.y),
                ImVec2(first.u,first.v),ImVec2(second.u,second.v),ImVec2(third.u,third.v),ImVec2(third.u,third.v),
                IM_COL32(255,255,255,255));
        }
    }
    if(radarOverlay)radarOverlay(draw,center,radarRadius,radarOrigin,cameraYaw,range,invertedMap,
        eRadarLayer::Areas);
    const auto gpsDestination=ResolveMissionGpsDestination(runtime.pauseMapWaypoint,
        mission,player,runtime.missionRoutesEnabled,vcs);
    runtime.gpsRoute.update(paths, player, gpsDestination, gpsEnabled,
        mission ? &mission->roadChanges : nullptr);
    if(gpsEnabled && gpsVisible && gpsDestination.active && !stadiumRadar &&
       (!mission || mission->radarDisplayMode!=1)) {
        const auto& points=runtime.gpsRoute.points();
        const ImVec2 clipRadius(std::max(0.1f,radarRadius.x-3.0f),std::max(0.1f,radarRadius.y-3.0f));
        const float width=std::clamp(radarRadius.y/55.0f,1.0f,2.5f);
        for(size_t index=1;index<points.size();++index) {
            auto first=radar(points[index-1]);
            auto second=radar(points[index]);
            if(!ClipGpsRadarSegment(center,clipRadius,first,second))continue;
            draw->AddLine(first,second,GpsOutlineColor(vcs),width+2.0f);
            draw->AddLine(first,second,GpsRouteColor(vcs),width);
        }
    }
    const bool quarterRadar=pcSpriteBound("radardisc","pc:radardisc_quarter");
    if(quarterRadar) {
        constexpr float outer=4.0f/64.0f;
        for(unsigned row=0;row<2;++row)for(unsigned column=0;column<2;++column) {
            const ImVec2 position(column?center.x:radarTop.x,row?center.y:radarTop.y);
            sprite("radardisc",position,radarRadius,
                ImVec2(column?1.0f:outer,row?1.0f:outer),
                ImVec2(column?outer:1.0f,row?outer:1.0f));
        }
    }
    else {
        sprite("radardisc",radarTop,radarSize,ImVec2(2.0f/64,2.0f/64),ImVec2(62.0f/64,62.0f/64));
        draw->AddEllipse(center,ImVec2(radarRadius.x+1,radarRadius.y+1),accent,0,96,2);
    }
    if(radarOverlay)radarOverlay(draw,center,radarRadius,radarOrigin,cameraYaw,range,invertedMap,
        eRadarLayer::Markers);
    if(!mission||mission->radarDisplayMode!=2) {
    if(runtime.pickupsEnabled) for(const auto& pickup:runtime.pickups) {
        if(pickup.respawn>0) continue;
        const auto point=radar(pickup.position);
        if(inside(point)) draw->AddCircleFilled(point,3,IM_COL32(80,245,210,255));
    }
    for(const auto* item:radarBlips) {
        const auto& blip=*item;
        if(!MissionRadarTraceDisplayed(*mission,blip,vcs,false))continue;
        CVector position;
        if(!MissionBlipPosition(*mission,blip,position,vcs))continue;
        position = RadarBlipPoint(*mission, blip, position, false);
        if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) {
            continue;
        }
        const auto projected=ProjectMissionBlip(position,radarOrigin,cameraYaw,range,blip.shortRange);
        if(!projected.visible)continue;
        const ImVec2 point(center.x+InvertedMapHorizontal(projected.x*radarRadius.x,invertedMap),
            center.y+projected.y*radarRadius.y);
        const uint8_t distanceAlpha=projected.alpha;
        auto rgba=MissionRadarTint(blip,vcs,
            RadarSpriteAlpha(position,radarOrigin,distanceAlpha));
        const ImU32 tint=IM_COL32(rgba[0],rgba[1],rgba[2],rgba[3]);
        const char* textureName=RadarSpriteName(vcs,blip.sprite);
        const ImVec2 extent=radarIcon;
        const bool drawn=blip.sprite>0&&*textureName&&sprite(textureName,
            ImVec2(point.x-extent.x*.5f,point.y-extent.y*.5f),extent,ImVec2(0,0),ImVec2(1,1),tint);
        if(drawn||blip.sprite>0)continue;
        rgba=MissionBlipColor(blip.color,blip.bright,vcs);
        rgba[3]=255;
        const auto height=RadarHeight(position.z,player.z);
        drawVcsMissionRadarTrace(draw,point,uint8_t(blip.scale),height,rgba,
            ImVec2(vcsHud.scaleX,vcsHud.scaleY),nativeWide);
    }
    if(runtime.pauseMapWaypoint.active) {
        const CVector target{runtime.pauseMapWaypoint.x,runtime.pauseMapWaypoint.y,radarOrigin.z};
        const auto projected=ProjectMissionBlip(target,radarOrigin,cameraYaw,range,false);
        if(projected.valid&&projected.visible) {
            const float edgeInset=projected.atEdge?.91f:1.0f;
            const ImVec2 point(center.x+InvertedMapHorizontal(projected.x*radarRadius.x*edgeInset,invertedMap),
                center.y+projected.y*radarRadius.y*edgeInset);
            const float marker=std::clamp(radarRadius.y*.10f,3.0f,8.0f);
            draw->AddCircleFilled(point,marker+1.5f,IM_COL32(90,10,55,255),16);
            draw->AddCircleFilled(point,marker,IM_COL32(255,199,55,255),16);
        }
    }
    }
    {
    const float rotation=(heading-cameraYaw)*radians;
    const ImVec2 direction(InvertedMapHorizontal(-std::sin(rotation),invertedMap),-std::cos(rotation));
    const float markerSize = fixSprites ? radarIcon.y : 18.f;
    if(!sprite("radar_centre",ImVec2(center.x-markerSize*.5f,center.y-markerSize*.5f),ImVec2(markerSize,markerSize)))
        draw->AddTriangleFilled(ImVec2(center.x+direction.x*9,center.y+direction.y*9),
            ImVec2(center.x-direction.x*5+direction.y*5,center.y-direction.y*5-direction.x*5),
            ImVec2(center.x-direction.x*5-direction.y*5,center.y-direction.y*5+direction.x*5),IM_COL32_WHITE);
    const auto north=radar({radarOrigin.x,radarOrigin.y+range,radarOrigin.z});
        sprite("radar_north",ImVec2(north.x-radarIcon.x*.5f,north.y-radarIcon.y*.5f),radarIcon);
    }
    }
    if(runtime.radioPopupTime>0&&!runtime.radioStationLabel.empty()&&
        runtime.radioCarouselEnabled&&runtime.radioCarousel.active()) {
        const float popupAlpha=std::clamp(runtime.radioPopupTime/0.5f,0.0f,1.0f);
        const float scale=std::clamp(size.y/720.0f,0.45f,1.35f);
        const float spacing=std::min(136.0f*scale,size.x*0.24f);
        const float iconHeight=std::min(78.0f*scale,spacing*0.72f);
        const float centerX=size.x*0.5f;
        const float top=std::max(8.0f,size.y*0.035f);
        const float clipHalf=std::min(size.x*0.49f,spacing*1.65f);
        draw->PushClipRect(ImVec2(centerX-clipHalf,top),
            ImVec2(centerX+clipHalf,top+iconHeight*1.8f),true);
        for(const auto& item:runtime.radioCarousel.frame()) {
            const float alpha=std::clamp(item.opacity*popupAlpha,0.0f,1.0f);
            if(alpha<=0.0f)continue;
            const float emphasis=1.0f-0.22f*std::min(1.0f,std::fabs(item.offset));
            ImVec2 dimensions(iconHeight*emphasis,iconHeight*emphasis);
            const auto spriteName=retailHud?retailHud->radioSpriteName(item.key,vcs):std::string{};
            if(retailHud&&!spriteName.empty()) {
                const auto found=retailHud->sprites.find(spriteName);
                if(found!=retailHud->sprites.end()&&found->second&&found->second->height>0) {
                    dimensions.x=dimensions.y*float(found->second->width)/float(found->second->height);
                    if(dimensions.x>spacing*0.92f) {
                        const float fit=spacing*0.92f/dimensions.x;
                        dimensions.x*=fit;
                        dimensions.y*=fit;
                    }
                }
            }
            const float x=centerX+item.offset*spacing;
            const auto tint=IM_COL32(255,255,255,int(alpha*255));
            const bool drawn=!spriteName.empty()&&sprite(spriteName,
                ImVec2(x-dimensions.x*0.5f,top+(iconHeight-dimensions.y)*0.5f),
                dimensions,ImVec2(0,0),ImVec2(1,1),tint);
            if(!drawn&&!item.label.empty()) {
                const float fontHeight=std::clamp(15.0f*scale,10.0f,20.0f);
                revcsDrawText(draw,retailHud,ImVec2(x+1,top+iconHeight*0.4f+1),
                    IM_COL32(0,0,0,int(alpha*220)),item.label.c_str(),fontHeight,spacing*0.9f,"gametext",true);
                revcsDrawText(draw,retailHud,ImVec2(x,top+iconHeight*0.4f),
                    tint,item.label.c_str(),fontHeight,spacing*0.9f,"gametext",true);
            }
        }
        draw->PopClipRect();
        const float labelHeight=std::clamp(18.0f*scale,12.0f,24.0f);
        revcsDrawText(draw,retailHud,ImVec2(centerX+1,top+iconHeight+4*scale+1),
            IM_COL32(0,0,0,int(popupAlpha*220)),runtime.radioStationLabel.c_str(),labelHeight,spacing*2.0f,"gametext",true);
        revcsDrawText(draw,retailHud,ImVec2(centerX,top+iconHeight+4*scale),
            IM_COL32(255,255,255,int(popupAlpha*255)),runtime.radioStationLabel.c_str(),labelHeight,spacing*2.0f,"gametext",true);
    } else if(runtime.radioPopupTime>0&&!runtime.radioStationLabel.empty()) {
        const float opacity=std::clamp(std::min(runtime.radioPopupTime/0.5f,(3.0f-runtime.radioPopupTime)/0.15f),0.0f,1.0f);
        const auto color=IM_COL32(255,255,255,int(opacity*255));
        const auto spriteName=retailHud?retailHud->radioSpriteName(runtime.radioStationStem,vcs):std::string{};
        ImVec2 dimensions(128,96);
        if(retailHud) {
            const auto found=retailHud->sprites.find(spriteName);
            if(found!=retailHud->sprites.end()&&found->second&&found->second->height>0)
                dimensions.x=dimensions.y*float(found->second->width)/float(found->second->height);
        }
        const bool drawn=!spriteName.empty()&&sprite(spriteName,ImVec2((size.x-dimensions.x)*0.5f,28),
            dimensions,ImVec2(0,0),ImVec2(1,1),color);
        if(!drawn && (!VcsRadioSpriteName(runtime.radioStationStem).empty())) {
            {
                const float height=std::clamp(size.y*0.025f,14.0f,24.0f);
                revcsDrawText(draw,retailHud,ImVec2(size.x*0.5f+1,43),
                    IM_COL32(0,0,0,int(opacity*220)),runtime.radioStationLabel.c_str(),height,0,"gametext",true);
                revcsDrawText(draw,retailHud,ImVec2(size.x*0.5f,42),
                    color,runtime.radioStationLabel.c_str(),height,0,"gametext",true);
            }
        }
    }
    if (mission) {
        drawScriptFrameText(draw, retailHud, *mission, size, true);
    }
}


namespace {
uint32_t readRetailUtf8(const unsigned char*& cursor) {
    const uint32_t first=*cursor++;
    if(first<0x80)return first;
    const unsigned count=first>=0xC2&&first<=0xDF?1:first>=0xE0&&first<=0xEF?2:
        first>=0xF0&&first<=0xF4?3:0;
    if(!count)return 0xFFFD;
    uint32_t code=first&((1u<<(6-count))-1);
    const auto* next=cursor;
    for(unsigned index=0;index<count;++index) {
        if((*next&0xC0)!=0x80)return 0xFFFD;
        code=(code<<6)|(*next++&63);
    }
    cursor=next;
    if(code<(count==1?0x80u:count==2?0x800u:0x10000u)||code>0x10FFFF||
        (code>=0xD800&&code<=0xDFFF))return 0xFFFD;
    return code;
}

// # The GXT codes are case sensitive. Uppercase T, X, S and O are pad buttons.
bool TextColour(uint16_t token,bool vcs,ImU32 base,ImU32& current,bool bigMessageRed=false) {
    const int alpha=int((base>>IM_COL32_A_SHIFT)&255);
    ImU32 colour=base;
    if(token=='c')return true;
    if(token!='s') {
        {
            switch(token) {
            case 'r':colour=bigMessageRed?IM_COL32(237,130,180,alpha):IM_COL32(174,0,0,alpha);break;
            case 'g':colour=IM_COL32(75,151,75,alpha);break;
            case 'b':colour=IM_COL32(77,155,210,alpha);break;
            case 'w':colour=IM_COL32(255,255,255,alpha);break;
            case 'h':case 't':colour=IM_COL32(30,255,255,alpha);break;
            case 'y':case 'Y':colour=IM_COL32(237,130,180,alpha);break;
            case 'p':colour=IM_COL32(151,82,197,alpha);break;
            case 'l':colour=IM_COL32(0,0,0,alpha);break;
            default:return false;
            }
        }
    }
    if(base&~IM_COL32_A_MASK)current=colour;
    return true;
}

ImVec2 layoutRetailText(ImDrawList* draw,const CRetailHudAssets* assets,ImVec2 position,
    ImU32 colour,const char* text,float height,float wrapWidth,const char* fontName,ImTextureID texture,bool centered=false,
    const CTextLayout* layout=nullptr) {
    if(!text||!*text||!std::isfinite(height)||height<=0)return {};
    const CTextLayout standard;
    const auto& format=layout?*layout:standard;
    if(!std::isfinite(format.horizontalScale)||format.horizontalScale<=0||
        !std::isfinite(format.lineSpacing)||format.lineSpacing<=0||
        !std::isfinite(format.rasterScaleX)||format.rasterScaleX<=0||
        !std::isfinite(format.rasterScaleY)||format.rasterScaleY<=0||
        !std::isfinite(format.cursorAdvanceQuantum)||format.cursorAdvanceQuantum<0)return {};
    const CRetailFont* font=nullptr;
    const RgbaImage* raster=nullptr;
    if(assets) {
        const auto found=assets->fonts.find(fontName);
        if(found!=assets->fonts.end())font=&found->second;
        const auto image=assets->sprites.find(fontName);
        if(image!=assets->sprites.end()&&image->second&&image->second->width&&image->second->height)
            raster=image->second.get();
    }
    if(!raster)font=nullptr;
    const float scale=font?height/std::max(1u,unsigned(font->height)):1;
    const float horizontalScale=scale*(font?font->horizontalScale:1.0f)*format.horizontalScale;
    struct Character {
        uint32_t code=0;
        const CRetailFontGlyph* glyph=nullptr;
        std::string fallback;
        float advance=0;
        float x=0,y=0;
        size_t line=0;
        ImU32 colour=0;
        int pcKey=-1;
        bool special=false,positioned=false;
    };
    const std::string expanded=format.pcHelpBindings?
        ExpandPcHelpControlText(text,*format.pcHelpBindings):ExpandRetailControlText(text);
    std::vector<Character> characters;
    ImU32 currentColour=colour;
    const auto* cursor=reinterpret_cast<const unsigned char*>(expanded.c_str());
    while(*cursor) {
        bool special=false;
        uint32_t code=readRetailUtf8(cursor);
        if(code=='~') {
            const auto* end=reinterpret_cast<const unsigned char*>(std::strchr(reinterpret_cast<const char*>(cursor),'~'));
            if(end==cursor) {code='~';cursor=end+1;}
            else if(end&&end-cursor==5&&*cursor=='#') {
                uint32_t escaped=0;bool valid=true;
                for(const auto* digit=cursor+1;digit<end;++digit) {
                    const unsigned value=*digit>='0'&&*digit<='9'?*digit-'0':
                        *digit>='A'&&*digit<='F'?*digit-'A'+10:
                        *digit>='a'&&*digit<='f'?*digit-'a'+10:16;
                    if(value>15) {valid=false;break;}
                    escaped=(escaped<<4)|value;
                }
                if(valid&&escaped&&!(escaped>=0xD800&&escaped<=0xDFFF)) {code=escaped;cursor=end+1;}
            }
            else if(end&&end==cursor+1) {
                const char token=char(*cursor);
                if(token=='n'||token=='N') {code='\n';cursor=end+1;}
                else if(token=='T'||token=='S'||token=='X'||token=='O') {
                    code=uint32_t(token);special=true;cursor=end+1;
                } else if(TextColour(token,font&&font->vcsPalette,colour,currentColour,format.vcsBigMessageRed)) {
                    cursor=end+1;continue;
                }
            }
        }
        if(code=='\r')continue;
        Character character;
        character.code=code;character.colour=currentColour;character.special=special;
        if(format.pcHelpBindings&&code>=PcHelpKeyBase&&
            code<=PcHelpKeyBase+PcHelpMouseMotion) {
            character.pcKey=int(code-PcHelpKeyBase);
            character.fallback=PcHelpKeyLabel(character.pcKey);
            const float labelWidth=revcsMeasureText(assets,character.fallback.c_str(),height*.72f,0,fontName).x;
            const char* sprite=PcHelpButtonSprite(character.pcKey);
            const bool hasSprite=sprite&&assets&&assets->sprites.count(sprite)&&assets->sprites.at(sprite)&&
                assets->sprites.at(sprite)->width&&assets->sprites.at(sprite)->height;
            character.advance=(hasSprite?height:
                std::max(height,labelWidth+height*.5f))+height*.2f;
            characters.push_back(std::move(character));
            continue;
        }
        if(code==0xFFFD)character.fallback="?";
        else if(code<0x80)character.fallback.push_back(char(code));
        else {
            if(code<0x800)character.fallback.push_back(char(0xC0|(code>>6)));
            else {
                if(code<0x10000)character.fallback.push_back(char(0xE0|(code>>12)));
                else {
                    character.fallback.push_back(char(0xF0|(code>>18)));
                    character.fallback.push_back(char(0x80|((code>>12)&63)));
                }
                character.fallback.push_back(char(0x80|((code>>6)&63)));
            }
            character.fallback.push_back(char(0x80|(code&63)));
        }
        if(special)character.fallback=std::string("[")+char(code)+"]";
        if(code=='\n') {characters.push_back(std::move(character));continue;}
        if(font) {
            if(code<=0xFFFF)character.glyph=RetailTextGlyph(*font,uint16_t(code),special);
            if(!character.glyph&&!special) {
                const uint32_t alias=code==0x2018||code==0x2019?'\'':
                    code==0x201C||code==0x201D?'"':code==0x2013||code==0x2014?'-':code==0xA0?' ':code;
                if(alias<=0xFFFF)character.glyph=RetailTextGlyph(*font,uint16_t(alias));
            }
            if(!character.glyph&&!special&&code<0x80)character.glyph=RetailTextGlyph(*font,'?');
        }
        character.advance=character.glyph?character.glyph->advance*horizontalScale:
            ImGui::GetFont()->CalcTextSizeA(height,FLT_MAX,0,character.fallback.c_str()).x*format.horizontalScale;
        if(format.fixedAdvance>0&&!special)character.advance=format.fixedAdvance;
        if(code=='\t')character.advance=height*2;
        characters.push_back(std::move(character));
    }
    float x=0,y=0;
    std::vector<float> lineWidths(1,0);
    std::vector<bool> wrappedLines(1,false);
    const auto newLine=[&](bool wrapped=false) {
        wrappedLines.back()=wrapped;x=0;y+=height*format.lineSpacing;
        lineWidths.push_back(0);wrappedLines.push_back(false);
    };
    for(size_t index=0;index<characters.size();++index) {
        auto& character=characters[index];
        if(character.code=='\n') {newLine();continue;}
        const bool space=character.code==' '||character.code=='\t';
        if(wrapWidth>0&&!space&&(index==0||characters[index-1].code==' '||
            characters[index-1].code=='\t'||characters[index-1].code=='\n')) {
            float wordWidth=0;
            for(size_t end=index;end<characters.size();++end) {
                const auto& next=characters[end];
                if(next.code==' '||next.code=='\t'||next.code=='\n')break;
                wordWidth+=next.advance;
            }
            if(x>0&&x+wordWidth>wrapWidth)newLine(true);
        }
        if(format.breakLongWords&&wrapWidth>0&&x>0&&x+character.advance>wrapWidth) {
            if(space)continue;
            newLine(true);
        }
        character.x=x;character.y=y;character.line=lineWidths.size()-1;character.positioned=true;
        x+=character.advance;
        if(!space)lineWidths.back()=x;
    }
    if(format.cursorAdvanceQuantum>0) {
        std::vector<float> cursors(lineWidths.size(),0);
        for(auto& character:characters) {
            if(!character.positioned)continue;
            auto& cursor=cursors[character.line];
            character.x=cursor;
            cursor+=std::floor(character.advance/format.cursorAdvanceQuantum)*format.cursorAdvanceQuantum;
        }
    }
    if(format.justify&&!centered&&!format.rightAligned&&wrapWidth>0) {
        std::vector<unsigned> spaces(lineWidths.size(),0);
        for(const auto& character:characters)if(character.code==' '&&
            character.x>0&&character.x<lineWidths[character.line])++spaces[character.line];
        std::vector<float> offsets(lineWidths.size(),0);
        for(auto& character:characters) {
            const auto line=character.line;
            if(!wrappedLines[line]||!spaces[line]||wrapWidth<=lineWidths[line])continue;
            const bool space=character.code==' '&&character.x>0&&character.x<lineWidths[line];
            character.x+=offsets[line];
            if(space)offsets[line]+=(wrapWidth-lineWidths[line])/float(spaces[line]);
        }
        for(size_t line=0;line<lineWidths.size();++line)if(wrappedLines[line]&&spaces[line])lineWidths[line]=wrapWidth;
    }
    for(const auto& character:characters) {
        const bool space=character.code==' '||character.code=='\t'||character.code=='\n';
        const float x=character.x-(centered?lineWidths[character.line]*0.5f:
            format.rightAligned?lineWidths[character.line]:0);
        const float y=character.y;
        if(draw&&!space) {
            if(character.pcKey>=0) {
                const float keyWidth=character.advance-height*.2f;
                const ImVec2 first(position.x+x,position.y+y);
                const ImVec2 last(first.x+keyWidth,first.y+height);
                const char* sprite=PcHelpButtonSprite(character.pcKey);
                const ImTextureID keyTexture=sprite?RetailSpriteTexture(assets,sprite):0;
                const int alpha=int((character.colour>>IM_COL32_A_SHIFT)&255);
                if(keyTexture)draw->AddImage(keyTexture,first,last,ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,alpha));
                else {
                    draw->AddRectFilled(first,last,IM_COL32(36,40,46,alpha),height*.12f);
                    draw->AddRect(first,last,IM_COL32(210,216,224,alpha),height*.12f);
                    float labelHeight=height*.72f;
                    float labelWidth=revcsMeasureText(assets,character.fallback.c_str(),labelHeight,0,fontName).x;
                    if(labelWidth>keyWidth-height*.3f) {
                        const float scale=std::max(0.1f,(keyWidth-height*.3f)/labelWidth);
                        labelHeight*=scale;labelWidth*=scale;
                    }
                    revcsDrawText(draw,assets,
                        ImVec2(first.x+(keyWidth-labelWidth)*.5f,first.y+(height-labelHeight)*.5f),
                        IM_COL32(255,255,255,alpha),character.fallback.c_str(),labelHeight,0,fontName);
                }
                continue;
            }
            const auto* glyph=character.glyph;
            bool atlasGlyph=false;
            if(glyph&&texture&&raster) {
                const float rasterWidth=glyph->atlasWidth?float(glyph->atlasWidth):
                    float(glyph->rasterWidth())/(character.special?1.33f:1.0f);
                const float rasterHeight=glyph->atlasHeight?float(glyph->atlasHeight):float(glyph->height);
                if(glyph->u+rasterWidth<=raster->width&&glyph->v+rasterHeight<=raster->height) {
                    const float inkScale = horizontalScale * format.rasterScaleX;
                    const ImVec2 first(position.x+x-glyph->bearing*horizontalScale+glyph->inkLeft*inkScale,position.y+y);
                    const ImVec2 last(first.x+(glyph->inkWidth?glyph->inkWidth:glyph->rasterWidth())*inkScale,
                        first.y+glyph->height*scale*format.rasterScaleY);
                    const float inset=format.insetTextureCoordinates?.5f:0;
                    draw->AddImage(texture,first,last,
                        ImVec2((glyph->u+inset)/raster->width,float(glyph->v)/raster->height),
                        ImVec2((glyph->u+rasterWidth-inset)/raster->width,
                            (glyph->v+rasterHeight-inset)/raster->height),character.colour);
                    atlasGlyph=true;
                }
            }
            if(!atlasGlyph) {
                const int first=draw->VtxBuffer.Size;
                draw->AddText(ImGui::GetFont(),height*format.rasterScaleY,ImVec2(position.x+x,position.y+y),
                    character.colour,character.fallback.c_str());
                const float fallbackScale=format.horizontalScale*format.rasterScaleX/format.rasterScaleY;
                if(fallbackScale!=1.0f)for(int index=first;index<draw->VtxBuffer.Size;++index)
                    draw->VtxBuffer[index].pos.x=position.x+x+
                        (draw->VtxBuffer[index].pos.x-position.x-x)*fallbackScale;
            }
        }
    }
    return ImVec2(*std::max_element(lineWidths.begin(),lineWidths.end()),y+height);
}

}

std::string ExpandRetailControlText(const std::string& text) {
    const std::pair<const char*, const char*> bindings[] = {
        {"PED_SPRINT", "Shift"}, {"PDSPR", "Shift"},
        {"PED_DUCK", "C"}, {"PED_DIVE", "Ctrl"}, {"PED_SURFACE", "Space"},
        {"PED_JUMPING", "Space"}, {"SWIMO", "Space"},
        {"VEHICLE_ENTER_EXIT", "F"}, {"VEEE", "F"},
        {"PED_FIREWEAPON", "G / Mouse 1"}, {"PDFW", "G / Mouse 1"},
        {"VEHICLE_HANDBRAKE", "Space"},
        {"VEHICLE_ACCELERATE", "W / Up"}, {"VEACC", "W / Up"},
        {"VEHICLE_BRAKE", "S / Down"}, {"VEBRK", "S / Down"}, {"VEHB", "S / Down"},
        {"PDLT", "E"}, {"FREE1", "Mouse 2"}, {"FREE2", "Mouse"},
        {"SWIMD", "W / A / S / D"}, {"SWIMF", "Shift"}, {"VEHN", "H"},
        {"VEWEP", "G / Mouse 1"}, {"FIREH", "I / J / K / L"}
    };
    std::string expanded = text;
    size_t control = 0;
    while ((control = expanded.find("~k~", control)) != std::string::npos) {
        size_t opening = control + 3u;
        while (opening < expanded.size() &&
            std::isspace(static_cast<unsigned char>(expanded[opening]))) ++opening;
        if (opening >= expanded.size() || expanded[opening] != '~') {
            control += 3u;
            continue;
        }
        const size_t end = expanded.find('~', opening + 1u);
        if (end == std::string::npos) break;
        const std::string action = expanded.substr(opening + 1u, end - opening - 1u);
        if (action.empty()) {
            control = end + 1u;
            continue;
        }
        std::string label = action;
        for (const auto& binding : bindings) {
            if (action == binding.first) {
                label = binding.second;
                break;
            }
        }
        std::replace(label.begin(), label.end(), '_', ' ');
        label = "[" + label + "]";
        expanded.replace(control, end - control + 1u, label);
        control += label.size();
    }
    return expanded;
}

ImVec2 revcsMeasureText(const CRetailHudAssets* assets,const char* text,
    float height,float wrapWidth,const char* fontName,const CTextLayout* layout) {
    return layoutRetailText(nullptr,assets,{},0,text,height,wrapWidth,fontName,0,false,layout);
}
void revcsDrawText(ImDrawList* draw,const CRetailHudAssets* assets,ImVec2 position,
    ImU32 colour,const char* text,float height,float wrapWidth,const char* fontName,bool centered,
    const CTextLayout* layout) {
    const ImTextureID texture=assets&&assets->fonts.count(fontName)?
        RetailSpriteTexture(assets,fontName):0;
    layoutRetailText(draw,assets,position,colour,text,height,wrapWidth,fontName,texture,centered,layout);
}

namespace {
bool restartFontCovers(const CRetailHudAssets& assets,const char* face,const std::string& label) {
    const auto font=assets.fonts.find(face);
    const auto sprite=assets.sprites.find(face);
    if(font==assets.fonts.end()||!font->second.height||sprite==assets.sprites.end()||!sprite->second)return false;
    const auto& image=*sprite->second;
    if(image.width<=0||image.height<=0||image.rgba.size()/4<size_t(image.width)*image.height)return false;
    const auto* cursor=reinterpret_cast<const unsigned char*>(label.c_str());
    while(*cursor) {
        const auto code=readRetailUtf8(cursor);
        if(code==' ')continue;
        if(code>0xffff)return false;
        const auto* glyph=RetailTextGlyph(font->second,uint16_t(code));
        if(!glyph||glyph->advance<=0||!glyph->height||glyph->rasterWidth()<=0)return false;
        const int width=glyph->atlasWidth?glyph->atlasWidth:glyph->rasterWidth();
        const int height=glyph->atlasHeight?glyph->atlasHeight:glyph->height;
        if(glyph->u+width>image.width||glyph->v+height>image.height)return false;
        bool ink=false;
        for(int y=glyph->v;y<glyph->v+height&&!ink;++y) {
            size_t alpha=(size_t(y)*image.width+glyph->u)*4+3;
            for(int x=0;x<width;++x,alpha+=4) {
                if(image.rgba[alpha]>16) {ink=true;break;}
            }
        }
        if(!ink)return false;
    }
    return true;
}
}

void VcsDrawRestartTitle(ImDrawList* draw,const CRetailHudAssets* assets,
    ImVec2 display,bool vcs,bool arrested,const std::string& localizedTitle) {
    if(!draw||display.x<=0||display.y<=0)return;
    std::string label;
    for(size_t i=0;i<localizedTitle.size();++i) {
        if(localizedTitle[i]=='~') {
            const auto end=localizedTitle.find('~',i+1);
            if(end!=std::string::npos) {i=end;continue;}
        }
        if(static_cast<unsigned char>(localizedTitle[i])<=32) {
            if(!label.empty()&&label.back()!=' ')label+=' ';
        } else label+=localizedTitle[i];
    }
    if(!label.empty()&&label.back()==' ')label.pop_back();
    if(label.empty()||label==(arrested?"BUSTED":"DEAD"))label=arrested?"Busted!":"Wasted!";
    const char* face=nullptr;
    if(assets)for(const char* candidate:{"bigtext","fancytext","gametext"}) {
        if(restartFontCovers(*assets,candidate,label)&&RetailSpriteTexture(assets,candidate)) {
            face=candidate;
            break;
        }
    }
    if(!face) {assets=nullptr;face="gametext";}
    float height=std::clamp(display.y*.075f,30.f,64.f);
    const float width=revcsMeasureText(assets,label.c_str(),height,0,face).x;
    if(width>display.x*.92f)height*=display.x*.92f/width;
    const ImVec2 center(display.x*.5f,display.y*.43f);
    const float edge=std::max(1.f,height/28.f);
    for(const ImVec2 offset:{ImVec2(-edge,0),ImVec2(edge,0),ImVec2(0,-edge),ImVec2(0,edge)})
        revcsDrawText(draw,assets,{center.x+offset.x,center.y+offset.y},
            IM_COL32_BLACK,label.c_str(),height,0,face,true);
    revcsDrawText(draw,assets,center,IM_COL32(244,112,196,255),
        label.c_str(),height,0,face,true);
}

namespace {
int32_t scriptCoordinateAdd(int32_t first,int32_t second) {
    const uint32_t bits=uint32_t(first)+uint32_t(second);
    int32_t result;std::memcpy(&result,&bits,sizeof(result));return result;
}
int32_t scriptCoordinateSubtract(int32_t first,int32_t second) {
    const uint32_t bits=uint32_t(first)-uint32_t(second);
    int32_t result;std::memcpy(&result,&bits,sizeof(result));return result;
}
int32_t scriptTruncate(float value) {
    if(!std::isfinite(value))return 0;
    return int32_t(std::clamp(double(value),double(INT32_MIN),double(INT32_MAX)));
}
int32_t scriptMetric(float value) {
    if(!std::isfinite(value))return 0;
    return int32_t(std::clamp(std::ceil(double(value)),double(INT32_MIN),double(INT32_MAX)));
}
ImU32 scriptColor(const std::array<uint8_t,4>& color) {
    return IM_COL32(color[0],color[1],color[2],color[3]);
}
std::string scriptTextUtf8(const std::u16string& value) {
    std::string result;
    for(size_t index=0;index<value.size();++index) {
        uint32_t code=value[index];
        if(code>=0xD800&&code<=0xDBFF&&index+1<value.size()&&value[index+1]>=0xDC00&&value[index+1]<=0xDFFF)
            code=0x10000+((code-0xD800)<<10)+(value[++index]-0xDC00);
        else if(code>=0xD800&&code<=0xDFFF)code=0xFFFD;
        if(code<0x80)result.push_back(char(code));
        else {
            if(code<0x800)result.push_back(char(0xC0|(code>>6)));
            else {
                if(code<0x10000)result.push_back(char(0xE0|(code>>12)));
                else {result.push_back(char(0xF0|(code>>18)));result.push_back(char(0x80|((code>>12)&63)));}
                result.push_back(char(0x80|((code>>6)&63)));
            }
            result.push_back(char(0x80|(code&63)));
        }
    }
    return result;
}
ImTextureID scriptHudTexture(const CRetailHudAssets* assets,const std::string& name,
    eWeaponIconColor color) {
#ifdef REVCS_NATIVE_HUD_OPENGL
    static HudContext context=nullptr;
    static const CRetailHudAssets* previous=nullptr;
    static uint64_t generation=UINT64_MAX;
    using Variants=std::array<GLuint,WeaponIconPalettes.size()>;
    static std::map<const RgbaImage*,Variants> textures;
    const auto current=CurrentHudContext();
    if(current!=context||previous!=assets||(assets&&generation!=assets->generation)) {
        if(context==current)for(const auto& entry:textures)
            glDeleteTextures(static_cast<GLsizei>(entry.second.size()),entry.second.data());
        textures.clear();context=current;previous=assets;generation=assets?assets->generation:0;
    }
    if(!current||!assets)return 0;
    const auto found=assets->sprites.find(lowerHudName(name));
    if(found==assets->sprites.end()||!found->second)return 0;
    const auto* image=found->second.get();
    auto& texture=textures[image][WeaponIconColorIndex(color)];
    if(!texture) {
        std::optional<RgbaImage> colored;
        if(WeaponIconColorIndex(color)) {
            colored=*image;
            const unsigned ink=WeaponIconInk(colored->rgba);
            ColorWeaponIcon(colored->rgba,color,ink);
            for(auto& level:colored->mipLevels)ColorWeaponIcon(level.rgba,color,ink);
        }
        GLint binding=0,alignment=4;glGetIntegerv(GL_TEXTURE_BINDING_2D,&binding);glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
        GLuint handle=0;glGenTextures(1,&handle);if(!handle)return 0;
        glBindTexture(GL_TEXTURE_2D,handle);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        UploadRgbaTexture(colored?*colored:*image);
        glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);glBindTexture(GL_TEXTURE_2D,GLuint(binding));
        texture=handle;
    }
    return static_cast<ImTextureID>(texture);
#else
    (void)assets;(void)name;(void)color;return 0;
#endif
}
void drawScriptTextLayout(ImDrawList* draw,const CRetailHudAssets* assets,const char* fontName,
    const CScriptTextLayout& layout,ImVec2 scale,ImVec2 offset={}) {
    if(!draw)return;
    const RgbaImage* raster=nullptr;
    ImTextureID texture=0;
    if(assets) {
        const auto image=assets->sprites.find(fontName);
        if(image!=assets->sprites.end()&&image->second) {
            raster=image->second.get();
            texture=scriptHudTexture(assets,fontName);
        }
    }
    for(const auto& item:layout.glyphs) {
        if(item.unicodeFallback) {
            if(!ImGui::GetCurrentContext()||!ImGui::GetFont()||item.size.y<=0)continue;
            const unsigned int code=item.code;
            char utf8[4]={};
            if(code<0x800) {utf8[0]=char(0xC0|(code>>6));utf8[1]=char(0x80|(code&63));}
            else {utf8[0]=char(0xE0|(code>>12));utf8[1]=char(0x80|((code>>6)&63));utf8[2]=char(0x80|(code&63));}
            const ImVec2 first((item.position.x+offset.x)*scale.x,(item.position.y+offset.y)*scale.y);
            ImFont* fallbackFont=ImGui::GetFont();
            const float fallbackHeight=item.size.y*scale.y;
            const float fallbackWidth=fallbackFont->CalcTextSizeA(fallbackHeight,FLT_MAX,0,utf8).x;
            const int firstVertex=draw->VtxBuffer.Size;
            draw->AddText(fallbackFont,fallbackHeight,first,item.color,utf8);
            if(fallbackWidth>0) {
                const float horizontalScale=item.size.x*scale.x/fallbackWidth;
                for(int index=firstVertex;index<draw->VtxBuffer.Size;++index)
                    draw->VtxBuffer[index].pos.x=first.x+(draw->VtxBuffer[index].pos.x-first.x)*horizontalScale;
            }
            continue;
        }
        if(!texture||!raster)continue;
        const auto& glyph=item.glyph;
        const float width=glyph.atlasWidth?float(glyph.atlasWidth):
            float(glyph.rasterWidth())/(item.special?1.33f:1.0f);
        const float height=glyph.atlasHeight?float(glyph.atlasHeight):float(glyph.height);
        if(width<=0||height<=0||glyph.u+width>raster->width||glyph.v+height>raster->height)continue;
        const float pixelWidth = glyph.inkWidth ? item.size.x / glyph.rasterWidth() : 0.0f;
        const float left = item.position.x + glyph.inkLeft * pixelWidth;
        const float drawWidth = glyph.inkWidth ? glyph.inkWidth * pixelWidth : item.size.x;
        const ImVec2 first((left+offset.x)*scale.x,(item.position.y+offset.y)*scale.y);
        draw->AddImage(texture,first,ImVec2(first.x+drawWidth*scale.x,first.y+item.size.y*scale.y),
            ImVec2((glyph.u+.5f)/raster->width,float(glyph.v)/raster->height),
            ImVec2((glyph.u+width-.5f)/raster->width,(glyph.v+height-.5f)/raster->height),item.color);
    }
}
}

CScriptTextLayout LayoutScriptText(const CRetailFont& font,
    const std::u16string& text,float scale,bool widescreen,bool proportional,int32_t x,int32_t y,
    const ImVec4& clip,int32_t alignment,ImU32 color,bool correctRightEdge,bool wordWrap,
    bool preciseGlyphGeometry) {
    CScriptTextLayout result;
    if(text.empty()||!std::isfinite(scale)||scale<0)return result;
    const float wideFactor=widescreen?.75f:1.0f;
    const float horizontal=scale*wideFactor;
    result.lineHeight=scriptMetric(font.height*scale);
    struct Character {
        uint16_t code=0;const CRetailFontGlyph* glyph=nullptr;
        int32_t advance=0;ImU32 color=0;bool special=false,unicodeFallback=false;
    };
    std::vector<Character> characters;
    ImU32 current=color;
    for(size_t index=0;index<text.size();++index) {
        uint16_t code=text[index];bool special=false;
        if(code=='\r')continue;
        if(code=='~'&&index+2<text.size()&&text[index+2]=='~') {
            const uint16_t token=text[index+1];
            if(TextColour(token,font.vcsPalette,color,current)) {index+=2;continue;}
            if(token=='n'||token=='N') {code='\n';index+=2;}
            else if(font.specialGlyphs.count(token)) {code=token;special=true;index+=2;}
        }
        Character character;character.code=code;character.color=current;character.special=special;
        character.glyph=RetailTextGlyph(font,code,special);
        if(character.glyph) {
            const float advance=float(proportional?character.glyph->advance:font.width);
            character.advance=scriptMetric(preciseGlyphGeometry?(advance*scale)*wideFactor:advance*horizontal);
        }
        else if(!special&&code>=0xA0&&(code<0xD800||code>0xDFFF)) {
            character.unicodeFallback=true;
            character.advance=scriptMetric(preciseGlyphGeometry?
                (float(font.width)*scale)*wideFactor:float(font.width)*horizontal);
        }
        characters.push_back(character);
    }
    struct Line {size_t first=0,last=0;int32_t width=0;};
    const auto makeLines=[&](int32_t start,float right) {
        std::vector<Line> lines;
        size_t first=0,index=0;int32_t width=0,trimmed=0;
        while(index<characters.size()) {
            const auto& character=characters[index];
            if(character.code=='\n') {
                lines.push_back({first,index,trimmed});++index;first=index;width=trimmed=0;continue;
            }
            if(wordWrap&&character.code!=' '&&(index==first||characters[index-1].code==' ')) {
                int64_t word=0;
                for(size_t end=index;end<characters.size()&&characters[end].code!=' '&&characters[end].code!='\n';++end)
                    word+=characters[end].advance;
                if(trimmed>0&&double(start)+width+word>right) {
                    lines.push_back({first,index,trimmed});first=index;width=trimmed=0;
                }
            }
            width=scriptCoordinateAdd(width,character.advance);
            if(character.code!=' ')trimmed=width;
            ++index;
        }
        if(first<characters.size()||lines.empty())lines.push_back({first,characters.size(),trimmed});
        return lines;
    };
    if(correctRightEdge) {
        const auto measured=makeLines(0,478);
        const int32_t width=measured.empty()?0:measured.front().width;
        if(scriptCoordinateAdd(x,width)>480)x=std::max(0,scriptCoordinateSubtract(480,width));
    }
    result.originX=x;result.originY=y;
    const bool alignLeft=(alignment&1)!=0,alignCenter=!alignLeft&&(alignment&2)!=0;
    const bool alignRight=!alignLeft&&!alignCenter&&(alignment&4)!=0;
    const int32_t start=(alignLeft||alignCenter||alignRight)?scriptTruncate(clip.x):x;
    const auto lines=makeLines(start,clip.z);
    int32_t top=y;
    if(alignment&8)top=scriptTruncate(clip.y);
    else if(alignment&16)top=scriptTruncate(clip.y+(clip.w-clip.y)*.5f-float(lines.size())*float(std::max(0,result.lineHeight))*.5f);
    else if(alignment&32)top=scriptTruncate(clip.w-float(lines.size())*float(std::max(0,result.lineHeight)));
    for(size_t row=0;row<lines.size();++row) {
        const auto& line=lines[row];result.lineWidths.push_back(line.width);
        int32_t left=start;
        if(alignCenter)left=scriptTruncate(clip.x+(clip.z-clip.x)*.5f-float(line.width/2));
        else if(alignRight)left=scriptTruncate(clip.z-float(line.width));
        int32_t pen=left;
        const int32_t baseline=scriptCoordinateAdd(top,int32_t(uint32_t(row)*uint32_t(result.lineHeight)));
        for(size_t index=line.first;index<line.last;++index) {
            const auto& character=characters[index];
            if(character.glyph&&character.code!=' ') {
                const auto& glyph=*character.glyph;
                CScriptGlyph item;item.glyph=glyph;item.code=character.code;
                item.special=character.special;item.color=character.color;
                if(preciseGlyphGeometry) {
                    const float left=float(pen)-(glyph.bearing*scale)*wideFactor;
                    const float right=float(pen)+((glyph.advance+glyph.trailing)*scale)*wideFactor;
                    item.position={left,float(baseline)};
                    item.size={right-left,glyph.height*scale};
                } else {
                    item.position={float(scriptCoordinateSubtract(pen,scriptMetric(glyph.bearing*horizontal))),float(baseline)};
                    item.size={float(scriptMetric(glyph.rasterWidth()*horizontal)),float(scriptMetric(glyph.height*scale))};
                }
                result.glyphs.push_back(item);
            } else if(character.unicodeFallback) {
                CScriptGlyph item;item.code=character.code;item.color=character.color;
                item.position={float(pen),float(baseline)};
                item.size={float(character.advance),float(result.lineHeight)};
                item.unicodeFallback=true;
                result.glyphs.push_back(item);
            }
            pen=scriptCoordinateAdd(pen,character.advance);
        }
    }
    return result;
}

std::vector<COpticQuad> ManualAimOverlay(int32_t weapon,int32_t mode,bool widescreen) {
    std::vector<COpticQuad> result;
    const auto quad=[&](const char* texture,float left,float top,float right,float bottom,
        std::array<ImVec2,4> uv) {
        result.push_back({texture,{{{left,top},{right,top},{right,bottom},{left,bottom}}},uv});
    };
    if(mode==8) {
        // SLUS 0x32358C: the rocket sight is a single native sprite centered
        // in the 640 x 448 sprite coordinate space, with half extents 40.
        quad("siterocket",210,136-40*272.0f/448.0f,270,136+40*272.0f/448.0f,
            {{{0,0},{1,0},{1,1},{0,1}}});
        return result;
    }
    if(mode!=7&&mode!=46&&mode!=47)return result;
    // 0x323648..0x32398C mirrors a complete quarter raster with deliberate
    // .01/.99 UV insets. It does not stretch one whole scope over the viewport.
    const char* texture=mode==46?"viewfinder_128":mode==47?"binox_128":
        (weapon==31||weapon==29)?"sitelaser":"sitesniper";
    const float halfWidth=(mode==46?238.0f:mode==47?241.0f:280.0f)*(widescreen?.75f:1.0f);
    const float halfHeight=mode==46||mode==47?102.0f:210.0f;
    quad(texture,240-halfWidth,136-halfHeight,240,136,{{{.01f,.01f},{1,0},{1,1},{.01f,1}}});
    quad(texture,240,136-halfHeight,240+halfWidth,136,{{{.99f,0},{.01f,.01f},{.01f,1},{.99f,1}}});
    quad(texture,240-halfWidth,136,240,136+halfHeight,{{{.01f,.99f},{1,.99f},{1,.01f},{.01f,.01f}}});
    quad(texture,240,136,240+halfWidth,136+halfHeight,{{{.99f,.99f},{.01f,.99f},{.01f,.01f},{.99f,.01f}}});
    return result;
}

ImU32 TargetHealthColor(float health,float maximumHealth) {
    // Native319678 interpolates these three RGB knots at0,.5,1. A dead
    // target is black; the native CPed+828 divisor belongs to this reticle.
    if(!std::isfinite(health)||!std::isfinite(maximumHealth)||health<=0||maximumHealth<=0)
        return IM_COL32(0,0,0,255);
    const float ratio=std::clamp(health/maximumHealth,0.0f,1.0f);
    const float t=ratio<=.5f?ratio*2:(ratio-.5f)*2;
    const int red=int(ratio<=.5f?222.0f*(1-t)+255.0f*t:255.0f*(1-t));
    const int green=int(ratio<=.5f?165.0f*t:165.0f*(1-t)+222.0f*t);
    return IM_COL32(red,green,0,255);
}

ImU32 TargetIndicatorColor(bool vcs,bool character,float healthRatio) {
    // # New targets start red. A character changes colour with health.
    ImU32 nativeColor=IM_COL32(255,0,0,255);
    if(character) {
        const float ratio=std::isfinite(healthRatio)?std::clamp(healthRatio,0.0f,1.0f):0;
        nativeColor=TargetHealthColor(ratio,1);
    }
    return IM_COL32(((nativeColor>>IM_COL32_R_SHIFT)&255)*158/256,
        ((nativeColor>>IM_COL32_G_SHIFT)&255)*158/256,
        ((nativeColor>>IM_COL32_B_SHIFT)&255)*158/256,
        (nativeColor>>IM_COL32_A_SHIFT)&255);
}

std::vector<COpticQuad> TargetIndicatorQuads(ImVec2 center,float depth,float aspect) {
    std::vector<COpticQuad> quads;
    if(!std::isfinite(center.x)||!std::isfinite(center.y)||!std::isfinite(depth)||depth<=0||
        !std::isfinite(aspect)||aspect<=0)return quads;
    // # Keep the spacing from the 640 by 448 target display.
    const float width=640.0f/(depth*aspect),height=448.0f/depth;
    if(!std::isfinite(width)||!std::isfinite(height))return quads;
    const float halfX=10.0f-std::max(80.0f-height,0.0f)*.08f;
    const float halfY=(10.0f-std::max(80.0f-width,0.0f)*.08f)*.8f;
    const ImVec2 spriteCenter(center.x/.75f,center.y*(448.0f/272.0f));
    if(!std::isfinite(spriteCenter.x)||!std::isfinite(spriteCenter.y))return quads;
    const std::array<ImVec2,3> centers{{{spriteCenter.x-width*.4f,spriteCenter.y-height*.2f},
        {spriteCenter.x+width*.4f,spriteCenter.y-height*.2f},{spriteCenter.x,spriteCenter.y+height*.5f}}};
    constexpr float angles[]={-.8f,3.94159265359f,1.57079632679f};
    for(size_t index=0;index<centers.size();++index) {
        COpticQuad quad;quad.texture="triangle16";
        quad.uv={{{0,0},{1,0},{1,1},{0,1}}};
        const float c=std::cos(angles[index]),s=std::sin(angles[index]);
        const std::array<ImVec2,4> local{{{-halfX,-halfY},{halfX,-halfY},{halfX,halfY},{-halfX,halfY}}};
        // Native 3A1E68..3A1EE0 rotates sprite axes clockwise in screen space.
        for(size_t corner=0;corner<4;++corner) {
            quad.corners[corner]={(centers[index].x+local[corner].x*c+local[corner].y*s)*.75f,
                (centers[index].y-local[corner].x*s+local[corner].y*c)*(272.0f/448.0f)};
            if(!std::isfinite(quad.corners[corner].x)||!std::isfinite(quad.corners[corner].y))return {};
        }
        quads.push_back(std::move(quad));
    }
    return quads;
}

bool ResolveTargetIndicator(const CGame& runtime,
    const std::vector<CTrafficActor>& pedestrians,CTargetIndicator& indicator) {
    indicator={};
    if(!revcsHasTarget(runtime))return false;
    const auto finite=[](const CVector& point) {
        return std::isfinite(point.x)&&std::isfinite(point.y)&&std::isfinite(point.z);
    };
    if(runtime.targetedDriverIdentity) {
        const auto slot=VcsFindTargetedDriver(runtime);
        if(slot==SIZE_MAX)return false;
        const auto& aim=runtime.vehicles[slot].driverAim;
        indicator.origin=aim.root;indicator.position={aim.root.x,aim.root.y,(aim.root.z+aim.head.z)*.5f};
        indicator.character=true;indicator.health=indicator.maximumHealth=100;
        indicator.positionValid=finite(indicator.position);return finite(indicator.origin);
    }
    const auto* mission=runtime.missionEnvironment;
    const auto character=[&](int32_t handle) {
        if(!mission)return false;
        const auto found=mission->missionCharacters.find(handle);
        if(found==mission->missionCharacters.end())return false;
        const auto& actor=found->second;
        if(!actor.alive||actor.health<=0||!actor.visible||actor.renderAlpha==0)return false;
        indicator.origin={actor.x,actor.y,actor.z};
        indicator.health=actor.health;indicator.maximumHealth=actor.maximumHealth;
        indicator.character=true;
        const auto pose=runtime.missionCombat.find(handle);
        if(pose!=runtime.missionCombat.end()&&pose->second.anchorsValid&&pose->second.nativeRootValid&&
            finite(pose->second.head)&&finite(pose->second.nativeRoot)) {
            const auto& root=pose->second.nativeRoot;
            indicator.position={root.x,root.y,(root.z+pose->second.head.z)*.5f};
            indicator.positionValid=true;
        }
        return finite(indicator.origin);
    };
    if(runtime.targetedPed>=0) {
        const size_t index=size_t(runtime.targetedPed);
        if(index>=runtime.pedestrians.size()||index>=pedestrians.size())return false;
        const auto& ped=runtime.pedestrians[index];
        if(ped.health<=0||ped.state==ePedState::Dead)return false;
        if(ped.scriptHandle>=0&&character(ped.scriptHandle))return true;
        indicator.origin=pedestrians[index].position;
        indicator.health=ped.health;indicator.maximumHealth=100;
        indicator.character=true;
        if(ped.headValid&&ped.nativeRootValid&&finite(ped.head)&&finite(ped.nativeRoot)) {
            indicator.position={ped.nativeRoot.x,ped.nativeRoot.y,(ped.nativeRoot.z+ped.head.z)*.5f};
            indicator.positionValid=true;
        }
        return finite(indicator.origin);
    }
    if(!mission)return false;
    if(mission->playerTarget.kind==CScriptWorld::TargetKind::Character)
        return character(mission->playerTarget.handle);
    if(mission->playerTarget.kind!=CScriptWorld::TargetKind::Object)return false;
    const auto found=std::find_if(mission->objects.begin(),mission->objects.end(),[&](const auto& object) {
        return object.handle==mission->playerTarget.handle;
    });
    if(found==mission->objects.end()||!found->damage.visible)return false;
    indicator.origin={found->x,found->y,found->z};
    indicator.health=indicator.maximumHealth=1;
    if(mission->objectWorld) {
        const auto collision=mission->objectWorld->collisionModels.find(uint32_t(found->model));
        if(collision!=mission->objectWorld->collisionModels.end()) {
            const float radius=collision->second.boundingRadius;
            if(std::isfinite(radius)&&radius>0) {
                indicator.position={found->x,found->y,found->z+radius*.33f};
                indicator.positionValid=finite(indicator.position);
            }
        }
    }
    return finite(indicator.origin);
}

static bool equippedWeaponIsFirearm(const CGame& runtime) {
    if(runtime.equippedWeapon>=runtime.weapons.size()||runtime.equippedWeapon>=runtime.inventory.size()||
        !runtime.heldWeaponInventory().owned)return false;
    const auto& weapon=runtime.weapons[runtime.equippedWeapon];
    return weapon.nativeId>=0&&(weapon.fireType==1||weapon.fireType==3||
        (weapon.fireType==2&&weapon.slot==7));
}

void VcsDrawTargetIndicator(ImDrawList* draw,ImTextureID texture,ImTextureID firearmSight,
    const CGame& runtime,const std::vector<CTrafficActor>& pedestrians,
    const CCamera& camera,ImVec2 displaySize,float nearClip) {
    if(!draw||displaySize.x<=0||displaySize.y<=0||!std::isfinite(displaySize.x)||
        !std::isfinite(displaySize.y)||!std::isfinite(nearClip)||nearClip<0)return;
    const bool unarmed = runtime.equippedWeapon < runtime.weapons.size() &&
        runtime.equippedWeapon < runtime.inventory.size() && runtime.heldWeaponInventory().owned &&
        runtime.weapons[runtime.equippedWeapon].nativeId == 0;
    if(!runtime.hud||runtime.paused||runtime.pauseMenu||runtime.health<=0||
        (!equippedWeaponIsFirearm(runtime)&&!unarmed)||
        (camera.manualAimActive&&camera.manualAimMode!=11))return;
    const auto* mission=runtime.missionEnvironment;
    if(mission&&(!mission->wantsHud||mission->widescreen||mission->cutscene.playing))return;
    if((runtime.playerAiming&&runtime.freeAimActive&&camera.freeAimActive&&revcsCanFreeAimWeapon(runtime))||
        (runtime.manualAimActive&&camera.manualAimActive&&camera.manualAimMode==11)) {
        if(runtime.freeAimActive&&camera.freeAimActive&&runtime.freeAimLock.active()&&texture) {
            const auto& point=runtime.freeAimLock.position;
            const float dx=camera.target.x-camera.eye.x,dy=camera.target.y-camera.eye.y,
                dz=camera.target.z-camera.eye.z;
            const float length=std::hypot(dx,dy,dz);
            const float depth=length>0?((point.x-camera.eye.x)*dx+(point.y-camera.eye.y)*dy+
                (point.z-camera.eye.z)*dz)/length:0;
            std::array<float,2> screen{};
            const float aspect=displaySize.x/displaySize.y;
            if(std::isfinite(depth)&&depth>nearClip&&depth<2000&&
                CameraScreenCoordinates(camera,point,aspect,screen)) {
                const bool character=runtime.freeAimLock.kind!=eFreeAimLockKind::Object;
                const ImU32 color=TargetIndicatorColor(runtime.crime.vcs,character,
                    runtime.freeAimLock.healthRatio);
                const ImVec2 scale(displaySize.x/480.0f,displaySize.y/272.0f);
                const auto coordinate=[&](ImVec2 value) {return ImVec2(value.x*scale.x,value.y*scale.y);};
                draw->PushClipRect({0,0},displaySize,true);
                for(const auto& quad:TargetIndicatorQuads({screen[0],screen[1]},depth,aspect))
                    draw->AddImageQuad(texture,coordinate(quad.corners[0]),coordinate(quad.corners[1]),
                        coordinate(quad.corners[2]),coordinate(quad.corners[3]),
                        quad.uv[0],quad.uv[1],quad.uv[2],quad.uv[3],color);
                draw->PopClipRect();
                return;
            }
        }
        if(!firearmSight)return;
        const ImVec2 center(displaySize.x*.5f,displaySize.y*.5f);
        // VCS319370 binds hud:siteM16. Native3193CC uses half extents
        //14x14 in640x448, reducing horizontal extent to10.5 in widescreen.
        const float halfWidth=(displaySize.x/displaySize.y>1.5f?10.5f:14.0f)*displaySize.x/640.0f;
        const float halfHeight=14.0f*displaySize.y/448.0f;
        draw->AddImage(firearmSight,{center.x-halfWidth,center.y-halfHeight},
            {center.x+halfWidth,center.y+halfHeight},{0,0},{1,1},IM_COL32_WHITE);
        return;
    }
    if(!texture)return;
    CTargetIndicator indicator;
    if(!ResolveTargetIndicator(runtime,pedestrians,indicator)||!indicator.positionValid)return;
    CCamera view=camera;
    const auto& eye=view.eye;
    const float dx=view.target.x-eye.x,dy=view.target.y-eye.y,dz=view.target.z-eye.z;
    const float length=std::hypot(dx,dy,dz);
    if(!std::isfinite(length)||length<=0)return;
    const float depth=((indicator.position.x-eye.x)*dx+(indicator.position.y-eye.y)*dy+
        (indicator.position.z-eye.z)*dz)/length;
    if(!std::isfinite(depth)||depth<=nearClip||depth>=2000)return;
    const float aspect=displaySize.x/displaySize.y;
    std::array<float,2> screen{};
    if(!CameraScreenCoordinates(view,indicator.position,aspect,screen))return;
    const float ratio=runtime.targetIndicator.active?runtime.targetIndicator.healthRatio:
        indicator.maximumHealth>0?indicator.health/indicator.maximumHealth:0;
    const ImU32 color=TargetIndicatorColor(runtime.crime.vcs,indicator.character,ratio);
    const ImVec2 scale(displaySize.x/480.0f,displaySize.y/272.0f);
    const auto coordinate=[&](ImVec2 point) {return ImVec2(point.x*scale.x,point.y*scale.y);};
    draw->PushClipRect({0,0},displaySize,true);
    for(const auto& quad:TargetIndicatorQuads({screen[0],screen[1]},depth,aspect))
        draw->AddImageQuad(texture,coordinate(quad.corners[0]),coordinate(quad.corners[1]),
            coordinate(quad.corners[2]),coordinate(quad.corners[3]),
            quad.uv[0],quad.uv[1],quad.uv[2],quad.uv[3],color);
    draw->PopClipRect();
}

bool HudObjectVisible(CScriptWorld& mission,int16_t object,float meterValue) {
    const bool flashing=mission.flashingHudObject==object;
    if((flashing||(object==4&&meterValue<10.0f))&&(mission.nativeFrameCounter&8)==0)return false;
    if(flashing&&(object==3||object==4)&&meterValue>10.0f) {
        const size_t index=object==4?0:1;
        if(mission.hudFlashLastFrame[index]!=mission.nativeFrameCounter) {
            mission.hudFlashLastFrame[index]=mission.nativeFrameCounter;
            // Native31DBC0/31E550 reset each independent counter to50 only
            // after it becomes -1. Reissuing0269 does not reset the counter.
            if(--mission.hudFlashFrames[index]<0) {
                mission.hudFlashFrames[index]=50;mission.flashingHudObject=-1;
            }
        }
    }
    return true;
}

std::string OnscreenTimerText(int32_t milliseconds) {
    char text[32];
    std::snprintf(text,sizeof(text),"%02d:%02d",(milliseconds/60000)%100,(milliseconds/1000)%60);
    return text;
}

std::string OnscreenCounterText(int32_t value,int32_t maximum,bool money) {
    std::string text=money?"$":"";
    text+=std::to_string(maximum==-1?value:std::min(value,99));
    if(maximum!=-1)text+=" / "+std::to_string(std::min(uint32_t(maximum),99u));
    return text;
}

std::u16string MissionAreaName(const CScriptWorld& mission) {
    if (!mission.wantsHud || !mission.vcsAreaCaption.visible) {
        return {};
    }
    const std::string key = MissionAreaNameKey(mission);
    return key.empty() ? std::u16string{} : MissionFormattedText(mission, key);
}

void VcsDrawVcsAreaCaption(ImDrawList* draw,const CRetailHudAssets* assets,
    const CScriptWorld& mission,ImVec2 displaySize) {
    const auto& caption = mission.vcsAreaCaption;
    if (!draw || !assets || displaySize.x <= 0 || displaySize.y <= 0 ||
        !mission.wantsHud || mission.widescreen || mission.cutscene.playing || mission.credits.active ||
        !caption.visible || caption.alpha == 0 || caption.displayedKey.empty()) {
        return;
    }
    if (!mission.helpMessage.empty() || !mission.bigMessageQueues[1].empty() ||
        !mission.bigMessageQueues[6].empty() || !mission.bigMessageQueues[2].empty()) {
        return;
    }
    const auto font = assets->fonts.find("fancytext");
    if (font == assets->fonts.end()) {
        return;
    }
    const ImVec2 scale(displaySize.x / 480.0f, displaySize.y / 272.0f);
    const ImVec4 clip(0, 234, 456, 234 + float(scriptMetric(font->second.height)));
    const auto text = MissionFormattedText(mission, caption.displayedKey);
    const auto layout = LayoutScriptText(font->second, text, 1.0f,
        displaySize.x / displaySize.y > 1.5f, true, 0, 0, clip, 0x14,
        IM_COL32(255, 255, 255, caption.alpha));
    draw->PushClipRect({clip.x * scale.x, clip.y * scale.y},
        {clip.z * scale.x, clip.w * scale.y}, true);
    drawScriptTextLayout(draw, assets, "fancytext", layout, scale);
    draw->PopClipRect();
}

void VcsDrawVcsVehicleCaption(ImDrawList* draw,const CRetailHudAssets* assets,
    const CScriptWorld& mission,ImVec2 displaySize) {
    const auto& caption = mission.vcsVehicleCaption;
    if (!draw || !assets || displaySize.x <= 0 || displaySize.y <= 0 ||
        !mission.wantsHud || mission.widescreen || mission.cutscene.playing || mission.credits.active ||
        !VcsHudComponentVisible(mission,7) || !caption.drawing ||
        caption.displayedKey.empty() || !mission.helpMessage.empty()) return;
    const auto font = assets->fonts.find("fancytext");
    if (font == assets->fonts.end()) return;
    const ImVec2 scale(displaySize.x / 480.0f,displaySize.y / 272.0f);
    const ImVec4 clip(0,210,456,210 + float(scriptMetric(font->second.height)));
    auto text = MissionFormattedText(mission,caption.displayedKey);
    for(const auto& car:VcsBonusCars)
        if(caption.displayedKey==car.nameKey)text=car.displayName;
    const auto layout = LayoutScriptText(font->second,text,1.0f,
        displaySize.x / displaySize.y > 1.5f,true,0,0,clip,0x14,IM_COL32_WHITE);
    draw->PushClipRect({clip.x * scale.x,clip.y * scale.y},{clip.z * scale.x,clip.w * scale.y},true);
    drawScriptTextLayout(draw,assets,"fancytext",layout,scale);
    draw->PopClipRect();
}

static CScriptTextLayout LayoutCreditsText(const CRetailFont& font,
    const std::u16string& text,int32_t y,ImU32 color,bool vcs) {
    auto layout=LayoutScriptText(font,text,.6f,false,true,306,y,
        {40,0,440,272.0f},2,color);
    return layout;
}

CScriptTextLayout LayoutNativeCreditLine(const CRetailFont& font,
    const CScriptWorld::CreditsLine& line,uint32_t scroll,bool vcs) {
    const int64_t y=int64_t(498)+line.offset-int64_t(scroll);
    if(y<=(-206)||y>=(398))return {};
    return LayoutCreditsText(font,line.text,int32_t(y-1),IM_COL32(220,220,220,255),vcs);
}

bool PrepareNativeCredits(const CGxtFile& gxt,const CRetailHudAssets& assets,
    int32_t group,std::vector<CScriptWorld::CreditsLine>& lines,std::string& error,bool vcs) {
    if(group<0||group>98) {error="Credit group is outside the native two-digit table names.";return false;}
    char tableName[16];std::snprintf(tableName,sizeof(tableName),"CRED%02d",group+1);
    const auto table=std::find_if(gxt.tables().begin(),gxt.tables().end(),
        [&](const auto& item){return item.name==tableName;});
    const auto font=assets.fonts.find("gametext");
    if(table==gxt.tables().end()||table->entries.empty()||table->entries.size()>(1024u)||font==assets.fonts.end()) {
        error="Native credits require their GXT table and game font.";return false;
    }
    std::vector<CScriptWorld::CreditsLine> prepared;
    int32_t section=(group+1),line=1,offset=0;
    for(size_t index=0;index<table->entries.size();++index) {
        char key[32];std::snprintf(key,sizeof(key),"CR%02d_%02d",section,line);
        const auto findKey=[&](const char* name)->size_t {
            for(size_t entry:table->entries)if(entry<gxt.entries().size()&&gxt.entries()[entry].key==name)
                return entry;
            return gxt.entries().size();
        };
        size_t entry=findKey(key);
        if(entry==gxt.entries().size()) {
            ++section;line=1;
            if(section>99) {error="Native credit section exceeds two digits.";return false;}
            std::snprintf(key,sizeof(key),"CR%02d_%02d",section,line);entry=findKey(key);
        }
        if(entry==gxt.entries().size()) {error="Native credit key sequence contains a missing line.";return false;}
        const auto decoded=gxt.text(entry);
        const auto layout=LayoutCreditsText(font->second,decoded,0,IM_COL32(220,220,220,255),vcs);
        const int32_t height=std::max(1,layout.lineHeight)*int(std::max(size_t(1),layout.lineWidths.size()));
        prepared.push_back({key,offset,height,decoded});
        offset+=height+(0);
        if(offset>1000000) {error="Native credits exceed the bounded scroll range.";return false;}
        ++line;
    }
    lines=std::move(prepared);return true;
}

int CompletionStage(const CScriptWorld& mission) {
    int stage=0;
    for(int index=0;index<3;++index) {
        const auto found=mission.statistics.find("GameCompletionMilestone"+std::to_string(index));
        if(found!=mission.statistics.end()&&found->second!=0)stage=index+1;
    }
    const auto made=mission.statistics.find("ProgressMade");
    const auto total=mission.statistics.find("TotalProgressInGame");
    const double numerator=made==mission.statistics.end()?mission.progressMade:made->second;
    const double denominator=total==mission.statistics.end()?mission.progressTotal:total->second;
    if(denominator>0&&numerator>=denominator)stage=4;
    return stage;
}

void VcsDrawMissionPresentation(ImDrawList* draw,const CRetailHudAssets* assets,
    CScriptWorld& mission,ImVec2 displaySize,const CCamera* camera,
    const CGame* runtime,bool vcs) {
    if(!draw||!assets||displaySize.x<=0||displaySize.y<=0)return;
    const ImVec2 screenScale(displaySize.x/480.0f,displaySize.y/(272.0f));
    const bool widescreen=displaySize.x/displaySize.y>1.5f;
    const auto coordinate=[&](float x,float y) {return ImVec2(x*screenScale.x,y*screenScale.y);};
    if (!mission.resprayMessage.empty() && !mission.cutscene.playing &&
        uint32_t(mission.gameMilliseconds - mission.resprayMessageStartedAt) < 4000u) {
        const auto caption = scriptTextUtf8(MissionFormattedText(mission, mission.resprayMessage));
        const ImVec2 center(displaySize.x * 0.5f, displaySize.y * 0.68f);
        const float height = 12.0f * screenScale.y;
        revcsDrawText(draw, assets, {center.x + screenScale.x, center.y + screenScale.y},
            IM_COL32_BLACK, caption.c_str(), height, displaySize.x * 0.9f, "font1", true);
        revcsDrawText(draw, assets, center, IM_COL32_WHITE, caption.c_str(), height,
            displaySize.x * 0.9f, "font1", true);
    }
    if(mission.photographFlashUntil&&int32_t(mission.photographFlashUntil-mission.gameMilliseconds)>0)
        draw->AddRectFilled({0,0},displaySize,IM_COL32(255,255,255,180));
    if(mission.securityCamera) {
        // Retained CCTV switch; the host composes its visible scan filter here.
        draw->AddRectFilled({0,0},displaySize,IM_COL32(35,55,45,45));
        const float spacing=std::max(2.0f,displaySize.y/272.0f*3);
        const float offset=float(mission.gameMilliseconds%120u)/120.0f*spacing;
        for(float y=offset;y<displaySize.y;y+=spacing)
            draw->AddLine({0,y},{displaySize.x,y},IM_COL32(0,0,0,55),1);
    }
    if(mission.drunkVisualIntensity) {
        const float phase=mission.drunkVisualPeriod?
            float(uint32_t(mission.gameMilliseconds-mission.drunkVisualStartedAt)%mission.drunkVisualPeriod)/
                float(mission.drunkVisualPeriod):0;
        const int alpha=std::clamp(int((.5f+.5f*std::sin(phase*6.283185307f))*
            std::min(55.0f,mission.drunkVisualAmplitude*4)),0,55);
        draw->AddRectFilled({0,0},displaySize,IM_COL32(80,95,110,alpha));
    }
    if(mission.credits.active) {
        const auto font=assets->fonts.find("gametext");
        if(font!=assets->fonts.end()) {
            draw->PushClipRect({0,0},displaySize,true);
            for(const auto& line:mission.credits.lines) {
                auto resolved=line;
                if(resolved.text.empty())resolved.text=MissionFormattedText(mission,line.key);
                const auto layout=LayoutNativeCreditLine(font->second,resolved,mission.credits.scroll,vcs);
                drawScriptTextLayout(draw,assets,"gametext",layout,screenScale);
            }
            draw->PopClipRect();
        }
    }
    const auto clipBegin=[&](const ImVec4& rectangle) {
        draw->PushClipRect(coordinate(rectangle.x,rectangle.y),coordinate(rectangle.z,rectangle.w),true);
    };
    const bool manualOverlay=camera&&camera->manualAimActive&&
        (camera->manualAimMode==46||camera->manualAimMode==47||
            (runtime&&runtime->manualAimActive&&equippedWeaponIsFirearm(*runtime)));
    if(mission.scriptBinocularOverlay||manualOverlay) {
        // Native323750 selects the binocular raster for weapon39 or HUD+2C28.
        const int32_t overlayMode=mission.scriptBinocularOverlay?47:camera->manualAimMode;
        if(overlayMode==47) {
            // Native21F570..21F724 masks the optic independently of player aim.
            const float halfWidth=widescreen?170.0f:210.0f;
            draw->AddRectFilled(coordinate(0,0),coordinate(480,40),IM_COL32_BLACK);
            draw->AddRectFilled(coordinate(0,232),coordinate(480,272),IM_COL32_BLACK);
            draw->AddRectFilled(coordinate(0,0),coordinate(240-halfWidth,272),IM_COL32_BLACK);
            draw->AddRectFilled(coordinate(240+halfWidth,0),coordinate(480,272),IM_COL32_BLACK);
        }
        for(const auto& quad:ManualAimOverlay(mission.currentWeapon,overlayMode,widescreen)) {
            const auto texture=scriptHudTexture(assets,quad.texture);
            if(texture)draw->AddImageQuad(texture,coordinate(quad.corners[0].x,quad.corners[0].y),
                coordinate(quad.corners[1].x,quad.corners[1].y),coordinate(quad.corners[2].x,quad.corners[2].y),
                coordinate(quad.corners[3].x,quad.corners[3].y),quad.uv[0],quad.uv[1],quad.uv[2],quad.uv[3]);
        }
        if(overlayMode==47) {
            // Native323C58 uses the same scripted flag for the binocular heading ruler.
            const ImU32 rulerColor=IM_COL32(0,220,0,100);
            draw->AddRectFilled(coordinate(140,27),coordinate(340,29),rulerColor);
            for(unsigned index=0;index<9;++index) {
                const float x=140+float(index)*25;
                const bool shortTick=(index&1)!=0;
                draw->AddRectFilled(coordinate(x,shortTick?23.0f:18.0f),
                    coordinate(x+1,shortTick?33.0f:38.0f),rulerColor);
            }
            std::array<float,3> eye{},target{};
            bool cameraAvailable=false;
            if(camera) {
                eye={camera->eye.x,camera->eye.y,camera->eye.z};
                target={camera->target.x,camera->target.y,camera->target.z};
                cameraAvailable=true;
            } else if(mission.activeCameraVectors)
                cameraAvailable=mission.activeCameraVectors(eye,target);
            const float dx=target[0]-eye[0],dy=target[1]-eye[1];
            if(cameraAvailable&&std::isfinite(dx)&&std::isfinite(dy)&&std::hypot(dx,dy)>0) {
                const float bearing=std::atan2(-dx,dy)*57.295776f+180;
                for(unsigned heading=0;heading<360;heading+=45) {
                    float difference=bearing-float(heading);
                    if(difference>=315)difference-=360;
                    if(difference<=-20||difference>=20)continue;
                    const float x=240+difference*5;
                    draw->AddRectFilled(coordinate(x-2,18),coordinate(x+2,38),IM_COL32(0,220,0,150));
                    if(bearing>160&&bearing<200) {
                        // Native116CD8 draws radar sprite3 (radar_north) with half extents6.
                        const auto north=scriptHudTexture(assets,"radar_north");
                        if(north)draw->AddImage(north,coordinate(x-6,10),coordinate(x+6,22),
                            ImVec2(0,0),ImVec2(1,1),IM_COL32(0,255,0,150));
                    }
                    break;
                }
            }
        }
        if(camera&&overlayMode==7&&mission.currentWeapon==31&&camera->manualAimHit) {
            const auto texture=scriptHudTexture(assets,"laserdot");
            if(texture) {
                const auto& eye=camera->eye;const auto& target=camera->target;const auto& hit=camera->manualAimHitPoint;
                const float dx=target.x-eye.x,dy=target.y-eye.y,dz=target.z-eye.z;
                const float length=std::hypot(dx,dy,dz),horizontal=std::hypot(dx,dy);
                if(length>0&&horizontal>0) {
                    const float x=hit.x-eye.x,y=hit.y-eye.y,z=hit.z-eye.z;
                    const float depth=(x*dx+y*dy+z*dz)/length;
                    const float tangent=std::tan(camera->fieldOfView*.00872664626f);
                    if(depth>0&&tangent>0) {
                        const float side=(x*dy-y*dx)/horizontal;
                        const float up=(z*horizontal-(x*dx+y*dy)*dz/horizontal)/length;
                        const ImVec2 center(displaySize.x*.5f+side/depth/tangent*displaySize.y*.5f,
                            displaySize.y*.5f-up/depth/tangent*displaySize.y*.5f);
                        const float radius=std::clamp(80.0f/std::max(1.0f,depth),1.0f,8.0f)*screenScale.y;
                        draw->AddImage(texture,ImVec2(center.x-radius,center.y-radius),ImVec2(center.x+radius,center.y+radius),
                            ImVec2(0,0),ImVec2(1,1),IM_COL32(255,0,0,255));
                    }
                }
            }
        }
    }
    static constexpr const char* fonts[]={"fancytext","gametext","bigtext","pagertext"};
    for(const auto& panel:mission.scriptPanels) {
        if(!panel.visible||panel.width<=0||panel.height<=0)continue;
        const int32_t right=scriptCoordinateAdd(panel.x,panel.width),bottom=scriptCoordinateAdd(panel.y,panel.height);
        if(right<=panel.x||bottom<=panel.y)continue;
        const ImVec4 clip(float(panel.x),float(panel.y),float(right),float(bottom));
        draw->AddRectFilled(coordinate(float(panel.x),float(panel.y)),coordinate(float(right),float(bottom)),scriptColor(panel.backgroundColor));
        draw->AddRect(coordinate(float(panel.x)-2,float(panel.y)-2),coordinate(float(right)+2,float(bottom)+2),scriptColor(panel.borderColor),0,0,2*screenScale.y);
        clipBegin(clip);
        for(const auto& item:panel.items) {
            const int32_t x=scriptCoordinateAdd(panel.x,item.x),y=scriptCoordinateAdd(panel.y,item.y);
            if(item.sprite) {
                const auto texture=scriptHudTexture(assets,item.key);
                if(texture)draw->AddImage(texture,coordinate(float(x),float(y)),
                    coordinate(float(scriptCoordinateAdd(x,item.width)),float(scriptCoordinateAdd(y,item.height))),
                    ImVec2(0,0),ImVec2(1,1),scriptColor(item.color));
                continue;
            }
            if(item.font<0||item.font>=4)continue;
            const char* fontName=fonts[item.font];const auto font=assets->fonts.find(fontName);
            if(font==assets->fonts.end())continue;
            const auto text=MissionFormattedText(mission,item.key,item.numbers);
            const auto layout=LayoutScriptText(font->second,text,item.scale,widescreen,true,x,y,clip,item.alignment,scriptColor(item.color));
            if(item.highlight) {
                const float first=item.highlight==2?float(panel.x):float(x);
                const float last=item.highlight==2?float(right):float(x)+(layout.lineWidths.empty()?0:layout.lineWidths.front());
                draw->AddRectFilled(coordinate(first-2,float(y)-2),coordinate(last+2,float(y)+float(layout.lineHeight)+2),scriptColor(item.highlightColor));
            }
            drawScriptTextLayout(draw,assets,fontName,layout,screenScale);
        }
        draw->PopClipRect();
    }
    const auto gameFont=assets->fonts.find("gametext");
    if(gameFont!=assets->fonts.end()&&mission.scriptGlobalValue&&mission.wantsHud) {
        // CHud::DrawCounter/DrawClock, 0x3209D0..0x3214B4. The slot's
        // alpha belongs to the timer manager; the HUD uses its own opacity.
        const auto& font=gameFont->second;
        const float height=float(scriptMetric(font.height*.6f));
        const auto textLine=[&](const std::u16string& text,float right,float y,ImU32 color,bool proportional) {
            const ImVec4 clip(0,y,right,y+height);
            const auto layout=LayoutScriptText(font,text,.6f,widescreen,proportional,0,0,clip,0x14,color);
            clipBegin(clip);drawScriptTextLayout(draw,assets,"gametext",layout,screenScale);draw->PopClipRect();
            return layout.lineWidths.empty()?0:layout.lineWidths.front();
        };
        const auto toUnits=[](const std::string& text) {return std::u16string(text.begin(),text.end());};
        const auto rgb=[](const auto& color) {return IM_COL32(color[0],color[1],color[2],255);};
        struct CounterFlash {bool active=false;uint32_t started=0;};
        static const CScriptWorld* previous=nullptr;
        static uint32_t lastFrame=0;
        static std::array<CounterFlash,3> flashes{};
        if(previous!=&mission||mission.nativeFrameCounter<lastFrame)flashes={};
        previous=&mission;lastFrame=mission.nativeFrameCounter;
        std::array<bool,3> flashHidden{};
        for(size_t index=0;index<flashes.size();++index) {
            auto& flash=flashes[index];const bool active=mission.onscreenCounters[index].globalSlot>=0;
            if(active&&!flash.active)flash.started=mission.nativeFrameCounter;
            flash.active=active;
            flashHidden[index]=active&&uint32_t(mission.nativeFrameCounter-flash.started)<50&&
                (mission.nativeFrameCounter&4)==0;
        }
        int rows=0,headings=0;
        for(size_t index=0;index<mission.onscreenCounters.size();++index) {
            const auto& counter=mission.onscreenCounters[index];
            if(counter.globalSlot<0||counter.secondaryLabel.empty())continue;
            if(!flashHidden[index])textLine(MissionFormattedText(mission,counter.secondaryLabel),454,
                float(100+31*headings),IM_COL32_WHITE,true);
            ++headings;
        }
        if(mission.onscreenTimer.globalSlot>=0) {
            const auto& timer=mission.onscreenTimer;
            if(!timer.warningFrames) {
                const float y=float(100+31*headings);
                const auto value=toUnits(OnscreenTimerText(mission.scriptGlobalValue(timer.globalSlot)));
                const int width=textLine(value,456,y,rgb(timer.color),false);
                if(!timer.label.empty())textLine(MissionFormattedText(mission,timer.label),
                    std::min(widescreen?415.0f:405.0f,452.0f-float(width)),y,rgb(timer.color),true);
            }
            ++rows;
        }
        for(size_t index=0;index<mission.onscreenCounters.size();++index) {
            auto& counter=mission.onscreenCounters[index];
            if(counter.globalSlot<0)continue;
            const float y=float(100+20*rows+31*headings);++rows;
            if(flashHidden[index]&&counter.secondaryLabel.empty())continue;
            // 0x3962C4 persists this unsigned clamp as part of formatting.
            if(counter.maximum!=-1)counter.maximum=int32_t(std::min(uint32_t(counter.maximum),99u));
            const auto value=OnscreenCounterText(mission.scriptGlobalValue(counter.globalSlot),counter.maximum,counter.money);
            float occupied=0;
            if(!counter.type)occupied=float(textLine(toUnits(value),456,y,rgb(counter.color),false))+4;
            else {
                const float left=widescreen?426.0f:414.0f;
                occupied=widescreen?35.0f:47.0f;
                // Native atoi is followed by a signed halfword conversion;
                // money-prefixed bars therefore have zero fill.
                const long long parsed=std::strtoll(value.c_str(),nullptr,10);
                const uint16_t bits=uint16_t(uint64_t(parsed));
                int16_t percentage;std::memcpy(&percentage,&bits,sizeof(percentage));
                draw->AddRectFilled(coordinate(left-1,y),coordinate(456,y+13),IM_COL32_BLACK);
                draw->AddRectFilled(coordinate(left,y+1),coordinate(455,y+12),rgb(counter.background));
                draw->AddRectFilled(coordinate(left,y+1),coordinate(left+(widescreen?29.0f:41.0f)*float(percentage)*.01f,y+12),rgb(counter.color));
            }
            if(!counter.label.empty())textLine(MissionFormattedText(mission,counter.label),
                std::min(widescreen?415.0f:405.0f,456.0f-occupied),y,rgb(counter.color),true);
        }
    }
    drawScriptFrameText(draw, assets, mission, displaySize, false);
    // Big print queues are independent of subtitle/HUD visibility. Each native
    // style owns its active front entry, including mission result banners.
    for(size_t style=0;style<mission.bigMessageQueues.size();++style) {
        const auto& queue=mission.bigMessageQueues[style];
        if(queue.empty()||!queue.front().remaining)continue;
        const auto& message=queue.front();
        if(style==1) {
            const auto font=assets->fonts.find("fancytext");
            if(font==assets->fonts.end()||!assets->sprites.count("fsfonts:fancytext"))continue;
            const auto text=MissionFormattedText(mission,message.key,message.numbers,message.stringKey);
            const int32_t top=268-scriptMetric(font->second.height*1.2f);
            const ImVec4 clip(0,0,460,272);
            const auto layout=LayoutScriptText(font->second,text,1.2f,widescreen,true,
                0,top,clip,4,IM_COL32(220,172,2,255),false,false,true);
            auto shadow=layout;
            for(auto& glyph:shadow.glyphs)glyph.color=IM_COL32(0,0,0,255);
            draw->PushClipRect({2*screenScale.x,2*screenScale.y},
                {467*screenScale.x,274*screenScale.y},true);
            drawScriptTextLayout(draw,assets,"fsfonts:fancytext",shadow,screenScale,{2,2});
            draw->PopClipRect();
            draw->PushClipRect({0,0},{465*screenScale.x,272*screenScale.y},true);
            drawScriptTextLayout(draw,assets,"fsfonts:fancytext",layout,screenScale,{});
            draw->PopClipRect();
            continue;
        }
        const auto utf8=scriptTextUtf8(MissionFormattedText(mission,message.key,message.numbers,message.stringKey));
        const bool result=message.key=="M_PASS"||message.key=="M_PASSN"||message.key=="M_FAIL";
        CTextLayout messageLayout;
        messageLayout.vcsBigMessageRed=(style==0||style==7);
        const char* fontName=style==6?"fancytext":style>=3?"gametext":"bigtext";
        const float height=(style==7?16.0f:result?25.0f:21.0f)*screenScale.y;
        const float top=(style==7?210.0f:style==4?170.0f:style==5?45.0f:110.0f)*screenScale.y;
        const float alpha=std::min(1.0f,float(message.remaining)/300.0f);
        // # A GXT tag can override the starting tint, including ~Y~ on M_PASS.
        const int opacity=int(alpha*255);
        ImU32 color=IM_COL32(237,130,180,opacity);
        switch(style) {
        case 0:
            if(message.key!="M_FAIL"&&message.key!="M_OVER"&&message.key!="RAMP_F")
                color=IM_COL32(255,227,79,opacity);
            break;
        case 2:color=IM_COL32(0,220,135,opacity);break;
        case 3:color=IM_COL32(0,106,164,opacity);break;
        case 4:color=IM_COL32(8,143,59,opacity);break;
        case 5:color=IM_COL32(255,255,255,opacity);break;
        case 6:color=IM_COL32(220,172,2,opacity);break;
        default:break;
        }
        revcsDrawText(draw,assets,ImVec2(displaySize.x*.5f+screenScale.x,top+screenScale.y),
            IM_COL32(0,0,0,int(alpha*255)),utf8.c_str(),height,displaySize.x*.94f,fontName,true,&messageLayout);
        if((message.key=="M_PASS"||message.key=="M_PASSN"))
            VcsDrawUiGlow(ImVec2(displaySize.x*.5f,top),ImVec2(screenScale.x*1.25f,screenScale.y*1.25f),color,
                [&](ImVec2 point,ImU32 tint) {
                    revcsDrawText(draw,assets,point,tint,utf8.c_str(),height,displaySize.x*.94f,fontName,true,&messageLayout);
                });
        revcsDrawText(draw,assets,ImVec2(displaySize.x*.5f,top),color,utf8.c_str(),height,displaySize.x*.94f,fontName,true,&messageLayout);
    }
}

static void drawScriptFrameText(ImDrawList* draw, const CRetailHudAssets* assets,
    const CScriptWorld& mission, ImVec2 displaySize, bool late) {
    if (!draw || !assets || displaySize.x <= 0 || displaySize.y <= 0) {
        return;
    }
    static constexpr const char* fontNames[]={"fancytext","gametext","bigtext","pagertext"};
    const ImVec2 screenScale(displaySize.x / 480.0f, displaySize.y / 272.0f);
    const bool widescreen = displaySize.x / displaySize.y > 1.5f;
    for (const auto& text : mission.scriptFrameText) {
        if(text.font>=std::size(fontNames))continue;
        const auto* fontName=fontNames[text.font];
        const auto font=assets->fonts.find(fontName);
        if(font==assets->fonts.end())continue;
        if (((text.flags & 0x20) != 0) != late) {
            continue;
        }
        // Native 0x321758 draws after the HUD. Its clip is [x,x+wrap], and it
        // preserves authored X rather than correcting the normal right edge.
        const float left = late ? float(text.x) : 0.0f;
        const ImVec4 clip(left, 0, left + text.wrap, 272);
        if (clip.z <= clip.x) {
            continue;
        }
        const int32_t alignment = (text.flags & 2) ? 2 : (text.flags & 64) ? 4 : (text.flags & 1) ? 1 : 0;
        const auto layout = LayoutScriptText(font->second, text.text, text.scaleY, widescreen,
            (text.flags & 16) != 0, text.x, text.y, clip, alignment, scriptColor(text.color), !late);
        draw->PushClipRect(ImVec2(clip.x * screenScale.x, clip.y * screenScale.y),
            ImVec2(clip.z * screenScale.x, clip.w * screenScale.y), true);
        drawScriptTextLayout(draw, assets, fontName, layout, screenScale);
        draw->PopClipRect();
    }
}

ImTextureID RetailSpriteTexture(const CRetailHudAssets* assets,const std::string& name) {
    return scriptHudTexture(assets,name);
}
