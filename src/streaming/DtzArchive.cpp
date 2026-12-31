// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/debug/FrameTrace.h"
#include "DTZArtwork.h"
#include "DtzArchive.h"
#include "DTZNameMatch.h"
#include "src/modelinfo/NativeLayout.h"
#include "VCSVerifiedModelNames.h"
#include "VCSPSPShiftedModelNames.h"
#include "src/modelinfo/ModelInfo.h"
#include "src/animation/AnimManager.h"
#include "src/modelinfo/VehicleModelInfo.h"
#include "src/core/FileMgr.h"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <cmath>
#include <cstddef>
#include <cwctype>
#include <cwchar>
#include <deque>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <initializer_list>
#include <utility>
#include <tuple>
#include <limits>
#include <map>
#include <set>
#include <sstream>

#include <zlib.h>

static uint32_t readU32(const std::vector<uint8_t>& data, size_t offset) {
    if (offset + 4 > data.size()) return 0;
    return uint32_t(data[offset]) | (uint32_t(data[offset + 1]) << 8) | (uint32_t(data[offset + 2]) << 16) | (uint32_t(data[offset + 3]) << 24);
}

static uint32_t nativeImageMagic(const std::string& extension) {
    if (extension == ".mdl") return 0x006D646Cu;
    if (extension == ".xtx") return 0x00746578u;
    if (extension == ".anim") return 0x616E696Du;
    if (extension == ".col2") return 0x636F6C32u;
    return 0u;
}

static bool nativeImageRangeValid(const std::vector<uint8_t>& image, uint64_t offset,
    uint64_t allocation, const std::string& extension, bool exactAllocation = false) {
    const uint32_t magic = nativeImageMagic(extension);
    if (!magic || offset > image.size() || allocation < 32u || allocation > image.size() - offset)
        return false;
    const size_t begin = size_t(offset);
    if (readU32(image, begin) != magic) return false;
    const uint32_t length = readU32(image, begin + 8u);
    const uint32_t relocations = readU32(image, begin + 16u);
    const uint32_t count = readU32(image, begin + 20u);
    if (length < 32u || length > allocation || relocations < 24u || relocations > length ||
        uint64_t(relocations) + uint64_t(count) * 4ull > length) return false;
    return !exactAllocation || ((uint64_t(length) + 2047ull) / 2048ull) * 2048ull == allocation;
}

static uint16_t readU16(const std::vector<uint8_t>& data, size_t offset) {
    if (offset + 2 > data.size()) return 0;
    return uint16_t(data[offset]) | (uint16_t(data[offset + 1]) << 8);
}

static int16_t readI16(const std::vector<uint8_t>& data, size_t offset) {
    return static_cast<int16_t>(readU16(data, offset));
}

static int32_t readI32(const std::vector<uint8_t>& data, size_t offset) {
    return static_cast<int32_t>(readU32(data, offset));
}

static float readFloat32(const std::vector<uint8_t>& data, size_t offset) {
    if (offset + 4 > data.size()) return 0.0f;
    uint32_t raw = readU32(data, offset);
    float value = 0.0f;
    std::memcpy(&value, &raw, sizeof(value));
    return value;
}

static std::string formatFloat32(float value) {
    std::ostringstream ss;
    ss << std::setprecision(9) << value;
    return ss.str();
}

static std::string readFixedAscii(const std::vector<uint8_t>& data, size_t offset, size_t length) {
    std::string text;
    for (size_t i = 0; i < length && offset + i < data.size(); ++i) {
        char c = char(data[offset + i]);
        if (c == '\0') break;
        if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7E) {
            text.push_back('.');
        } else {
            text.push_back(c);
        }
    }
    return text;
}

static std::string hex32(uint32_t value) {
    std::ostringstream ss;
    ss << "0x" << std::uppercase << std::hex << std::setw(8) << std::setfill('0') << value;
    return ss.str();
}

static std::string hexOffset(uint32_t value) {
    std::ostringstream ss;
    ss << "0x" << std::uppercase << std::hex << std::setw(6) << std::setfill('0') << value;
    return ss.str();
}

static bool validStreamingPair(uint32_t start, uint32_t count) {
    if (start == 0xFFFFFFFFu || count == 0xFFFFFFFFu) return false;
    if (count == 0 || count > 0x20000u) return false;
    if (start > 0x400000u) return false;
    return true;
}

static constexpr uint64_t MaxLoadedFileBytes = 2ull * 1024ull * 1024ull * 1024ull;
static constexpr size_t MaxInflatedDtzBytes = 512ull * 1024ull * 1024ull;

static bool readWholeFile(const std::wstring& filePath, std::vector<uint8_t>& bytes, std::string& errorMessage) {
    std::ifstream file(std::filesystem::path(filePath), std::ios::binary);
    if (!file) {
        errorMessage = "Could not open file.";
        return false;
    }

    file.seekg(0, std::ios::end);
    const std::streamoff fileSize = file.tellg();
    if (fileSize < 0) {
        errorMessage = "Could not determine file size.";
        return false;
    }

    const uint64_t size64 = static_cast<uint64_t>(fileSize);
    if (size64 > MaxLoadedFileBytes ||
        size64 > static_cast<uint64_t>(std::numeric_limits<size_t>::max()) ||
        size64 > static_cast<uint64_t>(std::numeric_limits<std::streamsize>::max())) {
        errorMessage = "File is too large to load safely.";
        return false;
    }

    file.seekg(0, std::ios::beg);
    try {
        bytes.assign(static_cast<size_t>(size64), uint8_t(0));
    } catch (const std::bad_alloc&) {
        errorMessage = "Not enough memory to read this file.";
        return false;
    } catch (const std::length_error&) {
        errorMessage = "File size exceeds the supported allocation size.";
        return false;
    }
    if (!bytes.empty()) {
        const std::streamsize readSize = static_cast<std::streamsize>(bytes.size());
        file.read(reinterpret_cast<char*>(bytes.data()), readSize);
        if (file.gcount() != readSize) {
            bytes.clear();
            errorMessage = "Could not read full file.";
            return false;
        }
    }
    return true;
}

static std::wstring asciiWide(const std::string& text) {
    return std::wstring(text.begin(), text.end());
}

static std::wstring lowercaseWide(const std::wstring& text) {
    std::wstring result = text;
    std::transform(result.begin(), result.end(), result.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
    return result;
}

static std::wstring canonicalDtzDirEntryWideName(const std::wstring& displayName) {
    std::wstring lower = lowercaseWide(displayName);
    const wchar_t* knownExtensions[] = {
        L".mdl", L".dff", L".xtx", L".chk", L".tex", L".anim", L".col", L".col2", L".dat", L".ipl", L".ide", L".cut", L".dir", L".bin", L".dtz"
    };

    size_t bestPos = std::wstring::npos;
    size_t bestEnd = std::wstring::npos;
    for (const wchar_t* extension : knownExtensions) {
        size_t pos = lower.find(extension);
        if (pos == std::wstring::npos) continue;
        size_t end = pos + wcslen(extension);
        if (bestPos == std::wstring::npos || pos < bestPos) {
            bestPos = pos;
            bestEnd = end;
        }
    }
    if (bestEnd != std::wstring::npos) return displayName.substr(0, bestEnd);

    size_t noteStart = displayName.find(L" (");
    if (noteStart != std::wstring::npos) return displayName.substr(0, noteStart);
    return displayName;
}

static std::wstring widePathStemLower(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    size_t start = slash == std::wstring::npos ? 0 : slash + 1;
    size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos || dot < start) dot = path.size();
    return lowercaseWide(path.substr(start, dot - start));
}

static std::wstring widePathExtensionLower(const std::wstring& path) {
    size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) return L"";
    return lowercaseWide(path.substr(dot));
}

static std::string readDirName(const std::vector<uint8_t>& bytes, size_t offset, size_t length) {
    std::string name;
    for (size_t i = 0; i < length && offset + i < bytes.size(); ++i) {
        char c = char(bytes[offset + i]);
        if (c == '\0') break;
        if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7E) break;
        name.push_back(c);
    }
    return name;
}

static bool looksLikeDirName(const std::string& name) {
    if (name.empty() || name.size() > 24) return false;
    bool hasDot = false;
    for (char c : name) {
        if (c == '.') hasDot = true;
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
        if (!ok) return false;
    }
    return hasDot;
}

static bool looksLikeRawDtz(const std::vector<uint8_t>& bytes) {
    if (bytes.size() < 4) return false;
    uint32_t magic = readU32(bytes, 0);
    return magic == 0x47544147 || magic == 0x47415447;
}

static bool inflateZlibBytes(const std::vector<uint8_t>& source, std::vector<uint8_t>& unpacked, std::string& errorMessage) {
    if (source.empty()) {
        errorMessage = "Compressed DTZ input is empty.";
        return false;
    }

    z_stream stream = {};
    const int initResult = inflateInit(&stream);
    if (initResult != Z_OK) {
        errorMessage = "zlib inflateInit failed.";
        return false;
    }

    unpacked.clear();
    std::vector<uint8_t> chunk(1024u * 1024u);
    size_t inputOffset = 0;
    int result = Z_OK;
    bool madeProgress = true;

    while (result != Z_STREAM_END) {
        if (stream.avail_in == 0 && inputOffset < source.size()) {
            const size_t remaining = source.size() - inputOffset;
            const size_t feedBytes = std::min<size_t>(remaining, std::numeric_limits<uInt>::max());
            stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(source.data() + inputOffset));
            stream.avail_in = static_cast<uInt>(feedBytes);
            inputOffset += feedBytes;
        }

        stream.next_out = reinterpret_cast<Bytef*>(chunk.data());
        stream.avail_out = static_cast<uInt>(chunk.size());
        const uLong previousTotalIn = stream.total_in;
        const uLong previousTotalOut = stream.total_out;
        result = inflate(&stream, Z_NO_FLUSH);

        if (result != Z_OK && result != Z_STREAM_END) {
            inflateEnd(&stream);
            unpacked.clear();
            errorMessage = "zlib inflate failed before stream end.";
            return false;
        }

        const size_t produced = chunk.size() - static_cast<size_t>(stream.avail_out);
        if (produced != 0) {
            if (unpacked.size() > MaxInflatedDtzBytes - std::min(MaxInflatedDtzBytes, produced)) {
                inflateEnd(&stream);
                unpacked.clear();
                errorMessage = "Inflated GAME.DTZ exceeds the safe 512 MiB limit.";
                return false;
            }
            unpacked.insert(unpacked.end(), chunk.data(), chunk.data() + produced);
        }

        madeProgress = stream.total_in != previousTotalIn || stream.total_out != previousTotalOut;
        if (result != Z_STREAM_END && !madeProgress && stream.avail_in == 0 && inputOffset >= source.size()) {
            inflateEnd(&stream);
            unpacked.clear();
            errorMessage = "Compressed DTZ ended before the zlib stream completed.";
            return false;
        }
    }

    inflateEnd(&stream);
    if (!looksLikeRawDtz(unpacked)) {
        unpacked.clear();
        errorMessage = "Inflated file does not look like a raw GAME.DTZ/GATG block.";
        return false;
    }
    return true;
}

static void addHeaderField(std::vector<CDtzHeaderField>& headers, const char* name, uint32_t offset, const std::vector<uint8_t>& data, const char* note) {
    headers.push_back({name, offset, readU32(data, offset), note ? note : ""});
}

static void addHint(std::vector<CDtzResourceHint>& hints, const std::vector<uint8_t>& data, const char* name, uint32_t offsetField, const char* note) {
    uint32_t value = readU32(data, offsetField);
    if (value != 0 && value < data.size()) hints.push_back({name, value, 0, note});
}

static std::string classifyKnownStreamingRecord(uint32_t, uint32_t) {
    // # Sector numbers can change between releases.
    return "";
}

static std::string describeKnownStreamingRecord(uint32_t start, uint32_t count) {
    std::ostringstream ss;
    ss << "Streaming allocation: sectors [" << start << ", " << (uint64_t(start) + uint64_t(count))
       << "), " << (uint64_t(count) * 2048ull) << " bytes at 2048 bytes/sector.";
    return ss.str();
}

// # GAME.DTZ & GAME.BIN
bool CDtzArchive::loadFromFile(const std::wstring& filePath, std::string& errorMessage, bool loadCompanion) {
    ++contentGeneration;
    detectedGameVariant = eDtzGameVariant::Unknown;
    nativePsp = false;
    records.clear();
    nativeWorldData = {};
    originalUnbackedRanges.clear();
    companionImageMismatch = false;
    companionDirStale = false;
    companionImageStatus.clear();
    path = filePath;
    dirPath.clear();
    imgPath.clear();
    explicitStreamNames.clear();
    dirMap.clear();
    modelDirectoryByStreamingId.clear();
    modelDirectoryByNameHash.clear();
    externalDirMap.clear();
    dirRawData.clear();
    std::vector<uint8_t>().swap(imgRawData);
    std::vector<uint8_t>().swap(unpackedData);

    std::vector<uint8_t> fileBytes;
    if (!readWholeFile(filePath, fileBytes, errorMessage)) return false;

    compressedInput = false;
    if (looksLikeRawDtz(fileBytes)) {
        unpackedData = std::move(fileBytes);
    } else {
        compressedInput = true;
        if (!inflateZlibBytes(fileBytes, unpackedData, errorMessage)) return false;
    }

    if (!parse(errorMessage, false)) return false;

    if (loadCompanion) {
        tryAutoLoadCompanionImg();
        if (imgPath.empty()) {
            errorMessage = nativePsp
                ? "Choose the VCS PSP folder with GAME.DTZ or GAME.BIN and its matching GTA3PSP.IMG."
                : "Choose the VCS PS2 folder with GAME.DTZ or GAME.BIN and its matching gta3PS2.img.";
            return false;
        }
    }

    rebuildDirMatches();

    // A DIR is optional. Only consult one if GAME.DTZ cannot identify every
    // resource; never let it change the IMG allocations or the entry order.
    if (!imgPath.empty()) {
        bool hasUnresolvedNames = false;
        for (const CDtzDirEntry& entry : dirMap) {
            if (entry.name.rfind("model_", 0) == 0 ||
                entry.name.rfind("texture_", 0) == 0 ||
                entry.name.rfind("hash_", 0) == 0) {
                hasUnresolvedNames = true;
                break;
            }
        }
        if (hasUnresolvedNames) {
            std::filesystem::path imageFile(imgPath);
            std::filesystem::path folder = imageFile.parent_path();
            std::vector<std::filesystem::path> candidates;
            std::error_code ec;
            for (const auto& item : std::filesystem::directory_iterator(folder, ec)) {
                if (ec) break;
                if (!item.is_regular_file(ec)) continue;
                std::filesystem::path candidate = item.path();
                std::wstring extension = candidate.extension().wstring();
                std::transform(extension.begin(), extension.end(), extension.begin(),
                    [](wchar_t c) { return wchar_t(std::towlower(c)); });
                if (extension != L".dir") continue;
                candidates.push_back(resolveGameFile(candidate.filename().string(), candidate));
            }
            std::sort(candidates.begin(), candidates.end(), [&](const auto& left, const auto& right) {
                const bool leftMatches = left.stem().wstring() == imageFile.stem().wstring();
                const bool rightMatches = right.stem().wstring() == imageFile.stem().wstring();
                if (leftMatches != rightMatches) return leftMatches;
                return left.filename().wstring() < right.filename().wstring();
            });

            size_t bestMatches = 0;
            std::filesystem::path bestDir;
            for (const auto& candidate : candidates) {
                std::vector<uint8_t> bytes;
                std::string readError;
                if (!readWholeFile(candidate.wstring(), bytes, readError) ||
                    bytes.empty() || bytes.size() % 32u != 0u) continue;
                size_t matching = 0;
                for (size_t offset = 0; offset + 32u <= bytes.size(); offset += 32u) {
                    const uint32_t start = readU32(bytes, offset);
                    const uint32_t count = readU32(bytes, offset + 4u);
                    const std::string name = readDirName(bytes, offset + 8u, 24u);
                    if (!looksLikeDirName(name)) continue;
                    for (const CDtzDirEntry& entry : dirMap) {
                        if (entry.startSector != start || entry.sectorCount != count) continue;
                        std::string extension = std::filesystem::path(name).extension().string();
                        std::transform(extension.begin(), extension.end(), extension.begin(),
                            [](unsigned char c) { return char(std::tolower(c)); });
                        if (extension == entry.detectedExtension ||
                            (extension == ".chk" && entry.detectedExtension == ".xtx")) ++matching;
                        break;
                    }
                }
                if (matching > bestMatches) {
                    bestMatches = matching;
                    bestDir = candidate;
                }
            }
            // Reject incidental or unrelated DIR files. This is a names-only
            // fallback, not a separate streaming map.
            if (!bestDir.empty() && bestMatches >= 8u &&
                bestMatches * 2u >= dirMap.size()) {
                std::string dirError;
                loadCompanionDir(bestDir.wstring(), dirError);
            }
        }
    }
    rememberOriginalUnbackedRanges();
    return true;
}

// # Matching the .DIR to the .IMG
bool CDtzArchive::loadCompanionDir(const std::wstring& filePath, std::string& errorMessage) {
    ++contentGeneration;
    std::vector<uint8_t> bytes;
    const auto effectivePath = std::filesystem::path(filePath);
    if (!readWholeFile(effectivePath.wstring(), bytes, errorMessage)) return false;
    if (bytes.size() < 32 || (bytes.size() % 32) != 0) {
        errorMessage = "DIR file size is not a multiple of 32 bytes.";
        return false;
    }

    std::vector<CDtzDirEntry> parsed;
    parsed.reserve(bytes.size() / 32);
    for (size_t offset = 0, index = 0; offset + 32 <= bytes.size(); offset += 32, ++index) {
        uint32_t start = readU32(bytes, offset + 0);
        uint32_t count = readU32(bytes, offset + 4);
        std::string name = readDirName(bytes, offset + 8, 24);
        if (!looksLikeDirName(name)) continue;
        if (count == 0 || count > 0x20000 || start > 0x400000) continue;
        CDtzDirEntry entry;
        entry.dirIndex = uint32_t(index);
        entry.startSector = start;
        entry.sectorCount = count;
        entry.name = name;
        parsed.push_back(entry);
    }

    if (parsed.empty()) {
        errorMessage = "No valid IMG/DIR entries were found.";
        return false;
    }

    dirPath = effectivePath.wstring();
    dirRawData = bytes;
    externalDirMap = std::move(parsed);
    rebuildDirMatches();
    return true;
}

static bool VcsImageMatches(const std::vector<uint8_t>& game, const std::vector<uint8_t>& img,
    const std::vector<CDtzSectorRecord>& records, bool psp, std::string& error) {
    if (psp) return ValidateVcsPspStreamPair(game, img, error);
    if (game.size() < 0xE0 || records.empty() || img.empty() || img.size() % 2048) return false;

    const uint32_t manager = readU32(game, 0x7C);
    if (uint64_t(manager) + 0xCC > game.size()) return false;
    const uint32_t table = readU32(game, manager + 0xC8);
    const uint32_t textures = readU32(game, manager + 8);
    const uint32_t collisions = readU32(game, manager + 12);
    const uint32_t animations = readU32(game, manager + 16);
    for (const auto& entry : records) {
        const uint32_t index = (entry.recordOffset - table) / 24;
        const char* type = index < textures ? ".mdl" : index < collisions ? ".xtx" :
                           index < animations ? ".col2" : ".anim";
        if (!nativeImageRangeValid(img, uint64_t(entry.startSector) * 2048,
                                  uint64_t(entry.sectorCount) * 2048, type)) {
            error = "The PS2 image does not match the selected game files.";
            return false;
        }
    }
    return true;
}

bool CDtzArchive::loadCompanionImg(const std::wstring& filePath, std::string& errorMessage) {
    ++contentGeneration;
    std::vector<uint8_t> bytes;
    const auto effectivePath = std::filesystem::path(filePath);
    if (!readWholeFile(effectivePath.wstring(), bytes, errorMessage)) return false;
    if (!VcsImageMatches(unpackedData, bytes, records, nativePsp, errorMessage)) {
        if (errorMessage.empty()) errorMessage = "Choose the matching VCS image.";
        return false;
    }

    imgPath = effectivePath.wstring();
    imgRawData = std::move(bytes);
    rebuildDirMatches();
    rememberOriginalUnbackedRanges();
    return true;
}

std::filesystem::path CDtzArchive::resolveGameFile(const std::string& retailName,
    const std::filesystem::path& fallback) const {
    if (!fallback.empty()) return fallback;
    return VcsFindNativeGameFile(std::filesystem::path(path).parent_path(), retailName);
}

void CDtzArchive::tryAutoLoadCompanionImg() {
    if (path.empty()) return;

    std::error_code ec;
    std::filesystem::path dtzPath(path);
    std::filesystem::path folder = dtzPath.parent_path();
    if (folder.empty()) folder = std::filesystem::current_path(ec);
    if (ec || !std::filesystem::exists(folder, ec) || !std::filesystem::is_directory(folder, ec)) return;

    std::vector<std::filesystem::path> candidates;
    auto addCandidate = [&](std::filesystem::path candidate) {
        if (candidate.empty()) return;
        std::error_code candidateEc;
        if (!std::filesystem::exists(candidate, candidateEc) ||
            !std::filesystem::is_regular_file(candidate, candidateEc)) return;
        const std::filesystem::path normalized = candidate.lexically_normal();
        for (const auto& existing : candidates) {
            std::error_code compareEc;
            if (std::filesystem::equivalent(existing, normalized, compareEc) && !compareEc) return;
            if (existing.lexically_normal() == normalized) return;
        }
        candidates.push_back(normalized);
    };

    // # Match the IMG to the sectors in GAME.DTZ.
    const wchar_t* preferredNames[] = {
        L"gta3PS2.img", L"GTA3PS2.IMG", L"gta3ps2.img",
        L"gta3PSP.img", L"GTA3PSP.IMG", L"gta3psp.img",
        L"GTA3PSPHR.IMG", L"gta3psphr.img",
        L"GTA3.IMG", L"gta3.img"
    };
    for (const auto& gameFolder : NativeGameFolders(folder)) {
        std::error_code directoryError;
        std::filesystem::directory_iterator cursor(gameFolder,
            std::filesystem::directory_options::skip_permission_denied, directoryError), end;
        for (; !directoryError && cursor != end; cursor.increment(directoryError)) {
            const auto name = NativePathLower(cursor->path().filename().string());
            if (name == "gta3ps2.img" || name == "gta3psp.img" ||
                name == "gta3psphr.img" || name == "gta3.img")
                addCandidate(cursor->path());
        }
    }
    for (const wchar_t* name : preferredNames) addCandidate(folder / name);
    for (const wchar_t* child : {L"PS2",L"ps2",L"PSP",L"psp",L"MODELS",L"models",L"DATA",L"data"})
        for (const wchar_t* name : preferredNames) addCandidate(folder / child / name);
    std::wstring folderName = folder.filename().wstring();
    std::transform(folderName.begin(), folderName.end(), folderName.begin(),
        [](wchar_t c) { return wchar_t(std::towlower(c)); });
    const bool searchParent = (folderName == L"ps2" || folderName == L"psp" || folderName == L"models" || folderName == L"data") &&
        folder.has_parent_path();
    if (searchParent) {
        for (const wchar_t* name : preferredNames) addCandidate(folder.parent_path() / name);
    }

    std::filesystem::path sameStemImg = dtzPath;
    sameStemImg.replace_extension(L".img");
    addCandidate(sameStemImg);
    sameStemImg = dtzPath;
    sameStemImg.replace_extension(L".IMG");
    addCandidate(sameStemImg);

    for (const auto& searchFolder : {folder, searchParent ? folder.parent_path() : folder}) {
        ec.clear();
        for (const auto& item : std::filesystem::directory_iterator(searchFolder, ec)) {
            if (ec) break;
            if (!item.is_regular_file(ec)) continue;
            std::filesystem::path candidate = item.path();
            std::wstring ext = candidate.extension().wstring();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
            std::wstring stem = candidate.stem().wstring();
            std::transform(stem.begin(), stem.end(), stem.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
            if (ext == L".img" && stem.find(L"gta3") != std::wstring::npos) addCandidate(candidate);
        }
        if (!searchParent) break;
    }

    if (candidates.empty()) return;

    // # Try the original filename beside GAME.DTZ first. Read each image only once.
    const char* originalName = nativePsp ? "gta3psp.img" : "gta3ps2.img";
    auto priority = [&](const std::filesystem::path& candidate) {
        return (NativePathLower(candidate.filename().string()) == originalName ? 2 : 0) +
               (candidate.parent_path().lexically_normal() == folder.lexically_normal() ? 1 : 0);
    };
    std::stable_sort(candidates.begin(), candidates.end(), [&](const auto& left, const auto& right) {
        return priority(left) > priority(right);
    });
    for (const auto& candidate : candidates) {
        std::string error;
        if (!readWholeFile(candidate.wstring(), imgRawData, error)) continue;
        if (VcsImageMatches(unpackedData, imgRawData, records, nativePsp, error)) {
            imgPath = candidate.wstring();
            return;
        }
    }
    imgRawData.clear();
}

void CDtzArchive::rebuildDirMatches(bool) {
    dirMap.clear();
    modelDirectoryByStreamingId.clear();
    modelDirectoryByNameHash.clear();
    companionImageStatus.clear();
    companionImageMismatch = false;
    companionDirStale = false;
    if (detectedGameVariant != eDtzGameVariant::Vcs) return;

    auto lowerAscii = [](std::string text) -> std::string {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return text;
    };

    auto recordIsUsable = [](const CDtzSectorRecord& record) -> bool {
        return validStreamingPair(record.startSector, record.sectorCount);
    };

    auto classifySliceExtension = [&](uint32_t startSector, uint32_t sectorCount) -> std::string {
        if (imgRawData.empty()) return "";
        const uint64_t byteOffset = uint64_t(startSector) * 2048ull;
        const uint64_t byteLength = uint64_t(sectorCount) * 2048ull;
        if (byteOffset > imgRawData.size() || byteLength < 4ull || byteOffset + 4ull > imgRawData.size()) return "";
        const size_t offset = static_cast<size_t>(byteOffset);
        const uint8_t b0 = imgRawData[offset + 0u], b1 = imgRawData[offset + 1u], b2 = imgRawData[offset + 2u], b3 = imgRawData[offset + 3u];
        if (b0 == 'l' && b1 == 'd' && b2 == 'm' && b3 == 0) return ".mdl";
        if (b0 == 'P' && b1 == 'M' && b2 == 'L' && b3 == 'C') return ".mdl";
        if (b0 == 'x' && b1 == 'e' && b2 == 't' && b3 == 0) return ".xtx";
        if (b0 == 'm' && b1 == 'i' && b2 == 'n' && b3 == 'a') return ".anim";
        if (b0 == 'G' && b1 == 'T' && b2 == 'A' && b3 == 'G') return ".dtz";
        if (b0 == 'G' && b1 == 'A' && b2 == 'T' && b3 == 'G') return ".dtz";
        if (b0 == 'C' && b1 == 'O' && b2 == 'L') return ".col";
        if (b0 == '2' && b1 == 'l' && b2 == 'o' && b3 == 'c') return ".col2";
        if (b0 == 'I' && b1 == 'D' && b2 == 'E') return ".ide";
        if (b0 == 'I' && b1 == 'P' && b2 == 'L') return ".ipl";
        const uint32_t chunkType = readU32(imgRawData, offset);
        if (chunkType == 0x10u && byteLength >= 12ull && byteOffset + 12ull <= imgRawData.size()) {
            const uint32_t chunkSize = readU32(imgRawData, offset + 4u);
            const uint64_t totalChunkBytes = 12ull + uint64_t(chunkSize);
            if (chunkSize >= 12u && totalChunkBytes <= byteLength && byteOffset + totalChunkBytes <= imgRawData.size()) return ".dff";
        }
        return ".bin";
    };

    auto populateImageRangeInfo = [&](CDtzDirEntry& entry) {
        entry.byteOffset = uint64_t(entry.startSector) * 2048ull;
        entry.byteLength = uint64_t(entry.sectorCount) * 2048ull;
        entry.detectedExtension = classifySliceExtension(entry.startSector, entry.sectorCount);
        entry.availableBytes = 0;
        entry.fullyBackedByImg = false;
        if (imgRawData.empty() || entry.byteOffset > imgRawData.size()) return;
        const uint64_t remaining = uint64_t(imgRawData.size()) - entry.byteOffset;
        entry.availableBytes = std::min(entry.byteLength, remaining);
        entry.fullyBackedByImg = entry.availableBytes == entry.byteLength;
    };

    auto knownNameExtension = [&](const std::string& name) -> std::string {
        const std::string lower = lowerAscii(name);
        static const char* extensions[] = {".mdl", ".dff", ".xtx", ".chk", ".tex", ".txd", ".anim", ".col", ".col2", ".dat", ".ipl", ".ide", ".cut", ".cam", ".bin", ".dtz"};
        for (const char* extension : extensions) {
            const size_t length = std::strlen(extension);
            if (lower.size() >= length && lower.rfind(extension) == lower.size() - length) return extension;
        }
        return "";
    };

    auto forceNameExtension = [&](const std::string& name, const std::string& extension) -> std::string {
        if (extension.empty() || extension == ".bin") return name;
        const std::string oldExtension = knownNameExtension(name);
        if (oldExtension.empty()) return name + extension;
        return name.substr(0, name.size() - oldExtension.size()) + extension;
    };

    auto makeRecoveredName = [&](size_t recoveredIndex, uint32_t startSector, uint32_t sectorCount, const std::string& extension) -> std::string {
        std::string prefix = "resource_";
        if (extension == ".anim") prefix = "anim_clip_";
        else if (extension == ".xtx" || extension == ".chk" || extension == ".tex" || extension == ".txd") prefix = "texture_";
        else if (extension == ".mdl" || extension == ".dff") prefix = "model_";
        std::ostringstream name;
        name << prefix << std::setw(4) << std::setfill('0') << recoveredIndex
             << "_s" << std::setw(6) << std::setfill('0') << startSector
             << "_c" << std::setw(4) << std::setfill('0') << sectorCount
             << (extension.empty() ? ".bin" : extension);
        return name.str();
    };

    auto parseTwentyEightByteNameRow = [&](size_t offset, std::string& nameOut) -> bool {
        nameOut.clear();
        if (offset > unpackedData.size() || 28u > unpackedData.size() - offset) return false;
        size_t cursor = offset;
        while (cursor < offset + 20u) {
            const uint8_t value = unpackedData[cursor];
            if (value == 0u) break;
            const bool allowed = (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
                                 (value >= '0' && value <= '9') || value == '_';
            if (!allowed) return false;
            nameOut.push_back(char(value));
            ++cursor;
        }
        if (nameOut.size() < 2u || nameOut.size() >= 20u || unpackedData[offset + nameOut.size()] != 0u) return false;
        for (size_t pad = offset + nameOut.size() + 1u; pad < offset + 20u; ++pad) {
            const uint8_t value = unpackedData[pad];
            if (value != 0xAAu && value != 0x00u) return false;
        }
        return true;
    };

    struct InternalNameTable { size_t offset = 0u; std::vector<std::string> names; };
    InternalNameTable nameTable;
    size_t nameTableLength = 0;
    // Seven stride sequences cover every four-byte-aligned candidate. Keep
    // each unique run once instead of reparsing all of its suffixes.
    for (size_t alignment = 0; alignment < 28u; alignment += 4u) {
        std::deque<std::pair<std::string, size_t>> candidate;
        std::map<std::string, size_t> uniqueNames;
        for (size_t offset = alignment; offset <= unpackedData.size() &&
            28u <= unpackedData.size() - offset; offset += 28u) {
            std::string name;
            if (!parseTwentyEightByteNameRow(offset, name)) {
                candidate.clear();
                uniqueNames.clear();
                continue;
            }
            name = lowerAscii(std::move(name));
            const auto duplicate = uniqueNames.find(name);
            if (duplicate != uniqueNames.end()) {
                const size_t previousOffset = duplicate->second;
                while (!candidate.empty() && candidate.front().second <= previousOffset) {
                    uniqueNames.erase(candidate.front().first);
                    candidate.pop_front();
                }
            }
            if (candidate.size() == 4096u) {
                uniqueNames.erase(candidate.front().first);
                candidate.pop_front();
            }
            uniqueNames.emplace(name, offset);
            candidate.emplace_back(std::move(name), offset);
            if (candidate.size() >= 8u && (candidate.size() > nameTableLength ||
                (candidate.size() == nameTableLength && candidate.front().second < nameTable.offset))) {
                nameTable.offset = candidate.front().second;
                nameTableLength = candidate.size();
            }
        }
    }
    nameTable.names.reserve(nameTableLength);
    for (size_t row = 0; row < nameTableLength; ++row) {
        std::string name;
        parseTwentyEightByteNameRow(nameTable.offset + row * 28u, name);
        nameTable.names.push_back(std::move(name));
    }

    auto nameHash = [](const std::string& name) -> uint32_t {
        std::string upper = name;
        std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return char(std::toupper(c)); });
        uLong crc = crc32(0L, Z_NULL, 0);
        crc = crc32(crc, reinterpret_cast<const Bytef*>(upper.data()), static_cast<uInt>(upper.size()));
        return uint32_t(crc) ^ 0xFFFFFFFFu;
    };

    const uint32_t ideCount = readU32(unpackedData, 0x38);
    const uint32_t modelInfoTable = readU32(unpackedData, 0x3C);
    const uint32_t manager = readU32(unpackedData, 0x7C);
    const uint32_t texOffset = readU32(unpackedData, manager + 8);
    const uint32_t colOffset = readU32(unpackedData, manager + 12);
    const uint32_t anmOffset = readU32(unpackedData, manager + 16);
    const uint32_t numStreamInfos = readU32(unpackedData, manager + 20);
    const uint32_t streamTable = readU32(unpackedData, manager + (nativePsp ? 0x98 : 0xC8));
    const uint32_t stride = nativePsp ? 20 : 24;
    const uint32_t startField = stride - 8;

    // Some VCS PS2 DIR files retain M16's old five-sector allocation after
    // the matching DTZ/IMG have reduced it to three sectors. Verify every
    // directory record against its corrected physical wrapper before using
    // any adjusted range. The original DIR remains untouched.
    std::map<std::pair<uint32_t,uint32_t>,std::string> correctedDirNames;
    std::set<std::pair<uint32_t,uint32_t>> ambiguousDirRanges;
    if (detectedGameVariant == eDtzGameVariant::Vcs && !nativePsp && !imgRawData.empty()) {
        if (!dirRawData.empty() && dirRawData.size() != externalDirMap.size() * 32u)
            companionDirStale = true;
        std::vector<std::pair<uint64_t,uint64_t>> ranges;
        for (const auto& external : externalDirMap) {
            const std::string extension = knownNameExtension(external.name);
            if (!nativeImageMagic(extension)) continue;
            const uint64_t start = uint64_t(external.startSector) * 2048u;
            const uint64_t end = start + uint64_t(external.sectorCount) * 2048u;
            ranges.emplace_back(start, end);
            if (!nativeImageRangeValid(imgRawData, start, end - start, extension)) {
                companionDirStale = true;
            }
        }
        std::sort(ranges.begin(), ranges.end());
        for (size_t i = 1; i < ranges.size(); ++i)
            if (ranges[i].first < ranges[i-1].second) companionDirStale = true;
    }
    bool companionDirCorrectionVerified = false;
    if (detectedGameVariant == eDtzGameVariant::Vcs && !nativePsp &&
        !imgRawData.empty() && externalDirMap.size() >= 64 &&
        dirRawData.size() == externalDirMap.size() * 32u && ideCount > 352 && texOffset > 352 &&
        uint64_t(modelInfoTable) + 353ull * 4 <= unpackedData.size()) {
        const uint32_t info = readU32(unpackedData, size_t(modelInfoTable) + 352u * 4u);
        const size_t row = streamTable + 352u * 24u;
        const uint32_t nativeStart = readU32(unpackedData, row + 16u);
        const uint32_t nativeCount = readU32(unpackedData, row + 20u);
        size_t anchor = SIZE_MAX;
        bool valid = info >= 32u && uint64_t(info) + 12 <= unpackedData.size() &&
            readU32(unpackedData, size_t(info) + 8u) == nameHash("M16") && nativeCount > 0;
        for (size_t i = 0; valid && i < externalDirMap.size(); ++i) {
            if (lowerAscii(externalDirMap[i].name) != "m16.mdl") continue;
            if (anchor != SIZE_MAX) { valid = false; break; }
            anchor = i;
        }
        valid = valid && anchor != SIZE_MAX && externalDirMap[anchor].startSector == nativeStart &&
            externalDirMap[anchor].sectorCount == nativeCount + 2u;
        std::map<std::pair<uint32_t,uint32_t>,std::string> candidateNames;
        std::set<std::pair<uint32_t,uint32_t>> conflicts;
        uint64_t previousEnd = 0;
        for (size_t i = 0; valid && i < externalDirMap.size(); ++i) {
            const auto& external = externalDirMap[i];
            if (external.dirIndex != i) { valid = false; break; }
            uint32_t start = external.startSector;
            uint32_t count = external.sectorCount;
            if (i == anchor) count = nativeCount;
            else if (i > anchor) {
                if (start < 2u) { valid = false; break; }
                start -= 2u;
            }
            const std::string extension = knownNameExtension(external.name);
            if (uint64_t(start) != previousEnd || !nativeImageRangeValid(imgRawData,
                uint64_t(start) * 2048u, uint64_t(count) * 2048u, extension, true)) {
                valid = false;
                break;
            }
            previousEnd = uint64_t(start) + count;
            const auto key = std::make_pair(start, count);
            const auto added = candidateNames.emplace(key, external.name);
            if (!added.second && lowerAscii(added.first->second) != lowerAscii(external.name))
                conflicts.insert(key);
        }
        if (valid && previousEnd * 2048u == imgRawData.size()) {
            companionDirStale = true;
            companionDirCorrectionVerified = true;
            correctedDirNames = std::move(candidateNames);
            ambiguousDirRanges = std::move(conflicts);
        }
    }

    auto readCcPaddedAnimName = [&](size_t offset, size_t length, std::string& nameOut) -> bool {
        nameOut.clear();
        if (offset > unpackedData.size() || length > unpackedData.size() - offset) return false;
        for (size_t index = 0; index < length; ++index) {
            const uint8_t value = unpackedData[offset + index];
            if (value == 0u || value == 0xCCu) break;
            const bool allowed = (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
                                 (value >= '0' && value <= '9') || value == '_';
            if (!allowed) return false;
            nameOut.push_back(char(value));
        }
        return nameOut.size() >= 2u && nameOut.size() < length;
    };
    auto canonicalAnimName = [](std::string name) -> std::string {
        if (name.find('_') != std::string::npos && !name.empty() && std::isupper(static_cast<unsigned char>(name[0])) && name.size() <= 7u)
            name.erase(std::remove(name.begin(), name.end(), '_'), name.end());
        return name;
    };
    struct AnimName { std::string name; uint32_t offset = 0xFFFFFFFFu; };
    std::vector<AnimName> animNames;
    if (unpackedData.size() > 0x84u) {
        const uint32_t blockOffset = readU32(unpackedData, 0x80u);
        if (blockOffset != 0u && blockOffset < unpackedData.size()) {
            for (size_t row = 0; row < 512u; ++row) {
                const uint64_t rowOffset64 = uint64_t(blockOffset) + uint64_t(row) * 52ull;
                if (rowOffset64 + 52ull > unpackedData.size()) break;
                std::string archiveName, hierarchyName;
                const size_t rowOffset = static_cast<size_t>(rowOffset64);
                if (!readCcPaddedAnimName(rowOffset, 24u, archiveName) || !readCcPaddedAnimName(rowOffset + 24u, 24u, hierarchyName)) break;
                animNames.push_back({canonicalAnimName(archiveName), uint32_t(rowOffset)});
            }
        }
    }

    std::map<std::pair<uint32_t, uint32_t>, std::vector<size_t>> recordIndicesByPair;
    for (size_t recordIndex = 0; recordIndex < records.size(); ++recordIndex) {
        const CDtzSectorRecord& record = records[recordIndex];
        if (recordIsUsable(record)) {
            recordIndicesByPair[{record.startSector, record.sectorCount}].push_back(recordIndex);
        }
    }
    std::map<std::pair<uint32_t, uint32_t>, size_t> entryIndexByPair;
    auto attachMatchingRecords = [&](CDtzDirEntry& entry) {
        const auto matching = recordIndicesByPair.find({entry.startSector, entry.sectorCount});
        if (matching != recordIndicesByPair.end()) {
            entry.matchingRecordIndices.insert(entry.matchingRecordIndices.end(),
                matching->second.begin(), matching->second.end());
        }
    };

    {
        for (uint32_t streamIndex = 0; streamIndex < numStreamInfos; ++streamIndex) {
            const size_t rowOffset = streamTable + size_t(streamIndex) * stride;
            if (rowOffset + stride > unpackedData.size()) break;
            const uint32_t start = readU32(unpackedData, rowOffset + startField);
            const uint32_t count = readU32(unpackedData, rowOffset + startField + 4u);
            if (!validStreamingPair(start, count)) continue;
            const std::pair<uint32_t, uint32_t> key{start, count};
            if (entryIndexByPair.count(key)) continue;

            CDtzDirEntry entry;
            entry.streamingIndex = streamIndex;
            entry.startSector = start;
            entry.sectorCount = count;
            entry.matchedDtzSectorCount = count;
            entry.startStorageOffset = uint32_t(rowOffset + startField);
            entry.countStorageOffset = uint32_t(rowOffset + startField + 4u);
            entry.expectedExtension = streamIndex < texOffset ? ".mdl" :
                streamIndex < colOffset ? ".xtx" : streamIndex < anmOffset ? ".col2" : ".anim";
            populateImageRangeInfo(entry);
            attachMatchingRecords(entry);

            std::string baseName;
            auto explicitName = explicitStreamNames.find(streamIndex);
            if (explicitName != explicitStreamNames.end()) {
                baseName = explicitName->second;
            } else if (streamIndex < texOffset) {
                if (streamIndex < ideCount && modelInfoTable != 0u && uint64_t(modelInfoTable) + uint64_t(streamIndex + 1u) * 4ull <= unpackedData.size()) {
                    const uint32_t modelInfo = readU32(unpackedData, modelInfoTable + streamIndex * 4u);
                    if (modelInfo != 0u && uint64_t(modelInfo) + 12ull <= unpackedData.size()) {
                        const uint32_t hash = readU32(unpackedData, modelInfo + 8u);
                        const char* verified = VcsVerifiedModelName(streamIndex, hash, nativePsp);
                        if (verified) baseName = verified;
                        if (baseName.empty() && nativePsp && detectedGameVariant == eDtzGameVariant::Vcs) {
                            const char* shiftedName = VcsPspShiftedModelName(streamIndex, hash);
                            if (shiftedName) baseName = shiftedName;
                        }
                        if (baseName.empty() && detectedGameVariant == eDtzGameVariant::Vcs &&
                            !nativePsp && entry.fullyBackedByImg && entry.detectedExtension == ".mdl" &&
                            nativeImageRangeValid(imgRawData, entry.byteOffset, entry.byteLength, ".mdl")) {
                            std::string candidate;
                            bool ambiguous = false;
                            for (const auto& external : externalDirMap) {
                                if (external.startSector != start || external.sectorCount != count ||
                                    knownNameExtension(external.name) != ".mdl") continue;
                                const std::string stem = std::filesystem::path(external.name).stem().string();
                                if (stem.empty() || nameHash(stem) != hash) continue;
                                if (!candidate.empty() && lowerAscii(candidate) != lowerAscii(stem)) {
                                    ambiguous = true;
                                    break;
                                }
                                candidate = stem;
                            }
                            if (!ambiguous) baseName = candidate;
                        }
                        if (baseName.empty()) {
                            std::ostringstream unknown; unknown << "hash_" << std::uppercase << std::hex << std::setw(8) << std::setfill('0') << hash;
                            baseName = unknown.str();
                        }
                        entry.nameStorageOffset = modelInfo + 8u;
                        entry.nameStorageLength = 4u;
                        entry.nameStoredAsHash = true;
                    }
                }
            } else if (streamIndex >= texOffset && streamIndex < colOffset) {
                const uint32_t slot = streamIndex - texOffset;
                if (slot < nameTable.names.size()) {
                    baseName = nameTable.names[slot];
                    const uint64_t nameOffset64 = uint64_t(nameTable.offset) + uint64_t(slot) * 28ull;
                    if (nameOffset64 + 20ull <= unpackedData.size()) {
                        entry.nameStorageOffset = uint32_t(nameOffset64);
                        entry.nameStorageLength = 20u;
                    }
                }
            } else if (streamIndex >= anmOffset) {
                const uint32_t slot = streamIndex - anmOffset;
                if (slot < animNames.size()) {
                    baseName = animNames[slot].name;
                    entry.nameStorageOffset = animNames[slot].offset;
                    entry.nameStorageLength = 24u;
                }
            }

            const auto corrected = correctedDirNames.find(key);
            const bool unresolved = baseName.empty() || baseName.rfind("hash_", 0) == 0 ||
                baseName.rfind("model_", 0) == 0 || baseName.rfind("texture_", 0) == 0;
            if (unresolved && corrected != correctedDirNames.end() && !ambiguousDirRanges.count(key) &&
                knownNameExtension(corrected->second) == entry.expectedExtension) {
                const std::string stem = std::filesystem::path(corrected->second).stem().string();
                bool validName = !stem.empty();
                if (streamIndex < texOffset) {
                    const uint32_t info = streamIndex < ideCount &&
                        uint64_t(modelInfoTable) + uint64_t(streamIndex + 1u) * 4ull <= unpackedData.size() ?
                        readU32(unpackedData, size_t(modelInfoTable) + size_t(streamIndex) * 4u) : 0;
                    validName = validName && info >= 32u && uint64_t(info) + 12 <= unpackedData.size() &&
                        nameHash(stem) == readU32(unpackedData, size_t(info) + 8u);
                }
                if (validName) baseName = stem;
            }

            // When the real CStreaming table is present, its indices and GAME.DTZ name tables
            // are authoritative.  Do not let a separately loaded beta/backup DIR relabel or
            // duplicate retail entries.
            if (baseName.empty()) entry.name = makeRecoveredName(dirMap.size(), start, count, entry.expectedExtension);
            else entry.name = forceNameExtension(baseName, entry.expectedExtension);
            entryIndexByPair[key] = dirMap.size();
            dirMap.push_back(std::move(entry));
        }
    }

    // Retail GAME.DTZ also stores a compact internal name directory immediately after
    // CStreamingInfo_ms_aInfoForModel[].  These rows are 32 bytes:
    //   u32 startSector, u32 sectorCount, char baseName[], '\0', char extension[], '\0'.
    // They cover resources such as special/cutscene MDLs that are not live CStreaming rows.
    // They are part of GAME.DTZ itself and must move whenever IMG sectors are inserted/removed.
    {
        const uint64_t namedDirectoryBase64 = uint64_t(streamTable) + uint64_t(numStreamInfos) * stride;
        if (namedDirectoryBase64 <= unpackedData.size()) {
            const size_t namedDirectoryBase = size_t(namedDirectoryBase64);
            auto readSplitToken = [&](size_t begin, size_t end, std::string& token, size_t& next) -> bool {
                token.clear();
                next = begin;
                if (begin >= end || end > unpackedData.size()) return false;
                while (next < end) {
                    const uint8_t value = unpackedData[next++];
                    if (value == 0u) return !token.empty();
                    const bool allowed = (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
                                         (value >= '0' && value <= '9') || value == '_';
                    if (!allowed) return false;
                    token.push_back(char(value));
                }
                return false;
            };

            for (size_t row = 0; row < 4096u; ++row) {
                const uint64_t rowOffset64 = uint64_t(namedDirectoryBase) + uint64_t(row) * 32ull;
                if (rowOffset64 + 32ull > unpackedData.size()) break;
                const size_t rowOffset = size_t(rowOffset64);
                const uint32_t start = readU32(unpackedData, rowOffset + 0u);
                const uint32_t count = readU32(unpackedData, rowOffset + 4u);
                if (!validStreamingPair(start, count)) break;

                std::string baseName, extensionToken;
                size_t next = rowOffset + 8u;
                if (!readSplitToken(rowOffset + 8u, rowOffset + 32u, baseName, next)) break;
                if (!readSplitToken(next, rowOffset + 32u, extensionToken, next)) break;
                if (baseName.size() > 19u || extensionToken.size() > 7u) break;

                std::string extension = "." + lowerAscii(extensionToken);
                const std::pair<uint32_t, uint32_t> key{start, count};
                auto existing = entryIndexByPair.find(key);
                if (existing != entryIndexByPair.end()) {
                    CDtzDirEntry& entry = dirMap[existing->second];
                    if (entry.expectedExtension.empty()) entry.expectedExtension = extension;
                    if (entry.nameStorageOffset == 0xFFFFFFFFu) {
                        entry.nameStorageOffset = uint32_t(rowOffset + 8u);
                        entry.nameStorageLength = 24u;
                        entry.nameStoredAsSplitExtension = true;
                    }
                    continue;
                }

                CDtzDirEntry entry;
                entry.startSector = start;
                entry.sectorCount = count;
                entry.matchedDtzSectorCount = count;
                entry.startStorageOffset = uint32_t(rowOffset + 0u);
                entry.countStorageOffset = uint32_t(rowOffset + 4u);
                entry.nameStorageOffset = uint32_t(rowOffset + 8u);
                entry.nameStorageLength = 24u;
                entry.nameStoredAsSplitExtension = true;
                entry.expectedExtension = extension;
                populateImageRangeInfo(entry);
                if (entry.detectedExtension.empty() || entry.detectedExtension == ".bin") entry.detectedExtension = extension;
                entry.name = baseName + extension;
                entryIndexByPair[key] = dirMap.size();
                dirMap.push_back(std::move(entry));
            }
        }
    }

    std::sort(dirMap.begin(), dirMap.end(), [](const CDtzDirEntry& left, const CDtzDirEntry& right) {
        if (left.startSector != right.startSector) return left.startSector < right.startSector;
        if (left.sectorCount != right.sectorCount) return left.sectorCount < right.sectorCount;
        return left.name < right.name;
    });
    validateCompanionImageRanges();
    if (companionDirStale && companionImageStatus.empty() && companionDirCorrectionVerified)
        companionImageStatus = "Companion DIR uses an older M16 allocation: later entries are two sectors ahead. "
            "All adjusted directory ranges were verified for viewing only; the original files are unchanged. "
            "Repair or replace the DIR before rebuilding.";
    else if (companionDirStale && companionImageStatus.empty())
        companionImageStatus = "Companion DIR allocations do not match the loaded IMG. "
            "No complete directory correction was verified. Repair or replace the DIR before rebuilding.";
    for (size_t index = 0; index < dirMap.size(); ++index) {
        auto& entry = dirMap[index];
        entry.dirIndex = static_cast<uint32_t>(index);
        for (size_t recordIndex : entry.matchingRecordIndices)
            if (recordIndex < records.size()) records[recordIndex].resourceName = entry.name;

        if (entry.detectedExtension != ".mdl" && entry.detectedExtension != ".dff") continue;
        modelDirectoryByStreamingId.emplace(entry.streamingIndex, index);
        const uint32_t hash = nameHash(std::filesystem::path(entry.name).stem().string());
        auto inserted = modelDirectoryByNameHash.emplace(hash, index);
        if (!inserted.second) {
            size_t& previous = inserted.first->second;
            if (previous == SIZE_MAX) continue;
            const auto& other = dirMap[previous];
            previous = other.startSector == entry.startSector && other.sectorCount == entry.sectorCount
                ? index : SIZE_MAX;
        }
    }
    rebuildNativeWorld();
}

void CDtzArchive::validateCompanionImageRanges() {
    if (imgRawData.empty()) return;
    if (nativePsp) return;
    size_t firstMismatch = dirMap.size();
    for (size_t index = 0; index < dirMap.size(); ++index) {
        const auto& entry = dirMap[index];
        if (!nativeImageMagic(entry.expectedExtension)) continue;
        if (!nativeImageRangeValid(imgRawData, entry.byteOffset, entry.byteLength, entry.expectedExtension)) {
            firstMismatch = index;
            break;
        }
    }
    if (firstMismatch == dirMap.size()) return;
    companionImageMismatch = true;
    const auto& first = dirMap[firstMismatch];
    std::ostringstream failure;
    failure << "Companion IMG allocation mismatch: '" << first.name << "' at DTZ sector "
        << first.startSector << " does not contain a valid native " << first.expectedExtension
        << " resource. No unique complete suffix alignment was verified.";
    companionImageStatus = failure.str();
    // A coincidental same-type header inside a damaged suffix is not evidence
    // that one individual row still names the correct resource.
    for (size_t index = firstMismatch; index < dirMap.size(); ++index)
        dirMap[index].imageRangeMismatch = true;

    size_t modelCount = 0, textureCount = 0, animationCount = 0;
    for (size_t index = firstMismatch; index < dirMap.size(); ++index) {
        const auto& type = dirMap[index].expectedExtension;
        if (!nativeImageMagic(type)) return;
        modelCount += type == ".mdl";
        textureCount += type == ".xtx";
        animationCount += type == ".anim";
    }
    // Recovery is a whole-directory relationship, never a nearby-magic guess
    // for one asset. Require independent clumps, textures and animation banks.
    if (modelCount < 2u || textureCount < 2u || animationCount < 2u ||
        dirMap.size() - firstMismatch < 12u) return;

    std::vector<int64_t> candidates;
    for (uint64_t sector = 0; sector < imgRawData.size() / 2048ull; ++sector) {
        if (!nativeImageRangeValid(imgRawData, sector * 2048ull, first.byteLength,
            first.expectedExtension, true)) continue;
        const int64_t delta = int64_t(sector) - int64_t(first.startSector);
        bool valid = true;
        for (size_t index = firstMismatch; valid && index < dirMap.size(); ++index) {
            const auto& entry = dirMap[index];
            const int64_t shifted = int64_t(entry.startSector) + delta;
            valid = shifted >= 0 && nativeImageRangeValid(imgRawData, uint64_t(shifted) * 2048ull,
                entry.byteLength, entry.expectedExtension, true);
        }
        const uint64_t boundary = sector * 2048ull;
        for (size_t index = 0; valid && index < firstMismatch; ++index) {
            const auto& entry = dirMap[index];
            if (entry.byteOffset + entry.byteLength <= boundary) continue;
            // A resized preceding resource can leave a stale allocation count.
            // Only its unused sector padding may overlap the recovered suffix.
            valid = nativeImageMagic(entry.expectedExtension) && entry.byteOffset < boundary &&
                nativeImageRangeValid(imgRawData, entry.byteOffset, boundary - entry.byteOffset,
                    entry.expectedExtension);
        }
        if (valid) candidates.push_back(delta);
        if (candidates.size() > 1u) return;
    }
    if (candidates.size() != 1u) return;

    const int64_t delta = candidates.front();
    const uint64_t boundary = uint64_t(int64_t(first.startSector) + delta) * 2048ull;
    for (size_t index = 0; index < dirMap.size(); ++index) {
        auto& entry = dirMap[index];
        if (index >= firstMismatch) {
            entry.byteOffset = uint64_t(int64_t(entry.startSector) + delta) * 2048ull;
            entry.detectedExtension = entry.expectedExtension;
            entry.imageRangeMismatch = false;
        } else if (entry.byteOffset + entry.byteLength > boundary) {
            entry.byteLength = boundary - entry.byteOffset;
        }
        entry.availableBytes = entry.byteLength;
        entry.fullyBackedByImg = true;
    }
    std::ostringstream recovered;
    recovered << "Companion IMG allocation mismatch recovered for reading: "
        << (dirMap.size() - firstMismatch) << " native resources from '" << first.name
        << "' (DTZ sector " << first.startSector << ") use the unique " << std::showpos << delta
        << std::noshowpos << " sector alignment, verified across " << modelCount << " models, "
        << textureCount << " textures and " << animationCount << " animation banks. "
        << "Original DTZ and IMG bytes are unchanged.";
    companionImageStatus = recovered.str();
}

bool CDtzArchive::parse(std::string& errorMessage, bool rebuildDirectory) {
    headers.clear();
    records.clear();
    hints.clear();

    if (!looksLikeRawDtz(unpackedData)) {
        errorMessage = "Raw data does not begin with GTAG/GATG.";
        return false;
    }
    if (unpackedData.size() < 0xE0) {
        errorMessage = "DTZ header is too small.";
        return false;
    }

    rebuildSectorRecords();
    if (detectedGameVariant != eDtzGameVariant::Vcs) {
        errorMessage = "Select the PSP or PS2 game files for Vice City Stories.";
        return false;
    }
    const auto artwork = DtzArtworkHeaders(*this);
    addHeaderField(headers, "FourCC", 0x00, unpackedData, "GTAG/GATG raw DTZ signature after zlib inflate.");
    addHeaderField(headers, "VersionOrUnknown", 0x04, unpackedData, "Usually 1 for VCS DTZ.");
    addHeaderField(headers, "UnpackedDtzSize", 0x08, unpackedData, "Full raw DTZ size.");
    addHeaderField(headers, "DataSizeBeforeRelocationTables", 0x0C, unpackedData, "Data size before relocation/global tables.");
    addHeaderField(headers, "RelocationTable", 0x10, unpackedData, "Pointer relocation table offset.");
    addHeaderField(headers, "RelocationOffsetCount", 0x14, unpackedData, "Count of relocation offsets.");
    addHeaderField(headers, "VmtHashOffsetTable", 0x18, unpackedData, "Jenkins hash/VMT replacement table pointer.");
    addHeaderField(headers, "VmtHashCounts", 0x1C, unpackedData, "Two u16 counts packed in one dword.");
    addHeaderField(headers, "gpThePaths", 0x20, unpackedData, "Path data pointer.");
    addHeaderField(headers, "BuildingPoolIPL", 0x24, unpackedData, "Static building IPL-like data.");
    addHeaderField(headers, "TreadableIPL", 0x28, unpackedData, "Road/treadable IPL-like data.");
    addHeaderField(headers, "DummyIPL", 0x2C, unpackedData, "Dynamic dummy IPL-like data.");
    addHeaderField(headers, "EntryInfoNodes", 0x30, unpackedData, "Streaming dynamic object entry-info nodes.");
    addHeaderField(headers, "PtrNodes", 0x34, unpackedData, "Streaming map PtrNodes.");
    addHeaderField(headers, "IdeCount", 0x38, unpackedData, "Number of binary IDE pointers/records.");
    addHeaderField(headers, "IdePointerTable", 0x3C, unpackedData, "Table of offsets to binary IDE strings.");
    addHeaderField(headers, "VehicleClassTable", 0x40, unpackedData, "Vehicle class/model id table.");
    addHeaderField(headers, "VehicleClassItemCount", 0x44, unpackedData, "Count per vehicle class table row.");
    addHeaderField(headers, "ZoneData", 0x48, unpackedData, "info.zon/navig.zon-like data.");
    addHeaderField(headers, "CWorld_ms_aSectors", 0x4C, unpackedData, "Game world sector data.");
    addHeaderField(headers, "CWorld_ms_bigBuildingsList", 0x50, unpackedData, "Big building PtrNode list.");
    addHeaderField(headers, "TwoDfxCount", 0x54, unpackedData, "2dfx record count.");
    addHeaderField(headers, "TwoDfxTable", 0x58, unpackedData, "2dfx table, 64-byte rows.");
    addHeaderField(headers, "HardcodedModelIndexArray", 0x5C, unpackedData, "Hardcoded model indices.");
    addHeaderField(headers, "TexList", 0x60, unpackedData, "Texture archive loader block / TexList.");
    addHeaderField(headers, "UnknownZero_0x64", 0x64, unpackedData, "Usually zero.");
    addHeaderField(headers, "Col2LoaderBlock", 0x68, unpackedData, "COL2 loader block.");
    addHeaderField(headers, "UnknownZero_0x6C", 0x6C, unpackedData, "Usually zero.");
    addHeaderField(headers, "DummyCollision", 0x70, unpackedData, "Dummy collision.");
    addHeaderField(headers, "ObjectDat", 0x74, unpackedData, "object.dat analogue, documented as 32-byte rows.");
    addHeaderField(headers, "CarcolsPalette", 0x78, unpackedData, "RGBA palette used by carcols.dat.");
    addHeaderField(headers, "CStreamingInfo_ms_aInfoForModel", 0x7C, unpackedData, "GTA3PS*.DIR analogue; important for gta3PS2.img sector metadata.");
    addHeaderField(headers, "AnimLoaderBlock", 0x80, unpackedData, "ANIM/IFP loader block.");
    addHeaderField(headers, "fistfite.dat", 0x84, unpackedData, "fistfite.dat analogue.");
    addHeaderField(headers, "PedAnimInfo", 0x88, unpackedData, "PedAnimInfo table.");
    addHeaderField(headers, "ped.dat", 0x8C, unpackedData, "ped.dat analogue.");
    addHeaderField(headers, "pedstats.dat", 0x90, unpackedData, "pedstats.dat analogue.");
    addHeaderField(headers, "CullIplCountOrOffset", 0x94, unpackedData, "Documented cull.ipl count/related field; layout differs between supported builds.");
    addHeaderField(headers, "CullIpl", 0x98, unpackedData, "cull.ipl analogue, documented as 16-byte rows.");
    addHeaderField(headers, "OcclusionUnused_0x9C", 0x9C, unpackedData, "Unused occlusion field, often zero.");
    addHeaderField(headers, "OcclusionUnused_0xA0", 0xA0, unpackedData, "Unused occlusion field, often zero.");
    addHeaderField(headers, "waterpro.dat", 0xA4, unpackedData, "waterpro.dat analogue.");
    addHeaderField(headers, "HANDLING.CFG", 0xA8, unpackedData, "handling data analogue.");
    addHeaderField(headers, "surface.dat", 0xAC, unpackedData, "surface.dat analogue.");
    addHeaderField(headers, "timecyc.dat", 0xB0, unpackedData, "timecyc.dat analogue.");
    addHeaderField(headers, "pedgrp.dat", 0xB4, unpackedData, "pedgrp.dat analogue.");
    addHeaderField(headers, "particle.cfg", 0xB8, unpackedData, "particle.cfg analogue.");
    addHeaderField(headers, "weapon.dat", 0xBC, unpackedData, "weapon.dat analogue.");
    addHeaderField(headers, "EmbeddedMdlClumpPointerTable", 0xC0, unpackedData, "Table of offsets to DTZ-embedded MDL clumps.");
    addHeaderField(headers, "CUTS.DIR", 0xC4, unpackedData, "CUTS.DIR analogue.");
    addHeaderField(headers, "ferry.dat", 0xC8, unpackedData, "ferry.dat analogue.");
    addHeaderField(headers, "tracks.dat/tracks2.dat", 0xCC, unpackedData, "tracks.dat and tracks2.dat analogue.");
    addHeaderField(headers, "flight.dat", 0xD0, unpackedData, "flight.dat analogue.");
    addHeaderField(headers, "menu.chk", artwork.menu, unpackedData, "Offset of the compressed menu texture dictionary.");
    addHeaderField(headers, "fonts.chk real size", artwork.fontSize, unpackedData, "Uncompressed font dictionary size in bytes.");
    addHeaderField(headers, "fonts.chk", artwork.fonts, unpackedData, "Offset of the compressed font texture dictionary.");

    addHint(hints, unpackedData, "TexList / CHK loader block", 0x60, "DTZ header field 0x60");
    addHint(hints, unpackedData, "COL2 loader block", 0x68, "DTZ header field 0x68");
    addHint(hints, unpackedData, "CStreamingInfo ms_aInfoForModel[]", 0x7C, "Main GTA3PS2.IMG mapping analogue");
    addHint(hints, unpackedData, "ANIM loader block", 0x80, "DTZ header field 0x80");
    addHint(hints, unpackedData, "Embedded MDL clump pointer table", 0xC0, "DTZ-embedded MDL table");
    addHint(hints, unpackedData, "CUTS.DIR analogue", 0xC4, "DTZ header field 0xC4");
    addHint(hints, unpackedData, "menu.chk compressed", artwork.menu, "Compressed CHK texture archive where present");
    addHint(hints, unpackedData, "fonts.chk compressed", artwork.fonts, "Compressed CHK texture archive where present");

    if(detectedGameVariant==eDtzGameVariant::Vcs) {
        const std::map<uint32_t,std::string> names={{0x78,"VCS reserved"},{0x88,"ped.dat"},{0x8C,"pedstats.dat"},
            {0x90,"pedcols.dat + carcols.dat RGB palette"},{0x94,"VCS reserved"},{0x98,"CullIplCount"},{0x9C,"CullIpl"},
            {0xA0,"OccluderCount"},{0xA4,"Occluders"},{0xA8,"waterpro.dat"},{0xAC,"weather type list"},
            {0xB0,"surface.dat"},{0xB4,"timecyc.dat"},{0xB8,"pedgrp.dat"},{0xBC,"particle.cfg"},{0xC0,"weapon.dat"}};
        for(auto& header:headers) {
            const auto found=names.find(header.offset);
            if(found!=names.end()) {header.name=found->second;header.note="VCS native ResourceImage field.";}
        }
        for(auto& hint:hints) if(hint.name=="Embedded MDL clump pointer table") {
            hint.name="weapon.dat";hint.note="VCS weapon tables.";
        }
    }
    rebuildLeeds2dfxEffects();
    rebuildDataBlocksAndFields();
    if (rebuildDirectory) rebuildDirMatches();
    return true;
}

static bool dtzFiniteReasonableFloat(float value, float limit) {
    return std::isfinite(value) && std::fabs(value) <= limit;
}

static const char* dtzLeeds2dfxEffectTypeName(uint8_t effectType) {
    switch (effectType) {
    case 0: return "LIGHT";
    case 1: return "PARTICLE";
    case 2: return "ATTRACTOR";
    case 3: return "PED_BEHAVIOUR";
    default: return "UNKNOWN";
    }
}

void CDtzArchive::rebuildLeeds2dfxEffects() {
    leeds2dfxEffectsCache.clear();
    leeds2dfxWorldInstancesCache.clear();
    if (unpackedData.size() < 0x5Cu) return;

    const uint32_t declaredCount = readU32(unpackedData, 0x54u);
    const uint32_t tableOffset = readU32(unpackedData, 0x58u);
    constexpr uint32_t rowStride = 0x40u;
    if (declaredCount == 0u || declaredCount > 100000u) return;
    if (tableOffset == 0u || uint64_t(tableOffset) + uint64_t(declaredCount) * rowStride > unpackedData.size()) return;

    struct ModelEffectRange {
        int32_t modelIndex = -1;
        uint32_t modelHash = 0;
        uint32_t modelInfoOffset = 0;
        uint8_t modelType = 0;
        uint32_t firstEffect = 0;
        uint32_t effectCount = 0;
    };

    std::vector<int32_t> effectOwner(declaredCount, -1);
    std::vector<uint32_t> effectOwnerHash(declaredCount, 0u);
    std::vector<uint32_t> effectOwnerInfo(declaredCount, 0u);
    std::vector<uint8_t> effectOwnerType(declaredCount, 0u);
    std::vector<uint32_t> effectOwnerLocalIndex(declaredCount, 0u);

    const uint32_t ideCount = readU32(unpackedData, 0x38u);
    const uint32_t idePointerTable = readU32(unpackedData, 0x3Cu);
    if (ideCount > 0u && ideCount <= 200000u &&
        idePointerTable != 0u &&
        uint64_t(idePointerTable) + uint64_t(ideCount) * 4ull <= unpackedData.size()) {
        for (uint32_t modelIndex = 0u; modelIndex < ideCount; ++modelIndex) {
            const uint32_t modelInfoOffset = readU32(unpackedData, size_t(idePointerTable) + size_t(modelIndex) * 4u);
            if (modelInfoOffset == 0u || uint64_t(modelInfoOffset) + 0x20ull > unpackedData.size()) continue;

            const uint32_t modelHash = readU32(unpackedData, size_t(modelInfoOffset) + 0x08u);
            const uint8_t modelType = unpackedData[size_t(modelInfoOffset) + 0x10u];
            const uint8_t effectCount = unpackedData[size_t(modelInfoOffset) + 0x11u];
            const int16_t firstEffect = readI16(unpackedData, size_t(modelInfoOffset) + 0x18u);
            if (effectCount == 0u || firstEffect < 0) continue;
            if (uint32_t(firstEffect) >= declaredCount ||
                uint32_t(firstEffect) + uint32_t(effectCount) > declaredCount) continue;

            ModelEffectRange range;
            range.modelIndex = int32_t(modelIndex);
            range.modelHash = modelHash;
            range.modelInfoOffset = modelInfoOffset;
            range.modelType = modelType;
            range.firstEffect = uint32_t(firstEffect);
            range.effectCount = uint32_t(effectCount);

            for (uint32_t localIndex = 0u; localIndex < range.effectCount; ++localIndex) {
                const uint32_t globalIndex = range.firstEffect + localIndex;
                effectOwner[globalIndex] = range.modelIndex;
                effectOwnerHash[globalIndex] = range.modelHash;
                effectOwnerInfo[globalIndex] = range.modelInfoOffset;
                effectOwnerType[globalIndex] = range.modelType;
                effectOwnerLocalIndex[globalIndex] = localIndex;
            }
        }
    }

    leeds2dfxEffectsCache.reserve(declaredCount);
    for (uint32_t index = 0u; index < declaredCount; ++index) {
        const size_t row = size_t(tableOffset) + size_t(index) * rowStride;

        CDtz2dfxEffect effect;
        effect.index = index;
        effect.rowOffset = uint32_t(row);
        effect.localX = readFloat32(unpackedData, row + 0x00u);
        effect.localY = readFloat32(unpackedData, row + 0x04u);
        effect.localZ = readFloat32(unpackedData, row + 0x08u);
        effect.positionW = readFloat32(unpackedData, row + 0x0Cu);
        effect.red = unpackedData[row + 0x10u];
        effect.green = unpackedData[row + 0x11u];
        effect.blue = unpackedData[row + 0x12u];
        effect.alpha = unpackedData[row + 0x13u];
        effect.effectType = unpackedData[row + 0x14u];
        effect.isLight = effect.effectType == 0u;

        effect.valid =
            effect.effectType <= 3u &&
            dtzFiniteReasonableFloat(effect.localX, 1000000.0f) &&
            dtzFiniteReasonableFloat(effect.localY, 1000000.0f) &&
            dtzFiniteReasonableFloat(effect.localZ, 1000000.0f);

        if (effect.effectType == 0u) {
            effect.coronaFarClip = readFloat32(unpackedData, row + 0x18u);
            // The world light can have a range even with no corona raster.
            effect.pointLightRange = readFloat32(unpackedData, row + 0x1Cu);
            effect.coronaSize = readFloat32(unpackedData, row + 0x20u);
            effect.shadowSize = readFloat32(unpackedData, row + 0x24u);
            effect.lightType = unpackedData[row + 0x28u];
            effect.roadReflection = unpackedData[row + 0x29u];
            effect.flareType = unpackedData[row + 0x2Au];
            effect.shadowIntensity = unpackedData[row + 0x2Bu];
            effect.flags = unpackedData[row + 0x2Cu];
            effect.coronaTexturePointer = readU32(unpackedData, row + 0x30u);
            effect.shadowTexturePointer = readU32(unpackedData, row + 0x34u);
            const auto textureName = [&](uint32_t pointer) {
                std::string name;
                if (!pointer || uint64_t(pointer) + 0x30 > unpackedData.size()) return name;
                for (size_t character = 0; character < 32; ++character) {
                    const uint8_t value = unpackedData[size_t(pointer) + 0x10 + character];
                    if (!value) return name;
                    if (value < 32 || value > 126) return std::string{};
                    name.push_back(char(std::tolower(value)));
                }
                return std::string{};
            };
            effect.coronaTextureName = textureName(effect.coronaTexturePointer);
            effect.shadowTextureName = textureName(effect.shadowTexturePointer);
            effect.valid = effect.valid &&
                dtzFiniteReasonableFloat(effect.coronaFarClip, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.pointLightRange, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.coronaSize, 100000.0f) &&
                dtzFiniteReasonableFloat(effect.shadowSize, 100000.0f);
        } else if (effect.effectType == 1u) {
            effect.particleSubtype = readI32(unpackedData, row + 0x18u);
            effect.directionX = readFloat32(unpackedData, row + 0x1Cu);
            effect.directionY = readFloat32(unpackedData, row + 0x20u);
            effect.directionZ = readFloat32(unpackedData, row + 0x24u);
            effect.particleScale = readFloat32(unpackedData, row + 0x28u);
            effect.valid = effect.valid &&
                dtzFiniteReasonableFloat(effect.directionX, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.directionY, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.directionZ, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.particleScale, 1000000.0f);
        } else if (effect.effectType == 2u) {
            effect.directionX = readFloat32(unpackedData, row + 0x18u);
            effect.directionY = readFloat32(unpackedData, row + 0x1Cu);
            effect.directionZ = readFloat32(unpackedData, row + 0x20u);
            effect.attractorSubtype = unpackedData[row + 0x24u];
            effect.attractorProbability = unpackedData[row + 0x25u];
            effect.valid = effect.valid &&
                dtzFiniteReasonableFloat(effect.directionX, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.directionY, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.directionZ, 1000000.0f);
        } else if (effect.effectType == 3u) {
            effect.directionX = readFloat32(unpackedData, row + 0x18u);
            effect.directionY = readFloat32(unpackedData, row + 0x1Cu);
            effect.directionZ = readFloat32(unpackedData, row + 0x20u);
            effect.pedRotationX = readFloat32(unpackedData, row + 0x24u);
            effect.pedRotationY = readFloat32(unpackedData, row + 0x28u);
            effect.pedRotationZ = readFloat32(unpackedData, row + 0x2Cu);
            effect.pedSubtype = unpackedData[row + 0x30u];
            effect.valid = effect.valid &&
                dtzFiniteReasonableFloat(effect.directionX, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.directionY, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.directionZ, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.pedRotationX, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.pedRotationY, 1000000.0f) &&
                dtzFiniteReasonableFloat(effect.pedRotationZ, 1000000.0f);
        }

        if (effectOwner[index] >= 0) {
            effect.modelIndex = effectOwner[index];
            effect.modelHash = effectOwnerHash[index];
            effect.modelInfoOffset = effectOwnerInfo[index];
            effect.modelType = effectOwnerType[index];
            effect.modelEffectIndex = effectOwnerLocalIndex[index];
            effect.hasModelAssociation = true;
        }

        leeds2dfxEffectsCache.push_back(effect);
    }
}

void CDtzArchive::rebuildLeeds2dfxWorldInstances() {
    leeds2dfxWorldInstancesCache.clear();
    nativeWorldData.pedAttractors.clear();
    if (unpackedData.size() < 0x5Cu || leeds2dfxEffectsCache.empty()) return;

    std::map<int32_t, std::vector<uint32_t>> effectIndicesByModel;
    for (const CDtz2dfxEffect& effect : leeds2dfxEffectsCache) {
        if (effect.valid && effect.hasModelAssociation) {
            effectIndicesByModel[effect.modelIndex].push_back(effect.index);
        }
    }

    std::map<std::pair<uint32_t, uint32_t>, const CNativeCollisionInstance*> activeInstances;
    for (const auto& instance : nativeWorldData.instances)
        activeInstances[{instance.poolHeader, instance.poolIndex}] = &instance;

    struct PoolDescriptor {
        const char* name;
        uint32_t headerOffset;
    };
    const PoolDescriptor pools[] = {
        {"BUILDING", 0x24u},
        {"TREADABLE", 0x28u},
        {"DUMMY", 0x2Cu}
    };

    for (const PoolDescriptor& pool : pools) {
        const uint32_t poolOffset = readU32(unpackedData, pool.headerOffset);
        if (poolOffset == 0u || uint64_t(poolOffset) + 0x20ull > unpackedData.size()) continue;

        const uint32_t itemsOffset = readU32(unpackedData, size_t(poolOffset) + 0x00u);
        const uint32_t flagsOffset = readU32(unpackedData, size_t(poolOffset) + 0x04u);
        const int32_t poolSize = readI32(unpackedData, size_t(poolOffset) + 0x08u);
        if (poolSize < 0 || poolSize > 200000) continue;
        if (uint64_t(itemsOffset) + uint64_t(poolSize) * 0x60ull > unpackedData.size()) continue;
        if (uint64_t(flagsOffset) + uint64_t(poolSize) > unpackedData.size()) continue;

        for (int32_t poolIndex = 0; poolIndex < poolSize; ++poolIndex) {
            const uint8_t poolFlag = unpackedData[size_t(flagsOffset) + size_t(poolIndex)];
            if ((poolFlag & 0x80u) != 0u) continue;

            const size_t entityOffset = size_t(itemsOffset) + size_t(poolIndex) * 0x60u;
            const auto active = activeInstances.find({pool.headerOffset, uint32_t(poolIndex)});
            const int32_t modelIndex = active == activeInstances.end() ?
                int32_t(readI16(unpackedData, entityOffset + 0x56u)) :
                (active->second->modelId <= uint32_t(INT32_MAX) ? int32_t(active->second->modelId) : -1);
            const auto modelEffects = effectIndicesByModel.find(modelIndex);
            if (modelEffects == effectIndicesByModel.end() || modelEffects->second.empty()) continue;

            float matrix[16] = {};
            bool matrixValid = true;
            for (size_t column = 0; column < 4; ++column)
                for (size_t component = 0; component < 3; ++component) {
                    const size_t index = column * 4 + component;
                    matrix[index] = active == activeInstances.end() ?
                        readFloat32(unpackedData, entityOffset + index * 4) : active->second->matrix[index];
                    if (!dtzFiniteReasonableFloat(matrix[index], 10000000.0f)) matrixValid = false;
                }
            matrix[15] = 1;
            if (!matrixValid) continue;

            const float rightX = matrix[0], rightY = matrix[1], rightZ = matrix[2];
            const float upX = matrix[4], upY = matrix[5], upZ = matrix[6];
            const float atX = matrix[8], atY = matrix[9], atZ = matrix[10];
            const float entityX = matrix[12], entityY = matrix[13], entityZ = matrix[14];
            const int32_t secondaryModelIndex = int32_t(readI16(unpackedData, entityOffset + 0x58u));
            const uint8_t level = unpackedData[entityOffset + 0x5Au];
            const uint8_t area = unpackedData[entityOffset + 0x5Bu];

            for (uint32_t effectIndex : modelEffects->second) {
                if (effectIndex >= leeds2dfxEffectsCache.size()) continue;
                const CDtz2dfxEffect& effect = leeds2dfxEffectsCache[effectIndex];

                CDtz2dfxWorldInstance instance;
                instance.index = uint32_t(leeds2dfxWorldInstancesCache.size());
                instance.effectIndex = effectIndex;
                instance.entityOffset = uint32_t(entityOffset);
                instance.poolIndex = uint32_t(poolIndex);
                instance.poolName = pool.name;
                instance.poolFlag = poolFlag;
                instance.poolHeader = pool.headerOffset;
                const uint64_t flags = uint64_t(readU32(unpackedData, entityOffset + (0x48))) |
                    (uint64_t(readU32(unpackedData, entityOffset + (0x4C))) << 32);
                const uint64_t lightMask = uint64_t(0x02080000u);
                const uint64_t lightValue = uint64_t(0x00080000u);
                instance.nativeProcessLights = (flags & lightMask) == lightValue;
                const uint64_t extraFlags = uint64_t(readU32(unpackedData, entityOffset + 0x48)) |
                    (uint64_t(readU32(unpackedData, entityOffset + 0x4C)) << 32);
                instance.lightPhase = uint16_t(uint8_t(extraFlags >> 54));
                instance.modelIndex = modelIndex;
                instance.secondaryModelIndex = secondaryModelIndex;
                instance.level = level;
                instance.area = area;
                instance.rightX = rightX;
                instance.rightY = rightY;
                instance.rightZ = rightZ;
                instance.upX = upX;
                instance.upY = upY;
                instance.upZ = upZ;
                instance.atX = atX;
                instance.atY = atY;
                instance.atZ = atZ;
                instance.entityX = entityX;
                instance.entityY = entityY;
                instance.entityZ = entityZ;
                instance.worldX = rightX * effect.localX + upX * effect.localY + atX * effect.localZ + entityX;
                instance.worldY = rightY * effect.localX + upY * effect.localY + atY * effect.localZ + entityY;
                instance.worldZ = rightZ * effect.localX + upZ * effect.localY + atZ * effect.localZ + entityZ;
                instance.valid =
                    dtzFiniteReasonableFloat(instance.worldX, 10000000.0f) &&
                    dtzFiniteReasonableFloat(instance.worldY, 10000000.0f) &&
                    dtzFiniteReasonableFloat(instance.worldZ, 10000000.0f);
                if (!instance.valid) continue;
                leeds2dfxWorldInstancesCache.push_back(instance);
                if(effect.effectType==2u||effect.effectType==3u) {
                    const bool behavior=effect.effectType==3u;
                    const float x=behavior?effect.pedRotationX:effect.directionX;
                    const float y=behavior?effect.pedRotationY:effect.directionY;
                    const float z=behavior?effect.pedRotationZ:effect.directionZ;
                    const float dx=rightX*x+upX*y+atX*z,dy=rightY*x+upY*y+atY*z;
                    CNativePedAttractor slot;
                    slot.identity=(uint64_t(entityOffset)<<32)|(uint64_t(effectIndex)+1u);
                    slot.position={instance.worldX,instance.worldY,instance.worldZ};
                    slot.area=instance.area;
                    slot.type=effect.effectType;
                    slot.subtype=behavior?effect.pedSubtype:effect.attractorSubtype;
                    slot.probability=behavior?100:effect.attractorProbability;
                    slot.hasHeading=std::isfinite(dx)&&std::isfinite(dy)&&std::hypot(dx,dy)>.01f;
                    if(slot.hasHeading)slot.heading=std::atan2(dy,dx)*57.2957795f;
                    // Both stock bench owners in the VCS PSP fixture have
                    // subtype 1 records; don't guess the other subtype poses.
                    slot.benchSeat=behavior&&slot.subtype==1&&slot.hasHeading&&
                        (effect.modelHash==0x5C3E302Du||effect.modelHash==0x8F6D7643u);
                    nativeWorldData.pedAttractors.push_back(slot);
                }
            }
        }
    }
}
void CDtzArchive::rebuildSectorRecords() {
    records.clear();
    detectedGameVariant = eDtzGameVariant::Unknown;
    nativePsp = false;

    const uint32_t manager = readU32(unpackedData, 0x7C);
    if (manager < 0xE0 || uint64_t(manager) + 0xAC > unpackedData.size()) return;

    CVcsPspStreamingLayout psp;
    nativePsp = VcsPspStreamingLayout(unpackedData, psp);
    const uint32_t count = readU32(unpackedData, manager + 20);
    const uint32_t stride = nativePsp ? 20 : 24;
    uint32_t table = psp.table;

    if (!nativePsp) {
        if (uint64_t(manager) + 0xCC > unpackedData.size()) return;
        table = readU32(unpackedData, manager + 0xC8);
        const uint32_t textures = readU32(unpackedData, manager + 8);
        const uint32_t collisions = readU32(unpackedData, manager + 12);
        const uint32_t animations = readU32(unpackedData, manager + 16);
        if (table < 0xE0 || count < 256 || count > 100000 ||
            textures == 0 || textures > collisions || collisions > animations || animations > count ||
            uint64_t(table) + uint64_t(count) * stride > unpackedData.size()) return;
    }

    // # PS2 and PSP store the sector and length in the last eight bytes of each row.
    for (uint32_t index = 0; index < count; ++index) {
        const uint32_t row = table + index * stride;
        if (!nativePsp && (readU32(unpackedData, row) != 0xAAAAAAAAu ||
                          readU32(unpackedData, row + 4) != 0 ||
                          readU32(unpackedData, row + 8) != 0 ||
                          readU32(unpackedData, row + 12) != 0xAAAA0000u)) {
            records.clear();
            return;
        }
        const uint32_t start = readU32(unpackedData, row + stride - 8);
        const uint32_t sectors = readU32(unpackedData, row + stride - 4);
        if ((start == 0 || start == UINT32_MAX) && sectors == 0) continue;
        if (!validStreamingPair(start, sectors)) {
            records.clear();
            return;
        }

        CDtzSectorRecord record;
        record.recordOffset = row;
        record.startOffset = row + stride - 8;
        record.countOffset = row + stride - 4;
        record.startSector = start;
        record.sectorCount = sectors;
        record.source = nativePsp ? "VCS PSP" : "VCS PS2";
        record.resourceName = classifyKnownStreamingRecord(start, sectors);
        record.note = describeKnownStreamingRecord(start, sectors);
        records.push_back(std::move(record));
    }
    if (records.size() < 32) {
        records.clear();
        return;
    }
    detectedGameVariant = eDtzGameVariant::Vcs;
    std::sort(records.begin(), records.end(), [](const CDtzSectorRecord& left, const CDtzSectorRecord& right) {
        if (left.startSector != right.startSector) return left.startSector < right.startSector;
        if (left.sectorCount != right.sectorCount) return left.sectorCount < right.sectorCount;
        return left.recordOffset < right.recordOffset;
    });
}

static bool dtzValidOffset(const std::vector<uint8_t>& data, uint32_t offset) {
    return offset >= 0xE0 && offset < data.size();
}

static uint32_t dtzDataLimit(const std::vector<uint8_t>& data) {
    uint32_t declaredDataEnd = readU32(data, 0x0C);
    uint32_t relocationTable = readU32(data, 0x10);
    uint32_t limit = uint32_t(data.size());
    if (declaredDataEnd >= 0xE0 && declaredDataEnd < limit) limit = declaredDataEnd;
    if (relocationTable >= 0xE0 && relocationTable < limit) limit = relocationTable;
    return limit;
}

static std::string hexForValue(uint32_t value) {
    std::ostringstream ss;
    ss << "0x" << std::uppercase << std::hex << std::setw(8) << std::setfill('0') << value;
    return ss.str();
}

static std::string formatSignedInt(int32_t value) {
    std::ostringstream ss;
    ss << value;
    return ss.str();
}

static bool hasAsciiNameAt(const std::vector<uint8_t>& data, uint32_t offset, size_t length, const char* prefix) {
    if (offset + length > data.size()) return false;
    std::string name = readFixedAscii(data, offset, length);
    if (name.empty()) return false;
    for (char c : name) {
        if (c != '.' && (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7E)) return false;
    }
    if (prefix == nullptr || prefix[0] == '\0') return true;
    return name.rfind(prefix, 0) == 0;
}

static void addDtzDataField(
    std::vector<CDtzDataField>& fields,
    size_t blockIndex,
    const CDtzDataBlock& block,
    uint32_t rowIndex,
    uint32_t absoluteOffset,
    uint32_t relativeOffset,
    uint32_t size,
    const std::string& rowLabel,
    const std::string& name,
    const std::string& type,
    const std::string& valueText,
    bool editable,
    const std::string& note
) {
    CDtzDataField field;
    field.blockIndex = blockIndex;
    field.rowIndex = rowIndex;
    field.absoluteOffset = absoluteOffset;
    field.relativeOffset = relativeOffset;
    field.size = size;
    field.blockName = block.name;
    field.rowLabel = rowLabel;
    field.name = name;
    field.type = type;
    field.valueText = valueText;
    field.editable = editable;
    field.note = note;
    fields.push_back(field);
}

static std::string byteValueText(uint8_t value) {
    std::ostringstream ss;
    ss << unsigned(value) << " / 0x" << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << unsigned(value);
    return ss.str();
}

static std::string u16ValueText(uint16_t value) {
    std::ostringstream ss;
    ss << value << " / 0x" << std::uppercase << std::hex << std::setw(4) << std::setfill('0') << value;
    return ss.str();
}

static std::string i16ValueText(int16_t value) {
    std::ostringstream ss;
    ss << value << " / 0x" << std::uppercase << std::hex << std::setw(4) << std::setfill('0') << uint16_t(value);
    return ss.str();
}

static std::string u32ValueText(uint32_t value) {
    std::ostringstream ss;
    ss << value << " / " << hexForValue(value);
    return ss.str();
}

static std::string i32ValueText(int32_t value) {
    std::ostringstream ss;
    ss << value << " / " << hexForValue(uint32_t(value));
    return ss.str();
}

static std::string f32ValueText(const std::vector<uint8_t>& data, uint32_t offset) {
    std::ostringstream ss;
    float value = readFloat32(data, offset);
    uint32_t raw = readU32(data, offset);
    ss << formatFloat32(value) << " / raw=" << hexForValue(raw);
    return ss.str();
}

static uint32_t clampRecordCountBySize(uint32_t offset, uint32_t recordSize, uint32_t wantedCount, uint32_t limit) {
    if (recordSize == 0 || offset >= limit) return 0;
    uint64_t maxCount = (uint64_t(limit) - uint64_t(offset)) / uint64_t(recordSize);
    if (maxCount > 0xFFFFFFFFull) maxCount = 0xFFFFFFFFull;
    if (wantedCount == 0 || wantedCount > maxCount) return uint32_t(maxCount);
    return wantedCount;
}

static uint32_t inferNextHeaderPointerEnd(const std::vector<uint8_t>& data, uint32_t start) {
    uint32_t limit = dtzDataLimit(data);
    uint32_t end = limit;
    for (uint32_t headerOffset = 0x20; headerOffset <= 0xDC; headerOffset += 4) {
        uint32_t candidate = readU32(data, headerOffset);
        if (candidate > start && candidate < end && candidate >= 0xE0 && candidate < limit) {
            end = candidate;
        }
    }
    return end;
}

static size_t appendDtzDataBlock(
    std::vector<CDtzDataBlock>& blocks,
    const std::string& name,
    const std::string& parser,
    uint32_t headerOffset,
    uint32_t offset,
    uint32_t inferredEnd,
    uint32_t rowSize,
    uint32_t rowCount,
    bool editable,
    const std::string& note
) {
    CDtzDataBlock block;
    block.name = name;
    block.parser = parser;
    block.headerOffset = headerOffset;
    block.offset = offset;
    block.inferredEnd = inferredEnd;
    block.rowSize = rowSize;
    block.rowCount = rowCount;
    if (rowSize != 0 && rowCount != 0) {
        uint64_t sized = uint64_t(rowSize) * uint64_t(rowCount);
        uint64_t maxSize = offset < inferredEnd ? uint64_t(inferredEnd - offset) : 0;
        block.size = uint32_t(std::min(sized, maxSize));
    } else {
        block.size = offset < inferredEnd ? inferredEnd - offset : 0;
    }
    block.editable = editable;
    block.note = note;
    blocks.push_back(block);
    return blocks.size() - 1;
}

static void appendGenericPreviewFields(
    const std::vector<uint8_t>& data,
    std::vector<CDtzDataField>& fields,
    size_t blockIndex,
    const CDtzDataBlock& block,
    uint32_t maxRows
) {
    if (block.offset >= data.size() || block.rowSize == 0 || block.rowCount == 0) return;
    uint32_t rows = std::min(block.rowCount, maxRows);
    for (uint32_t row = 0; row < rows; ++row) {
        uint32_t rowOffset = block.offset + row * block.rowSize;
        if (rowOffset + block.rowSize > data.size()) break;
        std::ostringstream rowLabel;
        rowLabel << "record " << row;
        for (uint32_t rel = 0; rel + 4 <= block.rowSize; rel += 4) {
            uint32_t off = rowOffset + rel;
            std::ostringstream name;
            name << "+0x" << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << rel;
            addDtzDataField(fields, blockIndex, block, row, off, rel, 4, rowLabel.str(), name.str() + " u32", "u32", u32ValueText(readU32(data, off)), block.editable, "generic u32 view/edit of this row slot");
            addDtzDataField(fields, blockIndex, block, row, off, rel, 4, rowLabel.str(), name.str() + " f32", "float", f32ValueText(data, off), block.editable, "same four bytes viewed as float");
        }
    }
}

static void appendCarcolsPaletteFields(
    const std::vector<uint8_t>& data,
    std::vector<CDtzDataField>& fields,
    size_t blockIndex,
    const CDtzDataBlock& block
) {
    for (uint32_t row = 0; row < block.rowCount; ++row) {
        uint32_t base = block.offset + row * 4;
        if (base + 4 > data.size()) break;
        std::ostringstream rowLabel;
        rowLabel << "color " << row;
        addDtzDataField(fields, blockIndex, block, row, base + 0, 0, 1, rowLabel.str(), "red", "u8", byteValueText(data[base + 0]), true, "RGBA palette byte used by carcols-style data");
        addDtzDataField(fields, blockIndex, block, row, base + 1, 1, 1, rowLabel.str(), "green", "u8", byteValueText(data[base + 1]), true, "RGBA palette byte used by carcols-style data");
        addDtzDataField(fields, blockIndex, block, row, base + 2, 2, 1, rowLabel.str(), "blue", "u8", byteValueText(data[base + 2]), true, "RGBA palette byte used by carcols-style data");
        addDtzDataField(fields, blockIndex, block, row, base + 3, 3, 1, rowLabel.str(), "alpha", "u8", byteValueText(data[base + 3]), true, "RGBA palette byte used by carcols-style data");
    }
}

static void appendCullFields(
    const std::vector<uint8_t>& data,
    std::vector<CDtzDataField>& fields,
    size_t blockIndex,
    const CDtzDataBlock& block
) {
    const uint32_t safeRows = std::min<uint32_t>(block.rowCount, 16384u);
    for (uint32_t row = 0; row < safeRows; ++row) {
        uint32_t base = block.offset + row * 16;
        if (base + 16 > data.size()) break;
        std::ostringstream rowLabel;
        rowLabel << "cull " << row;
        const char* names[8] = {"boxLowerX", "boxUpperX", "boxLowerY", "boxUpperY", "boxLowerZ", "boxUpperZ", "flag1", "flag2"};
        for (uint32_t i = 0; i < 8; ++i) {
            uint32_t off = base + i * 2;
            std::string type = i < 6 ? "i16" : "u16";
            std::string value = i < 6 ? i16ValueText(readI16(data, off)) : u16ValueText(readU16(data, off));
            addDtzDataField(fields, blockIndex, block, row, off, i * 2, 2, rowLabel.str(), names[i], type, value, true, "cull.ipl 16-byte record field");
        }
    }
}

static uint32_t countPedstatPointers(const std::vector<uint8_t>& data, uint32_t pointerTable) {
    if (!dtzValidOffset(data, pointerTable)) return 0;
    uint32_t count = 0;
    for (uint32_t i = 0; i < 128; ++i) {
        uint32_t ptr = readU32(data, pointerTable + i * 4);
        if (!dtzValidOffset(data, ptr) || ptr + 0x34 > data.size()) break;
        if (!hasAsciiNameAt(data, ptr + 0x1A, 26, "STAT_")) break;
        count++;
    }
    return count;
}

static void appendPedstatFields(
    const std::vector<uint8_t>& data,
    std::vector<CDtzDataField>& fields,
    size_t blockIndex,
    const CDtzDataBlock& block
) {
    for (uint32_t row = 0; row < block.rowCount; ++row) {
        uint32_t recordPtrOffset = block.offset + row * 4;
        uint32_t base = readU32(data, recordPtrOffset);
        if (!dtzValidOffset(data, base) || base + 0x34 > data.size()) break;
        std::string name = readFixedAscii(data, base + 0x1A, 26);
        std::ostringstream rowLabel;
        rowLabel << row << " " << name;
        addDtzDataField(fields, blockIndex, block, row, recordPtrOffset, row * 4, 4, rowLabel.str(), "record pointer", "u32", u32ValueText(base), false, "pointer table entry; not edited here until relocation handling is safer");
        addDtzDataField(fields, blockIndex, block, row, base + 0x00, 0x00, 4, rowLabel.str(), "iNumber", "i32", i32ValueText(readI32(data, base + 0x00)), true, "VCS pedstats record");
        addDtzDataField(fields, blockIndex, block, row, base + 0x04, 0x04, 4, rowLabel.str(), "fFleeDistance", "float", f32ValueText(data, base + 0x04), true, "VCS pedstats record");
        addDtzDataField(fields, blockIndex, block, row, base + 0x08, 0x08, 4, rowLabel.str(), "fHeadingChangeRate", "float", f32ValueText(data, base + 0x08), true, "VCS pedstats record");
        addDtzDataField(fields, blockIndex, block, row, base + 0x0C, 0x0C, 4, rowLabel.str(), "fAttackStrength", "float", f32ValueText(data, base + 0x0C), true, "VCS pedstats record");
        addDtzDataField(fields, blockIndex, block, row, base + 0x10, 0x10, 4, rowLabel.str(), "fDefendWeakness", "float", f32ValueText(data, base + 0x10), true, "VCS pedstats record");
        addDtzDataField(fields, blockIndex, block, row, base + 0x14, 0x14, 1, rowLabel.str(), "btStatFlags", "u8", byteValueText(data[base + 0x14]), true, "VCS pedstats record byte");
        addDtzDataField(fields, blockIndex, block, row, base + 0x15, 0x15, 1, rowLabel.str(), "btZero", "u8", byteValueText(data[base + 0x15]), true, "VCS pedstats record byte");
        addDtzDataField(fields, blockIndex, block, row, base + 0x16, 0x16, 1, rowLabel.str(), "btFear", "u8", byteValueText(data[base + 0x16]), true, "VCS pedstats record byte");
        addDtzDataField(fields, blockIndex, block, row, base + 0x17, 0x17, 1, rowLabel.str(), "btTemper", "u8", byteValueText(data[base + 0x17]), true, "VCS pedstats record byte");
        addDtzDataField(fields, blockIndex, block, row, base + 0x18, 0x18, 1, rowLabel.str(), "btLawfulness", "u8", byteValueText(data[base + 0x18]), true, "VCS pedstats record byte");
        addDtzDataField(fields, blockIndex, block, row, base + 0x19, 0x19, 1, rowLabel.str(), "btView", "u8", byteValueText(data[base + 0x19]), true, "VCS pedstats record byte");
        addDtzDataField(fields, blockIndex, block, row, base + 0x1A, 0x1A, 26, rowLabel.str(), "name", "ascii", name, false, "fixed 26-byte name; view-only in this patch");
    }
}

static bool looksLikeParticleRow(const std::vector<uint8_t>& data, uint32_t offset) {
    if (offset + 24 > data.size()) return false;
    std::string name = readFixedAscii(data, offset + 4, 20);
    if (name.size() < 2) return false;
    int letters = 0;
    for (char c : name) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '-' || (c >= '0' && c <= '9')) letters++;
    }
    return letters >= 2;
}

static void appendParticlePreviewFields(
    const std::vector<uint8_t>& data,
    std::vector<CDtzDataField>& fields,
    size_t blockIndex,
    const CDtzDataBlock& block
) {
    uint32_t rows = std::min(block.rowCount, 128u);
    for (uint32_t row = 0; row < rows; ++row) {
        uint32_t base = block.offset + row * block.rowSize;
        if (base + block.rowSize > data.size()) break;
        if (!looksLikeParticleRow(data, base)) continue;
        std::string rowName = readFixedAscii(data, base + 4, 20);
        std::ostringstream rowLabel;
        rowLabel << row << " " << rowName;
        addDtzDataField(fields, blockIndex, block, row, base + 0x00, 0x00, 4, rowLabel.str(), "dwID", "u32", u32ValueText(readU32(data, base + 0x00)), true, "particle row ID");
        addDtzDataField(fields, blockIndex, block, row, base + 0x04, 0x04, 20, rowLabel.str(), "Name", "ascii", rowName, false, "particle name");
        for (uint32_t rel = 0x18; rel + 4 <= std::min(block.rowSize, 0x54u); rel += 4) {
            uint32_t off = base + rel;
            std::ostringstream name;
            name << "+0x" << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << rel;
            addDtzDataField(fields, blockIndex, block, row, off, rel, 4, rowLabel.str(), name.str() + " f32/u32", "float", f32ValueText(data, off), true, "particle numeric field; shown by offset and storage type");
        }
    }
}

static void appendNativeTimecycleFields(const std::vector<uint8_t>& data,
    std::vector<CDtzDataField>& fields,size_t blockIndex,const CDtzDataBlock& block,bool psp) {
    const char* channels[]={"ambient.r","ambient.g","ambient.b","object_ambient.r","object_ambient.g","object_ambient.b",
        "ambient_bl.r","ambient_bl.g","ambient_bl.b","object_ambient_bl.r","object_ambient_bl.g","object_ambient_bl.b",
        "directional.r","directional.g","directional.b","sky_top.r","sky_top.g","sky_top.b","sky_bottom.r","sky_bottom.g","sky_bottom.b",
        "sun_core.r","sun_core.g","sun_core.b","sun_corona.r","sun_corona.g","sun_corona.b","sun_size","sprite_size","sprite_brightness",
        "shadow_strength","light_shadow_strength","pole_shadow_strength"};
    for(uint32_t weather=0;weather<8;++weather) for(uint32_t hour=0;hour<24;++hour) {
        const uint32_t sample=hour*8+weather;
        const std::string label="weather "+std::to_string(weather)+" hour "+std::to_string(hour);
        for(uint32_t channel=0;channel<33;++channel) {
            const uint32_t relative=0x280+channel*192+sample,offset=block.offset+relative;
            if(offset>=data.size()) continue;
            addDtzDataField(fields,blockIndex,block,weather*24+hour,offset,relative,1,label,channels[channel],"u8",
                std::to_string(data[offset]),true,channel>=27&&channel<=29?"Native tuning value; size fields use tenths.":"Native 24 x 8 byte channel.");
        }
        for(uint32_t channel=0;channel<2;++channel) {
            const uint32_t relative=0x280+(33+channel*2)*192+sample*2,offset=block.offset+relative;
            if(uint64_t(offset)+2>data.size()) continue;
            addDtzDataField(fields,blockIndex,block,weather*24+hour,offset,relative,2,label,channel==0?"far_clip":"fog_start","i16",
                i16ValueText(readI16(data,offset)),true,"Native signed distance.");
        }
        const uint32_t cloudStart=0x280+(!psp?40u:38u)*192u;
        const char* cloudNames[] = {"low_cloud.r", "low_cloud.g", "low_cloud.b", "cloud_top.r", "cloud_top.g", "cloud_top.b", "cloud_bottom.r", "cloud_bottom.g", "cloud_bottom.b"};
        for (uint32_t channel = 0; channel < 9; ++channel) {
            const uint32_t relative = cloudStart + channel * 192 + sample;
            const uint32_t offset = block.offset + relative;
            if (offset < data.size()) addDtzDataField(fields, blockIndex, block, weather * 24 + hour,
                offset, relative, 1, label, cloudNames[channel], "u8", std::to_string(data[offset]), true, "");
        }
        {
            const char* waterNames[]={"water.r","water.g","water.b","water.a"};
            for(uint32_t channel=0;channel<4;++channel) {
                const uint32_t relative=cloudStart+(12+channel)*192+sample;
                const uint32_t offset=block.offset+relative;
                if(offset<data.size())addDtzDataField(fields,blockIndex,block,weather*24+hour,
                    offset,relative,1,label,waterNames[channel],"u8",std::to_string(data[offset]),true,"");
            }
        }
    }
}

static void appendTimecycFields(
    const std::vector<uint8_t>& data,
    std::vector<CDtzDataField>& fields,
    size_t blockIndex,
    const CDtzDataBlock& block
) {
    if (block.rowSize == 36 && block.rowCount > 0) {
        static const char* channelNames[9] = {
            "ambient.r",
            "ambient.g",
            "ambient.b",
            "directional.r",
            "directional.g",
            "directional.b",
            "sky/top.r",
            "sky/top.g",
            "sky/top.b"
        };

        for (uint32_t row = 0; row < block.rowCount; ++row) {
            uint32_t base = block.offset + row * block.rowSize;
            if (base + block.rowSize > data.size()) break;

            uint32_t weather = row / 24u;
            uint32_t hour = row % 24u;
            std::ostringstream rowLabel;
            if (block.rowCount >= 24 && (block.rowCount % 24u) == 0) {
                rowLabel << "weather " << weather << " hour " << std::setw(2) << std::setfill('0') << hour;
            } else {
                rowLabel << "hour row " << row;
            }

            for (uint32_t channel = 0; channel < 9; ++channel) {
                uint32_t rel = channel * 4;
                std::ostringstream note;
                note << "Compact hourly timecycle row: 36 bytes containing 9 float channels grouped as three RGB triplets. Offsets and values are shown directly so each channel can be edited without changing the row layout.";
                addDtzDataField(fields, blockIndex, block, row, base + rel, rel, 4, rowLabel.str(), channelNames[channel], "float", f32ValueText(data, base + rel), true, note.str());
            }
        }
        return;
    }

    uint32_t dwordCount = block.size / 4;
    uint32_t shown = std::min(dwordCount, 512u);
    for (uint32_t i = 0; i < shown; ++i) {
        uint32_t off = block.offset + i * 4;
        if (off + 4 > data.size()) break;
        std::ostringstream rowLabel;
        rowLabel << "dword " << i << " +0x" << std::uppercase << std::hex << std::setw(4) << std::setfill('0') << (i * 4);
        addDtzDataField(fields, blockIndex, block, i, off, i * 4, 4, rowLabel.str(), "float value", "float", f32ValueText(data, off), true, "timecyc.dat raw dword viewed as float");
        addDtzDataField(fields, blockIndex, block, i, off, i * 4, 4, rowLabel.str(), "raw u32", "u32", u32ValueText(readU32(data, off)), true, "same timecyc.dat dword viewed as raw u32");
    }
}

static bool finiteFloatInRange(const std::vector<uint8_t>& data, uint32_t offset, float minValue, float maxValue) {
    if (offset + 4 > data.size()) return false;
    float value = readFloat32(data, offset);
    return std::isfinite(value) && value >= minValue && value <= maxValue;
}

static uint32_t scoreVcsWeaponRecord(const std::vector<uint8_t>& data, uint32_t offset) {
    if (offset + 0x70 > data.size()) return 0;
    uint32_t score = 0;
    int32_t fireType = readI32(data, offset + 0x04);
    int32_t firingRate = readI32(data, offset + 0x0C);
    int32_t reload = readI32(data, offset + 0x10);
    int32_t ammo = readI32(data, offset + 0x14);
    int32_t damage = readI32(data, offset + 0x18);
    uint32_t paddingA = readU32(data, offset + 0x2C);
    uint32_t paddingB = readU32(data, offset + 0x6C);
    uint32_t zero3C = readU32(data, offset + 0x3C);

    if (fireType >= 0 && fireType <= 8) score += 4;
    if (finiteFloatInRange(data, offset + 0x08, 0.0f, 1000.0f)) score += 5;
    if (firingRate >= 0 && firingRate <= 10000) score += 3;
    if (reload >= 0 && reload <= 10000) score += 3;
    if (ammo >= 0 && ammo <= 100000) score += 2;
    if (damage >= 0 && damage <= 5000) score += 3;
    if (finiteFloatInRange(data, offset + 0x1C, -10.0f, 10000.0f)) score += 2;
    if (finiteFloatInRange(data, offset + 0x20, -10.0f, 10000.0f)) score += 2;
    if (finiteFloatInRange(data, offset + 0x24, -10.0f, 10000.0f)) score += 2;
    if (finiteFloatInRange(data, offset + 0x28, -10.0f, 10000.0f)) score += 2;
    if (paddingA == 0xAAAAAAAAu) score += 8;
    if (paddingB == 0xAAAAAAAAu) score += 8;
    if (zero3C == 0) score += 2;
    return score;
}

static uint32_t scoreVcsWeaponBlock(const std::vector<uint8_t>& data, uint32_t offset, uint32_t count) {
    if (offset + uint64_t(count) * 0x70ull > data.size()) return 0;
    uint32_t total = 0;
    for (uint32_t row = 0; row < count; ++row) {
        uint32_t score = scoreVcsWeaponRecord(data, offset + row * 0x70);
        if (score < 20) return 0;
        total += score;
    }
    return total;
}

static bool findVcsWeaponBlock(const std::vector<uint8_t>& data, uint32_t& offsetOut, uint32_t& countOut, uint32_t& scoreOut) {
    uint32_t limit = dtzDataLimit(data);
    const uint32_t owner = readU32(data, 0xC0);
    const uint32_t models = readU32(data, 0x3C);
    const uint32_t modelCount = readU32(data, 0x38);
    const auto validWeaponModel = [&](int32_t model) {
        if (model < 0 || uint32_t(model) >= modelCount) return false;
        const uint32_t info = readU32(data, models + uint32_t(model) * 4);
        return dtzValidOffset(data, info) && uint64_t(info) + 0x11 <= limit &&
            data[size_t(info) + 0x10] == 4;
    };
    // VCS retains the active weapon table in its owner. PSP padding contains
    // unrelated memory, so it cannot identify records by the PS2 fill pattern.
    if (dtzValidOffset(data, owner) && uint64_t(owner) + 8 <= limit &&
        modelCount > 0 && modelCount <= 65536 && dtzValidOffset(data, models) &&
        uint64_t(models) + uint64_t(modelCount) * 4 <= limit) {
        const uint32_t table = readU32(data, owner);
        constexpr uint32_t count = 40;
        bool valid = dtzValidOffset(data, table) && uint64_t(table) + count * 0x70u <= limit;
        for (uint32_t row = 0; valid && row < count; ++row) {
            const uint32_t record = table + row * 0x70u;
            const int32_t model = readI32(data, record + 0x60);
            const int32_t secondModel = readI32(data, record + 0x64);
            valid = readU32(data, record + 4) <= 4 &&
                finiteFloatInRange(data, record + 8, 0.01f, 1000.0f) &&
                readU32(data, record + 0x0C) <= 10000 &&
                readU32(data, record + 0x10) <= 10000 &&
                readU32(data, record + 0x14) <= 100000 &&
                readU32(data, record + 0x18) <= 5000 &&
                readU32(data, record + 0x40) < 200 &&
                readU32(data, record + 0x68) < 10 &&
                (row == 0 ? model == -1 && readU32(data, record + 4) == 0 : validWeaponModel(model)) &&
                (secondModel == -1 || validWeaponModel(secondModel));
            for (uint32_t field : {0x1Cu, 0x20u, 0x24u, 0x28u})
                valid = valid && finiteFloatInRange(data, record + field, -10.0f, 10000.0f);
            for (uint32_t field : {0x30u, 0x34u, 0x38u})
                valid = valid && finiteFloatInRange(data, record + field, -100.0f, 100.0f);
        }
        if (valid) {
            offsetOut = table;
            countOut = count;
            scoreOut = scoreVcsWeaponBlock(data, table, count);
            return true;
        }
    }
    uint32_t bestOffset = 0;
    uint32_t bestCount = 0;
    uint32_t bestScore = 0;

    auto testCandidate = [&](uint32_t offset, uint32_t count) {
        if (!dtzValidOffset(data, offset) || offset + uint64_t(count) * 0x70ull > limit) return;
        uint32_t score = scoreVcsWeaponBlock(data, offset, count);
        if (score > bestScore) {
            bestScore = score;
            bestOffset = offset;
            bestCount = count;
        }
    };

    testCandidate(0x003D7530u, 40);
    testCandidate(0x0040A980u, 38);
    testCandidate(0x0044FAE0u, 38);
    testCandidate(readU32(data, 0xBC), 40);
    testCandidate(readU32(data, 0xBC), 38);

    for (uint32_t offset = 0xE0; offset + 0x70u * 38u <= limit; offset += 0x10) {
        if (readU32(data, offset + 0x2C) != 0xAAAAAAAAu) continue;
        if (!finiteFloatInRange(data, offset + 0x08, 0.0f, 1000.0f)) continue;
        testCandidate(offset, 40);
        testCandidate(offset, 38);
    }

    if (bestScore == 0) return false;
    offsetOut = bestOffset;
    countOut = bestCount;
    scoreOut = bestScore;
    return true;
}

static void appendVcsWeaponFields(
    const std::vector<uint8_t>& data,
    std::vector<CDtzDataField>& fields,
    size_t blockIndex,
    const CDtzDataBlock& block
) {
    for (uint32_t row = 0; row < block.rowCount; ++row) {
        uint32_t base = block.offset + row * 0x70;
        if (base + 0x70 > data.size()) break;

        int32_t weaponSlot = readI32(data, base + 0x68);
        int32_t modelId = readI32(data, base + 0x60);
        int32_t model2Id = readI32(data, base + 0x64);

        std::ostringstream rowLabel;
        rowLabel << "weapon " << std::setw(2) << std::setfill('0') << row
                 << "  slot=" << weaponSlot
                 << "  model=" << modelId;
        if (model2Id != -1) rowLabel << "/" << model2Id;

        auto addU32 = [&](uint32_t rel, const std::string& name, bool editable, const std::string& note) {
            addDtzDataField(fields, blockIndex, block, row, base + rel, rel, 4, rowLabel.str(), name, "u32", u32ValueText(readU32(data, base + rel)), editable, note);
        };
        auto addI32 = [&](uint32_t rel, const std::string& name, bool editable, const std::string& note) {
            addDtzDataField(fields, blockIndex, block, row, base + rel, rel, 4, rowLabel.str(), name, "i32", i32ValueText(readI32(data, base + rel)), editable, note);
        };
        auto addF32 = [&](uint32_t rel, const std::string& name, bool editable, const std::string& note) {
            addDtzDataField(fields, blockIndex, block, row, base + rel, rel, 4, rowLabel.str(), name, "float", f32ValueText(data, base + rel), editable, note);
        };

        addU32(0x00, "dwType / weapon type flags", true, "VCS weapon.dat leading DWORD; documented VCS-only field before iFireType");
        addI32(0x04, "iFireType", true, "weapon.dat fire type");
        addF32(0x08, "fRange", true, "weapon.dat range");
        addI32(0x0C, "iFiringRate", true, "weapon.dat firing rate");
        addI32(0x10, "iReload", true, "weapon.dat reload time");
        addI32(0x14, "iAmountOfAmmunition", true, "weapon.dat ammo amount");
        addI32(0x18, "iDamage", true, "weapon.dat damage");
        addF32(0x1C, "fSpeed", true, "weapon.dat projectile/speed value");
        addF32(0x20, "fRadius", true, "weapon.dat radius");
        addF32(0x24, "fLifeSpan", true, "weapon.dat lifespan");
        addF32(0x28, "fSpread", true, "weapon.dat spread");
        addU32(0x2C, "padding_0x2C", false, "padding/sentinel, normally 0xAAAAAAAA in the VCS PS2 block");
        addF32(0x30, "m_vFireOffset.x", true, "weapon.dat muzzle/fire offset vector x");
        addF32(0x34, "m_vFireOffset.y", true, "weapon.dat muzzle/fire offset vector y");
        addF32(0x38, "m_vFireOffset.z", true, "weapon.dat muzzle/fire offset vector z");
        addU32(0x3C, "_f3C / zero", true, "documented VCS unknown DWORD, usually zero");
        addU32(0x40, "_f40 / anim-or-effect id", true, "documented VCS integer field after fire offset");
        addU32(0x44, "_f44 / unknown dword", true, "documented VCS unknown DWORD");
        addF32(0x48, "m_vTimeStrc0.x", true, "weapon.dat timing vector 0 x");
        addF32(0x4C, "m_vTimeStrc0.y", true, "weapon.dat timing vector 0 y");
        addF32(0x50, "m_vTimeStrc0.z", true, "weapon.dat timing vector 0 z");
        addF32(0x54, "m_vTimeStrc1.x", true, "weapon.dat timing vector 1 x");
        addF32(0x58, "m_vTimeStrc1.y", true, "weapon.dat timing vector 1 y");
        addF32(0x5C, "m_vTimeStrc1.z", true, "weapon.dat timing vector 1 z");
        addI32(0x60, "dwModelID / documented unk slot", true, "In the tested VCS PS2 block this behaves like the primary model id; some old docs describe this offset as an unknown/float slot, so reVCS keeps the offset explicit");
        addI32(0x64, "dwModel2ID", true, "secondary model id; -1 means none/null on many records");
        addI32(0x68, "dwWeaponSlot", true, "weapon slot/index field visible in the tested VCS PS2 weapon table");
        addU32(0x6C, "padding_0x6C", false, "padding/sentinel, normally 0xAAAAAAAA in the tested VCS PS2 block");
    }
}

static void appendLeeds2dfxFields(
    const std::vector<CDtz2dfxEffect>& effects,
    std::vector<CDtzDataField>& fields,
    size_t blockIndex,
    const CDtzDataBlock& block
) {
    for (const CDtz2dfxEffect& effect : effects) {
        if (effect.rowOffset < block.offset || effect.rowOffset >= block.inferredEnd) continue;
        std::ostringstream rowLabel;
        rowLabel << "effect[" << effect.index << "] " << dtzLeeds2dfxEffectTypeName(effect.effectType);
        if (effect.hasModelAssociation) {
            rowLabel << " model=" << effect.modelIndex << " hash=" << hex32(effect.modelHash);
        }

        const uint32_t base = effect.rowOffset;
        addDtzDataField(fields, blockIndex, block, effect.index, base + 0x00u, 0x00u, 4u, rowLabel.str(), "position.x", "float", formatFloat32(effect.localX), false, "native model-space Leeds C2dEffect position x");
        addDtzDataField(fields, blockIndex, block, effect.index, base + 0x04u, 0x04u, 4u, rowLabel.str(), "position.y", "float", formatFloat32(effect.localY), false, "native model-space Leeds C2dEffect position y");
        addDtzDataField(fields, blockIndex, block, effect.index, base + 0x08u, 0x08u, 4u, rowLabel.str(), "position.z", "float", formatFloat32(effect.localZ), false, "native model-space Leeds C2dEffect position z");
        addDtzDataField(fields, blockIndex, block, effect.index, base + 0x0Cu, 0x0Cu, 4u, rowLabel.str(), "position.w", "float", formatFloat32(effect.positionW), false, "fourth serialized position component");
        addDtzDataField(fields, blockIndex, block, effect.index, base + 0x10u, 0x10u, 1u, rowLabel.str(), "red", "u8", byteValueText(effect.red), false, "effect color red");
        addDtzDataField(fields, blockIndex, block, effect.index, base + 0x11u, 0x11u, 1u, rowLabel.str(), "green", "u8", byteValueText(effect.green), false, "effect color green");
        addDtzDataField(fields, blockIndex, block, effect.index, base + 0x12u, 0x12u, 1u, rowLabel.str(), "blue", "u8", byteValueText(effect.blue), false, "effect color blue");
        addDtzDataField(fields, blockIndex, block, effect.index, base + 0x13u, 0x13u, 1u, rowLabel.str(), "alpha", "u8", byteValueText(effect.alpha), false, "effect color alpha");
        addDtzDataField(fields, blockIndex, block, effect.index, base + 0x14u, 0x14u, 1u, rowLabel.str(), "effectType", "u8", byteValueText(effect.effectType), false, "0=LIGHT, 1=PARTICLE, 2=ATTRACTOR, 3=PED_BEHAVIOUR");

        if (effect.effectType == 0u) {
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x18u, 0x18u, 4u, rowLabel.str(), "lightDistance", "float", formatFloat32(effect.coronaFarClip), false, "corona/far distance");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x1Cu, 0x1Cu, 4u, rowLabel.str(), "lightOuterRange", "float", formatFloat32(effect.pointLightRange), false, "point-light outer range");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x20u, 0x20u, 4u, rowLabel.str(), "lightSize", "float", formatFloat32(effect.coronaSize), false, "corona/light sprite size");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x24u, 0x24u, 4u, rowLabel.str(), "lightInnerRange", "float", formatFloat32(effect.shadowSize), false, "point-light inner range");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x28u, 0x28u, 1u, rowLabel.str(), "lightFlash", "u8", byteValueText(effect.lightType), false, "steady/night/flicker/flash behavior");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x29u, 0x29u, 1u, rowLabel.str(), "lightWet", "u8", byteValueText(effect.roadReflection), false, "wet-road reflection mode");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x2Au, 0x2Au, 1u, rowLabel.str(), "lightFlare", "u8", byteValueText(effect.flareType), false, "lens flare mode");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x2Bu, 0x2Bu, 1u, rowLabel.str(), "shadowIntensity", "u8", byteValueText(effect.shadowIntensity), false, "shadow intensity");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x2Cu, 0x2Cu, 1u, rowLabel.str(), "lightFlags", "u8", byteValueText(effect.flags), false, "native Leeds light flags");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x30u, 0x30u, 4u, rowLabel.str(), "coronaTexturePointer", "u32", u32ValueText(effect.coronaTexturePointer), false, "relocated corona texture pointer");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x34u, 0x34u, 4u, rowLabel.str(), "shadowTexturePointer", "u32", u32ValueText(effect.shadowTexturePointer), false, "relocated shadow texture pointer");
        } else if (effect.effectType == 1u) {
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x18u, 0x18u, 4u, rowLabel.str(), "particleSubtype", "i32", formatSignedInt(effect.particleSubtype), false, "particle effect subtype");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x1Cu, 0x1Cu, 4u, rowLabel.str(), "direction.x", "float", formatFloat32(effect.directionX), false, "particle direction x");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x20u, 0x20u, 4u, rowLabel.str(), "direction.y", "float", formatFloat32(effect.directionY), false, "particle direction y");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x24u, 0x24u, 4u, rowLabel.str(), "direction.z", "float", formatFloat32(effect.directionZ), false, "particle direction z");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x28u, 0x28u, 4u, rowLabel.str(), "particleScale", "float", formatFloat32(effect.particleScale), false, "particle scale");
        } else if (effect.effectType == 2u) {
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x18u, 0x18u, 4u, rowLabel.str(), "direction.x", "float", formatFloat32(effect.directionX), false, "attractor direction x");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x1Cu, 0x1Cu, 4u, rowLabel.str(), "direction.y", "float", formatFloat32(effect.directionY), false, "attractor direction y");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x20u, 0x20u, 4u, rowLabel.str(), "direction.z", "float", formatFloat32(effect.directionZ), false, "attractor direction z");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x24u, 0x24u, 1u, rowLabel.str(), "attractorSubtype", "u8", byteValueText(effect.attractorSubtype), false, "attractor subtype");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x25u, 0x25u, 1u, rowLabel.str(), "attractorProbability", "u8", byteValueText(effect.attractorProbability), false, "attractor probability");
        } else if (effect.effectType == 3u) {
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x18u, 0x18u, 4u, rowLabel.str(), "direction.x", "float", formatFloat32(effect.directionX), false, "ped behavior direction x");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x1Cu, 0x1Cu, 4u, rowLabel.str(), "direction.y", "float", formatFloat32(effect.directionY), false, "ped behavior direction y");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x20u, 0x20u, 4u, rowLabel.str(), "direction.z", "float", formatFloat32(effect.directionZ), false, "ped behavior direction z");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x24u, 0x24u, 4u, rowLabel.str(), "rotation.x", "float", formatFloat32(effect.pedRotationX), false, "ped behavior rotation x");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x28u, 0x28u, 4u, rowLabel.str(), "rotation.y", "float", formatFloat32(effect.pedRotationY), false, "ped behavior rotation y");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x2Cu, 0x2Cu, 4u, rowLabel.str(), "rotation.z", "float", formatFloat32(effect.pedRotationZ), false, "ped behavior rotation z");
            addDtzDataField(fields, blockIndex, block, effect.index, base + 0x30u, 0x30u, 1u, rowLabel.str(), "pedSubtype", "u8", byteValueText(effect.pedSubtype), false, "ped behavior subtype");
        }
    }
}
#include "DTZBehaviour.h"

void CDtzArchive::rebuildDataBlocksAndFields() {
    dataBlocksCache.clear();
    dataFieldsCache.clear();
    if (unpackedData.size() < 0xE0) return;

    const uint32_t limit = dtzDataLimit(unpackedData);
    std::set<uint32_t> addedRawOffsets;

    for (const CDtzHeaderField& header : headers) {
        uint32_t value = header.value;
        if (!dtzValidOffset(unpackedData, value) || value >= limit) continue;
        if (!addedRawOffsets.insert(value).second) continue;
        uint32_t end = inferNextHeaderPointerEnd(unpackedData, value);
        std::ostringstream note;
        note << "real range derived from GTAG header field " << hexOffset(header.offset)
             << "; end is the next higher valid header pointer or relocation/data limit";
        appendDtzDataBlock(dataBlocksCache, header.name, "raw-scanned-header-pointer", header.offset, value, end, 4, (end > value ? (end - value) / 4 : 0), false, note.str());
    }

    auto findBlockByName = [&](const std::string& name) -> size_t {
        for (size_t i = 0; i < dataBlocksCache.size(); ++i) {
            if (dataBlocksCache[i].name == name) return i;
        }
        return size_t(-1);
    };

    uint32_t objectOffset = readU32(unpackedData, 0x74);
    if (dtzValidOffset(unpackedData, objectOffset)) {
        uint32_t count = clampRecordCountBySize(objectOffset, 32, 117, limit);
        appendDtzDataBlock(dataBlocksCache, "object.dat records", "object.dat-32-byte-records", 0x74, objectOffset, std::min<uint32_t>(limit, objectOffset + count * 32), 32, count, true, "object.dat analogue parsed from real header pointer 0x74; documented 32-byte rows, 117 rows on known builds");
    }

    uint32_t carcolsOffset = readU32(unpackedData, 0x78);
    if (dtzValidOffset(unpackedData, carcolsOffset)) {
        uint32_t count = clampRecordCountBySize(carcolsOffset, 4, 256, limit);
        appendDtzDataBlock(dataBlocksCache, "carcols.dat RGBA palette", "carcols-rgba-palette", 0x78, carcolsOffset, std::min<uint32_t>(limit, carcolsOffset + count * 4), 4, count, true, "256 RGBA color table parsed from real header pointer 0x78 when present");
    }

    uint32_t cullA = readU32(unpackedData, 0x94);
    uint32_t cullB = readU32(unpackedData, 0x98);
    uint32_t cullOffset = 0;
    uint32_t cullCount = 0;
    if (dtzValidOffset(unpackedData, cullA) && cullB > 0 && cullB < 100000) {
        cullOffset = cullA;
        cullCount = cullB;
    } else if (dtzValidOffset(unpackedData, cullB) && cullA > 0 && cullA < 100000) {
        cullOffset = cullB;
        cullCount = cullA;
    }
    if (cullOffset != 0 && cullCount != 0) {
        cullCount = clampRecordCountBySize(cullOffset, 16, cullCount, limit);
        uint64_t cullEnd64 = uint64_t(cullOffset) + uint64_t(cullCount) * 16ull;
        uint32_t cullEnd = uint32_t(std::min<uint64_t>(uint64_t(limit), cullEnd64));
        appendDtzDataBlock(dataBlocksCache, "cull.ipl records", "cull-ipl-16-byte-records", dtzValidOffset(unpackedData, cullA) ? 0x94 : 0x98, cullOffset, cullEnd, 16, cullCount, true, "real cull.ipl range detected by finding which of header 0x94/0x98 is the pointer and which is the count");
    }

    for (uint32_t headerOffset : {0xB8u, 0xBCu}) {
        uint32_t offset = readU32(unpackedData, headerOffset);
        if (!dtzValidOffset(unpackedData, offset) || !looksLikeParticleRow(unpackedData, offset)) continue;
        uint32_t end = inferNextHeaderPointerEnd(unpackedData, offset);
        uint32_t rowSize = 0x54;
        uint32_t count = clampRecordCountBySize(offset, rowSize, 128, end);
        std::ostringstream name;
        name << "particle-style named rows from header " << hexOffset(headerOffset);
        appendDtzDataBlock(dataBlocksCache, name.str(), "particle-named-row-scan", headerOffset, offset, end, rowSize, count, true, "actual content scan: rows begin with an id and a printable particle/effect name such as SPARK; some VCS field names are still generic");
    }

    const uint32_t timecycleHeader=0xB4;
    const uint32_t timecycOffset=readU32(unpackedData,timecycleHeader);
    const uint32_t timecycleSize=((nativePsp?0x2B00u:0x2C80u));
    if(dtzValidOffset(unpackedData,timecycOffset)&&uint64_t(timecycOffset)+timecycleSize<=limit) {
        appendDtzDataBlock(dataBlocksCache,"timecyc.dat native hourly/weather tables","timecyc-native-tables",
            timecycleHeader,timecycOffset,timecycOffset+timecycleSize,0,192,true,"24 hours x 8 weather tables. Byte RGB channels and signed distance arrays.");
    }

    uint32_t weaponOffset = 0;
    uint32_t weaponCount = 0;
    uint32_t weaponScore = 0;
    if (findVcsWeaponBlock(unpackedData, weaponOffset, weaponCount, weaponScore)) {
        std::ostringstream note;
        note << "actual content scan for VCS weapon.dat-style 0x70-byte records; scanner score=" << weaponScore
             << "; header 0xBC can point at other row types on some VCS DTZs";
        appendDtzDataBlock(dataBlocksCache, "weapon.dat real scanned records", "vcs-weapon-0x70-records", 0xBC, weaponOffset, weaponOffset + weaponCount * 0x70u, 0x70, weaponCount, true, note.str());
    }

    if (!leeds2dfxEffectsCache.empty()) {
        uint32_t tableOffset = readU32(unpackedData, 0x58);
        uint32_t count = uint32_t(leeds2dfxEffectsCache.size());
        uint32_t rowSize = 0x40u;
        uint64_t end64 = uint64_t(tableOffset) + uint64_t(count) * uint64_t(rowSize);
        uint32_t end = end64 <= unpackedData.size() ? uint32_t(end64) : uint32_t(unpackedData.size());
        appendDtzDataBlock(
            dataBlocksCache,
            "Leeds GAME.DTZ C2dEffect table",
            "leeds-c2deffect-table",
            0x58,
            tableOffset,
            end,
            rowSize,
            count,
            false,
            "Each effect uses a 64-byte row, located by header fields 0x54 and 0x58. Rows store position, color, effect type, effect settings and the model that owns the effect. Object placements are read separately to place these effects in the world.");
    }

    std::sort(dataBlocksCache.begin(), dataBlocksCache.end(), [](const CDtzDataBlock& left, const CDtzDataBlock& right) {
        if (left.offset != right.offset) return left.offset < right.offset;
        return left.name < right.name;
    });

    for (size_t blockIndex = 0; blockIndex < dataBlocksCache.size(); ++blockIndex) {
        const CDtzDataBlock& block = dataBlocksCache[blockIndex];
        if (block.parser == "object.dat-32-byte-records") appendGenericPreviewFields(unpackedData, dataFieldsCache, blockIndex, block, block.rowCount);
        else if (block.parser == "carcols-rgba-palette") appendCarcolsPaletteFields(unpackedData, dataFieldsCache, blockIndex, block);
        else if (block.parser == "cull-ipl-16-byte-records") appendCullFields(unpackedData, dataFieldsCache, blockIndex, block);
        else if (block.parser == "vcs-pedstats-pointer-table") appendPedstatFields(unpackedData, dataFieldsCache, blockIndex, block);
        else if (block.parser == "particle-named-row-scan") appendParticlePreviewFields(unpackedData, dataFieldsCache, blockIndex, block);
        else if (block.parser == "timecyc-native-tables") appendNativeTimecycleFields(unpackedData,dataFieldsCache,blockIndex,block,nativePsp);
        else if (block.parser == "timecyc-3d-era-36-byte-hourly-rows") appendTimecycFields(unpackedData, dataFieldsCache, blockIndex, block);
        else if (block.parser == "timecyc-real-dword-view") appendTimecycFields(unpackedData, dataFieldsCache, blockIndex, block);
        else if (block.parser == "vcs-weapon-0x70-records") appendVcsWeaponFields(unpackedData, dataFieldsCache, blockIndex, block);
        else if (block.parser == "generic-0xE0-handling-view") appendGenericPreviewFields(unpackedData, dataFieldsCache, blockIndex, block, std::min(block.rowCount, 32u));
        else if (block.parser == "leeds-c2deffect-table") appendLeeds2dfxFields(leeds2dfxEffectsCache, dataFieldsCache, blockIndex, block);
        else if (block.parser == "raw-scanned-header-pointer") appendGenericPreviewFields(unpackedData, dataFieldsCache, blockIndex, block, std::min(block.rowCount, 24u));
    }
    appendDtzBehaviourData(unpackedData, detectedGameVariant == eDtzGameVariant::Vcs, dataBlocksCache, dataFieldsCache);
}

std::vector<int32_t> CDtzArchive::findModelIdsByNames(const std::vector<std::string>& names) const {
    struct Match {
        uint32_t model = UINT32_MAX;
        bool ambiguous = false;
    };
    std::vector<int32_t> result(names.size(), -1);
    std::vector<uint32_t> hashes(names.size(), 0);
    std::map<uint32_t, Match> matches;
    for (size_t index = 0; index < names.size(); ++index) {
        if (names[index].empty()) continue;
        std::string upper = names[index];
        std::transform(upper.begin(), upper.end(), upper.begin(),
            [](unsigned char character) { return char(std::toupper(character)); });
        uLong crc = crc32(0L, Z_NULL, 0);
        crc = crc32(crc, reinterpret_cast<const Bytef*>(upper.data()), static_cast<uInt>(upper.size()));
        hashes[index] = uint32_t(crc) ^ 0xFFFFFFFFu;
        matches.emplace(hashes[index], Match{});
    }
    if (matches.empty()) return result;
    const uint32_t count = readU32(unpackedData, 0x38), table = readU32(unpackedData, 0x3C);
    if (count <= 200000 && table >= 0x20 && uint64_t(table) + uint64_t(count) * 4 <= unpackedData.size()) {
        for (uint32_t index = 0; index < count; ++index) {
            const uint32_t info = readU32(unpackedData, size_t(table) + size_t(index) * 4);
            if (info < 0x20 || uint64_t(info) + 0x20 > unpackedData.size()) continue;
            const auto found = matches.find(readU32(unpackedData, size_t(info) + 8));
            if (found == matches.end()) continue;
            Match& match = found->second;
            if (match.model != UINT32_MAX && match.model != index) match.ambiguous = true;
            else match.model = index;
        }
    }
    for (size_t index = 0; index < names.size(); ++index) {
        if (names[index].empty()) continue;
        const Match& match = matches.at(hashes[index]);
        if (match.ambiguous) continue;
        if (match.model != UINT32_MAX) result[index] = int32_t(match.model);
        else {
            uint32_t model = 0;
            if (findModelIdByName(names[index], model) && model <= uint32_t(INT32_MAX))
                result[index] = int32_t(model);
        }
    }
    return result;
}

bool CDtzArchive::findModelIdByName(const std::string& name, uint32_t& modelId) const {
    if(name.empty())return false;
    std::string upper=name;
    std::transform(upper.begin(),upper.end(),upper.begin(),[](unsigned char c){return char(std::toupper(c));});
    uLong crc=crc32(0L,Z_NULL,0);
    crc=crc32(crc,reinterpret_cast<const Bytef*>(upper.data()),static_cast<uInt>(upper.size()));
    const uint32_t hash=uint32_t(crc)^0xFFFFFFFFu;
    // Buildings and other world models do not necessarily have a standalone
    // DIR entry. Their native model-info table uses the same name CRC.
    const uint32_t count=readU32(unpackedData,0x38),table=readU32(unpackedData,0x3C);
    if(count<=200000&&table>=0x20&&uint64_t(table)+uint64_t(count)*4<=unpackedData.size()) {
        uint32_t selected=UINT32_MAX;
        for(uint32_t index=0;index<count;++index) {
            const uint32_t info=readU32(unpackedData,size_t(table)+size_t(index)*4);
            if(info>=0x20&&uint64_t(info)+0x20<=unpackedData.size()&&readU32(unpackedData,size_t(info)+8)==hash) {
                if(selected!=UINT32_MAX&&selected!=index)return false;
                selected=index;
            }
        }
        if(selected!=UINT32_MAX){modelId=selected;return true;}
    }
    uint32_t selected=UINT32_MAX;
    for(const auto& entry:dirMap) {
        if(entry.streamingIndex==UINT32_MAX||
            (entry.detectedExtension!=".mdl"&&entry.detectedExtension!=".dff"))continue;
        // Resolve the native model hash even when the directory only has a
        // generated hash_XXXXXXXX display name.
        if(entry.nameStoredAsHash&&entry.nameStorageLength==4&&
            uint64_t(entry.nameStorageOffset)+4<=unpackedData.size()&&
            readU32(unpackedData,entry.nameStorageOffset)==hash) {
            if(selected!=UINT32_MAX&&selected!=entry.streamingIndex)return false;
            selected=entry.streamingIndex;
            continue;
        }
        std::string stem=entry.name.substr(0,entry.name.find_last_of('.'));
        std::transform(stem.begin(),stem.end(),stem.begin(),[](unsigned char c){return char(std::toupper(c));});
        if(stem==upper) {
            if(selected!=UINT32_MAX&&selected!=entry.streamingIndex)return false;
            selected=entry.streamingIndex;
        }
    }
    if(selected==UINT32_MAX)return false;
    modelId=selected;return true;
}

bool CDtzArchive::findModelDirEntryByModelId(uint32_t modelId, size_t& outIndex, std::string& outName) const {
    const auto direct = modelDirectoryByStreamingId.find(modelId);
    size_t index;
    if (direct != modelDirectoryByStreamingId.end()) {
        index = direct->second;
    } else {
        const uint32_t count = readU32(unpackedData, 0x38);
        const uint32_t table = readU32(unpackedData, 0x3C);
        const uint64_t field = uint64_t(table) + uint64_t(modelId) * 4u;
        if (modelId >= count || table < 0x20 || field + 4u > unpackedData.size()) return false;
        const uint32_t info = readU32(unpackedData, size_t(field));
        if (info < 0x20 || uint64_t(info) + 12u > unpackedData.size()) return false;
        const auto named = modelDirectoryByNameHash.find(readU32(unpackedData, size_t(info) + 8u));
        if (named == modelDirectoryByNameHash.end() || named->second == SIZE_MAX) return false;
        index = named->second;
    }
    outIndex = index;
    outName = dirMap[index].name;
    return true;
}

bool CDtzArchive::viewDirEntryBytes(size_t dirEntryIndex, std::string_view& bytes, std::string& errorMessage) const {
    bytes = {};
    if (dirEntryIndex >= dirMap.size()) {
        errorMessage = "DIR entry index is out of range.";
        return false;
    }
    if (imgRawData.empty()) {
        errorMessage = "No companion IMG is loaded for this GAME.DTZ.";
        return false;
    }

    const auto& entry = dirMap[dirEntryIndex];
    const uint64_t startByte = entry.byteOffset;
    const uint64_t budgetBytes = entry.byteLength;
    if (entry.imageRangeMismatch || (nativeImageMagic(entry.expectedExtension) &&
        !nativeImageRangeValid(imgRawData, startByte, budgetBytes, entry.expectedExtension))) {
        std::ostringstream message;
        message << "Cannot read '" << entry.name << "' at DTZ sector " << entry.startSector
            << " (IMG sector " << startByte / 2048ull << "): native resource type, declared size, "
            << "or allocation alignment is invalid. " << companionImageStatus;
        errorMessage = message.str();
        return false;
    }
    if (startByte > uint64_t(imgRawData.size())) {
        errorMessage = "DIR entry start sector is outside the loaded IMG.";
        return false;
    }
    if (budgetBytes > uint64_t(std::numeric_limits<size_t>::max())) {
        errorMessage = "DIR entry is too large to extract on this build.";
        return false;
    }
    if (budgetBytes > uint64_t(imgRawData.size()) - startByte) {
        std::ostringstream ss;
        ss << "DIR entry range is truncated in the loaded IMG: requested "
           << budgetBytes << " bytes at offset " << startByte
           << ", but only " << (uint64_t(imgRawData.size()) - startByte) << " bytes remain.";
        errorMessage = ss.str();
        return false;
    }

    const size_t begin = static_cast<size_t>(startByte);
    const size_t length = static_cast<size_t>(budgetBytes);
    bytes = std::string_view(reinterpret_cast<const char*>(imgRawData.data() + begin), length);
    return true;
}

bool CDtzArchive::extractDirEntryBytes(size_t dirEntryIndex, std::vector<uint8_t>& bytes, std::string& errorMessage) const {
    std::string_view view;
    if (!viewDirEntryBytes(dirEntryIndex, view, errorMessage)) return false;
    const auto* begin = reinterpret_cast<const uint8_t*>(view.data());
    bytes.assign(begin, begin + view.size());
    return true;
}

bool CDtzArchive::findDirEntryByStemAndExtension(const std::wstring& stem, const std::vector<std::wstring>& extensions, size_t& outIndex) const {
    std::wstring wantedStem = lowercaseWide(stem);
    std::vector<std::wstring> wantedExtensions;
    wantedExtensions.reserve(extensions.size());
    for (const auto& extension : extensions) wantedExtensions.push_back(lowercaseWide(extension));

    for (size_t index = 0; index < dirMap.size(); ++index) {
        bool asciiMatch = false;
        if (MatchAsciiDtzEntry(dirMap[index].name, wantedStem, wantedExtensions, asciiMatch)) {
            if (asciiMatch) {
                outIndex = index;
                return true;
            }
            continue;
        }
        std::wstring entryName = canonicalDtzDirEntryWideName(asciiWide(dirMap[index].name));
        if (widePathStemLower(entryName) != wantedStem) continue;
        std::wstring entryExtension = widePathExtensionLower(entryName);
        for (const auto& extension : wantedExtensions) {
            if (entryExtension == extension) {
                outIndex = index;
                return true;
            }
        }
    }
    const bool wantsModel = std::find(wantedExtensions.begin(), wantedExtensions.end(), L".mdl") != wantedExtensions.end() ||
        std::find(wantedExtensions.begin(), wantedExtensions.end(), L".dff") != wantedExtensions.end();
    if (wantsModel && !wantedStem.empty() && std::all_of(wantedStem.begin(), wantedStem.end(),
            [](wchar_t c) { return c > 0 && c < 128; })) {
        std::string name;
        name.reserve(wantedStem.size());
        for (wchar_t character : wantedStem) name.push_back(static_cast<char>(character));
        uint32_t id = 0;
        size_t index = 0;
        std::string label;
        if (findModelIdByName(name, id) && findModelDirEntryByModelId(id, index, label)) {
            const auto extension = widePathExtensionLower(asciiWide(label));
            if (std::find(wantedExtensions.begin(), wantedExtensions.end(), extension) != wantedExtensions.end()) {
                outIndex = index;
                return true;
            }
        }
    }
    return false;
}

const std::vector<CDtzHeaderField>& CDtzArchive::headerFields() const { return headers; }
const std::vector<CDtzSectorRecord>& CDtzArchive::sectorRecords() const { return records; }
const std::vector<CDtzResourceHint>& CDtzArchive::resourceHints() const { return hints; }
const std::vector<CDtzDirEntry>& CDtzArchive::dirEntries() const { return dirMap; }
const std::vector<CDtzDataBlock>& CDtzArchive::dataBlocks() const { return dataBlocksCache; }
const std::vector<CDtzDataField>& CDtzArchive::dataFields() const { return dataFieldsCache; }
const std::vector<CDtz2dfxEffect>& CDtzArchive::leeds2dfxEffects() const { return leeds2dfxEffectsCache; }
const std::vector<CDtz2dfxWorldInstance>& CDtzArchive::leeds2dfxWorldInstances() const { return leeds2dfxWorldInstancesCache; }
const std::vector<uint8_t>& CDtzArchive::unpackedBytes() const { return unpackedData; }
const std::wstring& CDtzArchive::sourcePath() const { return path; }
const std::wstring& CDtzArchive::companionDirPath() const { return dirPath; }
const std::wstring& CDtzArchive::companionImgPath() const { return imgPath; }
uint64_t CDtzArchive::companionImgSize() const { return uint64_t(imgRawData.size()); }
bool CDtzArchive::wasCompressedInput() const { return compressedInput; }
bool CDtzArchive::hasCompanionDir() const { return !externalDirMap.empty(); }
bool CDtzArchive::hasCompanionImg() const { return !imgRawData.empty(); }

eDtzGameVariant CDtzArchive::gameVariant() const {
    return detectedGameVariant;
}

CWorld& CDtzArchive::nativeWorld() { return nativeWorldData; }
const CWorld& CDtzArchive::nativeWorld() const { return nativeWorldData; }
void CDtzArchive::bindScriptCollisionWorld(const CScriptWorld* environment) {
    nativeWorldData.scriptEnvironment=environment;
}
bool CDtzArchive::ensureNativeCollision(const CVector& point,std::string& error) {
    if(!std::isfinite(point.x)||!std::isfinite(point.y)||!std::isfinite(point.z)) {
        error="Collision request has non-finite coordinates.";return false;
    }
    if(nativeWorldData.collisionModels.empty()||nativeWorldData.instances.empty()) {
        error="The matching native collision archive is unavailable.";return false;
    }
    // Scene requests can repeat after the map or a building swap already indexed the resident COL sectors.
    const auto& world=nativeWorldData;
    if(world.collisionIndexOwner!=world.instances.data()||world.collisionIndexCount!=world.instances.size()||
        world.collisionIndexModels!=world.collisionModels.size())
        PrepareNativeCollisionIndex(nativeWorldData);
    error.clear();return true;
}
void CDtzArchive::resetBuildingSwaps() {
    ResetBuildingSwaps(nativeWorldData);
    rebuildLeeds2dfxWorldInstances();
}
bool CDtzArchive::replaceBuildingModel(uint64_t worldKey,uint32_t model) {
    const auto instance = std::find_if(nativeWorldData.instances.begin(), nativeWorldData.instances.end(),
        [worldKey](const auto& value) {
            return ((uint64_t(value.poolHeader) << 32) | value.poolIndex) == worldKey;
        });
    if (instance == nativeWorldData.instances.end()) return false;
    if (instance->modelId == model) return true;
    if (!ReplaceNativeBuildingModel(nativeWorldData, worldKey, model)) return false;
    rebuildLeeds2dfxWorldInstances();
    return true;
}
bool CDtzArchive::setNativeInstanceTransform(uint64_t worldKey,const std::array<float,16>& matrix) {
    return SetNativeInstanceTransform(nativeWorldData,worldKey,matrix);
}
size_t CDtzArchive::applyBuildingSwaps(const std::vector<CBuildingSwap>& swaps,
    const std::map<uint32_t,int32_t>& states,std::set<uint32_t>* changedModelIds) {
    CFrameTraceScope timer(VcsSubsystem(eSubsystem::BuildingSwaps));
    std::set<uint32_t> affectedModels;
    const size_t changed=ApplyBuildingSwaps(nativeWorldData,swaps,states,&affectedModels);
    if(!affectedModels.empty()) {
        if(changedModelIds)changedModelIds->insert(affectedModels.begin(),affectedModels.end());
        const bool affectsLights=std::any_of(leeds2dfxEffectsCache.begin(),leeds2dfxEffectsCache.end(),
            [&](const auto& effect) {
                return effect.valid&&effect.hasModelAssociation&&affectedModels.count(uint32_t(effect.modelIndex));
            });
        if(affectsLights)rebuildLeeds2dfxWorldInstances();
    }
    return changed;
}

void CDtzArchive::rebuildNativeWorld() {
    nativeWorldData = {};
    nativeWorldData.nativePsp=isPsp();
    const bool vcs = detectedGameVariant == eDtzGameVariant::Vcs;
    const size_t surfacePointer=0xB0;
    if(unpackedData.size()>=surfacePointer+4) {
        const uint32_t table=readU32(unpackedData,surfacePointer);
        if(table&&uint64_t(table)+36*sizeof(float)<=unpackedData.size()) {
            bool valid=true;
            for(size_t i=0;i<36;++i) {
                const float value=readFloat32(unpackedData,size_t(table)+i*sizeof(float));
                if(!std::isfinite(value)||value<0||value>100)valid=false;
                nativeWorldData.nativeSurfaceAdhesion[i]=value;
            }
            nativeWorldData.nativeSurfaceAdhesionValid=valid;
        }
    }
    std::string error;
    DecodeNativePaths(unpackedData, vcs, nativeWorldData.paths, error);
    DecodeNativeZones(unpackedData, vcs, nativeWorldData.zones, error);
    DecodeNativeInstances(unpackedData, vcs, nativeWorldData.instances,
        &nativeWorldData.nativeCollisionSectors);

    size_t chunks = 0, failed = 0;
    // Each native COL2 chunk starts on an IMG sector boundary and declares its
    // own exact logical size. Read that size rather than a possibly stale DIR
    // allocation; validate the native resource table and every primitive buffer.
    for (size_t offset = 0; offset + 32 <= imgRawData.size(); offset += 2048) {
        if (std::memcmp(imgRawData.data() + offset, "2loc", 4) != 0) continue;
        const uint32_t size = readU32(imgRawData, offset + 8);
        if (size < 32 || size > imgRawData.size() - offset) { ++failed; continue; }
        std::vector<uint8_t> bytes(imgRawData.begin() + offset, imgRawData.begin() + offset + size);
        if (DecodeNativeCol2(bytes, vcs, nativeWorldData.collisionModels, error)) ++chunks;
        else ++failed;
    }
    // Some models carry their collision directly in the resource image.
    if (unpackedData.size() >= 0x40) {
        const uint32_t count = readU32(unpackedData, 0x38), table = readU32(unpackedData, 0x3C);
        const uint32_t limit = uint32_t(std::min<size_t>(unpackedData.size(), UINT32_MAX));
        if (count < 100000 && table >= 0x20 && uint64_t(table) + uint64_t(count)*4 <= limit) {
            for (uint32_t id = 0; id < count; ++id) {
                if (nativeWorldData.collisionModels.count(id)) continue;
                const uint32_t info = readU32(unpackedData, size_t(table)+id*4);
                if (info < 0x20 || uint64_t(info)+0x1C > limit) continue;
                const uint32_t col = readU32(unpackedData, size_t(info)+0x14);
                CColModel model;
                if (col < 0x20 || uint64_t(col)+(0x50u) > limit ||
                    !DecodeNativeCollisionModel(unpackedData, col, limit, vcs, model, error)) continue;
                // Bounds-only models still supply the native CREATE_OBJECT base
                // offset. NDC_MONEYPILE, for example, has no solid primitives.
                nativeWorldData.collisionModels[id] = std::move(model);
            }
        }
    }
    for (const auto& item : nativeWorldData.collisionModels) {
        for (const auto& triangle : item.second.triangles) ++nativeWorldData.surfaces[triangle.surface];
        for (const auto& box : item.second.boxes) ++nativeWorldData.surfaces[box.surface];
        for (const auto& sphere : item.second.spheres) ++nativeWorldData.surfaces[sphere.surface];
    }
    size_t placed = 0;
    for (const auto& instance : nativeWorldData.instances)
        if (nativeWorldData.collisionModels.count(instance.modelId)) ++placed;
    std::ostringstream status;
    status << chunks << " COL2 sections, " << nativeWorldData.collisionModels.size() << " models with physical shape data, " << placed
           << " objects on the map, " << nativeWorldData.surfaces.size() << " surface types";
    if (failed) status << "; " << failed << " unreadable COL2 sections";
    if (!hasCompanionImg()) status << "; matching IMG not loaded";
    PrepareNativeCollisionIndex(nativeWorldData);
    PrepareNativeWater(unpackedData,vcs,nativeWorldData);
    nativeWorldData.collisionStatus = status.str();
    rebuildLeeds2dfxWorldInstances();
}

void CDtzArchive::rememberOriginalUnbackedRanges() {
    originalUnbackedRanges.clear();
    if(imgRawData.empty()) return;
    for(const auto& entry:dirMap) {
        if(entry.sectorCount==0||(uint64_t(entry.startSector)+entry.sectorCount)*2048<=imgRawData.size()) continue;
        originalUnbackedRanges.push_back({entry.streamingIndex,entry.startStorageOffset,entry.countStorageOffset,
            entry.sectorCount,int64_t(entry.startSector)-int64_t((imgRawData.size()+2047)/2048)});
    }
}
size_t CDtzArchive::unbackedStreamCount() const {
    if(imgRawData.empty()) return 0;
    return size_t(std::count_if(dirMap.begin(),dirMap.end(),[&](const CDtzDirEntry& entry) {
        return entry.sectorCount!=0&&(uint64_t(entry.startSector)+entry.sectorCount)*2048>imgRawData.size();
    }));
}

bool CDtzArchive::extractNativeAnimationBank(const std::vector<std::string>& names,
    std::vector<uint8_t>& bytes,std::string& error) const {
    bytes.clear();
    const auto normalized=[](std::string value) {
        std::transform(value.begin(),value.end(),value.begin(),
            [](unsigned char c){return char(std::tolower(c));});
        return value;
    };
    std::set<std::string> required;
    for(const auto& name:names)if(!name.empty())required.insert(normalized(name));
    if(required.empty()) {error="An animation bank requires at least one native clip name.";return false;}
    for(size_t offset=0;offset+32<=imgRawData.size();offset+=2048) {
        if(readU32(imgRawData,offset)!=0x616e696d)continue;
        const uint32_t length=readU32(imgRawData,offset+8);
        if(length<32||length>8u*1024u*1024u||uint64_t(offset)+length>imgRawData.size())continue;
        const auto begin=imgRawData.begin()+offset,end=begin+length;
        const bool containsNames=std::all_of(required.begin(),required.end(),[&](const auto& name) {
            if(std::search(begin,end,name.begin(),name.end(),[](unsigned char a,unsigned char b){
                return std::tolower(a)==std::tolower(b);})==end)return false;
            return true;
        });
        if(!containsNames)continue;
        // Several retail banks reuse short pose names. A substring from one
        // association cannot identify the bank: POSES shares its four emotion
        // clips with an earlier bank but needs its other seventeen clips too.
        // Validate complete clip names in the decoded native directory before
        // allowing the caller to mark this bank resident.
        std::vector<uint8_t> candidate(begin,end);
        CAnimFile decoded;std::string diagnostic;
        if(!decoded.loadFromMemory(candidate,L"native-bank.anim",diagnostic))continue;
        std::set<std::string> available;
        for(const auto& clip:decoded.clips())available.insert(normalized(clip.name));
        if(!std::includes(available.begin(),available.end(),required.begin(),required.end()))continue;
        bytes=std::move(candidate);error.clear();return true;
    }
    error="No native animation bank in the IMG contains all requested clip names.";return false;
}
