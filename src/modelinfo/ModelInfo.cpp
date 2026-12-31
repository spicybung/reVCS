// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "VehiclePaint.h"
#include "NativeMaterialFX.h"
#include "NativeGeometry.h"
#include "PSPVertexUV.h"
#include "src/renderer/Renderware.h"
#include "ModelInfo.h"
#include "src/core/AtomicIo.h"
#include "src/validation/DmaValidator.h"
#include "src/validation/PSPValidator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <cctype>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <map>
#include <limits>
#include <set>
#include <sstream>

static uint32_t modelReadU32(const std::vector<uint8_t>& data, size_t offset) {
    if (offset + 4 > data.size()) return 0;
    return uint32_t(data[offset]) | (uint32_t(data[offset + 1]) << 8) | (uint32_t(data[offset + 2]) << 16) | (uint32_t(data[offset + 3]) << 24);
}

static uint16_t modelReadU16(const std::vector<uint8_t>& data, size_t offset) {
    if (offset + 2 > data.size()) return 0;
    return uint16_t(data[offset]) | (uint16_t(data[offset + 1]) << 8);
}

static int16_t modelReadI16(const std::vector<uint8_t>& data, size_t offset) {
    if (offset + 2 > data.size()) return 0;
    uint16_t raw = uint16_t(data[offset]) | (uint16_t(data[offset + 1]) << 8);
    return static_cast<int16_t>(raw);
}

static float modelReadF32(const std::vector<uint8_t>& data, size_t offset) {
    if (offset + 4 > data.size()) return 0.0f;
    float value = 0.0f;
    std::memcpy(&value, data.data() + offset, 4);
    return value;
}

static std::string modelHex32(uint32_t value) {
    std::ostringstream ss;
    ss << "0x" << std::uppercase << std::hex << std::setw(8) << std::setfill('0') << value;
    return ss.str();
}

static std::string modelHexOffset(size_t value) {
    std::ostringstream ss;
    ss << "0x" << std::uppercase << std::hex << std::setw(6) << std::setfill('0') << value;
    return ss.str();
}

static bool sanePreviewFloat(float value) {
    return std::isfinite(value) && value >= -64.0f && value <= 64.0f;
}

static const char* knownMdlHeaderName(size_t offset) {
    switch (offset) {
    case 0x00: return "sChunkHeader.ident";
    case 0x04: return "sChunkHeader.shrink_or_unknown";
    case 0x08: return "sChunkHeader.fileSize";
    case 0x0C: return "sChunkHeader.localReallocTable";
    case 0x10: return "sChunkHeader.globalReallocTable";
    case 0x14: return "sChunkHeader.relocationEntryCount";
    case 0x18: return "sChunkHeader.ptr2BeforeTexNameList";
    case 0x1C: return "sChunkHeader.allocatedMemory";
    case 0x20: return "payload.slot0 / colModel_or_elementGroup";
    case 0x24: return "payload.slot1 / elementGroup_or_type";
    default: return "sChunkHeader/payload dword";
    }
}

static bool modelPointerLooksValid(const std::vector<uint8_t>& data, uint32_t value) {
    return value >= 0x20 && value + 4 <= data.size() && (value % 4) == 0;
}

static std::string modelLowerAscii(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return value;
}

static bool modelLooksLikeTextureName(const std::string& value) {
    if (value.size() < 3 || value.size() > 64) return false;

    bool hasUnderscore = false;
    bool hasLetter = false;
    bool hasBadChar = false;
    for (char c : value) {
        unsigned char uc = static_cast<unsigned char>(c);
        if (uc < 32 || uc >= 127) {
            hasBadChar = true;
            break;
        }
        if (std::isalpha(uc)) hasLetter = true;
        if (c == '_') hasUnderscore = true;
        if (!(std::isalnum(uc) || c == '_' || c == '-' || c == '.')) {
            hasBadChar = true;
            break;
        }
    }
    if (hasBadChar || !hasLetter) return false;

    std::string lower = modelLowerAscii(value);
    static const char* rejectedExact[] = {
        "root", "pivots", "pelvis", "spine", "spine1", "neck", "head", "jaw", "l_calf", "r_calf",
        "l_foot", "r_foot", "l_toe0", "r_toe0", "l_hand", "r_hand", "l_finger", "r_finger",
        "scene_root", "male_base", "female_base", "object", "clump", "atomic", "geometry"
    };
    for (const char* rejected : rejectedExact) {
        if (lower == rejected) return false;
    }

    if (lower.find("bip01") != std::string::npos) return false;
    if (lower.find("dummy") != std::string::npos) return false;
    if (lower.find("bone") != std::string::npos) return false;
    if (lower.find("frame") != std::string::npos) return false;

    return hasUnderscore || lower.find("tex") != std::string::npos || lower.find("skin") != std::string::npos || lower.find("head") != std::string::npos || lower.find("body") != std::string::npos;
}

static std::string modelFileNameFromPath(const std::wstring& filePath) {
    size_t slash = filePath.find_last_of(L"\\/");
    std::wstring wideName = (slash == std::wstring::npos) ? filePath : filePath.substr(slash + 1);
    std::string name;
    name.reserve(wideName.size());
    for (wchar_t ch : wideName) name.push_back(ch >= 0 && ch <= 127 ? char(ch) : '?');
    return modelLowerAscii(name);
}

static bool modelContainsAsciiLower(const std::vector<uint8_t>& data, const char* needle) {
    const size_t length = std::strlen(needle);
    if (!length || length > data.size()) return false;

    const uint8_t first = uint8_t(*needle);
    const uint8_t uppercase = first >= 'a' && first <= 'z' ? uint8_t(first - 'a' + 'A') : first;
    const uint8_t* end = data.data() + data.size() - length + 1;
    for (const uint8_t initial : {first, uppercase}) {
        const uint8_t* current = data.data();
        while (current < end) {
            current = static_cast<const uint8_t*>(std::memchr(current, initial, size_t(end - current)));
            if (!current) break;
            size_t index = 1;
            for (; index < length; ++index) {
                uint8_t value = current[index];
                if (value >= 'A' && value <= 'Z') value = uint8_t(value - 'A' + 'a');
                if (value != uint8_t(needle[index])) break;
            }
            if (index == length) return true;
            ++current;
        }
        if (first == uppercase) break;
    }
    return false;
}

template <size_t N>
static bool modelHasAsciiHints(const std::vector<uint8_t>& data, const char* const (&hints)[N], unsigned required) {
    for (const char* hint : hints) {
        if (modelContainsAsciiLower(data, hint) && --required == 0) return true;
    }
    return false;
}

static bool modelIsNativeAtomicTag(uint32_t value) {
    return value == 0x0004AA01u || value == 0x0000AA01u ||
        value == 0x01050001u || value == 0x01000001u ||
        ((value & 0xFFFF00FFu) == 0x00040001u);
}

static std::string classifySectionId(uint32_t value) {
    if (value == 0xAAAAAAAAu) return "";
    if (value == 0x0000AA02u || value == 0x00000002u) return "Clump";
    if (modelIsNativeAtomicTag(value)) return "Atomic";
    if (value == 0x0180AA00u || value == 0x0003AA00u || value == 0x0C000000u || ((value & 0xFF0000FFu) == 0x01000000u)) return "RslNode1";
    if (value == 0x0380AA00u || value == 0x0003AA80u || value == 0x0380AA80u || ((value & 0xFF0000FFu) == 0x03000000u)) return "RslNode2";
    if (value == 0x0003AA01u || value == 0x0003AA02u || value == 0x0380AA01u || value == 0x0380AA02u) return "RslNode3";
    return "";
}

static std::string sectionValueBytes(uint32_t value) {
    std::ostringstream ss;
    ss << std::uppercase << std::hex << std::setfill('0')
       << std::setw(2) << ((value >> 0) & 0xFF) << ' '
       << std::setw(2) << ((value >> 8) & 0xFF) << ' '
       << std::setw(2) << ((value >> 16) & 0xFF) << ' '
       << std::setw(2) << ((value >> 24) & 0xFF);
    return ss.str();
}

static std::string mdlSectionMeaning(uint32_t value) {
    switch (value) {
    case 0x0000AA02u: return "RslElementGroup / Clump";
    case 0x00000002u: return "RslElementGroup / Clump";
    case 0x0004AA01u: return "RslElement / Atomic";
    case 0x01050001u: return "PSP RslElement / Atomic";
    case 0x01000001u: return "PSP RslElement / hidden Atomic";
    case 0x0000AA01u: return "RslElement / Atomic variant";
    case 0x0180AA00u: return "RslNode1 / Frame";
    case 0x0C000000u: return "RslNode / Frame";
    case 0x0003AA00u: return "RslNode1 / Frame variant";
    case 0x0380AA00u: return "RslNode2 / Frame with hierarchy/name extension";
    case 0x0003AA80u: return "RslNode2 / Frame variant";
    case 0x0380AA80u: return "RslNode2 / Frame variant";
    case 0x0003AA01u:
    case 0x0003AA02u:
    case 0x0380AA01u:
    case 0x0380AA02u: return "RslNode3 / Geometry-frame extension candidate";
    default: return "";
    }
}

static void addField(std::vector<CModelField>& fields, const std::string& group, const std::string& name, uint32_t offset, uint32_t value, const std::string& note);

static void addMatrixFields(const std::vector<uint8_t>& data, std::vector<CModelField>& fields, const std::string& group, uint32_t matrixOffset, const std::string& prefix) {
    static const char* rowNames[4] = {"right", "up", "at", "pos"};
    for (uint32_t row = 0; row < 4; ++row) {
        uint32_t base = matrixOffset + row * 0x10;
        if (base + 0x10 > data.size()) break;
        std::ostringstream note;
        note << prefix << '.' << rowNames[row] << " = ("
             << modelReadF32(data, base + 0x00) << ", "
             << modelReadF32(data, base + 0x04) << ", "
             << modelReadF32(data, base + 0x08) << ", "
             << modelReadF32(data, base + 0x0C) << ")";
        addField(fields, group, std::string(prefix) + "." + rowNames[row], base, modelReadU32(data, base), note.str());
    }
}

static bool looksLikeClumpAt(const std::vector<uint8_t>& data, uint32_t offset) {
    if (!modelPointerLooksValid(data, offset)) return false;
    uint32_t value = modelReadU32(data, offset);
    return value == 0x0000AA02u || value == 0x00000002u;
}

static bool looksLikeAtomicAt(const std::vector<uint8_t>& data, uint32_t offset) {
    if (!modelPointerLooksValid(data, offset)) return false;
    uint32_t value = modelReadU32(data, offset);
    return modelIsNativeAtomicTag(value);
}

static bool modelIsNativeVehicleAtomicTag(uint32_t value) {
    return modelIsNativeAtomicTag(value) ||
        ((value & 0xFFFF00FFu) == 0x00000001u && (value & 0x0000FF00u) != 0u);
}

static std::set<uint32_t> nativeVehicleAtomics(const std::vector<uint8_t>& data) {
    std::set<uint32_t> atomics;
    if (data.size() < 0x2cu || modelReadU32(data, 0u) != 0x006d646cu) return atomics;
    const uint32_t clump = modelReadU32(data, 0x20u);
    if (!looksLikeClumpAt(data, clump) || uint64_t(clump) + 16u > data.size()) return atomics;
    const uint32_t head = clump + 8u;
    uint32_t link = modelReadU32(data, head);
    while (link != head) {
        if (link < 0x1cu || uint64_t(link) + 8u > data.size() || atomics.size() >= 4096u) return {};
        const uint32_t atomic = link - 0x1cu;
        if (!modelIsNativeVehicleAtomicTag(modelReadU32(data, atomic)) || modelReadU32(data, atomic + 0x18u) != clump ||
            !atomics.insert(atomic).second) return {};
        link = modelReadU32(data, link);
    }
    const uint32_t count = modelReadU32(data, 0x24u);
    const uint32_t table = modelReadU32(data, 0x28u);
    if (count > 8u || (count && (!table || uint64_t(table) + uint64_t(count) * 4u > data.size()))) return {};
    for (uint32_t index = 0; index < count; ++index) {
        const uint32_t atomic = modelReadU32(data, size_t(table) + size_t(index) * 4u);
        if (uint64_t(atomic) + 0x38u > data.size() || !modelIsNativeVehicleAtomicTag(modelReadU32(data, atomic))) return {};
        atomics.insert(atomic);
    }
    return atomics;
}

static void addField(std::vector<CModelField>& fields, const std::string& group, const std::string& name, uint32_t offset, uint32_t value, const std::string& note) {
    fields.push_back({group, name, offset, value, note});
}

static void addFloatField(const std::vector<uint8_t>& data, std::vector<CModelField>& fields,
                          const std::string& group, const std::string& name, uint32_t offset,
                          const std::string& note = "") {
    if (size_t(offset) + 4u > data.size()) return;
    std::ostringstream fullNote;
    fullNote << "float=" << modelReadF32(data, offset);
    if (!note.empty()) fullNote << "; " << note;
    addField(fields, group, name, offset, modelReadU32(data, offset), fullNote.str());
}

static void addU16Field(const std::vector<uint8_t>& data, std::vector<CModelField>& fields,
                        const std::string& group, const std::string& name, uint32_t offset,
                        const std::string& note = "") {
    if (size_t(offset) + 2u > data.size()) return;
    addField(fields, group, name, offset, modelReadU16(data, offset), note);
}

static void addPointerField(const std::vector<uint8_t>& data, std::vector<CModelField>& fields, const std::string& group, const std::string& name, uint32_t offset, const std::string& note) {
    uint32_t value = modelReadU32(data, offset);
    std::string fullNote = note;
    if (modelPointerLooksValid(data, value)) {
        if (!fullNote.empty()) fullNote += "; ";
        fullNote += "valid file offset -> first dword " + modelHex32(modelReadU32(data, value));
    }
    addField(fields, group, name, offset, value, fullNote);
}

void CModelFile::detectModelKind() {
    kind = eModelKind::Unknown;
    if (data.size() < 0x28) return;

    if (data.size() >= 4 && data[0] == 'M' && data[1] == 'G' && data[2] == 0 && data[3] == 0) {
        kind = eModelKind::VehicleModel;
        return;
    }

    uint32_t collisionPointer = modelReadU32(data, 0x20);
    uint32_t clumpPointer = modelReadU32(data, 0x24);

    // # CUT files store the clump itself at +0x20, not a pointer to it. Check its first linked atomic so a filename cannot change the family.
    if (modelReadU32(data, 0) == 0x006d646cu && looksLikeClumpAt(data, 0x20u)) {
        const uint32_t link = modelReadU32(data, 0x28u);
        if (link >= 0x1cu && looksLikeAtomicAt(data, link - 0x1cu) &&
            modelReadU32(data, link - 4u) == 0x20u) {
            kind = eModelKind::CutsceneModel;
            return;
        }
    }

    if (modelReadU32(data, 0) == 0x006d646cu &&
        looksLikeClumpAt(data, collisionPointer) && NativeVehicleExtraCount(data) >= 0) {
        kind = eModelKind::VehicleModel;
        return;
    }

    if (modelReadU32(data, 0) == 0x006d646cu && looksLikeAtomicAt(data, collisionPointer) &&
        uint64_t(collisionPointer) + 0x38u <= data.size() &&
        modelReadU32(data, size_t(collisionPointer) + 0x18u) == 0u &&
        modelReadU32(data, size_t(collisionPointer) + 0x2cu) == 0u) {
        kind = eModelKind::SimpleModel;
        return;
    }

    bool hasCollision = modelPointerLooksValid(data, collisionPointer);
    bool hasClump = modelPointerLooksValid(data, clumpPointer);

    uint32_t atomicCount = 0;
    uint32_t clumpCount = 0;
    uint32_t rslNodeCount = 0;
    uint32_t rslNode2Count = 0;
    uint32_t aaTaggedCount = 0;

    for (size_t offset = 0; offset + 4 <= data.size(); offset += 4) {
        uint32_t value = modelReadU32(data, offset);
        if (modelIsNativeAtomicTag(value)) atomicCount++;
        if (value == 0x0000AA02u || value == 0x00000002u) clumpCount++;
        if (value == 0x0003AA00u || value == 0x0380AA00u || value == 0x0003AA80u || value == 0x0380AA80u || value == 0x0C000000u || ((value & 0xFF0000FFu) == 0x01000000u) || ((value & 0xFF0000FFu) == 0x03000000u)) rslNodeCount++;
        if (value == 0x0380AA00u || value == 0x0003AA80u || value == 0x0380AA80u) rslNode2Count++;
        if ((value & 0x0000FF00u) == 0x0000AA00u || (value & 0x00FF0000u) == 0x00AA0000u) aaTaggedCount++;
    }

    static const char* const pedHints[] = {
        "scene_root", "pelvis", "spine", "spine1", "neck", "head", "jaw",
        "upperarm", "forearm", "hand", "thigh", "calf", "foot", "male_base", "female_base"
    };

    static const char* const vehicleHints[] = {
        "chassis", "wheel", "bonnet", "boot", "door", "bump_front", "bump_rear",
        "windscreen", "exhaust", "ped_frontseat", "ped_backseat", "wing_l", "wing_r"
    };

    std::string lowerFileName = modelFileNameFromPath(path);
    bool cutsceneNameHint = lowerFileName.rfind("cs", 0) == 0 || lowerFileName.find("/cs") != std::string::npos || lowerFileName.find("\\cs") != std::string::npos;

    bool skeletalBySections = rslNodeCount >= 2 && rslNode2Count >= 1 && atomicCount >= 1 && clumpCount >= 1;
    const bool needsSkeletalHints = cutsceneNameHint || !skeletalBySections;
    const bool skeletalByNames = needsSkeletalHints && modelHasAsciiHints(data, pedHints, 3);
    const unsigned vehicleHintsRequired = atomicCount >= 3 && rslNodeCount >= 3 ? 1 : 3;

    if (cutsceneNameHint && skeletalByNames) kind = eModelKind::CutsceneModel;
    else if (modelHasAsciiHints(data, vehicleHints, vehicleHintsRequired)) kind = eModelKind::VehicleModel;
    else if (cutsceneNameHint && rslNodeCount >= 4) kind = eModelKind::CutsceneModel;
    else if (skeletalByNames || skeletalBySections) kind = eModelKind::PedModel;
    else if (cutsceneNameHint) kind = eModelKind::CutsceneModel;
    else if (hasClump || hasCollision || atomicCount >= 1 || clumpCount >= 1 || aaTaggedCount >= 1) kind = eModelKind::SimpleModel;
    else kind = eModelKind::Unknown;
}

bool CModelFile::hasNativePs2PreviewGeometry(const std::vector<uint8_t>& bytes) {
    constexpr uint64_t maxModelBytes = 1024ull * 1024ull * 1024ull;
    if (bytes.size() < 4u || uint64_t(bytes.size()) > maxModelBytes ||
        modelReadU32(bytes, 0u) != 0x006D646Cu) return false;
    if (!ValidatePs2DmaTlb(bytes, "recovered.mdl").safe()) return false;
    CModelFile model;
    model.path = L"recovered.mdl";
    model.data = bytes;
    if (model.parseDesktopRwDff())
        return !model.previewPoints().empty() && !model.previewTriangles().empty();
    model.detectModelKind();
    model.collectPreviewPoints();
    return !model.previewPoints().empty() && !model.previewTriangles().empty();
}

static void prepareWeaponEnvironmentNormals(std::vector<CModelPoint>& points,
    const std::vector<CModelTriangle>& triangles) {
    if (std::none_of(points.begin(), points.end(),
            [](const auto& point) { return !point.hasNormal; })) return;
    std::vector<std::array<double, 3>> sums(points.size());
    for (const auto& face : triangles) {
        if (face.a >= points.size() || face.b >= points.size() || face.c >= points.size()) continue;
        const auto& a = points[face.a];
        const auto& b = points[face.b];
        const auto& c = points[face.c];
        const double ux = double(b.x) - a.x, uy = double(b.y) - a.y, uz = double(b.z) - a.z;
        const double vx = double(c.x) - a.x, vy = double(c.y) - a.y, vz = double(c.z) - a.z;
        const double x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx;
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) continue;
        for (auto index : {face.a, face.b, face.c}) {
            sums[index][0] += x;
            sums[index][1] += y;
            sums[index][2] += z;
        }
    }
    for (size_t index = 0; index < points.size(); ++index) {
        auto& point = points[index];
        if (point.hasNormal) continue;
        const auto& sum = sums[index];
        const double length = std::sqrt(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
        if (!(length > 0.0) || !std::isfinite(length)) continue;
        point.nx = float(sum[0] / length);
        point.ny = float(sum[1] / length);
        point.nz = float(sum[2] / length);
        // # A prelit vertex still uses its original diffuse color on PSP and PS2.
        point.hasEnvironmentNormal = true;
    }
}

bool CModelFile::loadFromMemory(const std::vector<uint8_t>& bytes, const std::wstring& displayPath, std::string& errorMessage) {
    constexpr uint64_t maxModelBytes = 1024ull * 1024ull * 1024ull;
    if (uint64_t(bytes.size()) > maxModelBytes) {
        errorMessage = "Model data is too large to inspect safely.";
        return false;
    }
    if (bytes.size() >= 4u && modelReadU32(bytes, 0u) == 0x006D646Cu &&
        !ModelUsesPspMdl(bytes)) {
        const auto packets = ValidatePs2DmaTlb(bytes,
            std::filesystem::path(displayPath).u8string());
        if (!packets.safe()) {
            errorMessage = packets.firstError();
            return false;
        }
    }
    path = displayPath;
    data = bytes;
    emptyDraft = false;
    parse();
    if (std::find(materialEnvironmentNames.begin(), materialEnvironmentNames.end(), "chromeenv")
            != materialEnvironmentNames.end())
        prepareWeaponEnvironmentNormals(points, triangles);
    errorMessage.clear();
    return true;
}

bool CModelFile::loadFromFile(const std::wstring& filePath, std::string& errorMessage) {
    std::ifstream file(std::filesystem::path(filePath), std::ios::binary);
    if (!file) {
        errorMessage = "Could not open MDL file.";
        return false;
    }
    file.seekg(0, std::ios::end);
    std::streamoff size = file.tellg();
    file.seekg(0, std::ios::beg);
    if (size < 0) {
        errorMessage = "Could not determine model file size.";
        return false;
    }
    constexpr uint64_t maxModelBytes = 1024ull * 1024ull * 1024ull;
    if (uint64_t(size) > maxModelBytes || uint64_t(size) > uint64_t((std::numeric_limits<std::streamsize>::max)())) {
        errorMessage = "Model file is too large to inspect safely.";
        return false;
    }
    std::vector<uint8_t> bytes(size_t(size), uint8_t(0));
    if (!bytes.empty()) file.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(size));
    if (!file && size != 0) {
        errorMessage = "Could not read full MDL file.";
        return false;
    }
    return loadFromMemory(bytes, filePath, errorMessage);
}

bool CModelFile::loadNativeVehicleFromMemory(const std::vector<uint8_t>& bytes,
    const std::wstring& displayPath, std::string& errorMessage) {
    if (bytes.size() < 0x2Cu || modelReadU32(bytes, 0) != 0x006D646Cu ||
        !looksLikeClumpAt(bytes, modelReadU32(bytes, 0x20u)) ||
        NativeVehicleExtraCount(bytes) < 0) {
        errorMessage = "The vehicle MDL is missing its model or has an invalid list of parts.";
        return false;
    }
    if (!loadFromMemory(bytes, displayPath, errorMessage)) return false;
    parse(eModelKind::VehicleModel);
    return true;
}

static void storeNativeNormal(CModelPoint& p,float x,float y,float z){
    float length=std::sqrt(x*x+y*y+z*z);
    p.hasNormal=std::isfinite(length)&&length>1e-6f;
    if(p.hasNormal){p.nx=x/length;p.ny=y/length;p.nz=z/length;}
}
static void transformNativeNormal(CModelPoint& out,const CModelPoint& p,const float* m){
    TransformPs2ModelNormal(out,p,m);
    if(!p.hasNormal)return;
    float ax=m[0],ay=m[1],az=m[2],bx=m[4],by=m[5],bz=m[6],cx=m[8],cy=m[9],cz=m[10];
    float determinant=ax*(by*cz-bz*cy)-bx*(ay*cz-az*cy)+cx*(ay*bz-az*by);
    if(std::fabs(determinant)<1e-12f)return;
    storeNativeNormal(out,((by*cz-bz*cy)*p.nx+(cy*az-cz*ay)*p.ny+(ay*bz-az*by)*p.nz)/determinant,
        ((bz*cx-bx*cz)*p.nx+(cz*ax-cx*az)*p.ny+(az*bx-ax*bz)*p.nz)/determinant,
        ((bx*cy-by*cx)*p.nx+(cx*ay-cy*ax)*p.ny+(ax*by-ay*bx)*p.nz)/determinant);
}

struct CPreviewTransform {
    bool valid = false;
    float sx = 1.0f;
    float sy = 1.0f;
    float sz = 1.0f;
    float tx = 0.0f;
    float ty = 0.0f;
    float tz = 0.0f;
};

static bool previewFiniteReasonable(float value, float limit);

struct CGeometryPartEntry {
    uint32_t stripOffset = 0;
    uint32_t materialIndex = 0xFFFFFFFFu;
    float uvScaleU = 1.0f, uvScaleV = 1.0f;
};

struct CGeometryLayout {
    bool valid = false;
    uint32_t atomicOffset = 0;
    uint32_t frameOffset = 0;
    uint32_t geometryOffset = 0;
    uint32_t geoStart = 0;
    uint32_t geoEnd = 0;
    uint32_t materialCount = 0;
    std::string frameName;
    CPreviewTransform transform;
    std::vector<std::string> materialTextureNames;
    std::vector<CGeometryPartEntry> parts;
};

static std::string readModelCStringAt(const std::vector<uint8_t>& data, uint32_t offset, size_t maxLength = 96) {
    if (offset == 0 || offset >= data.size()) return std::string();
    std::string value;
    for (size_t index = 0; index < maxLength && offset + index < data.size(); ++index) {
        unsigned char ch = data[size_t(offset) + index];
        if (ch == 0) break;
        if (ch < 32 || ch >= 127) return std::string();
        value.push_back(char(ch));
    }
    return value;
}

static bool modelPointLooksReasonable(const CModelPoint& point, float limit) {
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z) && point.x >= -limit && point.x <= limit && point.y >= -limit && point.y <= limit && point.z >= -limit && point.z <= limit;
}

static std::string readLeedsFrameName(const std::vector<uint8_t>& bytes,uint32_t frame) {
    if(frame<0x20u||uint64_t(frame)+0xA8u>bytes.size())return {};
    if(uint64_t(frame)+0xACu<=bytes.size()) {
        const uint32_t vcsName=modelReadU32(bytes,size_t(frame)+0xA8u);
        if(vcsName>=0x20u) {
            auto name=readModelCStringAt(bytes,vcsName);
            if(!name.empty())return name;
        }
    }
    return {};
}

static CModelPoint readModelMatrixPosition(const std::vector<uint8_t>& data, uint32_t matrixOffset) {
    CModelPoint point;
    point.x = modelReadF32(data, size_t(matrixOffset) + 0x30);
    point.y = modelReadF32(data, size_t(matrixOffset) + 0x34);
    point.z = modelReadF32(data, size_t(matrixOffset) + 0x38);
    return point;
}

struct CModelMatrix {
    std::array<float, 16> m = {};
    bool valid = false;
};

static CModelMatrix identityModelMatrix() {
    CModelMatrix matrix;
    matrix.valid = true;
    matrix.m[0] = 1.0f;
    matrix.m[5] = 1.0f;
    matrix.m[10] = 1.0f;
    matrix.m[15] = 1.0f;
    return matrix;
}

static CModelMatrix readModelMatrix(const std::vector<uint8_t>& data, uint32_t matrixOffset) {
    CModelMatrix matrix;
    if (size_t(matrixOffset) + 0x40 > data.size()) return matrix;

    for (size_t column = 0; column < 4; ++column) {
        for (size_t axis = 0; axis < 3; ++axis) {
            const size_t index = column * 4u + axis;
            const float value = modelReadF32(data, size_t(matrixOffset) + index * 4u);
            if (!std::isfinite(value) || std::fabs(value) > 10000.0f) return {};
            matrix.m[index] = value;
        }
    }
    matrix.m[15] = 1.0f;
    matrix.valid = true;
    return matrix;
}

static CModelMatrix multiplyModelMatrix(const CModelMatrix& parent, const CModelMatrix& local) {
    if (!parent.valid) return local;
    if (!local.valid) return parent;

    CModelMatrix result;
    result.valid = true;
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            result.m[size_t(column) * 4u + size_t(row)] =
                parent.m[0 * 4 + row] * local.m[size_t(column) * 4u + 0] +
                parent.m[1 * 4 + row] * local.m[size_t(column) * 4u + 1] +
                parent.m[2 * 4 + row] * local.m[size_t(column) * 4u + 2] +
                parent.m[3 * 4 + row] * local.m[size_t(column) * 4u + 3];
        }
    }
    return result;
}

// # Native RSL matrices store flags in the fourth component of each vector.
static CModelMatrix affineModelMatrix(CModelMatrix matrix) {
    matrix.m[3] = matrix.m[7] = matrix.m[11] = 0.0f;
    matrix.m[15] = 1.0f;
    return matrix;
}

static CModelMatrix inverseModelAffine(const CModelMatrix& input) {
    if (!input.valid) return {};
    const auto& m = input.m;
    const double a=m[0], b=m[4], c=m[8], d=m[1], e=m[5], f=m[9],
                 g=m[2], h=m[6], i=m[10];
    const double determinant=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if (!std::isfinite(determinant) || std::abs(determinant)<1e-12) return {};
    auto r=identityModelMatrix();
    r.m[0]=float((e*i-f*h)/determinant); r.m[4]=float((c*h-b*i)/determinant); r.m[8]=float((b*f-c*e)/determinant);
    r.m[1]=float((f*g-d*i)/determinant); r.m[5]=float((a*i-c*g)/determinant); r.m[9]=float((c*d-a*f)/determinant);
    r.m[2]=float((d*h-e*g)/determinant); r.m[6]=float((b*g-a*h)/determinant); r.m[10]=float((a*e-b*d)/determinant);
    for (size_t row=0; row<3; ++row)
        r.m[12+row]=-(r.m[row]*m[12]+r.m[4+row]*m[13]+r.m[8+row]*m[14]);
    for (float value:r.m) if (!std::isfinite(value)) return {};
    return r;
}

bool NativeFrameMatrixRelativeToParent(const std::vector<uint8_t>& bytes,
    uint32_t frame, uint32_t referenceParent, std::array<float, 16>& output) {
    output = {};
    const auto validFrame = [&](uint32_t offset) {
        if (!offset || uint64_t(offset) + 0x90u > bytes.size()) return false;
        const auto kind = classifySectionId(modelReadU32(bytes, offset));
        return kind == "RslNode1" || kind == "RslNode2" || kind == "RslNode3";
    };
    if (!validFrame(frame) || (referenceParent && !validFrame(referenceParent))) return false;
    const auto ascend = [&](uint32_t& current, CModelMatrix& composed) {
        if (!validFrame(current)) return false;
        const auto local = affineModelMatrix(readModelMatrix(bytes, current + 0x10u));
        if (!local.valid || !inverseModelAffine(local).valid) return false;
        composed = multiplyModelMatrix(local, composed);
        current = modelReadU32(bytes, current + 4u);
        return std::all_of(composed.m.begin(), composed.m.end(), [](float value) { return std::isfinite(value); });
    };
    auto mesh = identityModelMatrix();
    std::map<uint32_t, CModelMatrix> meshAncestors;
    while (frame != referenceParent) {
        if (!frame) break;
        if (meshAncestors.size() >= 4096u || !meshAncestors.emplace(frame, mesh).second ||
            !ascend(frame, mesh)) return false;
    }
    if (frame == referenceParent) {
        output = mesh.m;
        return true;
    }

    // # Some cutscene meshes are on a separate branch beside the skeleton's reference frame. Express both transforms in their common frame.
    auto reference = identityModelMatrix();
    std::set<uint32_t> visited;
    while (referenceParent) {
        const auto common = meshAncestors.find(referenceParent);
        if (common != meshAncestors.end()) {
            const auto inverse = inverseModelAffine(reference);
            if (!inverse.valid) return false;
            const auto relative = multiplyModelMatrix(inverse, common->second);
            if (!inverseModelAffine(relative).valid) return false;
            output = relative.m;
            return true;
        }
        if (visited.size() >= 4096u || !visited.insert(referenceParent).second ||
            !ascend(referenceParent, reference)) return false;
    }
    return false;
}

static CModelPoint matrixModelPosition(const CModelMatrix& matrix) {
    return CModelPoint{matrix.m[12], matrix.m[13], matrix.m[14]};
}

static CModelPoint transformModelPoint(const CModelMatrix& matrix,
    const CModelPoint& point, bool pspNormals = false) {
    if (!matrix.valid) return point;
    CModelPoint out;
    out.x = matrix.m[0] * point.x + matrix.m[4] * point.y + matrix.m[8] * point.z + matrix.m[12];
    out.y = matrix.m[1] * point.x + matrix.m[5] * point.y + matrix.m[9] * point.z + matrix.m[13];
    out.z = matrix.m[2] * point.x + matrix.m[6] * point.y + matrix.m[10] * point.z + matrix.m[14];
    if (pspNormals && point.hasNormal) {
        storeNativeNormal(out,
            matrix.m[0] * point.nx + matrix.m[4] * point.ny + matrix.m[8] * point.nz,
            matrix.m[1] * point.nx + matrix.m[5] * point.ny + matrix.m[9] * point.nz,
            matrix.m[2] * point.nx + matrix.m[6] * point.ny + matrix.m[10] * point.nz);
    } else transformNativeNormal(out,point,matrix.m.data());
    return out;
}

static bool matrixModelRotationToQuat(const CModelMatrix& matrix, float& x, float& y, float& z, float& w) {
    x = 0.0f;
    y = 0.0f;
    z = 0.0f;
    w = 1.0f;

    if (!matrix.valid) return false;

    // # RSL/Rw matrices here are stored as right/up/at/pos vectors. Treat right/up/at as the 3x3 basis columns.
    float m00 = matrix.m[0];
    float m01 = matrix.m[4];
    float m02 = matrix.m[8];

    float m10 = matrix.m[1];
    float m11 = matrix.m[5];
    float m12 = matrix.m[9];

    float m20 = matrix.m[2];
    float m21 = matrix.m[6];
    float m22 = matrix.m[10];

    float trace = m00 + m11 + m22;
    if (trace > 0.0f) {
        float s = std::sqrt(trace + 1.0f) * 2.0f;
        if (s <= 0.00001f) return false;
        w = 0.25f * s;
        x = (m21 - m12) / s;
        y = (m02 - m20) / s;
        z = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        if (s <= 0.00001f) return false;
        w = (m21 - m12) / s;
        x = 0.25f * s;
        y = (m01 + m10) / s;
        z = (m02 + m20) / s;
    } else if (m11 > m22) {
        float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        if (s <= 0.00001f) return false;
        w = (m02 - m20) / s;
        x = (m01 + m10) / s;
        y = 0.25f * s;
        z = (m12 + m21) / s;
    } else {
        float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        if (s <= 0.00001f) return false;
        w = (m10 - m01) / s;
        x = (m02 + m20) / s;
        y = (m12 + m21) / s;
        z = 0.25f * s;
    }

    float length = std::sqrt(x * x + y * y + z * z + w * w);
    if (!std::isfinite(length) || length < 0.00001f) {
        x = 0.0f;
        y = 0.0f;
        z = 0.0f;
        w = 1.0f;
        return false;
    }

    x /= length;
    y /= length;
    z /= length;
    w /= length;
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::isfinite(w);
}

static CModelPoint pointAdd(const CModelPoint& a, const CModelPoint& b) {
    return CModelPoint{a.x + b.x, a.y + b.y, a.z + b.z};
}

static CModelPoint pointSub(const CModelPoint& a, const CModelPoint& b) {
    return CModelPoint{a.x - b.x, a.y - b.y, a.z - b.z};
}

static CModelPoint pointMul(const CModelPoint& a, float scale) {
    return CModelPoint{a.x * scale, a.y * scale, a.z * scale};
}

static const std::vector<std::string>& canonicalPedBoneNames() {
    static const std::vector<std::string> names = {
        "scene_root", "pivots", "male_base", "pelvis", "spine", "spine1", "neck", "head", "jaw",
        "l_clavicle", "l_upperarm", "l_forearm", "l_hand", "l_finger",
        "r_clavicle", "r_upperarm", "r_forearm", "r_hand", "r_finger",
        "l_thigh", "l_calf", "l_foot", "l_toe0",
        "r_thigh", "r_calf", "r_foot", "r_toe0"
    };
    return names;
}

static bool isKnownPedBoneName(const std::string& lower) {
    const auto& names = canonicalPedBoneNames();
    for (const std::string& name : names) {
        if (lower == name) return true;
    }

    if (lower == "female_base") return true;
    if (lower == "root") return true;
    if (lower == "base") return true;
    if (lower.find("pelvis") != std::string::npos) return true;
    if (lower.find("spine") != std::string::npos) return true;
    if (lower.find("head") != std::string::npos) return true;
    if (lower.find("jaw") != std::string::npos) return true;
    if (lower.find("neck") != std::string::npos) return true;
    if (lower.find("upperarm") != std::string::npos) return true;
    if (lower.find("forearm") != std::string::npos) return true;
    if (lower.find("clavicle") != std::string::npos) return true;
    if (lower.find("thigh") != std::string::npos) return true;
    if (lower.find("calf") != std::string::npos) return true;
    if (lower.find("foot") != std::string::npos) return true;
    if (lower.find("toe") != std::string::npos) return true;
    if (lower.find("finger") != std::string::npos) return true;
    if (lower == "l_hand" || lower == "r_hand") return true;
    return false;
}

struct CModelNameHit {
    uint32_t offset = 0;
    std::string name;
};

static std::vector<CModelNameHit> collectPedBoneNameHits(const std::vector<uint8_t>& data) {
    std::vector<CModelNameHit> hits;
    std::set<std::string> seenExact;

    for (size_t offset = 0; offset < data.size();) {
        unsigned char ch = data[offset];
        if (ch < 32 || ch >= 127) {
            ++offset;
            continue;
        }

        size_t start = offset;
        std::string value;
        while (offset < data.size()) {
            unsigned char c = data[offset];
            if (c == 0) break;
            if (c < 32 || c >= 127) break;
            value.push_back(char(c));
            ++offset;
            if (value.size() > 64) break;
        }

        if (offset < data.size() && data[offset] == 0 && value.size() >= 2 && value.size() <= 64) {
            std::string lower = modelLowerAscii(value);
            if (isKnownPedBoneName(lower)) {
                std::string key = std::to_string(start) + ":" + lower;
                if (seenExact.insert(key).second) {
                    hits.push_back({uint32_t(start), lower});
                }
            }
        }

        offset = std::max(offset + 1, start + 1);
    }

    std::sort(hits.begin(), hits.end(), [](const CModelNameHit& a, const CModelNameHit& b) {
        return a.offset < b.offset;
    });
    return hits;
}

static bool readLeedsGeometryParts(const std::vector<uint8_t>& data, CGeometryLayout& layout) {
    const size_t global = size_t(layout.geometryOffset) + 0x20u;
    if (global > data.size() || data.size() - global < 0x40u) return false;
    const uint32_t packed = modelReadU32(data, global + 0x10u);
    const size_t blockSize = packed & 0x000fffffu;
    const size_t partCount = packed >> 20;
    const size_t firstDma = modelReadU16(data, global + 0x1au);
    const size_t tableSize = 0x40u + partCount * 0x30u;
    if (!partCount || blockSize > data.size() - global || firstDma < tableSize ||
        firstDma >= blockSize || (firstDma & 15u) != 0) return false;
    layout.geoStart = uint32_t(global + firstDma);
    layout.geoEnd = uint32_t(global + blockSize);
    layout.parts.clear();
    for (size_t index = 0; index < partCount; ++index) {
        const size_t row = global + 0x40u + index * 0x30u;
        const uint32_t stripOffset = modelReadU32(data, row + 0x1cu);
        const uint16_t material = modelReadU16(data, row + 0x22u);
        if (stripOffset >= blockSize - firstDma || (stripOffset & 15u) != 0 ||
            material >= layout.materialCount) return false;
        const float scaleU = modelReadF32(data, row + 0x10u);
        const float scaleV = modelReadF32(data, row + 0x14u);
        layout.parts.push_back({stripOffset, material,
            std::isfinite(scaleU) && scaleU != 0.0f ? scaleU : 1.0f,
            std::isfinite(scaleV) && scaleV != 0.0f ? scaleV : 1.0f});
    }
    return true;
}

static bool collectLeedsDmaPackets(const std::vector<uint8_t>& data, size_t start,
    size_t end, std::vector<CDmaVifStream>& packets) {
    packets.clear();
    CDmaVifStream stream;
    std::vector<CVifCommand> commands;
    std::string error;
    if (!DecodeDmaVifStream(data, start, end, stream, error) ||
        !DecodeVifCommands(stream.bytes, commands, error)) return false;
    std::vector<size_t> markers;
    for (const auto& command : commands) {
        if (command.word == 0x6c018000u) markers.push_back(command.offset);
    }
    for (size_t index = 0; index < markers.size(); ++index) {
        const size_t begin = markers[index];
        const size_t finish = index + 1 < markers.size() ? markers[index + 1] : stream.bytes.size();
        if (finish - begin < 0x34u || NativeU32(stream.bytes, begin + 0x14u) != 0x20000000u ||
            NativeU32(stream.bytes, begin + 0x1cu) != 0x30000000u ||
            stream.bytes[begin + 0x33u] != 0x79u) return false;
        CDmaVifStream packet;
        packet.bytes.assign(stream.bytes.begin() + begin, stream.bytes.begin() + finish);
        packet.sourceOffsets.assign(stream.sourceOffsets.begin() + begin, stream.sourceOffsets.begin() + finish);
        packets.push_back(std::move(packet));
    }
    return !packets.empty();
}

static bool findLeedsGeometryLayout(const std::vector<uint8_t>& data, CGeometryLayout& layout) {
    layout = CGeometryLayout{};

    for (size_t atomicOffset = 0; atomicOffset + 0x38 <= data.size(); atomicOffset += 4) {
        uint32_t sectionId = modelReadU32(data, atomicOffset);
        if (!modelIsNativeAtomicTag(sectionId)) continue;

        uint32_t geometryPointer = modelReadU32(data, atomicOffset + 0x14);
        if (!modelPointerLooksValid(data, geometryPointer)) continue;
        if (geometryPointer + 0x60 > data.size()) continue;

        uint32_t materialListPointer = modelReadU32(data, geometryPointer + 0x0C);
        uint32_t materialCount = modelReadU32(data, geometryPointer + 0x10);
        if (materialCount == 0 || materialCount > 512) continue;
        if (!modelPointerLooksValid(data, materialListPointer)) continue;
        if (materialListPointer + materialCount * 4u > data.size()) continue;

        CGeometryLayout candidate;
        candidate.valid = true;
        candidate.atomicOffset = uint32_t(atomicOffset);
        candidate.frameOffset = modelReadU32(data, atomicOffset + 0x04u);
        candidate.geometryOffset = geometryPointer;
        candidate.materialCount = materialCount;

        candidate.materialTextureNames.reserve(materialCount);
        for (uint32_t materialIndex = 0; materialIndex < materialCount; ++materialIndex) {
            uint32_t materialPointer = modelReadU32(data, materialListPointer + materialIndex * 4u);
            std::string textureName;
            if (modelPointerLooksValid(data, materialPointer) && materialPointer + 0x10 <= data.size()) {
                uint32_t textureNamePointer = modelReadU32(data, materialPointer + 0x00);
                textureName = readModelCStringAt(data, textureNamePointer);
            }
            candidate.materialTextureNames.push_back(modelLowerAscii(textureName));
        }

        float sx = modelReadF32(data, geometryPointer + 0x48);
        float sy = modelReadF32(data, geometryPointer + 0x4C);
        float sz = modelReadF32(data, geometryPointer + 0x50);
        float tx = modelReadF32(data, geometryPointer + 0x54);
        float ty = modelReadF32(data, geometryPointer + 0x58);
        float tz = modelReadF32(data, geometryPointer + 0x5C);

        if (previewFiniteReasonable(sx, 1000.0f) && previewFiniteReasonable(sy, 1000.0f) && previewFiniteReasonable(sz, 1000.0f) &&
            previewFiniteReasonable(tx, 1000.0f) && previewFiniteReasonable(ty, 1000.0f) && previewFiniteReasonable(tz, 1000.0f)) {
            candidate.transform.valid = true;
            candidate.transform.sx = sx;
            candidate.transform.sy = sy;
            candidate.transform.sz = sz;
            candidate.transform.tx = tx;
            candidate.transform.ty = ty;
            candidate.transform.tz = tz;
        }

        if (!readLeedsGeometryParts(data, candidate)) continue;

        layout = std::move(candidate);
        return true;
    }

    return false;
}

static std::vector<CGeometryLayout> collectLeedsGeometryLayouts(const std::vector<uint8_t>& data,uint32_t selectedAtomic=UINT32_MAX) {
    std::vector<CGeometryLayout> layouts;
    std::set<std::pair<uint32_t, uint32_t>> seenFrameGeometry;

    for (size_t atomicOffset = selectedAtomic==UINT32_MAX?0:selectedAtomic; atomicOffset + 0x38 <= data.size(); atomicOffset += 4) {
        if(selectedAtomic!=UINT32_MAX&&atomicOffset!=selectedAtomic)break;
        uint32_t sectionId = modelReadU32(data, atomicOffset);
        if (!modelIsNativeAtomicTag(sectionId)) {
            continue;
        }

        uint32_t framePointer = modelReadU32(data, atomicOffset + 0x04u);
        uint32_t geometryPointer = modelReadU32(data, atomicOffset + 0x14u);
        if (!modelPointerLooksValid(data, geometryPointer) || size_t(geometryPointer) + 0x60u > data.size()) continue;

        uint32_t materialListPointer = modelReadU32(data, size_t(geometryPointer) + 0x0Cu);
        uint32_t materialCount = modelReadU32(data, size_t(geometryPointer) + 0x10u);
        if (materialCount == 0u || materialCount > 512u) continue;
        if (!modelPointerLooksValid(data, materialListPointer) ||
            size_t(materialListPointer) + size_t(materialCount) * 4u > data.size()) {
            continue;
        }

        if (!seenFrameGeometry.insert({framePointer, geometryPointer}).second) continue;

        CGeometryLayout candidate;
        candidate.valid = true;
        candidate.atomicOffset = uint32_t(atomicOffset);
        candidate.frameOffset = framePointer;
        candidate.geometryOffset = geometryPointer;
        candidate.materialCount = materialCount;

        if (modelPointerLooksValid(data, framePointer) && size_t(framePointer) + 0xACu <= data.size()) {
            candidate.frameName = modelLowerAscii(readLeedsFrameName(data,framePointer));
        }

        candidate.materialTextureNames.reserve(materialCount);
        for (uint32_t materialIndex = 0; materialIndex < materialCount; ++materialIndex) {
            uint32_t materialPointer = modelReadU32(data, size_t(materialListPointer) + size_t(materialIndex) * 4u);
            std::string textureName;
            if (modelPointerLooksValid(data, materialPointer) && size_t(materialPointer) + 0x10u <= data.size()) {
                uint32_t textureNamePointer = modelReadU32(data, size_t(materialPointer));
                textureName = readModelCStringAt(data, textureNamePointer);
            }
            candidate.materialTextureNames.push_back(modelLowerAscii(textureName));
        }

        float sx = modelReadF32(data, size_t(geometryPointer) + 0x48u);
        float sy = modelReadF32(data, size_t(geometryPointer) + 0x4Cu);
        float sz = modelReadF32(data, size_t(geometryPointer) + 0x50u);
        float tx = modelReadF32(data, size_t(geometryPointer) + 0x54u);
        float ty = modelReadF32(data, size_t(geometryPointer) + 0x58u);
        float tz = modelReadF32(data, size_t(geometryPointer) + 0x5Cu);
        if (previewFiniteReasonable(sx, 1000.0f) && previewFiniteReasonable(sy, 1000.0f) &&
            previewFiniteReasonable(sz, 1000.0f) &&
            previewFiniteReasonable(tx, 1000.0f) && previewFiniteReasonable(ty, 1000.0f) &&
            previewFiniteReasonable(tz, 1000.0f)) {
            candidate.transform.valid = true;
            candidate.transform.sx = sx;
            candidate.transform.sy = sy;
            candidate.transform.sz = sz;
            candidate.transform.tx = tx;
            candidate.transform.ty = ty;
            candidate.transform.tz = tz;
        }

        if (!readLeedsGeometryParts(data, candidate)) continue;

        layouts.push_back(std::move(candidate));
    }

    return layouts;
}

static bool vehicleFrameIsAlternatePreviewGeometry(const std::string& frameName) {
    if (frameName.empty()) return false;
    const std::string lower = modelLowerAscii(frameName);
    if (lower.find("moving_rotor") != std::string::npos ||
        lower.find("moving_prop") != std::string::npos ||
        lower.find("rotor_blur") != std::string::npos ||
        lower.find("prop_blur") != std::string::npos) {
        return true;
    }
    if (lower.find("_lod") != std::string::npos || lower.find("_slod") != std::string::npos) return true;
    if (lower.size()>=3 && lower.compare(lower.size()-3,3,"_lo")==0) return true;
    if (lower == "chassis_vlo" || lower == "chassis_lo" ||
        lower.find("_vlo") != std::string::npos) {
        return true;
    }
    return false;
}

static bool previewFiniteReasonable(float value, float limit) {
    return std::isfinite(value) && value >= -limit && value <= limit;
}

static CPreviewTransform findLeedsPreviewTransform(const std::vector<uint8_t>& data) {
    CGeometryLayout layout;
    if (findLeedsGeometryLayout(data, layout)) return layout.transform;
    return CPreviewTransform{};
}

static CModelPoint decodeLeedsPackedPosition(
    int16_t rawX,
    int16_t rawY,
    int16_t rawZ,
    const CPreviewTransform& transform
) {
    if (!transform.valid) {
        return CModelPoint{float(rawX), float(rawY), float(rawZ)};
    }

    const float globalScale = 100.0f * 0.00000030518203134641490805874367518203f;
    return CModelPoint{
        float(rawX) * transform.sx * globalScale + transform.tx,
        float(rawY) * transform.sy * globalScale + transform.ty,
        float(rawZ) * transform.sz * globalScale + transform.tz
    };
}

static float distanceSquared(const CModelPoint& a, const CModelPoint& b) {
    float dx = b.x - a.x;
    float dy = b.y - a.y;
    float dz = b.z - a.z;
    return dx * dx + dy * dy + dz * dz;
}

static float triangleAreaSquared(const CModelPoint& a, const CModelPoint& b, const CModelPoint& c) {
    float abX = b.x - a.x;
    float abY = b.y - a.y;
    float abZ = b.z - a.z;
    float acX = c.x - a.x;
    float acY = c.y - a.y;
    float acZ = c.z - a.z;

    float crossX = abY * acZ - abZ * acY;
    float crossY = abZ * acX - abX * acZ;
    float crossZ = abX * acY - abY * acX;

    return crossX * crossX + crossY * crossY + crossZ * crossZ;
}

static bool blockHasShape(const std::vector<CModelPoint>& blockPoints) {
    if (blockPoints.size() < 3) return false;

    float minX = blockPoints[0].x;
    float minY = blockPoints[0].y;
    float minZ = blockPoints[0].z;
    float maxX = blockPoints[0].x;
    float maxY = blockPoints[0].y;
    float maxZ = blockPoints[0].z;

    for (const CModelPoint& point : blockPoints) {
        minX = std::min(minX, point.x); maxX = std::max(maxX, point.x);
        minY = std::min(minY, point.y); maxY = std::max(maxY, point.y);
        minZ = std::min(minZ, point.z); maxZ = std::max(maxZ, point.z);
    }

    float spanX = std::fabs(maxX - minX);
    float spanY = std::fabs(maxY - minY);
    float spanZ = std::fabs(maxZ - minZ);

    if (!std::isfinite(spanX) || !std::isfinite(spanY) || !std::isfinite(spanZ)) return false;
    return (spanX + spanY + spanZ) > 0.0001f;
}

static void appendTriangleStripPreview(
    uint32_t baseVertex,
    size_t vertexCount,
    uint32_t materialIndex,
    const std::vector<CModelPoint>& allPoints,
    std::vector<CModelTriangle>& triangles, bool exactNative = false
) {
    std::vector<uint32_t> indices(vertexCount);
    for (size_t index = 0; index < vertexCount; ++index) indices[index] = baseVertex + uint32_t(index);
    VisitNativeTriangles(indices, eNativePrimitive::TriangleStrip,
        [&](uint32_t a, uint32_t b, uint32_t c) {
            if (a >= allPoints.size() || b >= allPoints.size() || c >= allPoints.size()) return;
            const float area = triangleAreaSquared(allPoints[a], allPoints[b], allPoints[c]);
            if (!std::isfinite(area) || (exactNative ? area <= 0.0f : area < 0.0000000001f)) return;
            CModelTriangle triangle;
            triangle.a = a;
            triangle.b = b;
            triangle.c = c;
            triangle.materialIndex = materialIndex;
            triangles.push_back(triangle);
        });
}

static void appendTriangleStripPreviewDistanceGuarded(
    uint32_t baseVertex,
    size_t vertexCount,
    uint32_t materialIndex,
    const std::vector<CModelPoint>& allPoints,
    std::vector<CModelTriangle>& triangles,
    float maxEdgeLength
) {
    if (vertexCount < 3) return;

    float maxEdgeLengthSq = maxEdgeLength * maxEdgeLength;
    if (!std::isfinite(maxEdgeLengthSq) || maxEdgeLengthSq <= 0.000001f) {
        appendTriangleStripPreview(baseVertex, vertexCount, materialIndex, allPoints, triangles);
        return;
    }

    size_t runStart = 0;

    for (size_t index = 0; index + 2 < vertexCount; ++index) {
        uint32_t ia = baseVertex + uint32_t(index + 0);
        uint32_t ib = baseVertex + uint32_t(index + 1);
        uint32_t ic = baseVertex + uint32_t(index + 2);

        if (ia >= allPoints.size() || ib >= allPoints.size() || ic >= allPoints.size()) {
            runStart = index + 1;
            continue;
        }

        const CModelPoint& a = allPoints[ia];
        const CModelPoint& b = allPoints[ib];
        const CModelPoint& c = allPoints[ic];

        if (distanceSquared(a, b) > maxEdgeLengthSq ||
            distanceSquared(b, c) > maxEdgeLengthSq ||
            distanceSquared(a, c) > maxEdgeLengthSq) {
            runStart = index + 1;
            continue;
        }

        if (triangleAreaSquared(a, b, c) < 0.0000000001f) continue;

        CModelTriangle tri;
        size_t localParity = (index >= runStart) ? (index - runStart) : index;
        if ((localParity & 1u) == 0) {
            tri.a = ia;
            tri.b = ib;
            tri.c = ic;
        } else {
            tri.a = ib;
            tri.b = ia;
            tri.c = ic;
        }
        tri.materialIndex = materialIndex;
        triangles.push_back(tri);
    }
}

static size_t alignModelOffset4(size_t offset) {
    return (offset + 3u) & ~size_t(3u);
}

static uint32_t packedPedSkinBoneIndexFromWord(uint32_t packedWord) {
    uint32_t boneToken = packedWord & 0x000000FFu;
    if ((boneToken % 4u) != 0u) {
        return 0xFFFFFFFFu;
    }
    return boneToken / 4u;
}

static float packedPedSkinWeightFromWord(uint32_t packedWord) {
    uint32_t weightBits = packedWord & 0xFFFFFF00u;
    float weight = 0.0f;
    std::memcpy(&weight, &weightBits, sizeof(float));

    if (!std::isfinite(weight) || weight < 0.0f || weight > 4.0f) {
        return 0.0f;
    }

    return weight;
}

static size_t findNextExactLeedsSplitMarkerOffset(
    const std::vector<uint8_t>& data,
    size_t searchStart,
    size_t searchEnd
) {
    searchEnd = std::min(searchEnd, data.size());
    if (searchStart >= searchEnd) {
        return SIZE_MAX;
    }

    for (size_t probe = alignModelOffset4(searchStart); probe + 0x34 <= searchEnd; probe += 4u) {
        if (modelReadU32(data, probe) != 0x6C018000u) {
            continue;
        }

        uint8_t count = data[probe + 0x32u];
        if (count >= 3u && count <= 128u) {
            return probe;
        }
    }

    return SIZE_MAX;
}

static bool decodeLeedsPedSkinWeights(
    const std::vector<uint8_t>& data,
    size_t searchStart,
    size_t searchEnd,
    uint8_t vertexCount,
    std::vector<CModelSkinWeights>& blockSkinWeights
) {
    blockSkinWeights.clear();

    if (vertexCount == 0) return false;
    if (searchStart >= data.size()) return false;
    searchEnd = std::min(searchEnd, data.size());
    if (searchEnd <= searchStart) return false;

    size_t skinHeaderOffset = SIZE_MAX;
    for (size_t probe = searchStart; probe + 4u <= searchEnd; probe += 4u) {
        uint8_t immediateLo = data[probe + 0u];
        uint8_t immediateHi = data[probe + 1u];
        uint8_t count = data[probe + 2u];
        uint8_t command = data[probe + 3u];

        if (command != 0x6Cu) continue;
        if (count != vertexCount) continue;
        if ((immediateHi & 0x80u) == 0) continue;
        if (immediateLo == 0x00u) continue;

        size_t payloadOffset = probe + 4u;
        size_t payloadSize = size_t(vertexCount) * 16u;
        if (payloadOffset + payloadSize > searchEnd) continue;

        skinHeaderOffset = probe;
        break;
    }

    if (skinHeaderOffset == SIZE_MAX) {
        for (size_t probe = searchStart; probe + 4u <= searchEnd; probe += 4u) {
            uint8_t count = data[probe + 2u];
            uint8_t command = data[probe + 3u];

            if (command != 0x6Cu) continue;
            if (count != vertexCount) continue;

            size_t payloadOffset = probe + 4u;
            size_t payloadSize = size_t(vertexCount) * 16u;
            if (payloadOffset + payloadSize > searchEnd) continue;

            uint32_t saneWordCount = 0;
            for (uint32_t testVertex = 0; testVertex < std::min<uint32_t>(vertexCount, 8u); ++testVertex) {
                for (uint32_t influenceIndex = 0; influenceIndex < 4u; ++influenceIndex) {
                    size_t wordOffset = payloadOffset + size_t(testVertex) * 16u + size_t(influenceIndex) * 4u;
                    uint32_t packedWord = modelReadU32(data, wordOffset);
                    uint32_t boneIndex = packedPedSkinBoneIndexFromWord(packedWord);
                    float weight = packedPedSkinWeightFromWord(packedWord);
                    if (boneIndex != 0xFFFFFFFFu && boneIndex <= 255u && weight > 0.00001f && weight <= 4.0f) {
                        saneWordCount++;
                    }
                }
            }

            if (saneWordCount > 0u) {
                skinHeaderOffset = probe;
                break;
            }
        }
    }

    if (skinHeaderOffset == SIZE_MAX) {
        blockSkinWeights.assign(vertexCount, CModelSkinWeights{});
        return false;
    }

    blockSkinWeights.reserve(vertexCount);

    size_t payloadOffset = skinHeaderOffset + 4u;
    for (uint32_t vertexIndex = 0; vertexIndex < vertexCount; ++vertexIndex) {
        CModelSkinWeights weights;
        float totalWeight = 0.0f;

        for (uint32_t influenceIndex = 0; influenceIndex < 4; ++influenceIndex) {
            size_t wordOffset = payloadOffset + size_t(vertexIndex) * 16u + size_t(influenceIndex) * 4u;
            uint32_t packedWord = modelReadU32(data, wordOffset);
            uint32_t rawMatrixIndex = packedWord & 0x000000FFu;
            uint32_t boneIndex = packedPedSkinBoneIndexFromWord(packedWord);
            float weight = packedPedSkinWeightFromWord(packedWord);

            if (weight <= 0.00001f) {
                continue;
            }

            if (boneIndex == 0xFFFFFFFFu || boneIndex > 255u) {
                continue;
            }

            if (weights.influenceCount < 4u) {
                CModelSkinInfluence& influence = weights.influences[weights.influenceCount++];
                influence.boneIndex = boneIndex;
                influence.rawMatrixIndex = rawMatrixIndex;
                influence.rawPackedWord = packedWord;
                influence.weight = weight;
                totalWeight += weight;
            }
        }

        if (weights.influenceCount > 0u && totalWeight > 0.00001f) {
            for (uint32_t influenceIndex = 0; influenceIndex < weights.influenceCount; ++influenceIndex) {
                weights.influences[influenceIndex].weight /= totalWeight;
            }
            weights.valid = true;
        }

        blockSkinWeights.push_back(weights);
    }

    return blockSkinWeights.size() == vertexCount;
}

static bool decodeLeedsStripTexcoords(
    const std::vector<uint8_t>& data,
    size_t vertexDataOffset,
    uint8_t vertexCount,
    std::vector<CModelTexcoord>& blockTexcoords
) {
    blockTexcoords.clear();
    if (vertexCount == 0) return false;

    size_t afterVertices = alignModelOffset4(vertexDataOffset + size_t(vertexCount) * 6u);
    if (afterVertices + 0x20 > data.size()) return false;

    size_t uvHeader = SIZE_MAX;

    if (modelReadU32(data, afterVertices + 0x00) == 0x20000000u &&
        modelReadU32(data, afterVertices + 0x08) == 0x30000000u) {
        size_t candidate = afterVertices + 0x1C;
        if (candidate + 4 <= data.size()) {
            uint8_t count = data[candidate + 2];
            uint8_t cmd = data[candidate + 3];
            if (cmd == 0x76 && count > 0 && count <= 0x80) uvHeader = candidate;
        }
    }

    if (uvHeader == SIZE_MAX) {
        size_t searchEnd = std::min(data.size(), afterVertices + 0x100);
        for (size_t probe = afterVertices; probe + 4 <= searchEnd; probe += 4) {
            uint8_t count = data[probe + 2];
            uint8_t cmd = data[probe + 3];
            if (cmd == 0x76 && count > 0 && count <= 0x80) {
                uvHeader = probe;
                break;
            }
        }
    }

    if (uvHeader == SIZE_MAX) return false;
    uint8_t uvCount = data[uvHeader + 2];
    if (uvCount <= 0 || uvCount > 0x80) return false;
    if (uvHeader + 4u + size_t(uvCount) * 2u > data.size()) return false;

    blockTexcoords.reserve(vertexCount);
    for (uint32_t index = 0; index < vertexCount; ++index) {
        uint8_t uRaw = 0;
        uint8_t vRaw = 0;
        if (index < uvCount) {
            size_t uvOffset = uvHeader + 4u + size_t(index) * 2u;
            uRaw = data[uvOffset + 0];
            vRaw = data[uvOffset + 1];
        }
        float u = float(uRaw) / 127.5f;
        float v = float(vRaw) / 127.5f;
        blockTexcoords.push_back({u, v});
    }
    return blockTexcoords.size() == vertexCount;
}

static bool decodeSkinWeightsFromPedPayload(
    const std::vector<uint8_t>& data,
    size_t skinPayloadOffset,
    uint32_t skinCount,
    uint32_t vertexCount,
    std::vector<CModelSkinWeights>& blockSkinWeights
) {
    blockSkinWeights.clear();
    if (vertexCount == 0) {
        return false;
    }

    if (skinCount == 0 || skinCount > vertexCount) {
        skinCount = vertexCount;
    }

    if (skinPayloadOffset + size_t(skinCount) * 16u > data.size()) {
        return false;
    }

    blockSkinWeights.reserve(vertexCount);

    for (uint32_t vertexIndex = 0; vertexIndex < vertexCount; ++vertexIndex) {
        CModelSkinWeights weights;

        if (vertexIndex < skinCount) {
            float totalWeight = 0.0f;

            for (uint32_t influenceIndex = 0; influenceIndex < 4u; ++influenceIndex) {
                size_t wordOffset = skinPayloadOffset + size_t(vertexIndex) * 16u + size_t(influenceIndex) * 4u;
                uint32_t packedWord = modelReadU32(data, wordOffset);
                uint32_t rawMatrixIndex = packedWord & 0x000000FFu;
                uint32_t boneIndex = packedPedSkinBoneIndexFromWord(packedWord);
                float weight = packedPedSkinWeightFromWord(packedWord);

                if (weight <= 0.00001f) {
                    continue;
                }

                if (boneIndex == 0xFFFFFFFFu || boneIndex > 255u) {
                    continue;
                }

                if (weights.influenceCount < 4u) {
                    CModelSkinInfluence& influence = weights.influences[weights.influenceCount++];
                    influence.boneIndex = boneIndex;
                    influence.rawMatrixIndex = rawMatrixIndex;
                    influence.rawPackedWord = packedWord;
                    influence.weight = weight;
                    totalWeight += weight;
                }
            }

            if (weights.influenceCount > 0u && totalWeight > 0.00001f) {
                for (uint32_t influenceIndex = 0; influenceIndex < weights.influenceCount; ++influenceIndex) {
                    weights.influences[influenceIndex].weight /= totalWeight;
                }
                weights.valid = true;
            }
        }

        blockSkinWeights.push_back(weights);
    }

    return blockSkinWeights.size() == vertexCount;
}

static bool decodeExactLeedsPedPostVertexPayload(
    const std::vector<uint8_t>& data,
    size_t markerOffset,
    uint8_t vertexCount,
    std::vector<CModelTexcoord>& blockTexcoords,
    std::vector<CModelSkinWeights>& blockSkinWeights,
    std::vector<CModelPoint>& blockPoints
) {
    blockTexcoords.clear();
    blockSkinWeights.clear();

    if (vertexCount == 0) {
        return false;
    }

    size_t cursor = alignModelOffset4(markerOffset + 0x34u + size_t(vertexCount) * 6u);
    if (cursor + 0x20u > data.size()) {
        return false;
    }

    uint32_t stmaskWord = modelReadU32(data, cursor + 0x00u);
    uint32_t strowWord = modelReadU32(data, cursor + 0x08u);
    if (stmaskWord != 0x20000000u || strowWord != 0x30000000u) {
        return false;
    }

    cursor += 0x1Cu;

    if (cursor + 4u > data.size()) {
        return false;
    }

    uint8_t uvCount = data[cursor + 2u];
    uint8_t uvCommand = data[cursor + 3u];
    if (uvCommand != 0x76u) {
        return false;
    }

    if (uvCount == 0 || uvCount > 0x80) {
        uvCount = vertexCount;
    }

    size_t uvPayloadOffset = cursor + 4u;
    if (uvPayloadOffset + size_t(uvCount) * 2u > data.size()) {
        return false;
    }

    blockTexcoords.reserve(vertexCount);
    for (uint32_t index = 0; index < vertexCount; ++index) {
        uint8_t uRaw = 0;
        uint8_t vRaw = 0;
        if (index < uvCount) {
            size_t uvOffset = uvPayloadOffset + size_t(index) * 2u;
            uRaw = data[uvOffset + 0u];
            vRaw = data[uvOffset + 1u];
        }

        blockTexcoords.push_back({float(uRaw) / 127.5f, float(vRaw) / 127.5f});
    }

    cursor = alignModelOffset4(uvPayloadOffset + size_t(uvCount) * 2u);

    if (cursor + 4u > data.size()) {
        return false;
    }

    uint8_t normalCount = data[cursor + 2u];
    uint8_t normalCommand = data[cursor + 3u];
    if (normalCommand != 0x6Au) {
        return false;
    }

    if (normalCount == 0 || normalCount > 0x80) {
        normalCount = vertexCount;
    }

    size_t normalPayloadOffset = cursor + 4u;
    if (normalPayloadOffset + size_t(normalCount) * 3u > data.size()) {
        return false;
    }

    for(size_t i=0;i<std::min(blockPoints.size(),size_t(normalCount));i++) {
        const int8_t x=int8_t(data[normalPayloadOffset+i*3]);
        const int8_t y=int8_t(data[normalPayloadOffset+i*3+1]);
        const int8_t z=int8_t(data[normalPayloadOffset+i*3+2]);
        storeNativeNormal(blockPoints[i],x,y,z);
        StorePs2ModelNormal(blockPoints[i],x,y,z);
    }
    cursor = alignModelOffset4(normalPayloadOffset + size_t(normalCount) * 3u);

    if (cursor + 4u > data.size()) {
        return false;
    }

    uint8_t skinCount = data[cursor + 2u];
    uint8_t skinCommand = data[cursor + 3u];
    if (skinCommand != 0x6Cu) {
        return false;
    }

    size_t skinPayloadOffset = cursor + 4u;
    if (!decodeSkinWeightsFromPedPayload(data, skinPayloadOffset, skinCount, vertexCount, blockSkinWeights)) {
        return false;
    }

    return blockTexcoords.size() == vertexCount && blockSkinWeights.size() == vertexCount;
}

static bool appendExactLeedsSplitMarker(
    const std::vector<uint8_t>& data,
    size_t markerOffset,
    size_t packetSearchEnd,
    uint32_t materialIndex,
    const CPreviewTransform& transform,
    std::vector<CModelPoint>& points,
    std::vector<CModelTriangle>& triangles,
    std::vector<CModelTexcoord>& texcoords,
    std::vector<CModelSkinWeights>& skinWeights,
    const CGeometryPartEntry* validatedPart = nullptr
) {
    if (markerOffset + 0x34 > data.size()) return false;
    if (modelReadU32(data, markerOffset) != 0x6C018000u) return false;

    uint8_t vertexCount = data[markerOffset + 0x32];
    if (vertexCount < 3 || vertexCount > 128) return false;

    size_t vertexDataOffset = markerOffset + 0x34;
    size_t vertexDataSize = size_t(vertexCount) * 6u;
    if (vertexDataOffset + vertexDataSize > data.size()) return false;

    std::vector<CModelPoint> blockPoints;
    blockPoints.reserve(vertexCount);
    for (uint32_t vertexIndex = 0; vertexIndex < vertexCount; ++vertexIndex) {
        size_t vertexOffset = vertexDataOffset + size_t(vertexIndex) * 6u;
        int16_t rawX = modelReadI16(data, vertexOffset + 0);
        int16_t rawY = modelReadI16(data, vertexOffset + 2);
        int16_t rawZ = modelReadI16(data, vertexOffset + 4);
        CModelPoint point = decodeLeedsPackedPosition(rawX, rawY, rawZ, transform);
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) return false;
        blockPoints.push_back(point);
    }

    if (!blockHasShape(blockPoints)) return false;

    std::vector<CModelTexcoord> blockTexcoords;
    std::vector<CModelSkinWeights> blockSkinWeights;

    bool exactPedPayloadDecoded = decodeExactLeedsPedPostVertexPayload(
        data,
        markerOffset,
        vertexCount,
        blockTexcoords,
        blockSkinWeights,
        blockPoints
    );

    if (!exactPedPayloadDecoded) {
        if (!decodeLeedsStripTexcoords(data, vertexDataOffset, vertexCount, blockTexcoords)) {
            blockTexcoords.assign(blockPoints.size(), CModelTexcoord{});
        }
        if (blockTexcoords.size() != blockPoints.size()) {
            blockTexcoords.assign(blockPoints.size(), CModelTexcoord{});
        }

        size_t skinSearchStart = vertexDataOffset + vertexDataSize;

        const size_t skinSearchEnd = std::min(packetSearchEnd, data.size());

        if (!decodeLeedsPedSkinWeights(data, skinSearchStart, skinSearchEnd, vertexCount, blockSkinWeights)) {
            blockSkinWeights.assign(blockPoints.size(), CModelSkinWeights{});
        }
    }

    if (blockTexcoords.size() != blockPoints.size()) {
        blockTexcoords.assign(blockPoints.size(), CModelTexcoord{});
    }
    if (blockSkinWeights.size() != blockPoints.size()) {
        blockSkinWeights.assign(blockPoints.size(), CModelSkinWeights{});
    }

    if (validatedPart) for (auto& uv : blockTexcoords) {
        uv.u *= validatedPart->uvScaleU;
        uv.v *= validatedPart->uvScaleV;
    }
    uint32_t baseVertex = uint32_t(points.size());
    points.insert(points.end(), blockPoints.begin(), blockPoints.end());
    texcoords.insert(texcoords.end(), blockTexcoords.begin(), blockTexcoords.end());
    skinWeights.insert(skinWeights.end(), blockSkinWeights.begin(), blockSkinWeights.end());
    appendTriangleStripPreview(baseVertex, blockPoints.size(), materialIndex, points, triangles, validatedPart != nullptr);
    return true;
}

static bool appendGlobalLeedsStripMarkerFallbackGeometry(
    const std::vector<uint8_t>& data,
    std::vector<CModelPoint>& points,
    std::vector<CModelTriangle>& triangles,
    std::vector<CModelTexcoord>& texcoords,
    std::vector<CModelSkinWeights>& skinWeights,
    std::vector<std::string>& materialTextureNames,
    uint32_t& stripCount,
    uint32_t& rejectedMarkerCount,
    uint32_t& partCount,
    bool& usedHeaderTransform
) {
    points.clear();
    triangles.clear();
    texcoords.clear();
    skinWeights.clear();
    materialTextureNames.clear();
    stripCount = 0;
    rejectedMarkerCount = 0;
    partCount = 0;
    usedHeaderTransform = false;

    CPreviewTransform transform;
    CGeometryLayout layout;
    if (findLeedsGeometryLayout(data, layout)) {
        transform = layout.transform;
        usedHeaderTransform = transform.valid;
        materialTextureNames = layout.materialTextureNames;
    }
    if (materialTextureNames.empty()) {
        materialTextureNames.push_back("<global-scan>");
    }

    const size_t maximumPreviewPoints = 250000;
    const size_t maximumPreviewTriangles = 250000;
    size_t lastAcceptedEnd = 0;

    for (size_t markerOffset = 0; markerOffset + 0x34u <= data.size(); markerOffset += 4u) {
        if (modelReadU32(data, markerOffset) != 0x6C018000u) {
            continue;
        }

        uint8_t vertexCount = data[markerOffset + 0x32u];
        if (vertexCount < 3u || vertexCount > 128u) {
            rejectedMarkerCount++;
            continue;
        }

        if (markerOffset < lastAcceptedEnd) {
            continue;
        }

        size_t packetEnd = std::min(data.size(), markerOffset + size_t(0x4000));
        uint32_t materialIndex = 0;
        size_t beforePointCount = points.size();
        size_t beforeTriangleCount = triangles.size();
        size_t beforeSkinWeightCount = skinWeights.size();

        if (appendExactLeedsSplitMarker(data, markerOffset, packetEnd, materialIndex, transform, points, triangles, texcoords, skinWeights)) {
            stripCount++;
            partCount++;
            lastAcceptedEnd = std::max(lastAcceptedEnd, alignModelOffset4(markerOffset + 0x34u + size_t(vertexCount) * 6u));
        } else {
            points.resize(beforePointCount);
            texcoords.resize(beforePointCount);
            skinWeights.resize(beforeSkinWeightCount);
            triangles.resize(beforeTriangleCount);
            rejectedMarkerCount++;
        }

        if (points.size() >= maximumPreviewPoints || triangles.size() >= maximumPreviewTriangles) {
            break;
        }
    }

    return stripCount > 0 && points.size() >= 3 && !triangles.empty();
}

struct CMgCompactStream {
    size_t start = 0;
    size_t count = 0;
};

static bool mgCompactRowLooksLikeVehicleVertex(
    const std::vector<uint8_t>& data,
    size_t row
) {
    if (row + 16u > data.size()) return false;

    int16_t rawX = modelReadI16(data, row + 0u);
    int16_t rawY = modelReadI16(data, row + 2u);
    int16_t rawZ = modelReadI16(data, row + 4u);

    if (rawX < -512 || rawX > 512) return false;
    if (rawY < -512 || rawY > 512) return false;
    if (rawZ < -256 || rawZ > 256) return false;
    if (std::abs(int(rawX)) + std::abs(int(rawY)) + std::abs(int(rawZ)) == 0) return false;

    uint8_t tailCommand = data[row + 15u];
    return tailCommand == 0x02u || tailCommand == 0x03u || tailCommand == 0x04u || tailCommand == 0x05u || tailCommand == 0x06u;
}

static CModelPoint decodeMgCompactVehiclePoint(
    const std::vector<uint8_t>& data,
    size_t row
) {
    int16_t rawX = modelReadI16(data, row + 0u);
    int16_t rawY = modelReadI16(data, row + 2u);
    int16_t rawZ = modelReadI16(data, row + 4u);

    return CModelPoint{
        float(rawX) / 64.0f,
        float(rawY) / 64.0f,
        float(rawZ) / 64.0f
    };
}

static void appendMgCompactVehicleStream(
    const std::vector<uint8_t>& data,
    const CMgCompactStream& stream,
    uint32_t materialIndex,
    std::vector<CModelPoint>& points,
    std::vector<CModelTriangle>& triangles,
    std::vector<CModelTexcoord>& texcoords,
    std::vector<CModelSkinWeights>& skinWeights,
    uint32_t& rejectedMarkerCount
) {
    if (stream.count < 3u) return;

    uint32_t baseVertex = uint32_t(points.size());
    points.reserve(points.size() + stream.count);
    texcoords.reserve(texcoords.size() + stream.count);
    skinWeights.reserve(skinWeights.size() + stream.count);

    for (size_t index = 0; index < stream.count; ++index) {
        size_t row = stream.start + index * 16u;
        if (!mgCompactRowLooksLikeVehicleVertex(data, row)) {
            rejectedMarkerCount++;
            continue;
        }

        CModelPoint point = decodeMgCompactVehiclePoint(data, row);
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) {
            rejectedMarkerCount++;
            continue;
        }

        points.push_back(point);
        texcoords.push_back(CModelTexcoord{});
        skinWeights.push_back(CModelSkinWeights{});
    }

    size_t actualCount = points.size() - baseVertex;
    if (actualCount < 3u) return;

    CModelPoint minPoint = points[baseVertex];
    CModelPoint maxPoint = points[baseVertex];
    for (size_t index = 0; index < actualCount; ++index) {
        const CModelPoint& point = points[size_t(baseVertex) + index];
        minPoint.x = std::min(minPoint.x, point.x); maxPoint.x = std::max(maxPoint.x, point.x);
        minPoint.y = std::min(minPoint.y, point.y); maxPoint.y = std::max(maxPoint.y, point.y);
        minPoint.z = std::min(minPoint.z, point.z); maxPoint.z = std::max(maxPoint.z, point.z);
    }

    float spanX = std::max(0.001f, maxPoint.x - minPoint.x);
    float spanY = std::max(0.001f, maxPoint.y - minPoint.y);
    float spanZ = std::max(0.001f, maxPoint.z - minPoint.z);
    float largestSpan = std::max(spanX, std::max(spanY, spanZ));
    float maxEdgeLength = std::max(0.20f, largestSpan * 0.35f);

    appendTriangleStripPreviewDistanceGuarded(baseVertex, actualCount, materialIndex, points, triangles, maxEdgeLength);
}

static bool streamOverlapsRange(const CMgCompactStream& stream, size_t start, size_t end) {
    size_t streamStart = stream.start;
    size_t streamEnd = stream.start + stream.count * 16u;
    return streamStart < end && streamEnd > start;
}

static bool streamLooksLikeDuplicateBodyLod(
    const CMgCompactStream& stream,
    size_t primaryStart,
    size_t primaryCount
) {
    if (stream.count < 512u || primaryCount < 512u) return false;
    if (stream.start <= primaryStart) return false;

    return stream.count >= (primaryCount * 3u) / 4u;
}

static bool appendMgVehicleRawPreviewGeometry(
    const std::vector<uint8_t>& data,
    std::vector<CModelPoint>& points,
    std::vector<CModelTriangle>& triangles,
    std::vector<CModelTexcoord>& texcoords,
    std::vector<CModelSkinWeights>& skinWeights,
    std::vector<std::string>& materialTextureNames,
    uint32_t& stripCount,
    uint32_t& rejectedMarkerCount,
    uint32_t& partCount,
    bool& usedHeaderTransform
) {
    points.clear();
    triangles.clear();
    texcoords.clear();
    skinWeights.clear();
    materialTextureNames.clear();
    stripCount = 0;
    rejectedMarkerCount = 0;
    partCount = 0;
    usedHeaderTransform = false;

    if (data.size() < 0x40 || data[0] != 'M' || data[1] != 'G' || data[2] != 0 || data[3] != 0) {
        return false;
    }

    std::vector<CMgCompactStream> streams;

    const size_t firstStreamStart = 0x30u;
    size_t firstStreamEnd = modelReadU32(data, 0x20u);
    if (firstStreamEnd <= firstStreamStart || firstStreamEnd > data.size()) {
        firstStreamEnd = std::min(data.size(), firstStreamStart + size_t(0x4000));
    }

    size_t firstCount = 0;
    for (size_t row = firstStreamStart; row + 16u <= firstStreamEnd; row += 16u) {
        if (!mgCompactRowLooksLikeVehicleVertex(data, row)) break;
        firstCount++;
    }

    if (firstCount >= 3u) {
        streams.push_back({firstStreamStart, firstCount});
    }

    size_t protectedEnd = firstStreamStart + firstCount * 16u;

    // # Find smaller additional atomics.  Use base-0 16-byte rows because the compact vehicle vertex rows in the tested MG resources are 16-aligned.
    for (size_t row = 0; row + 16u <= data.size(); row += 16u) {
        if (row < protectedEnd) continue;
        if (!mgCompactRowLooksLikeVehicleVertex(data, row)) continue;

        size_t runStart = row;
        size_t runCount = 0;
        while (row + 16u <= data.size() && mgCompactRowLooksLikeVehicleVertex(data, row)) {
            runCount++;
            row += 16u;
        }

        if (runCount >= 20u && runCount <= 256u) {
            CMgCompactStream stream{runStart, runCount};
            if (!streamOverlapsRange(stream, firstStreamStart, protectedEnd) &&
                !streamLooksLikeDuplicateBodyLod(stream, firstStreamStart, firstCount)) {
                streams.push_back(stream);
            }
        }

        if (row > 0) row -= 16u;
    }

    if (streams.empty()) {
        return false;
    }

    materialTextureNames.push_back("<MG multi-atomic compact stream>");
    points.reserve(20000u);
    texcoords.reserve(20000u);
    skinWeights.reserve(20000u);

    for (size_t streamIndex = 0; streamIndex < streams.size(); ++streamIndex) {
        appendMgCompactVehicleStream(
            data,
            streams[streamIndex],
            uint32_t(streamIndex),
            points,
            triangles,
            texcoords,
            skinWeights,
            rejectedMarkerCount
        );
    }

    stripCount = uint32_t(streams.size());
    partCount = uint32_t(streams.size());

    return points.size() >= 3u && !triangles.empty();
}

static size_t alignModelOffset(size_t offset, size_t alignment) {
    if (alignment <= 1u) return offset;
    return (offset + alignment - 1u) & ~(alignment - 1u);
}

struct PspNativeVertexLayout {
    size_t weightOffset = SIZE_MAX;
    size_t uvOffset = SIZE_MAX;
    size_t colorOffset = SIZE_MAX;
    size_t normalOffset = SIZE_MAX;
    size_t positionOffset = SIZE_MAX;
    size_t stride = 0u;
    uint32_t numberOfWeights = 0u;
    uint32_t positionFormat = 0u;
    uint32_t uvFormat = 0u;
    uint32_t colorFormat = 0u;
};

static bool buildPspNativeVertexLayout(uint32_t flags, PspNativeVertexLayout& layout) {
    layout = {};

    uint32_t uvFormat = flags & 3u;
    uint32_t colorFormat = (flags >> 2u) & 7u;
    uint32_t normalFormat = (flags >> 5u) & 3u;
    uint32_t positionFormat = (flags >> 7u) & 3u;
    uint32_t weightFormat = (flags >> 9u) & 3u;
    uint32_t indexFormat = (flags >> 11u) & 3u;
    uint32_t numberOfWeights = ((flags >> 14u) & 7u) + 1u;

    if ((colorFormat != 0u && colorFormat != 5u && colorFormat != 7u) ||
        normalFormat > 1u || positionFormat == 0u ||
        weightFormat > 1u || indexFormat != 0u) {
        return false;
    }

    size_t cursor = 0u;
    if (weightFormat == 1u) {
        layout.weightOffset = cursor;
        cursor += numberOfWeights;
    }
    const size_t uvBytes = PspUvComponentBytes(uvFormat);
    if (uvBytes != 0u) {
        cursor = alignModelOffset(cursor, uvBytes);
        layout.uvOffset = cursor;
        cursor += 2u * uvBytes;
    }
    if (colorFormat == 5u || colorFormat == 7u) {
        cursor = alignModelOffset(cursor, colorFormat == 7u ? 4u : 2u);
        layout.colorOffset = cursor;
        cursor += colorFormat == 7u ? 4u : 2u;
    }
    if (normalFormat == 1u) {
        layout.normalOffset = cursor;
        cursor += 3u;
    }

    const size_t positionAlignment = size_t(1u) << (positionFormat - 1u);
    cursor = alignModelOffset(cursor, positionAlignment);
    layout.positionOffset = cursor;
    cursor += 3u * positionAlignment;
    const size_t colorAlignment = colorFormat == 7u ? 4u : colorFormat == 5u ? 2u : 1u;
    const size_t recordAlignment = std::max({positionAlignment, colorAlignment, uvBytes});
    layout.stride = alignModelOffset(cursor, recordAlignment);
    layout.numberOfWeights = numberOfWeights;
    layout.positionFormat = positionFormat;
    layout.uvFormat = uvFormat;
    layout.colorFormat = colorFormat;
    return layout.stride > 0u;
}

static bool pspNativeGeometryHeaderLooksValid(
    const std::vector<uint8_t>& data,
    uint32_t geometryOffset,
    uint32_t& headerOffset
) {
    if (geometryOffset + 0x68u > data.size()) {
        return false;
    }

    headerOffset = geometryOffset + 0x20u;

    uint32_t size = modelReadU32(data, headerOffset + 0x00u);
    uint32_t flags = modelReadU32(data, headerOffset + 0x04u);
    uint32_t numStrips = modelReadU32(data, headerOffset + 0x08u);
    uint32_t vertexOffset = modelReadU32(data, headerOffset + 0x40u);

    if (size < 0x48u || size > data.size() - headerOffset) return false;
    if (numStrips == 0u || numStrips > 512u) return false;
    if (0x48u + numStrips * 0x30u > size) return false;
    if (vertexOffset < 0x48u + numStrips * 0x30u) return false;
    if (headerOffset + vertexOffset >= data.size()) return false;

    PspNativeVertexLayout layout;
    if (!buildPspNativeVertexLayout(flags, layout)) return false;

    float sx = modelReadF32(data, headerOffset + 0x20u);
    float sy = modelReadF32(data, headerOffset + 0x24u);
    float sz = modelReadF32(data, headerOffset + 0x28u);
    float tx = modelReadF32(data, headerOffset + 0x30u);
    float ty = modelReadF32(data, headerOffset + 0x34u);
    float tz = modelReadF32(data, headerOffset + 0x38u);

    return previewFiniteReasonable(sx, 1000.0f) &&
           previewFiniteReasonable(sy, 1000.0f) &&
           previewFiniteReasonable(sz, 1000.0f) &&
           previewFiniteReasonable(tx, 1000.0f) &&
           previewFiniteReasonable(ty, 1000.0f) &&
           previewFiniteReasonable(tz, 1000.0f);
}

// # Vehicle extras are stored separately and attached to the root when the clump is built.
static void attachDetachedVehicleExtra(const std::vector<uint8_t>& data,
    const std::set<uint32_t>& visitedFrames, CModelMatrix& frameMatrix) {
    const uint32_t clump = modelReadU32(data, 0x20u);
    if (!clump || uint64_t(clump) + 8u > data.size()) return;
    const uint32_t root = modelReadU32(data, size_t(clump) + 4u);
    if (!root || visitedFrames.count(root) || uint64_t(root) + 0x50u > data.size()) return;
    const auto rootMatrix = readModelMatrix(data, root + 0x10u);
    if (rootMatrix.valid) frameMatrix = multiplyModelMatrix(rootMatrix, frameMatrix);
}

static bool appendPspNativeGeometry(
    const std::vector<uint8_t>& data,
    std::vector<CModelPoint>& points,
    std::vector<CModelTriangle>& triangles,
    std::vector<CModelTexcoord>& texcoords,
    std::vector<CModelSkinWeights>& skinWeights,
    std::vector<std::string>& materialTextureNames,
    uint32_t& stripCount,
    uint32_t& rejectedMarkerCount,
    uint32_t& partCount,
    bool& usedHeaderTransform,
    uint32_t selectedAtomic = UINT32_MAX,
    std::vector<CModelPrelight>* selectedPrelights = nullptr,
    uint32_t stopFrame = 0,
    bool vehicleComponents = false,
    std::vector<uint32_t>* nativePointFrames = nullptr
) {
    if (selectedAtomic == UINT32_MAX) {
        points.clear();
        triangles.clear();
        texcoords.clear();
        skinWeights.clear();
        materialTextureNames.clear();
        if (selectedPrelights) selectedPrelights->clear();
        if (nativePointFrames) nativePointFrames->clear();
        stripCount = 0;
        rejectedMarkerCount = 0;
        partCount = 0;
        usedHeaderTransform = false;
    }
    std::map<uint32_t, int8_t> extraAtomics;
    if (vehicleComponents && data.size() >= 0x2Cu) {
        const uint32_t count = modelReadU32(data, 0x24u);
        const uint32_t table = modelReadU32(data, 0x28u);
        if (count <= 8u && table && uint64_t(table) + uint64_t(count) * 4u <= data.size()) {
            for (uint32_t index = 0; index < count; ++index) {
                extraAtomics.emplace(modelReadU32(data, size_t(table) + size_t(index) * 4u), int8_t(index));
            }
        }
    }
    bool decodedAnyGeometry = false;
    const auto vehicleAtomics = vehicleComponents ? nativeVehicleAtomics(data) : std::set<uint32_t>{};
    const size_t firstAtomic = selectedAtomic == UINT32_MAX ? 0u : selectedAtomic;
    for (size_t atomicOffset = firstAtomic; atomicOffset + 0x38u <= data.size(); atomicOffset += 4u) {
        if (selectedAtomic != UINT32_MAX && atomicOffset != selectedAtomic) break;
        if (vehicleComponents && !vehicleAtomics.empty() && !vehicleAtomics.count(uint32_t(atomicOffset))) continue;
        uint32_t sectionId = modelReadU32(data, atomicOffset);
        if (!modelIsNativeAtomicTag(sectionId) &&
            !(vehicleComponents && vehicleAtomics.count(uint32_t(atomicOffset)))) {
            continue;
        }

        uint32_t geometryOffset = modelReadU32(data, atomicOffset + 0x14u);
        if (!modelPointerLooksValid(data, geometryOffset)) {
            continue;
        }

        uint32_t headerOffset = 0;
        if (!pspNativeGeometryHeaderLooksValid(data, geometryOffset, headerOffset)) {
            continue;
        }

        uint32_t materialListPointer = modelReadU32(data, geometryOffset + 0x0Cu);
        uint32_t materialCount = modelReadU32(data, geometryOffset + 0x10u);
        std::vector<std::string> localMaterials;
        if (materialCount > 0u && materialCount <= 512u && modelPointerLooksValid(data, materialListPointer) && materialListPointer + materialCount * 4u <= data.size()) {
            for (uint32_t materialIndex = 0; materialIndex < materialCount; ++materialIndex) {
                uint32_t materialPointer = modelReadU32(data, materialListPointer + materialIndex * 4u);
                std::string textureName;
                if (modelPointerLooksValid(data, materialPointer) && materialPointer + 0x10u <= data.size()) {
                    uint32_t textureNamePointer = modelReadU32(data, materialPointer + 0x00u);
                    textureName = readModelCStringAt(data, textureNamePointer);
                }
                localMaterials.push_back(modelLowerAscii(textureName));
            }
        }
        if (localMaterials.empty()) {
            ++rejectedMarkerCount;
            continue;
        }
        const uint32_t frameOffset = modelReadU32(data, atomicOffset + 4u);
        const std::string frameName = modelLowerAscii(readLeedsFrameName(data, frameOffset));
        if (vehicleComponents && vehicleFrameIsAlternatePreviewGeometry(frameName)) continue;
        const uint32_t materialBase = uint32_t(materialTextureNames.size());
        materialTextureNames.insert(materialTextureNames.end(), localMaterials.begin(), localMaterials.end());
        CModelMatrix frameMatrix = identityModelMatrix();
        std::string framePath = frameName;
        const bool applyFrame = selectedAtomic != UINT32_MAX || vehicleComponents;
        if (applyFrame) {
            std::set<uint32_t> visited;
            uint32_t frame = frameOffset;
            while (frame && frame != stopFrame && visited.size() < 128u && visited.insert(frame).second) {
                if (!modelPointerLooksValid(data, frame) || uint64_t(frame) + 0x50u > data.size()) break;
                if (uint64_t(frame) + 0xACu <= data.size()) {
                    const auto name = modelLowerAscii(readLeedsFrameName(data, frame));
                    if (!name.empty()) framePath += "/" + name;
                }
                auto local = readModelMatrix(data, frame + 0x10u);
                if (!local.valid) break;
                local.m[3] = local.m[7] = local.m[11] = 0;
                local.m[15] = 1;
                frameMatrix = multiplyModelMatrix(local, frameMatrix);
                frame = modelReadU32(data, size_t(frame) + 4u);
            }
            if (vehicleComponents && extraAtomics.count(uint32_t(atomicOffset)) &&
                stopFrame == 0u && frame == 0u) {
                attachDetachedVehicleExtra(data, visited, frameMatrix);
            }
        }
        const size_t firstPoint = points.size();
        uint32_t size = modelReadU32(data, headerOffset + 0x00u);
        uint32_t flags = modelReadU32(data, headerOffset + 0x04u);
        uint32_t numStrips = modelReadU32(data, headerOffset + 0x08u);
        uint32_t vertexBaseOffset = modelReadU32(data, headerOffset + 0x40u);

        uint32_t weightFormat = (flags >> 9u) & 3u;
        PspNativeVertexLayout layout;
        if (!buildPspNativeVertexLayout(flags, layout)) {
            rejectedMarkerCount++;
            continue;
        }

        float scaleX = modelReadF32(data, headerOffset + 0x20u);
        float scaleY = modelReadF32(data, headerOffset + 0x24u);
        float scaleZ = modelReadF32(data, headerOffset + 0x28u);
        float posX = modelReadF32(data, headerOffset + 0x30u);
        float posY = modelReadF32(data, headerOffset + 0x34u);
        float posZ = modelReadF32(data, headerOffset + 0x38u);

        for (uint32_t stripIndex = 0; stripIndex < numStrips; ++stripIndex) {
            size_t stripHeader = size_t(headerOffset) + 0x48u + size_t(stripIndex) * 0x30u;
            if (stripHeader + 0x30u > data.size()) {
                rejectedMarkerCount++;
                continue;
            }

            uint32_t stripVertexOffset = modelReadU32(data, stripHeader + 0x00u);
            uint32_t triangleCount = modelReadU16(data, stripHeader + 0x04u);
            uint32_t materialIndex = modelReadU16(data, stripHeader + 0x06u);
            const float textureLodSlope = modelReadF32(data, stripHeader + 0x08u);
            float uvScaleX = modelReadF32(data, stripHeader + 0x0Cu);
            float uvScaleY = modelReadF32(data, stripHeader + 0x10u);

            uint8_t boneMap[8] = {};
            for (uint32_t boneMapIndex = 0; boneMapIndex < 8u; ++boneMapIndex) {
                if (stripHeader + 0x28u + boneMapIndex < data.size()) {
                    boneMap[boneMapIndex] = data[stripHeader + 0x28u + boneMapIndex];
                }
            }

            uint32_t vertexCount = triangleCount + 2u;
            if (vertexCount < 3u || vertexCount > 65535u) {
                rejectedMarkerCount++;
                continue;
            }

            size_t streamOffset = size_t(headerOffset) + size_t(vertexBaseOffset) + size_t(stripVertexOffset);
            const size_t geometryEnd = size_t(headerOffset) + size;
            if (streamOffset >= geometryEnd || vertexCount > (geometryEnd - streamOffset) / layout.stride) {
                rejectedMarkerCount++;
                continue;
            }

            if (materialIndex >= localMaterials.size()) {
                ++rejectedMarkerCount;
                continue;
            }
            uint32_t baseVertex = uint32_t(points.size());
            bool stripOk = true;
            const uint32_t weightCount = std::min(layout.numberOfWeights, 8u);
            const float safeUvScaleX = std::isfinite(uvScaleX) ? uvScaleX : 1.0f;
            const float safeUvScaleY = std::isfinite(uvScaleY) ? uvScaleY : 1.0f;
            const auto uvBytes = PspUvComponentBytes(layout.uvFormat);

            for (uint32_t vertexIndex = 0; vertexIndex < vertexCount; ++vertexIndex) {
                size_t vertexOffset = streamOffset + size_t(vertexIndex) * layout.stride;
                uint8_t rawWeights[8] = {};

                if (weightFormat == 1u) {
                    for (uint32_t weightIndex = 0; weightIndex < layout.numberOfWeights && weightIndex < 8u; ++weightIndex) {
                        rawWeights[weightIndex] = data[vertexOffset + layout.weightOffset + weightIndex];
                    }
                }

                float u = 0.0f;
                float v = 0.0f;
                if (uvBytes != 0u) {
                    const auto* rawUv = data.data() + vertexOffset + layout.uvOffset;
                    u = PspStripUv(rawUv, layout.uvFormat) * safeUvScaleX;
                    v = PspStripUv(rawUv + uvBytes, layout.uvFormat) * safeUvScaleY;
                    if (!std::isfinite(u) || !std::isfinite(v)) {
                        stripOk = false;
                        break;
                    }
                }

                CModelPoint point;
                if(layout.normalOffset!=SIZE_MAX)storeNativeNormal(point,
                    int8_t(data[vertexOffset+layout.normalOffset])/128.f,
                    int8_t(data[vertexOffset+layout.normalOffset+1])/128.f,
                    int8_t(data[vertexOffset+layout.normalOffset+2])/128.f);
                if (layout.positionFormat == 1u) {
                    int8_t rawX = static_cast<int8_t>(data[vertexOffset + layout.positionOffset + 0u]);
                    int8_t rawY = static_cast<int8_t>(data[vertexOffset + layout.positionOffset + 1u]);
                    int8_t rawZ = static_cast<int8_t>(data[vertexOffset + layout.positionOffset + 2u]);
                    point.x = float(rawX) / 128.0f * scaleX + posX;
                    point.y = float(rawY) / 128.0f * scaleY + posY;
                    point.z = float(rawZ) / 128.0f * scaleZ + posZ;
                } else if (layout.positionFormat == 2u) {
                    int16_t rawX = modelReadI16(data, vertexOffset + layout.positionOffset + 0u);
                    int16_t rawY = modelReadI16(data, vertexOffset + layout.positionOffset + 2u);
                    int16_t rawZ = modelReadI16(data, vertexOffset + layout.positionOffset + 4u);
                    point.x = float(rawX) / 32768.0f * scaleX + posX;
                    point.y = float(rawY) / 32768.0f * scaleY + posY;
                    point.z = float(rawZ) / 32768.0f * scaleZ + posZ;
                } else {
                    point.x = modelReadF32(data,vertexOffset+layout.positionOffset) * scaleX + posX;
                    point.y = modelReadF32(data,vertexOffset+layout.positionOffset+4u) * scaleY + posY;
                    point.z = modelReadF32(data,vertexOffset+layout.positionOffset+8u) * scaleZ + posZ;
                }

                if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) {
                    stripOk = false;
                    break;
                }

                if (applyFrame) point = transformModelPoint(frameMatrix, point, true);
                points.push_back(point);
                texcoords.push_back({u, v});
                if (selectedPrelights) {
                    CModelPrelight color;
                    if (layout.colorOffset != SIZE_MAX) {
                        const size_t offset = vertexOffset + layout.colorOffset;
                        if (layout.colorFormat == 7u) {
                            color.red = data[offset];
                            color.green = data[offset + 1u];
                            color.blue = data[offset + 2u];
                            color.alpha = data[offset + 3u];
                            color.encoding = ePrelightEncoding::Rgba8888;
                        } else {
                            const uint16_t packed = modelReadU16(data, offset);
                            const auto expand = [](uint32_t value) {
                                value &= 31u;
                                return uint8_t((value << 3u) | (value >> 2u));
                            };
                            color.red = expand(packed);
                            color.green = expand(packed >> 5u);
                            color.blue = expand(packed >> 10u);
                            color.alpha = (packed & 0x8000u) ? 255u : 0u;
                            color.encoding = ePrelightEncoding::Psp5551;
                        }
                        color.fileOffset = uint32_t(offset);
                        color.valid = true;
                    }
                    selectedPrelights->push_back(color);
                }

                CModelSkinWeights weights;
                if (weightFormat == 1u) {
                    std::array<uint32_t, 8> order{{0, 1, 2, 3, 4, 5, 6, 7}};
                    std::sort(order.begin(), order.begin() + weightCount, [&](uint32_t a, uint32_t b) {
                        return rawWeights[a] > rawWeights[b];
                    });

                    float totalWeight = 0.0f;
                    for (uint32_t orderIndex = 0; orderIndex < weightCount && weights.influenceCount < CModelSkinWeights::MaxInfluences; ++orderIndex) {
                        uint32_t weightIndex = order[orderIndex];
                        if (rawWeights[weightIndex] == 0u) continue;

                        CModelSkinInfluence& influence = weights.influences[weights.influenceCount++];
                        influence.boneIndex = boneMap[weightIndex];
                        influence.rawMatrixIndex = boneMap[weightIndex];
                        influence.rawPackedWord = rawWeights[weightIndex];
                        influence.weight = float(rawWeights[weightIndex]) / 128.0f;
                        totalWeight += influence.weight;
                    }

                    if (weights.influenceCount > 0u && totalWeight > 0.00001f) {
                        for (uint32_t influenceIndex = 0; influenceIndex < weights.influenceCount; ++influenceIndex) {
                            weights.influences[influenceIndex].weight /= totalWeight;
                        }
                        weights.valid = true;
                    }
                }
                skinWeights.push_back(weights);
            }

            if (!stripOk || points.size() < size_t(baseVertex) + 3u) {
                points.resize(baseVertex);
                texcoords.resize(baseVertex);
                skinWeights.resize(baseVertex);
                if (selectedPrelights) selectedPrelights->resize(baseVertex);
                rejectedMarkerCount++;
                continue;
            }

            const size_t firstTriangle = triangles.size();
            appendTriangleStripPreview(baseVertex, points.size() - baseVertex,
                materialBase + materialIndex, points, triangles, true);
            for (size_t index = firstTriangle; index < triangles.size(); ++index)
                triangles[index].pspTextureLodSlope = textureLodSlope;
            if (nativePointFrames) nativePointFrames->resize(points.size(), frameOffset);
            if (vehicleComponents) {
                std::string partName = frameName;
                const size_t damageSuffix = partName.find("_dam");
                bool damaged = damageSuffix != std::string::npos;
                if (damaged) partName.erase(damageSuffix, 4u);
                const size_t healthySuffix = partName.find("_ok");
                if (healthySuffix != std::string::npos) partName.erase(healthySuffix, 3u);
                const uint16_t state = modelReadU16(data, atomicOffset + 0x2Au) & 3u;
                if (state) damaged = state == 2u;
                for (size_t index = firstTriangle; index < triangles.size(); ++index) {
                    auto& triangle = triangles[index];
                    triangle.vehiclePart = partName;
                    triangle.damagedPart = damaged;
                    const auto extra = extraAtomics.find(uint32_t(atomicOffset));
                    if (extra != extraAtomics.end()) triangle.vehicleExtraIndex = extra->second;
                    triangle.vehicleWheel = framePath.find("wheel") != std::string::npos;
                    triangle.vehicleFrontWheel = framePath.find("wheel_lf") != std::string::npos ||
                        framePath.find("wheel_rf") != std::string::npos ||
                        framePath.find("wheel_fl") != std::string::npos ||
                        framePath.find("wheel_fr") != std::string::npos ||
                        framePath.find("front") != std::string::npos;
                    const bool rear = framePath.find("wheel_lr") != std::string::npos ||
                        framePath.find("wheel_rr") != std::string::npos ||
                        framePath.find("wheel_rl") != std::string::npos ||
                        framePath.find("rear") != std::string::npos;
                    if (triangle.vehicleWheel && !triangle.vehicleFrontWheel && !rear)
                        triangle.vehicleFrontWheel = frameMatrix.m[13] > 0;
                    triangle.vehiclePivot = {frameMatrix.m[12], frameMatrix.m[13], frameMatrix.m[14]};
                }
            }
            stripCount++;
            decodedAnyGeometry = true;
        }

        if (points.size() == firstPoint) materialTextureNames.resize(materialBase);
        partCount += numStrips;
        usedHeaderTransform = true;
    }

    return decodedAnyGeometry && points.size() >= 3u && !triangles.empty();
}

static void appendLeedsAtomicPrelights(const std::vector<uint8_t>& data,size_t marker,
    size_t end,size_t vertexCount,std::vector<CModelPrelight>& output) {
    end=std::min(end,data.size());
    const auto fits=[&](size_t offset,size_t length,size_t limit) {
        return offset<=limit&&length<=limit-offset;
    };
    std::vector<CModelPrelight> colors(vertexCount);
    const auto append=[&] {output.insert(output.end(),colors.begin(),colors.end());};
    if(!vertexCount||vertexCount>128||!fits(marker,0x34,end)||
        data[marker+0x32]!=vertexCount) {append();return;}
    size_t cursor=alignModelOffset4(marker+0x34+vertexCount*6);
    if(!fits(cursor,0x20,end)||modelReadU32(data,cursor)!=0x20000000u||
        modelReadU32(data,cursor+8)!=0x30000000u) {append();return;}
    cursor+=0x1C;
    if(!fits(cursor,4,end)||data[cursor+3]!=0x76u) {append();return;}
    size_t count=data[cursor+2];if(!count||count>128)count=vertexCount;
    cursor=alignModelOffset4(cursor+4+count*2);
    if(!fits(cursor,4,end)) {append();return;}
    if(data[cursor+3]==0x6Au) {
        count=data[cursor+2];if(!count||count>128)count=vertexCount;
        cursor=alignModelOffset4(cursor+4+count*3);
    }
    if(!fits(cursor,4,end)) {append();return;}
    const uint8_t format=data[cursor+3];
    const bool packed=format==0x6Fu||format==0x7Fu;
    if(!packed&&format!=0x6Eu&&format!=0x7Eu) {append();return;}
    count=data[cursor+2];if(!count||count>128)count=vertexCount;
    const size_t payload=cursor+4;
    if(count<vertexCount||!fits(payload,count*(packed?2:4),end)) {append();return;}
    for(size_t index=0;index<vertexCount;++index) {
        auto& color=colors[index];const size_t offset=payload+index*(packed?2:4);
        if(packed) {
            const uint16_t rgba=modelReadU16(data,offset);
            color.red=uint8_t((rgba&31u)*255u/31u);
            color.green=uint8_t(((rgba>>5)&31u)*255u/31u);
            color.blue=uint8_t(((rgba>>10)&31u)*255u/31u);
            color.alpha=(rgba&0x8000u)?255:0;
        } else {
            color.red=data[offset];color.green=data[offset+1];color.blue=data[offset+2];color.alpha=data[offset+3];
        }
        color.fileOffset=uint32_t(offset);
        color.encoding=packed?ePrelightEncoding::Ps2Vif5551:ePrelightEncoding::Ps2VifRgba8888;
        color.valid=true;
    }
    append();
}

static bool appendLeedsVehicleAtomicGeometry(
    const std::vector<uint8_t>& data,
    std::vector<CModelPoint>& points,
    std::vector<CModelTriangle>& triangles,
    std::vector<CModelTexcoord>& texcoords,
    std::vector<CModelSkinWeights>& skinWeights,
    std::vector<std::string>& materialTextureNames,
    uint32_t& stripCount,
    uint32_t& rejectedMarkerCount,
    uint32_t& partCount,
    bool& usedHeaderTransform,
    uint32_t selectedAtomic=UINT32_MAX,
    std::vector<CModelPrelight>* selectedPrelights=nullptr,
    uint32_t stopFrame=0,
    bool vehicleComponents=false,
    std::vector<uint32_t>* nativePointFrames=nullptr
) {
    if (selectedAtomic != UINT32_MAX && uint64_t(selectedAtomic) + 0x38u <= data.size()) {
        const uint32_t geometry = modelReadU32(data, size_t(selectedAtomic) + 0x14u);
        uint32_t header = 0;
        if (modelIsNativeAtomicTag(modelReadU32(data, selectedAtomic)) &&
            pspNativeGeometryHeaderLooksValid(data, geometry, header)) {
            return appendPspNativeGeometry(data, points, triangles, texcoords, skinWeights,
                materialTextureNames, stripCount, rejectedMarkerCount, partCount, usedHeaderTransform,
                selectedAtomic, selectedPrelights, stopFrame, vehicleComponents, nativePointFrames);
        }
    }
    // # Select before frame/geometry deduplication: healthy and damaged atomics may intentionally share their frame or geometry with another entry.
    std::vector<CGeometryLayout> layouts = collectLeedsGeometryLayouts(data,selectedAtomic);
    if (layouts.empty()) return false;

    const size_t maximumPreviewPoints = 250000u;
    const size_t maximumPreviewTriangles = 250000u;
    bool decodedAny = false;

    std::map<uint32_t, int8_t> extraAtomics;
    if (vehicleComponents && data.size() >= 0x2C) {
        const uint32_t count = modelReadU32(data, 0x24), table = modelReadU32(data, 0x28);
        if (count <= 8 && table && uint64_t(table) + uint64_t(count) * 4 <= data.size())
            for (uint32_t index = 0; index < count; ++index)
                extraAtomics.emplace(modelReadU32(data, size_t(table) + size_t(index) * 4), int8_t(index));
    }
    for (const CGeometryLayout& layout : layouts) {
        if(selectedAtomic!=UINT32_MAX&&layout.atomicOffset!=selectedAtomic)continue;
        if (vehicleFrameIsAlternatePreviewGeometry(layout.frameName)) continue;

        const size_t geometryEnd = layout.geoEnd;
        if (geometryEnd <= layout.geoStart) continue;

        const uint32_t materialBase = uint32_t(materialTextureNames.size());
        materialTextureNames.insert(
            materialTextureNames.end(),
            layout.materialTextureNames.begin(),
            layout.materialTextureNames.end());

        CModelMatrix frameMatrix=identityModelMatrix();
        std::string framePath=layout.frameName;
        std::set<uint32_t> visitedFrames;
        uint32_t frame=layout.frameOffset;
        while(frame&&frame!=stopFrame&&visitedFrames.size()<128&&visitedFrames.insert(frame).second) {
            if(!modelPointerLooksValid(data,frame)||uint64_t(frame)+0x50>data.size()) break;
            if(uint64_t(frame)+0xAC<=data.size()) {
                const auto name=modelLowerAscii(readLeedsFrameName(data,frame));
                if(!name.empty())framePath+="/"+name;
            }
            auto local=readModelMatrix(data,frame+0x10);
            if(!local.valid) break;
            // # RSL matrix padding contains flags, not homogeneous coordinates.
            local.m[3]=local.m[7]=local.m[11]=0;local.m[15]=1;
            frameMatrix=multiplyModelMatrix(local,frameMatrix);
            frame=modelReadU32(data,size_t(frame)+4);
        }

        if (vehicleComponents && extraAtomics.count(layout.atomicOffset) &&
            stopFrame == 0u && frame == 0u) {
            attachDetachedVehicleExtra(data, visitedFrames, frameMatrix);
        }

        bool layoutDecoded = false;
        for (size_t partIndex = 0; partIndex < layout.parts.size(); ++partIndex) {
            const CGeometryPartEntry& part = layout.parts[partIndex];
            size_t partStart = size_t(layout.geoStart) + size_t(part.stripOffset);
            if (partStart >= geometryEnd || partStart >= data.size()) {
                ++rejectedMarkerCount;
                continue;
            }

            std::vector<CDmaVifStream> packets;
            if (!collectLeedsDmaPackets(data, partStart, geometryEnd, packets)) {
                ++rejectedMarkerCount;
                continue;
            }
            bool partHadPacket = false;
            for (const CDmaVifStream& packet : packets) {
                const size_t beforePointCount = points.size();
                const size_t beforeTriangleCount = triangles.size();
                const size_t beforeSkinWeightCount = skinWeights.size();
                const uint32_t materialIndex = materialBase + part.materialIndex;

                if (appendExactLeedsSplitMarker(
                        packet.bytes, 0, packet.bytes.size(), materialIndex, layout.transform,
                        points, triangles, texcoords, skinWeights, &part)) {
                    if (selectedPrelights) {
                        const size_t firstColor = selectedPrelights->size();
                        appendLeedsAtomicPrelights(packet.bytes, 0, packet.bytes.size(),
                            points.size() - beforePointCount, *selectedPrelights);
                        for (size_t index = firstColor; index < selectedPrelights->size(); ++index) {
                            auto& color = (*selectedPrelights)[index];
                            if (color.valid && color.fileOffset < packet.sourceOffsets.size())
                                color.fileOffset = uint32_t(packet.sourceOffsets[color.fileOffset]);
                        }
                    }
                    for (size_t vertexIndex = beforePointCount; vertexIndex < points.size(); ++vertexIndex) {
                        points[vertexIndex] = transformModelPoint(frameMatrix, points[vertexIndex]);
                    }
                    if (nativePointFrames) nativePointFrames->resize(points.size(), layout.frameOffset);
                    std::string partName = modelLowerAscii(layout.frameName);
                    const size_t damageSuffix = partName.find("_dam");
                    bool damaged = damageSuffix != std::string::npos;
                    if (damageSuffix != std::string::npos) partName.erase(damageSuffix, 4);
                    const size_t healthySuffix = partName.find("_ok");
                    if (healthySuffix != std::string::npos) partName.erase(healthySuffix, 3);
                    if (vehicleComponents) {
                        const uint16_t componentState = modelReadU16(data,
                            size_t(layout.atomicOffset) + 0x2Au) & 3u;
                        // # Native damage callbacks select these bits. Both variants can reference the same dummy frame and have no name suffix.
                        if (componentState != 0) damaged = componentState == 2u;
                    }
                    for (size_t triangleIndex = beforeTriangleCount; triangleIndex < triangles.size(); ++triangleIndex) {
                        triangles[triangleIndex].vehiclePart = partName;
                        const auto extra = extraAtomics.find(layout.atomicOffset);
                        if (extra != extraAtomics.end()) triangles[triangleIndex].vehicleExtraIndex = extra->second;
                        triangles[triangleIndex].damagedPart = damaged;
                        triangles[triangleIndex].vehicleWheel=framePath.find("wheel")!=std::string::npos;
                        triangles[triangleIndex].vehicleFrontWheel=framePath.find("wheel_lf")!=std::string::npos||
                            framePath.find("wheel_rf")!=std::string::npos||framePath.find("wheel_fl")!=std::string::npos||
                            framePath.find("wheel_fr")!=std::string::npos||framePath.find("front")!=std::string::npos;
                        triangles[triangleIndex].vehiclePivot={frameMatrix.m[12],frameMatrix.m[13],frameMatrix.m[14]};
                        const bool rear=framePath.find("wheel_lr")!=std::string::npos||framePath.find("wheel_rr")!=std::string::npos||
                            framePath.find("wheel_rl")!=std::string::npos||framePath.find("rear")!=std::string::npos;
                        if(triangles[triangleIndex].vehicleWheel&&!triangles[triangleIndex].vehicleFrontWheel&&!rear)
                            triangles[triangleIndex].vehicleFrontWheel=frameMatrix.m[13]>0;
                    }
                    partHadPacket = true;
                    layoutDecoded = true;
                    decodedAny = true;
                    ++stripCount;
                } else {
                    points.resize(beforePointCount);
                    texcoords.resize(beforePointCount);
                    skinWeights.resize(beforeSkinWeightCount);
                    triangles.resize(beforeTriangleCount);
                    ++rejectedMarkerCount;
                }

                if (points.size() >= maximumPreviewPoints || triangles.size() >= maximumPreviewTriangles) break;
            }

            ++partCount;
            if (!partHadPacket) ++rejectedMarkerCount;
            if (points.size() >= maximumPreviewPoints || triangles.size() >= maximumPreviewTriangles) break;
        }

        if (!layoutDecoded) {
            materialTextureNames.resize(materialBase);
        }

        if (points.size() >= maximumPreviewPoints || triangles.size() >= maximumPreviewTriangles) break;
    }

    usedHeaderTransform = decodedAny;
    return decodedAny && points.size() >= 3u && !triangles.empty();
}

// # PS2 - Cutscene atomics
static std::set<uint32_t> ps2CutsceneRigidAtomics(const std::vector<uint8_t>& data) {
    constexpr uint32_t clump=0x20u,head=clump+8u;
    if(data.size()<0x30u||modelReadU32(data,0)!=0x006d646cu||modelReadU32(data,clump)!=2u)return {};
    std::set<uint32_t> atomics;
    for(uint32_t link=modelReadU32(data,head);link!=head;link=modelReadU32(data,link)) {
        if(link<0x1cu||uint64_t(link)+8u>data.size()||atomics.size()>=4096u)return {};
        const uint32_t atomic=link-0x1cu;
        if(!looksLikeAtomicAt(data,atomic)||modelReadU32(data,atomic+0x18u)!=clump||
            !atomics.insert(atomic).second)return {};
        const uint32_t geometry=modelReadU32(data,atomic+0x14u);
        uint32_t pspHeader=0;
        if(!geometry||uint64_t(geometry)+0x60u>data.size()||modelReadU32(data,geometry+0x18u)||
            pspNativeGeometryHeaderLooksValid(data,geometry,pspHeader))return {};
    }
    return atomics;
}

static bool appendExactLeedsStripGeometry(
    const std::vector<uint8_t>& data,
    std::vector<CModelPoint>& points,
    std::vector<CModelTriangle>& triangles,
    std::vector<CModelTexcoord>& texcoords,
    std::vector<CModelSkinWeights>& skinWeights,
    std::vector<std::string>& materialTextureNames,
    uint32_t& stripCount,
    uint32_t& rejectedMarkerCount,
    uint32_t& partCount,
    bool& usedHeaderTransform,
    bool& usedPspNativeSkinPalette,
    eModelKind modelKind,
    std::vector<CModelPrelight>& prelights,
    std::vector<uint32_t>& nativePointFrames,
    bool& nativePointFramesApplied
) {
    points.clear();
    triangles.clear();
    texcoords.clear();
    skinWeights.clear();
    prelights.clear();
    materialTextureNames.clear();
    nativePointFrames.clear();
    nativePointFramesApplied = false;
    stripCount = 0;
    rejectedMarkerCount = 0;
    partCount = 0;
    usedHeaderTransform = false;
    usedPspNativeSkinPalette = false;

    if (data.size() >= 4 && data[0] == 'M' && data[1] == 'G' && data[2] == 0 && data[3] == 0) {
        return appendMgVehicleRawPreviewGeometry(data, points, triangles, texcoords, skinWeights, materialTextureNames, stripCount, rejectedMarkerCount, partCount, usedHeaderTransform);
    }

    if(modelKind==eModelKind::CutsceneModel) {
        const auto atomics=ps2CutsceneRigidAtomics(data);
        if(atomics.size()>1u) {
            for(uint32_t atomic:atomics) {
                if(!appendLeedsVehicleAtomicGeometry(data,points,triangles,texcoords,skinWeights,
                    materialTextureNames,stripCount,rejectedMarkerCount,partCount,usedHeaderTransform,
                    atomic,&prelights,0,false,&nativePointFrames))return false;
            }
            nativePointFramesApplied=true;
            return true;
        }
    }
    const bool preferVehicleAtomicLayout=modelKind==eModelKind::VehicleModel;
    if (preferVehicleAtomicLayout &&
        appendLeedsVehicleAtomicGeometry(
            data, points, triangles, texcoords, skinWeights, materialTextureNames,
            stripCount, rejectedMarkerCount, partCount, usedHeaderTransform, UINT32_MAX, &prelights, 0, true,
            &nativePointFrames)) {
        nativePointFramesApplied = true;
        return true;
    }
    nativePointFrames.clear();

    if (appendPspNativeGeometry(data, points, triangles, texcoords, skinWeights, materialTextureNames,
            stripCount, rejectedMarkerCount, partCount, usedHeaderTransform,
            UINT32_MAX, &prelights, 0, preferVehicleAtomicLayout, &nativePointFrames)) {
        nativePointFramesApplied = preferVehicleAtomicLayout;
        usedPspNativeSkinPalette = true;
        return true;
    }

    CGeometryLayout layout;
    if (!findLeedsGeometryLayout(data, layout)) {
        return appendGlobalLeedsStripMarkerFallbackGeometry(data, points, triangles, texcoords, skinWeights, materialTextureNames, stripCount, rejectedMarkerCount, partCount, usedHeaderTransform);
    }

    usedHeaderTransform = layout.transform.valid;
    materialTextureNames = layout.materialTextureNames;
    partCount = uint32_t(layout.parts.size());

    const size_t maximumPreviewPoints = 200000;
    const size_t maximumPreviewTriangles = 200000;

    for (size_t partIndex = 0; partIndex < layout.parts.size(); ++partIndex) {
        const CGeometryPartEntry& part = layout.parts[partIndex];
        size_t partStart = size_t(layout.geoStart) + size_t(part.stripOffset);
        if (partStart >= data.size()) {
            rejectedMarkerCount++;
            continue;
        }

        std::vector<CDmaVifStream> packets;
        if (!collectLeedsDmaPackets(data, partStart, layout.geoEnd, packets)) {
            ++rejectedMarkerCount;
            continue;
        }
        bool partHadPacket = false;
        for (const CDmaVifStream& packet : packets) {
            size_t beforePointCount = points.size();
            size_t beforeTriangleCount = triangles.size();
            size_t beforeSkinWeightCount = skinWeights.size();
            if (appendExactLeedsSplitMarker(packet.bytes, 0, packet.bytes.size(), part.materialIndex, layout.transform, points, triangles, texcoords, skinWeights, &part)) {
                const size_t firstColor = prelights.size();
                appendLeedsAtomicPrelights(packet.bytes, 0, packet.bytes.size(),
                    points.size() - beforePointCount, prelights);
                for (size_t index = firstColor; index < prelights.size(); ++index) {
                    auto& color = prelights[index];
                    if (color.valid && color.fileOffset < packet.sourceOffsets.size())
                        color.fileOffset = uint32_t(packet.sourceOffsets[color.fileOffset]);
                }
                partHadPacket = true;
                nativePointFrames.resize(points.size(), layout.frameOffset);
                stripCount++;
            } else {
                points.resize(beforePointCount);
                texcoords.resize(beforePointCount);
                skinWeights.resize(beforeSkinWeightCount);
                triangles.resize(beforeTriangleCount);
                rejectedMarkerCount++;
            }

            if (points.size() >= maximumPreviewPoints || triangles.size() >= maximumPreviewTriangles) break;
        }

        if (!partHadPacket) rejectedMarkerCount++;
        if (points.size() >= maximumPreviewPoints || triangles.size() >= maximumPreviewTriangles) break;
    }

    return stripCount > 0 && points.size() >= 3 && !triangles.empty();
}

void CModelFile::collectPreviewPoints() {
    points.clear();
    triangles.clear();
    texcoords.clear();
    skinWeights.clear();
    materialTextureNames.clear();
    previewUsesPspNativeSkinPalette = false;

    uint32_t stripCount = 0;
    uint32_t rejectedMarkerCount = 0;
    uint32_t partCount = 0;
    bool usedHeaderTransform = false;
    if (appendExactLeedsStripGeometry(
            data, points, triangles, texcoords, skinWeights, materialTextureNames,
            stripCount, rejectedMarkerCount, partCount, usedHeaderTransform,
            previewUsesPspNativeSkinPalette, kind, prelights,
            nativePointFrames, nativePointFramesApplied)) {
        std::ostringstream line;
        line << "Preview: " << points.size() << " vertices, " << triangles.size()
             << " triangles, strips=" << stripCount << ", parts=" << partCount;
        line << (usedHeaderTransform ? ", header transform=yes" : ", header transform=no");
        if (data.size() >= 4 && data[0] == 'M' && data[1] == 'G' && data[2] == 0 && data[3] == 0) {
            line << ", MG compact path";
        } else if (kind == eModelKind::VehicleModel) {
            line << ", vehicle atomic frames";
        } else if (partCount > 0 && materialTextureNames.size() == 1 && materialTextureNames[0] == "<global-scan>") {
            line << ", global scan";
        }
        if (rejectedMarkerCount > 0) line << ", rejected=" << rejectedMarkerCount;
        outputLines.push_back({line.str()});

        if (!materialTextureNames.empty()) {
            std::ostringstream mats;
            mats << "Materials:";
            for (size_t index = 0; index < materialTextureNames.size(); ++index) {
                mats << " " << index << ":" << (materialTextureNames[index].empty() ? "-" : materialTextureNames[index]);
            }
            outputLines.push_back({mats.str()});
        }

        if (skinWeights.size() == points.size()) {
            uint32_t validSkinWeightCount = 0;
            uint32_t influenceTotal = 0;
            for (const auto& weights : skinWeights) {
                if (!weights.valid) continue;
                validSkinWeightCount++;
                influenceTotal += weights.influenceCount;
            }

            if (kind == eModelKind::PedModel || kind == eModelKind::CutsceneModel || validSkinWeightCount > 0) {
                std::ostringstream skinLine;
                skinLine << "Skin: " << validSkinWeightCount << "/" << skinWeights.size() << " weighted vertices";
                if (validSkinWeightCount > 0) skinLine << ", influences=" << influenceTotal;
                outputLines.push_back({skinLine.str()});
            } else {
                outputLines.push_back({"Skin: skipped for rigid model type."});
            }
        }
        return;
    }

    CGeometryLayout rejectedLayout;
    if (findLeedsGeometryLayout(data, rejectedLayout)) {
        points.clear();
        triangles.clear();
        texcoords.clear();
        skinWeights.clear();
        prelights.clear();
        outputLines.push_back({"Preview: native DMA/VIF geometry failed bounded decoding."});
        return;
    }

    outputLines.push_back({"Preview: no Leeds strip markers found; using float point runs."});

    struct RunCandidate { size_t offset = 0; size_t count = 0; };
    std::vector<RunCandidate> runs;

    size_t runStart = 0;
    size_t runCount = 0;
    for (size_t offset = 0; offset + 12 <= data.size(); offset += 4) {
        float x = modelReadF32(data, offset + 0);
        float y = modelReadF32(data, offset + 4);
        float z = modelReadF32(data, offset + 8);
        bool sane = sanePreviewFloat(x) && sanePreviewFloat(y) && sanePreviewFloat(z);
        bool notAllZero = std::fabs(x) + std::fabs(y) + std::fabs(z) > 0.0001f;
        if (sane && notAllZero) {
            if (runCount == 0) runStart = offset;
            runCount++;
        } else {
            if (runCount >= 12) runs.push_back({runStart, runCount});
            runCount = 0;
        }
    }
    if (runCount >= 12) runs.push_back({runStart, runCount});

    std::sort(runs.begin(), runs.end(), [](const RunCandidate& a, const RunCandidate& b) { return a.count > b.count; });
    if (runs.empty()) return;

    size_t selectedOffset = runs.front().offset;
    size_t selectedCount = std::min<size_t>(runs.front().count, 4096);
    for (size_t i = 0; i < selectedCount; ++i) {
        size_t offset = selectedOffset + i * 4;
        if (offset + 12 > data.size()) break;
        float x = modelReadF32(data, offset + 0);
        float y = modelReadF32(data, offset + 4);
        float z = modelReadF32(data, offset + 8);
        if (sanePreviewFloat(x) && sanePreviewFloat(y) && sanePreviewFloat(z)) {
            points.push_back({x, y, z});
            texcoords.push_back({0.0f, 0.0f});
        }
    }
}

// # .MDL - Bones & frames
void CModelFile::collectArmatureBones() {
    bones.clear();

    if (kind != eModelKind::PedModel && kind != eModelKind::CutsceneModel) {
        return;
    }

    struct NodeCandidate {
        uint32_t offset = 0;
        std::string kind;
        uint32_t parentPtr = 0;
        uint32_t childPtr = 0;
        uint32_t nextPtr = 0;
        uint32_t rootPtr = 0;
        uint32_t nodeId = 0xFFFFFFFFu;
        bool hasLocalPosition = false;
        bool hasLocalRotation = false;
        bool hasWorldPosition = false;
        bool hasWorldRotation = false;
        CModelPoint localPosition;
        CModelPoint worldPosition;
        CModelMatrix localMatrix;
        CModelMatrix worldMatrix;
        float localRotationX = 0.0f;
        float localRotationY = 0.0f;
        float localRotationZ = 0.0f;
        float localRotationW = 1.0f;
        float worldRotationX = 0.0f;
        float worldRotationY = 0.0f;
        float worldRotationZ = 0.0f;
        float worldRotationW = 1.0f;
    };

    struct HierarchyInfo {
        bool valid = false;
        uint32_t offset = 0;
        uint32_t count = 0;
        uint32_t entriesPtr = 0;
        uint32_t anchorFrame = 0;
    };

    struct HierarchyEntry {
        uint32_t packed = 0;
        uint32_t ordinal = 0;
        uint32_t boneId = 0;
        uint32_t nodeIndex = 0;
        uint32_t boneType = 0;
        uint32_t frameOffset = 0;
        bool useFrameName = false;
    };

    std::vector<NodeCandidate> nodes;
    std::map<uint32_t, uint32_t> offsetToNode;

    for (size_t offset = 0; offset + 0xA0 <= data.size(); offset += 4) {
        uint32_t sectionId = modelReadU32(data, offset);
        std::string kindName = classifySectionId(sectionId);
        if (kindName != "RslNode1" && kindName != "RslNode2") continue;

        CModelPoint localPosition = readModelMatrixPosition(data, uint32_t(offset + 0x10));
        CModelMatrix localMatrix = readModelMatrix(data, uint32_t(offset + 0x10));
        CModelMatrix worldMatrix = readModelMatrix(data, uint32_t(offset + 0x50));
        CModelPoint worldPosition = matrixModelPosition(worldMatrix);

        float localRotationX = 0.0f;
        float localRotationY = 0.0f;
        float localRotationZ = 0.0f;
        float localRotationW = 1.0f;
        bool hasLocalRotation = matrixModelRotationToQuat(localMatrix, localRotationX, localRotationY, localRotationZ, localRotationW);

        float worldRotationX = 0.0f;
        float worldRotationY = 0.0f;
        float worldRotationZ = 0.0f;
        float worldRotationW = 1.0f;
        bool hasWorldRotation = matrixModelRotationToQuat(worldMatrix, worldRotationX, worldRotationY, worldRotationZ, worldRotationW);

        bool hasLocalPosition = modelPointLooksReasonable(localPosition, 10000.0f);
        bool hasWorldPosition = modelPointLooksReasonable(worldPosition, 10000.0f);
        if (!hasLocalPosition && !hasWorldPosition) continue;

        uint32_t candidateRootPtr = modelReadU32(data, offset + 0x98);
        uint32_t candidateParentPtr = modelReadU32(data, offset + 0x04);
        bool pspFrameTag = sectionId == 0x0C000000u || ((sectionId & 0xFF0000FFu) == 0x01000000u) || ((sectionId & 0xFF0000FFu) == 0x03000000u);
        if (pspFrameTag) {
            bool rootPtrLooksUseful = candidateRootPtr == 0 || modelPointerLooksValid(data, candidateRootPtr);
            bool parentPtrLooksUseful = candidateParentPtr == 0 || modelPointerLooksValid(data, candidateParentPtr);
            if (!rootPtrLooksUseful || !parentPtrLooksUseful) continue;
        }

        NodeCandidate node;
        node.offset = uint32_t(offset);
        node.kind = kindName;
        node.parentPtr = modelReadU32(data, offset + 0x04);
        node.childPtr = modelReadU32(data, offset + 0x90);
        node.nextPtr = modelReadU32(data, offset + 0x94);
        node.rootPtr = modelReadU32(data, offset + 0x98);
        node.nodeId = modelReadU32(data, offset + 0x9C);
        node.localPosition = localPosition;
        node.worldPosition = worldPosition;
        node.localMatrix = localMatrix;
        node.worldMatrix = worldMatrix;
        node.localRotationX = localRotationX;
        node.localRotationY = localRotationY;
        node.localRotationZ = localRotationZ;
        node.localRotationW = localRotationW;
        node.worldRotationX = worldRotationX;
        node.worldRotationY = worldRotationY;
        node.worldRotationZ = worldRotationZ;
        node.worldRotationW = worldRotationW;
        node.hasLocalPosition = hasLocalPosition;
        node.hasLocalRotation = hasLocalRotation;
        node.hasWorldPosition = hasWorldPosition;
        node.hasWorldRotation = hasWorldRotation;

        offsetToNode[node.offset] = uint32_t(nodes.size());
        nodes.push_back(node);
    }

    if (nodes.empty()) return;

    auto nodeExists = [&](uint32_t offset) -> bool {
        return offsetToNode.find(offset) != offsetToNode.end();
    };

    std::map<uint32_t, uint32_t> directBoneIdToNodeOffset;
    std::map<uint32_t, uint32_t> compactBoneIdToNodeOffset;
    for (const NodeCandidate& node : nodes) {
        if (node.nodeId == 0xFFFFFFFFu) continue;
        if (node.nodeId > 10000u) continue;
        directBoneIdToNodeOffset[node.nodeId] = node.offset;
        if (node.nodeId > 255u) {
            const uint32_t token = node.nodeId & 0xFFu;
            const auto inserted = compactBoneIdToNodeOffset.emplace(token, node.offset);
            if (!inserted.second) inserted.first->second = 0;
        }
    }
    for (auto& entry : compactBoneIdToNodeOffset)
        if (directBoneIdToNodeOffset.count(entry.first)) entry.second = 0;

    HierarchyInfo hierarchy;
    for (size_t atomicOffset = 0; atomicOffset + 0x34 <= data.size(); atomicOffset += 4) {
        uint32_t sectionId = modelReadU32(data, atomicOffset);
        std::string kindName = classifySectionId(sectionId);
        if (kindName != "Atomic") continue;

        uint32_t candidate = modelReadU32(data, atomicOffset + 0x2C);
        if (candidate + 0x38 > data.size()) continue;
        uint32_t tag = modelReadU32(data, candidate + 0x00);
        uint32_t count = modelReadU32(data, candidate + 0x04);
        uint32_t entriesPtr = modelReadU32(data, candidate + 0x30);
        uint32_t anchorFrame = modelReadU32(data, candidate + 0x34);
        if (tag != 0x00003000u) continue;
        if (count == 0 || count > 80) continue;
        if (entriesPtr == 0 || entriesPtr + count * 8u > data.size()) continue;
        if (!nodeExists(anchorFrame)) continue;

        hierarchy.valid = true;
        hierarchy.offset = candidate;
        hierarchy.count = count;
        hierarchy.entriesPtr = entriesPtr;
        hierarchy.anchorFrame = anchorFrame;
        break;
    }

    if(kind==eModelKind::PedModel && !hierarchy.valid) {
        nativePspBindPoseError="Native pedestrian hierarchy missing or invalid; frame guessing disabled.";
        outputLines.push_back({nativePspBindPoseError});
        return;
    }

    auto replaceAllAscii = [](std::string& value, const std::string& oldText, const std::string& newText) -> void {
        if (oldText.empty()) return;
        size_t pos = 0;
        while ((pos = value.find(oldText, pos)) != std::string::npos) {
            value.replace(pos, oldText.size(), newText);
            pos += newText.size();
        }
    };

    auto bleedsDirectIdForHierarchyName = [&](const std::string& rawName) -> uint32_t {
        std::string name = rawName;
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        for (char& ch : name) {
            if (ch == ' ' || ch == '-' || ch == '.') ch = '_';
        }
        while (name.find("__") != std::string::npos) replaceAllAscii(name, "__", "_");

        if (name.rfind("bip01_", 0) == 0) name = name.substr(6);
        if (name == "scene_root" || name == "pivots" || name == "male_base" || name == "female_base" ||
            name == "male_base01" || name == "female_base01") {
            name = "root";
        }

        replaceAllAscii(name, "right_", "r_");
        replaceAllAscii(name, "left_", "l_");
        replaceAllAscii(name, "upper_arm", "upperarm");
        replaceAllAscii(name, "lower_arm", "forearm");
        replaceAllAscii(name, "lowerarm", "forearm");
        replaceAllAscii(name, "shin", "calf");

        if (name == "root") return 0;
        if (name == "pelvis") return 1;
        if (name == "spine") return 2;
        if (name == "spine1") return 3;
        if (name == "neck") return 4;
        if (name == "head") return 5;
        if (name == "r_clavicle") return 21;
        if (name == "r_upperarm") return 22;
        if (name == "r_forearm") return 23;
        if (name == "r_hand") return 24;
        if (name == "r_finger") return 25;
        if (name == "l_clavicle") return 31;
        if (name == "l_upperarm") return 32;
        if (name == "l_forearm") return 33;
        if (name == "l_hand") return 34;
        if (name == "l_finger") return 35;
        if (name == "l_thigh") return 41;
        if (name == "l_calf") return 42;
        if (name == "l_foot") return 43;
        if (name == "l_toe0" || name == "l_toe") return 54;
        if (name == "r_thigh") return 51;
        if (name == "r_calf") return 52;
        if (name == "r_foot") return 53;
        if (name == "r_toe0" || name == "r_toe") return 55;
        if (name == "jaw") return 8;
        return 0xFFFFFFFFu;
    };

    // VCS PS2 PEDs can carry valid frame-name pointers even when RslNode +0x9C
    // is zero.  The HAnim table node index is NOT a reliable allocation-order
    // index: PLR allocates arm frames before the HAnim anchor and leg frames
    // after it.  Mapping HAnim rows to a wrapped allocation list therefore
    // attaches arm IDs to leg frames and vice versa.  Resolve named frames to
    // direct Leeds bone ids first; this is the same authority BLeeds uses when
    // constructing the imported armature.
    std::map<uint32_t, uint32_t> namedDirectBoneIdToNodeOffset;
    for (const NodeCandidate& node : nodes) {
        std::string frameName;
        for (uint32_t relative : {0xA8u, 0xA4u}) {
            if (size_t(node.offset) + relative + 4u > data.size()) continue;
            uint32_t namePtr = modelReadU32(data, size_t(node.offset) + relative);
            // # Frame names are packed strings, not aligned structure pointers.
            if (namePtr < 0x20u || namePtr >= data.size()) continue;
            std::string candidate = readModelCStringAt(data, namePtr);
            if (!candidate.empty()) { frameName = candidate; break; }
        }
        if (frameName.empty()) continue;
        uint32_t directId = bleedsDirectIdForHierarchyName(frameName);
        if (directId != 0xFFFFFFFFu) {
            namedDirectBoneIdToNodeOffset[directId] = node.offset;
        }
    }

    auto hierarchyNameForDirectBoneId = [](uint32_t boneId) -> std::string {
        switch (boneId) {
        case 0: return "root";
        case 1: return "pelvis";
        case 2: return "spine";
        case 3: return "spine1";
        case 4: return "neck";
        case 5: return "head";
        case 8: return "jaw";
        case 21: return "bip01_r_clavicle";
        case 22: return "r_upperarm";
        case 23: return "r_forearm";
        case 24: return "r_hand";
        case 25: return "r_finger";
        case 31: return "bip01_l_clavicle";
        case 32: return "l_upperarm";
        case 33: return "l_forearm";
        case 34: return "l_hand";
        case 35: return "l_finger";
        case 41: return "l_thigh";
        case 42: return "l_calf";
        case 43: return "l_foot";
        case 51: return "r_thigh";
        case 52: return "r_calf";
        case 53: return "r_foot";
        case 54: return "l_toe0";
        case 55: return "r_toe0";
        case 2000: return "l_toe0";
        case 2001: return "r_toe0";
        default: break;
        }
        return "";
    };

    auto hierarchyNameForNodeIndex = [&](uint32_t nodeIndex, uint32_t boneId) -> std::string {
        std::string directName = hierarchyNameForDirectBoneId(boneId);
        if (!directName.empty()) return directName;

        const auto compactFrame = compactBoneIdToNodeOffset.find(boneId);
        if (compactFrame != compactBoneIdToNodeOffset.end() && compactFrame->second != 0) {
            const auto& node = nodes[offsetToNode[compactFrame->second]];
            directName = hierarchyNameForDirectBoneId(node.nodeId);
            if (!directName.empty()) return directName;
        }

        static const char* names[] = {
            "root",
            "pelvis",
            "spine",
            "spine1",
            "neck",
            "head",
            "jaw",
            "bip01_l_clavicle",
            "l_upperarm",
            "l_forearm",
            "l_hand",
            "l_finger",
            "bip01_r_clavicle",
            "r_upperarm",
            "r_forearm",
            "r_hand",
            "r_finger",
            "l_thigh",
            "l_calf",
            "l_foot",
            "l_toe0",
            "r_thigh",
            "r_calf",
            "r_foot",
            "r_toe0"
        };

        if (nodeIndex < (sizeof(names) / sizeof(names[0]))) return names[nodeIndex];

        std::ostringstream ss;
        ss << "hier_node_" << nodeIndex;
        if (boneId != 0xFFFFFFFFu) ss << "_bone_" << boneId;
        return ss.str();
    };

    std::vector<uint32_t> traversalOrder;
    if (hierarchy.valid) {
        std::vector<uint32_t> allocationOrder;
        allocationOrder.reserve(nodes.size());

        bool anchorIsNode2 = false;
        auto anchorIt = offsetToNode.find(hierarchy.anchorFrame);
        if (anchorIt != offsetToNode.end()) {
            anchorIsNode2 = nodes[anchorIt->second].kind == "RslNode2";
        }

        auto appendAllocationPass = [&](bool includeNode2) {
            allocationOrder.clear();

            std::vector<uint32_t> sortedOffsets;
            sortedOffsets.reserve(nodes.size());
            for (const NodeCandidate& node : nodes) {
                if (node.kind == "RslNode1" || includeNode2 || node.offset == hierarchy.anchorFrame) {
                    sortedOffsets.push_back(node.offset);
                }
            }

            std::sort(sortedOffsets.begin(), sortedOffsets.end());
            if (sortedOffsets.empty()) {
                return;
            }

            size_t startIndex = 0;
            auto foundAnchor = std::find(sortedOffsets.begin(), sortedOffsets.end(), hierarchy.anchorFrame);
            if (foundAnchor != sortedOffsets.end()) {
                startIndex = size_t(foundAnchor - sortedOffsets.begin());
            } else {
                for (size_t index = 0; index < sortedOffsets.size(); ++index) {
                    if (sortedOffsets[index] > hierarchy.anchorFrame) {
                        startIndex = index;
                        break;
                    }
                }
            }

            for (size_t step = 0; step < sortedOffsets.size(); ++step) {
                size_t index = (startIndex + step) % sortedOffsets.size();
                allocationOrder.push_back(sortedOffsets[index]);
                if (allocationOrder.size() >= hierarchy.count) {
                    break;
                }
            }
        };

        appendAllocationPass(anchorIsNode2);
        if (allocationOrder.size() < hierarchy.count) {
            appendAllocationPass(true);
        }

        traversalOrder = allocationOrder;
    }

    bool linkedHierarchy = false;
    if(hierarchy.valid) {
        std::vector<uint32_t> linkedOrder;
        std::set<uint32_t> visited;
        bool valid=true;
        std::function<void(uint32_t)> visit=[&](uint32_t frame) {
            if(!valid||!nodeExists(frame)||!visited.insert(frame).second) {valid=false;return;}
            linkedOrder.push_back(frame);
            if(linkedOrder.size()>hierarchy.count) {valid=false;return;}
            std::vector<uint32_t> children;
            std::set<uint32_t> siblings;
            uint32_t child=nodes[offsetToNode[frame]].childPtr;
            while(child) {
                if(!nodeExists(child)||!siblings.insert(child).second||
                    nodes[offsetToNode[child]].parentPtr!=frame) {valid=false;return;}
                children.push_back(child);child=nodes[offsetToNode[child]].nextPtr;
            }
            for(auto iterator=children.rbegin();iterator!=children.rend();++iterator)visit(*iterator);
        };
        visit(hierarchy.anchorFrame);
        if(valid&&linkedOrder.size()==hierarchy.count) {
            traversalOrder=std::move(linkedOrder);
            linkedHierarchy=true;
        } else if(kind==eModelKind::CutsceneModel) {
            if (previewUsesPspNativeSkinPalette)
                nativePspBindPoseError="The cutscene model's bone hierarchy is incomplete or invalid.";
            return;
        }
    }

    std::vector<HierarchyEntry> hierarchyEntries;
    std::set<uint32_t> hierarchyFrames;
    if (hierarchy.valid) {
        hierarchyEntries.reserve(hierarchy.count);
        for (uint32_t index = 0; index < hierarchy.count; ++index) {
            uint32_t packed = modelReadU32(data, size_t(hierarchy.entriesPtr) + size_t(index) * 8u);
            uint32_t packedHigh = (packed >> 24) & 0xFFu;
            uint32_t candidateBoneId = packed & 0xFFu;
            uint32_t candidateNodeIndex = (packed >> 8) & 0xFFu;
            bool vcsStyleEntry = packedHigh == 0xAAu || packedHigh == 0x09u || packedHigh == 0x0Au;

            if (candidateNodeIndex >= hierarchy.count) continue;

            HierarchyEntry entry;
            entry.packed = packed;
            entry.ordinal = index;
            entry.boneId = candidateBoneId;
            entry.nodeIndex = candidateNodeIndex;
            entry.boneType = (packed >> 16) & 0xFFu;

            const uint32_t namedId = bleedsDirectIdForHierarchyName(
                hierarchyNameForNodeIndex(entry.nodeIndex, entry.boneId));
            auto namedFrameIt = namedDirectBoneIdToNodeOffset.find(namedId);
            if(kind==eModelKind::PedModel && linkedHierarchy && index<traversalOrder.size()) {
                entry.frameOffset=traversalOrder[index];
                entry.useFrameName=true;
            } else if(kind==eModelKind::CutsceneModel&&entry.nodeIndex<traversalOrder.size()) {
                entry.frameOffset=traversalOrder[entry.nodeIndex];
            } else if (namedId == 0u && entry.nodeIndex == 0u) {
                entry.frameOffset = hierarchy.anchorFrame;
            } else if (namedFrameIt != namedDirectBoneIdToNodeOffset.end()) {
                entry.frameOffset = namedFrameIt->second;
            } else {
                auto directFrameIt = directBoneIdToNodeOffset.find(entry.boneId);
                const auto compactFrameIt = compactBoneIdToNodeOffset.find(entry.boneId);
                if (directFrameIt != directBoneIdToNodeOffset.end()) {
                    entry.frameOffset = directFrameIt->second;
                } else if (compactFrameIt != compactBoneIdToNodeOffset.end() && compactFrameIt->second != 0) {
                    entry.frameOffset = compactFrameIt->second;
                } else if (entry.nodeIndex < traversalOrder.size()) {
                    entry.frameOffset = traversalOrder[entry.nodeIndex];
                }
            }
            if(!previewUsesPspNativeSkinPalette&&linkedHierarchy&&entry.nodeIndex<traversalOrder.size()&&
                (entry.boneId==0xFFu||hierarchyFrames.count(entry.frameOffset))) {
                entry.frameOffset=traversalOrder[entry.nodeIndex];
                entry.useFrameName=true;
            }
            if (entry.frameOffset != 0 && nodeExists(entry.frameOffset)) {
                hierarchyFrames.insert(entry.frameOffset);
                hierarchyEntries.push_back(entry);
            }
        }
    }

    std::map<uint32_t, uint32_t> offsetToBone;

    if (!hierarchyEntries.empty()) {
        bones.reserve(hierarchyEntries.size());
        for (uint32_t index = 0; index < hierarchyEntries.size(); ++index) {
            const HierarchyEntry& entry = hierarchyEntries[index];
            const NodeCandidate& node = nodes[offsetToNode[entry.frameOffset]];

            CModelBone bone;
            bone.index = index;
            bone.offset = node.offset;
            bone.sectionKind = node.kind;
            bone.nodeId = entry.nodeIndex;
            bone.name = hierarchyNameForNodeIndex(entry.nodeIndex, entry.boneId);
            if(entry.useFrameName) {
                const std::string nativeName=readLeedsFrameName(data,node.offset);
                if(!nativeName.empty())bone.name=nativeName;
            }
            bone.retailHierarchyId = entry.boneId;
            bone.retailHierarchyOrdinal = entry.ordinal;
            bone.boneId = bleedsDirectIdForHierarchyName(bone.name);
            if(kind==eModelKind::CutsceneModel) {
                const std::string nativeName=readLeedsFrameName(data,node.offset);
                if(!nativeName.empty())bone.name=nativeName;
                bone.boneId=entry.boneId==0xFFu?0xFFFFFFFFu:entry.boneId;
                if(node.nodeId!=0xFFFFFFFFu&&(node.nodeId&0xFFu)==entry.boneId)
                    bone.boneId=node.nodeId;
            }
            bone.hasLocalPosition = node.hasLocalPosition;
            bone.hasLocalRotation = node.hasLocalRotation;
            bone.hasWorldPosition = node.hasWorldPosition;
            bone.hasWorldRotation = node.hasWorldRotation;
            bone.localRotationX = node.localRotationX;
            bone.localRotationY = node.localRotationY;
            bone.localRotationZ = node.localRotationZ;
            bone.localRotationW = node.localRotationW;
            bone.worldRotationX = node.worldRotationX;
            bone.worldRotationY = node.worldRotationY;
            bone.worldRotationZ = node.worldRotationZ;
            bone.worldRotationW = node.worldRotationW;
            bone.localPosition = node.localPosition;
            bone.worldPosition = node.hasWorldPosition ? node.worldPosition : node.localPosition;
            bone.composedPosition = bone.worldPosition;
            bone.previewPosition = bone.worldPosition;
            bone.previewPositionSource = "RslTAnim hierarchy node, imported_global_0x50 fitted to decoded mesh bounds";
            offsetToBone[bone.offset] = index;
            bones.push_back(bone);
        }

        auto normalizePedBoneLookupName = [&](std::string name) -> std::string {
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            for (char& ch : name) {
                if (ch == ' ' || ch == '-' || ch == '.') ch = '_';
            }
            while (name.find("__") != std::string::npos) replaceAllAscii(name, "__", "_");
            replaceAllAscii(name, "right_", "r_");
            replaceAllAscii(name, "left_", "l_");
            replaceAllAscii(name, "upper_arm", "upperarm");
            replaceAllAscii(name, "lower_arm", "forearm");
            replaceAllAscii(name, "lowerarm", "forearm");
            if (name == "l_clavicle") name = "bip01_l_clavicle";
            if (name == "r_clavicle") name = "bip01_r_clavicle";
            return name;
        };

        auto canonicalPedParentName = [&](const std::string& rawName) -> std::string {
            std::string name = normalizePedBoneLookupName(rawName);
            if (name == "pelvis") return "root";
            if (name == "spine") return "pelvis";
            if (name == "spine1") return "spine";
            if (name == "neck") return "spine1";
            if (name == "head") return "neck";
            if (name == "jaw") return "head";
            if (name == "bip01_l_clavicle") return "spine1";
            if (name == "l_upperarm") return "bip01_l_clavicle";
            if (name == "l_forearm") return "l_upperarm";
            if (name == "l_hand") return "l_forearm";
            if (name == "l_finger") return "l_hand";
            if (name == "bip01_r_clavicle") return "spine1";
            if (name == "r_upperarm") return "bip01_r_clavicle";
            if (name == "r_forearm") return "r_upperarm";
            if (name == "r_hand") return "r_forearm";
            if (name == "r_finger") return "r_hand";
            if (name == "l_thigh") return "pelvis";
            if (name == "l_calf") return "l_thigh";
            if (name == "l_foot") return "l_calf";
            if (name == "l_toe0" || name == "l_toe") return "l_foot";
            if (name == "r_thigh") return "pelvis";
            if (name == "r_calf") return "r_thigh";
            if (name == "r_foot") return "r_calf";
            if (name == "r_toe0" || name == "r_toe") return "r_foot";
            return "";
        };

        std::map<std::string, uint32_t> canonicalNameToBone;
        for (uint32_t index = 0; index < bones.size(); ++index) {
            canonicalNameToBone[normalizePedBoneLookupName(bones[index].name)] = index;
        }

        for (auto& bone : bones) {
            const NodeCandidate& actualNode = nodes[offsetToNode[bone.offset]];
            const auto actualParent = offsetToBone.find(actualNode.parentPtr);
            bool parentCycle = false;
            std::set<uint32_t> ancestors{bone.offset};
            uint32_t ancestor = actualNode.parentPtr;
            while (offsetToBone.find(ancestor) != offsetToBone.end()) {
                if (!ancestors.insert(ancestor).second) { parentCycle = true; break; }
                ancestor = nodes[offsetToNode[ancestor]].parentPtr;
            }
            if (!parentCycle && actualParent != offsetToBone.end() && actualParent->second != bone.index) {
                bone.parentIndex = actualParent->second;
                bone.parentOffset = actualNode.parentPtr;
                continue;
            }

            if (hierarchy.valid && (kind == eModelKind::PedModel ||
                (kind == eModelKind::CutsceneModel && previewUsesPspNativeSkinPalette))) continue;

            std::string parentName = canonicalPedParentName(bone.name);
            auto canonicalParentIt = canonicalNameToBone.find(parentName);
            if (!parentName.empty() && canonicalParentIt != canonicalNameToBone.end() && canonicalParentIt->second != bone.index) {
                bone.parentIndex = canonicalParentIt->second;
                bone.parentOffset = bones[canonicalParentIt->second].offset;
                continue;
            }

            const NodeCandidate& node = nodes[offsetToNode[bone.offset]];
            auto parentIt = offsetToBone.find(node.parentPtr);
            if (parentIt != offsetToBone.end() && parentIt->second != bone.index) {
                bone.parentIndex = parentIt->second;
                bone.parentOffset = node.parentPtr;
                continue;
            }
        }
    } else {
        bones.reserve(nodes.size());
        for (uint32_t index = 0; index < nodes.size(); ++index) {
            CModelBone bone;
            bone.index = index;
            bone.offset = nodes[index].offset;
            bone.sectionKind = nodes[index].kind;
            bone.nodeId = nodes[index].nodeId;
            bone.boneId = 0xFFFFFFFFu;
            bone.hasLocalPosition = nodes[index].hasLocalPosition;
            bone.hasLocalRotation = nodes[index].hasLocalRotation;
            bone.hasWorldPosition = nodes[index].hasWorldPosition;
            bone.hasWorldRotation = nodes[index].hasWorldRotation;
            bone.localRotationX = nodes[index].localRotationX;
            bone.localRotationY = nodes[index].localRotationY;
            bone.localRotationZ = nodes[index].localRotationZ;
            bone.localRotationW = nodes[index].localRotationW;
            bone.worldRotationX = nodes[index].worldRotationX;
            bone.worldRotationY = nodes[index].worldRotationY;
            bone.worldRotationZ = nodes[index].worldRotationZ;
            bone.worldRotationW = nodes[index].worldRotationW;
            bone.localPosition = nodes[index].localPosition;
            bone.worldPosition = nodes[index].hasWorldPosition ? nodes[index].worldPosition : nodes[index].localPosition;
            bone.composedPosition = bone.worldPosition;
            bone.previewPosition = bone.worldPosition;
            bone.previewPositionSource = "raw RslNode imported_global_0x50 fallback";
            std::ostringstream name;
            name << "rsl_frame_" << index;
            bone.name = name.str();
            offsetToBone[bone.offset] = index;
            bones.push_back(bone);
        }

        for (uint32_t index = 0; index < nodes.size(); ++index) {
            auto parentIt = offsetToBone.find(nodes[index].parentPtr);
            if (parentIt != offsetToBone.end() && parentIt->second != index) {
                bones[index].parentIndex = parentIt->second;
                bones[index].parentOffset = nodes[index].parentPtr;
            }
        }
    }

    if ((kind != eModelKind::PedModel && kind != eModelKind::CutsceneModel) || points.empty()) {
        for (auto& bone : bones) {
            bone.hasPreviewPosition = bone.hasWorldPosition || bone.hasLocalPosition;
            if (bone.hasPreviewPosition) bone.previewPosition = bone.hasWorldPosition ? bone.worldPosition : bone.localPosition;
        }
        return;
    }

    const bool nativePspCut = kind == eModelKind::CutsceneModel && previewUsesPspNativeSkinPalette &&
        std::any_of(skinWeights.begin(), skinWeights.end(), [](const auto& weight){return weight.valid;});
    if ((kind == eModelKind::PedModel && hierarchy.valid) || nativePspCut) {
        const size_t count = bones.size();
        uint32_t palette = 0;
        uint32_t atomicFrame = 0;
        for (size_t atomic = 0; atomic + 0x34u <= data.size(); atomic += 4u) {
            if (!modelIsNativeAtomicTag(modelReadU32(data, atomic)) ||
                modelReadU32(data, atomic + 0x2Cu) != hierarchy.offset) continue;
            const uint32_t geometry = modelReadU32(data, atomic + 0x14u);
            uint32_t nativeHeader = 0;
            if (!geometry || uint64_t(geometry)+0x1Cu>data.size() ||
                (previewUsesPspNativeSkinPalette && !pspNativeGeometryHeaderLooksValid(data, geometry, nativeHeader))) continue;
            const uint32_t skin = modelReadU32(data, size_t(geometry) + 0x18u);
            if (!skin || uint64_t(skin) + 16u > data.size() || modelReadU32(data, skin) != count) continue;
            const uint32_t candidate = modelReadU32(data, size_t(skin) + 12u);
            if (!candidate || uint64_t(candidate) + uint64_t(count)*64u > data.size()) continue;
            if (palette && palette != candidate) { palette = 0; break; }
            palette = candidate;
            atomicFrame = modelReadU32(data, atomic + 4u);
        }
        // # Retail VCS PEDs have a separate mesh frame and skeleton root, both under the same scene root. Older custom exports use one frame.
        const bool commonParent = atomicFrame && hierarchy.anchorFrame &&
            uint64_t(atomicFrame)+0x50u<=data.size() &&
            modelReadU32(data, atomicFrame+4u)==modelReadU32(data, hierarchy.anchorFrame+4u);
        CModelMatrix atomicBind;
        const bool sharedBasis = (commonParent || nativePspCut) &&
            NativeFrameMatrixRelativeToParent(data, atomicFrame,
                modelReadU32(data, hierarchy.anchorFrame + 4u), atomicBind.m);
        atomicBind.valid = sharedBasis;
        const bool attachmentInHierarchy = nativePspCut &&
            std::any_of(bones.begin(), bones.end(), [&](const CModelBone& bone) {
                return bone.offset == atomicFrame;
            });
        bool valid = hierarchy.valid && linkedHierarchy && count == hierarchy.count &&
            palette && sharedBasis && count != 0;
        std::vector<CModelMatrix> bind(count), composed(count);
        float maxResidual = 0.0f;
        if (valid) {
            const auto rootInverse = inverseModelAffine(atomicBind);
            valid = rootInverse.valid;
            std::vector<uint32_t> stack;
            uint32_t parent=UINT32_MAX;
            for (size_t index=0; valid && index<count; ++index) {
                const auto& bone=bones[index];
                if(bone.retailHierarchyOrdinal!=index || bone.parentIndex!=parent){valid=false;break;}
                const unsigned flags=data[hierarchy.entriesPtr+index*8+2]&3u;
                if(flags==2u)stack.push_back(parent);
                if(flags==0u||flags==2u)parent=uint32_t(index);
                else if(flags==1u){if(stack.empty()){if(index+1!=count){valid=false;break;}parent=UINT32_MAX;}else{parent=stack.back();stack.pop_back();}}
                if (bone.retailHierarchyOrdinal >= count ||
                    (index == 0 && bone.parentIndex != UINT32_MAX) ||
                    (index != 0 && bone.parentIndex >= index)) { valid=false; break; }
                const auto local=affineModelMatrix(readModelMatrix(data, bone.offset+0x10u));
                const auto inverseBind=affineModelMatrix(readModelMatrix(data, palette+bone.retailHierarchyOrdinal*64u));
                bind[index]=inverseModelAffine(inverseBind);
                if (!local.valid || !bind[index].valid) { valid=false; break; }
                composed[index]=index == 0 ? local : multiplyModelMatrix(composed[bone.parentIndex],local);
                const auto residual=multiplyModelMatrix(rootInverse,multiplyModelMatrix(composed[index],inverseBind));
                for (size_t cell=0;cell<16;++cell)
                    maxResidual=std::max(maxResidual,std::fabs(residual.m[cell]-(cell%5u==0u?1.0f:0.0f)));
            }
            if(!stack.empty())valid=false;
        }
        for (size_t index=0; index<count; ++index) {
            auto& bone=bones[index];
            bone.hasPreviewPosition=valid;
            bone.hasComposedPosition=valid;
            if (valid) {
                // # Show the actual bind pivot; retain raw serialized world and local fields for inspection.
                bone.previewPosition=matrixModelPosition(bind[index]);
                bone.composedPosition=bone.previewPosition;
                bone.previewPositionSource="native inverse-bind palette (atomic-local model coordinates)";
            } else {
                bone.previewPositionSource="native bind palette unavailable; not drawn";
            }
        }
        nativePspBindPoseError.clear();
        if (!valid) nativePspBindPoseError="The model's rest-pose bone matrices or hierarchy could not be read.";
        else if (maxResidual > 0.002f) {
            std::ostringstream message;
            message << "The model's frame hierarchy and rest-pose bone matrices disagree (maximum difference " << maxResidual << ").";
            nativePspBindPoseError=message.str();
        }
        if (!nativePspBindPoseError.empty()) outputLines.push_back({nativePspBindPoseError});
        const uint32_t sceneFrame=modelReadU32(data,hierarchy.anchorFrame+4u);
        const auto sceneName=sceneFrame?readLeedsFrameName(data,sceneFrame):std::string{};
        const auto attachmentName=atomicFrame?readLeedsFrameName(data,atomicFrame):std::string{};
        outputLines.push_back({"Scene parent frame: "+(sceneFrame?(sceneName.empty()?std::string("unnamed"):sceneName):std::string("absent"))});
        outputLines.push_back({"Skinned atomic attachment: "+(atomicFrame?(attachmentName.empty()?std::string("unnamed"):attachmentName):std::string("absent"))+
            (atomicFrame==hierarchy.anchorFrame?" (shared with skeleton root)":
                attachmentInHierarchy?" (inside skeleton)":" (separate non-skin frame)")});
        if(!nativePspCut && count==25u && !sceneFrame && atomicFrame==hierarchy.anchorFrame)
            outputLines.push_back({"Native PED warning: player-style 25-node hierarchy has no separate scene/mesh attachment frames; verify against the intended retail model."});
        if(linkedHierarchy && !nativePspCut) for(const auto& bone:bones) {
            const auto name=readLeedsFrameName(data,bone.offset);
            const uint32_t expected=bleedsDirectIdForHierarchyName(name);
            const uint32_t actual=bone.retailHierarchyId;
            if(expected==UINT32_MAX || expected==actual || (expected==8u&&actual==6u) ||
                ((expected==54u||expected==55u||expected==25u||expected==35u)&&actual==255u))continue;
            outputLines.push_back({"Native PED warning: "+name+" has serialized ID "+std::to_string(actual)+
                ", expected anatomical ID "+std::to_string(expected)+"; playback retains the serialized ID."});
        }
        return;
    }

    auto quantile = [](std::vector<float>& values, double q) -> float {
        if (values.empty()) return 0.0f;
        std::sort(values.begin(), values.end());
        double scaled = q * double(values.size() - 1);
        size_t lo = size_t(std::floor(scaled));
        size_t hi = size_t(std::ceil(scaled));
        float t = float(scaled - double(lo));
        return values[lo] * (1.0f - t) + values[hi] * t;
    };

    std::vector<float> xs;
    std::vector<float> ys;
    std::vector<float> zs;
    xs.reserve(points.size());
    ys.reserve(points.size());
    zs.reserve(points.size());
    for (const auto& point : points) {
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) continue;
        xs.push_back(point.x);
        ys.push_back(point.y);
        zs.push_back(point.z);
    }
    if (xs.empty() || ys.empty() || zs.empty()) return;

    CModelPoint meshMin{quantile(xs, 0.005), quantile(ys, 0.005), quantile(zs, 0.005)};
    CModelPoint meshMax{quantile(xs, 0.995), quantile(ys, 0.995), quantile(zs, 0.995)};

    auto pointIsFinite = [](const CModelPoint& p) -> bool {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
    };

    auto expandPointBounds = [](CModelPoint& outMin, CModelPoint& outMax, bool& haveBounds, const CModelPoint& p) {
        if (!haveBounds) {
            outMin = p;
            outMax = p;
            haveBounds = true;
        } else {
            outMin.x = std::min(outMin.x, p.x); outMax.x = std::max(outMax.x, p.x);
            outMin.y = std::min(outMin.y, p.y); outMax.y = std::max(outMax.y, p.y);
            outMin.z = std::min(outMin.z, p.z); outMax.z = std::max(outMax.z, p.z);
        }
    };

    CModelPoint worldBoneMin{};
    CModelPoint worldBoneMax{};
    bool haveWorldBoneBounds = false;
    for (const auto& bone : bones) {
        if (!bone.hasWorldPosition) continue;
        const CModelPoint& p = bone.worldPosition;
        if (!pointIsFinite(p)) continue;
        expandPointBounds(worldBoneMin, worldBoneMax, haveWorldBoneBounds, p);
    }

    float worldSpanX = haveWorldBoneBounds ? (worldBoneMax.x - worldBoneMin.x) : 0.0f;
    float worldSpanY = haveWorldBoneBounds ? (worldBoneMax.y - worldBoneMin.y) : 0.0f;
    float worldSpanZ = haveWorldBoneBounds ? (worldBoneMax.z - worldBoneMin.z) : 0.0f;
    bool worldPositionsHaveUsefulSpan =
        haveWorldBoneBounds &&
        std::isfinite(worldSpanX) && std::isfinite(worldSpanY) && std::isfinite(worldSpanZ) &&
        std::max(worldSpanX, std::max(worldSpanY, worldSpanZ)) > 0.0005f;

    bool useZeroWorldFallbackOverlay = !worldPositionsHaveUsefulSpan;

    float meshSpanX = std::max(0.0001f, meshMax.x - meshMin.x);
    float meshSpanY = std::max(0.0001f, meshMax.y - meshMin.y);
    float meshSpanZ = std::max(0.0001f, meshMax.z - meshMin.z);

    auto fitAxis = [](float value, float sourceMin, float sourceMax, float targetMin, float targetMax) -> float {
        float sourceSpan = std::max(0.0001f, sourceMax - sourceMin);
        float t = (value - sourceMin) / sourceSpan;
        return targetMin + t * (targetMax - targetMin);
    };

    auto pointAxisValue = [](const CModelPoint& point, int axis) -> float {
        if (axis == 0) return point.x;
        if (axis == 1) return point.y;
        return point.z;
    };

    auto setPointAxisValue = [](CModelPoint& point, int axis, float value) {
        if (axis == 0) point.x = value;
        else if (axis == 1) point.y = value;
        else point.z = value;
    };

    if (useZeroWorldFallbackOverlay) {
        std::vector<CModelPoint> skinCentroids(bones.size());
        std::vector<float> skinTotals(bones.size(), 0.0f);

        std::map<uint32_t, uint32_t> boneIndexByDirectId;
        bool hasJawBone = false;
        bool allWorldPositionsAreZero = !bones.empty();
        for (uint32_t boneIndex = 0; boneIndex < bones.size(); ++boneIndex) {
            const CModelBone& bone = bones[boneIndex];
            boneIndexByDirectId[bone.boneId] = boneIndex;

            std::string lowerName = bone.name;
            std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (lowerName == "jaw" || bone.boneId == 8u) {
                hasJawBone = true;
            }

            if (bone.hasWorldPosition &&
                (std::fabs(bone.worldPosition.x) > 0.00001f ||
                 std::fabs(bone.worldPosition.y) > 0.00001f ||
                 std::fabs(bone.worldPosition.z) > 0.00001f)) {
                allWorldPositionsAreZero = false;
            }
        }

        auto addWeightedSkinCentroid = [&](uint32_t boneIndex, const CModelPoint& point, float weight) {
            skinCentroids[boneIndex].x += point.x * weight;
            skinCentroids[boneIndex].y += point.y * weight;
            skinCentroids[boneIndex].z += point.z * weight;
            skinTotals[boneIndex] += weight;
        };

        if (skinWeights.size() == points.size()) {
            for (size_t vertexIndex = 0; vertexIndex < points.size(); ++vertexIndex) {
                const CModelPoint& point = points[vertexIndex];
                if (!pointIsFinite(point)) continue;

                const CModelSkinWeights& weights = skinWeights[vertexIndex];
                if (!weights.valid) continue;

                for (uint32_t influenceIndex = 0; influenceIndex < weights.influenceCount && influenceIndex < CModelSkinWeights::MaxInfluences; ++influenceIndex) {
                    const CModelSkinInfluence& influence = weights.influences[influenceIndex];
                    if (influence.weight <= 0.00001f || !std::isfinite(influence.weight)) continue;

                    uint32_t candidateIndices[3] = {
                        influence.boneIndex,
                        influence.rawMatrixIndex / 4u,
                        influence.rawMatrixIndex
                    };

                    for (uint32_t candidate : candidateIndices) {
                        if (candidate >= bones.size()) continue;

                        addWeightedSkinCentroid(candidate, point, influence.weight);
                        break;
                    }
                }
            }
        }

        uint32_t centroidCount = 0;
        for (uint32_t boneIndex = 0; boneIndex < bones.size(); ++boneIndex) {
            if (skinTotals[boneIndex] <= 0.00001f) continue;
            skinCentroids[boneIndex].x /= skinTotals[boneIndex];
            skinCentroids[boneIndex].y /= skinTotals[boneIndex];
            skinCentroids[boneIndex].z /= skinTotals[boneIndex];
            if (!pointIsFinite(skinCentroids[boneIndex])) continue;

            bones[boneIndex].hasComposedPosition = true;
            bones[boneIndex].composedPosition = skinCentroids[boneIndex];
            centroidCount++;
        }

        if (centroidCount >= std::max<uint32_t>(4u, uint32_t(bones.size() / 3u))) {
            // # Fill missing parents from child centroids so root/pelvis/spine links have visible endpoints even when those bones have few/no direct verts.
            for (uint32_t pass = 0; pass < 4u; ++pass) {
                for (uint32_t boneIndex = 0; boneIndex < bones.size(); ++boneIndex) {
                    if (bones[boneIndex].hasComposedPosition) continue;

                    CModelPoint sum{};
                    uint32_t childCount = 0;
                    for (const auto& child : bones) {
                        if (child.parentIndex != boneIndex) continue;
                        if (!child.hasComposedPosition || !pointIsFinite(child.composedPosition)) continue;
                        sum = pointAdd(sum, child.composedPosition);
                        childCount++;
                    }

                    if (childCount > 0u) {
                        bones[boneIndex].hasComposedPosition = true;
                        bones[boneIndex].composedPosition = pointMul(sum, 1.0f / float(childCount));
                    }
                }
            }

            float meshLargestSpan = std::max(
                std::max(meshMax.x - meshMin.x, meshMax.y - meshMin.y),
                meshMax.z - meshMin.z
            );
            meshLargestSpan = std::max(0.0001f, meshLargestSpan);

            auto pointLength = [](const CModelPoint& p) -> float {
                return std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
            };
            auto pointSub = [](const CModelPoint& a, const CModelPoint& b) -> CModelPoint {
                return CModelPoint{a.x - b.x, a.y - b.y, a.z - b.z};
            };
            auto pointAddLocal = [](const CModelPoint& a, const CModelPoint& b) -> CModelPoint {
                return CModelPoint{a.x + b.x, a.y + b.y, a.z + b.z};
            };
            auto pointScale = [](const CModelPoint& p, float scale) -> CModelPoint {
                return CModelPoint{p.x * scale, p.y * scale, p.z * scale};
            };

            for (uint32_t pass = 0; pass < 4u; ++pass) {
                for (uint32_t boneIndex = 0; boneIndex < bones.size(); ++boneIndex) {
                    CModelBone& bone = bones[boneIndex];
                    if (bone.hasComposedPosition && pointIsFinite(bone.composedPosition)) continue;
                    if (bone.parentIndex == 0xFFFFFFFFu || bone.parentIndex >= bones.size()) continue;

                    const CModelBone& parent = bones[bone.parentIndex];
                    if (!parent.hasComposedPosition || !pointIsFinite(parent.composedPosition)) continue;

                    CModelPoint direction{};
                    bool haveDirection = false;
                    if (parent.parentIndex != 0xFFFFFFFFu && parent.parentIndex < bones.size()) {
                        const CModelBone& grandParent = bones[parent.parentIndex];
                        if (grandParent.hasComposedPosition && pointIsFinite(grandParent.composedPosition)) {
                            direction = pointSub(parent.composedPosition, grandParent.composedPosition);
                            haveDirection = pointLength(direction) > 0.00001f;
                        }
                    }

                    if (!haveDirection) {
                        // # Fall back to the local offset if the parent has no usable displayed parent.  This is mostly for root-adjacent nodes.
                        direction = bone.hasLocalPosition ? bone.localPosition : CModelPoint{0.0f, 0.0f, 1.0f};
                        haveDirection = pointLength(direction) > 0.00001f;
                    }

                    float directionLength = std::max(0.00001f, pointLength(direction));
                    float localLength = bone.hasLocalPosition ? pointLength(bone.localPosition) : meshLargestSpan * 0.04f;
                    localLength = std::max(meshLargestSpan * 0.025f, std::min(localLength, meshLargestSpan * 0.12f));

                    bone.composedPosition = pointAddLocal(parent.composedPosition, pointScale(direction, localLength / directionLength));
                    bone.hasComposedPosition = true;
                }
            }

            CModelPoint fallbackCenter{
                (meshMin.x + meshMax.x) * 0.5f,
                (meshMin.y + meshMax.y) * 0.5f,
                (meshMin.z + meshMax.z) * 0.5f
            };

            for (auto& bone : bones) {
                if (!bone.hasComposedPosition || !pointIsFinite(bone.composedPosition)) {
                    bone.composedPosition = fallbackCenter;
                    bone.hasComposedPosition = true;
                }

                bone.hasPreviewPosition = true;
                bone.previewPosition = bone.composedPosition;
                bone.previewPositionSource = "PSP zero-world fallback: skin-weight centroid overlay with parent-anchored terminal bones";
            }
        } else {
            // # Last-resort fallback: compose local matrices and fit axis-rank to the mesh.  This is only used when no useful skin weights were decoded.
            std::vector<CModelMatrix> composedMatrices(bones.size());
            std::vector<uint8_t> composedSolved(bones.size(), 0u);

            std::function<CModelMatrix(uint32_t)> composeLocalMatrixForBone = [&](uint32_t boneIndex) -> CModelMatrix {
                if (boneIndex >= bones.size()) return identityModelMatrix();
                if (composedSolved[boneIndex] == 2u) return composedMatrices[boneIndex];
                if (composedSolved[boneIndex] == 1u) return identityModelMatrix();
                composedSolved[boneIndex] = 1u;

                CModelBone& bone = bones[boneIndex];
                CModelMatrix local = identityModelMatrix();
                auto nodeIt = offsetToNode.find(bone.offset);
                if (nodeIt != offsetToNode.end() && nodes[nodeIt->second].localMatrix.valid) {
                    local = nodes[nodeIt->second].localMatrix;
                }

                CModelMatrix composed = local;
                if (bone.parentIndex != 0xFFFFFFFFu && bone.parentIndex < bones.size() && bone.parentIndex != boneIndex) {
                    if (composedSolved[bone.parentIndex] == 1u) {
                        // # A recovered node hierarchy can contain a cycle. Cut this back edge instead of recursing until stack overflow.
                        bone.parentIndex = 0xFFFFFFFFu;
                    } else {
                        composed = multiplyModelMatrix(composeLocalMatrixForBone(bone.parentIndex), local);
                    }
                }

                composedMatrices[boneIndex] = composed;
                composedSolved[boneIndex] = 2u;
                return composed;
            };

            for (uint32_t boneIndex = 0; boneIndex < bones.size(); ++boneIndex) {
                CModelMatrix composedMatrix = composeLocalMatrixForBone(boneIndex);
                if (!composedMatrix.valid) continue;

                CModelPoint composedPosition = matrixModelPosition(composedMatrix);
                if (!pointIsFinite(composedPosition)) continue;

                CModelBone& bone = bones[boneIndex];
                bone.hasComposedPosition = true;
                bone.composedPosition = composedPosition;
            }

            CModelPoint sourceMin{};
            CModelPoint sourceMax{};
            bool haveSourceBounds = false;
            for (const auto& bone : bones) {
                if (!bone.hasComposedPosition || !pointIsFinite(bone.composedPosition)) continue;
                expandPointBounds(sourceMin, sourceMax, haveSourceBounds, bone.composedPosition);
            }
            if (!haveSourceBounds) return;

            float sourceSpans[3] = {
                std::max(0.0001f, sourceMax.x - sourceMin.x),
                std::max(0.0001f, sourceMax.y - sourceMin.y),
                std::max(0.0001f, sourceMax.z - sourceMin.z)
            };
            float targetSpans[3] = {meshSpanX, meshSpanY, meshSpanZ};

            int sourceAxes[3] = {0, 1, 2};
            int targetAxes[3] = {0, 1, 2};
            std::sort(std::begin(sourceAxes), std::end(sourceAxes), [&](int a, int b) {
                return sourceSpans[a] > sourceSpans[b];
            });
            std::sort(std::begin(targetAxes), std::end(targetAxes), [&](int a, int b) {
                return targetSpans[a] > targetSpans[b];
            });

            float sourceMinValues[3] = {sourceMin.x, sourceMin.y, sourceMin.z};
            float sourceMaxValues[3] = {sourceMax.x, sourceMax.y, sourceMax.z};
            float meshMinValues[3] = {meshMin.x, meshMin.y, meshMin.z};
            float meshMaxValues[3] = {meshMax.x, meshMax.y, meshMax.z};

            for (auto& bone : bones) {
                if (!bone.hasComposedPosition || !pointIsFinite(bone.composedPosition)) {
                    bone.hasPreviewPosition = false;
                    bone.previewPositionSource = "no zero-world fallback position for ped overlay";
                    continue;
                }

                CModelPoint mapped{
                    (meshMin.x + meshMax.x) * 0.5f,
                    (meshMin.y + meshMax.y) * 0.5f,
                    (meshMin.z + meshMax.z) * 0.5f
                };

                for (int rank = 0; rank < 3; ++rank) {
                    int sourceAxis = sourceAxes[rank];
                    int targetAxis = targetAxes[rank];

                    float targetMin = meshMinValues[targetAxis];
                    float targetMax = meshMaxValues[targetAxis];
                    float border = (targetMax - targetMin) * 0.06f;

                    float fitted = fitAxis(
                        pointAxisValue(bone.composedPosition, sourceAxis),
                        sourceMinValues[sourceAxis],
                        sourceMaxValues[sourceAxis],
                        targetMin + border,
                        targetMax - border
                    );
                    setPointAxisValue(mapped, targetAxis, fitted);
                }

                bone.hasPreviewPosition = true;
                bone.previewPosition = mapped;
                bone.previewPositionSource = "PSP zero-world fallback: local matrices fitted to decoded mesh axes";
            }
        }
    } else {
        CModelPoint boneMin{};
        CModelPoint boneMax{};
        bool haveBoneBounds = false;
        for (const auto& bone : bones) {
            if (!bone.hasWorldPosition || !pointIsFinite(bone.worldPosition)) continue;
            expandPointBounds(boneMin, boneMax, haveBoneBounds, bone.worldPosition);
        }
        if (!haveBoneBounds) return;

        for (auto& bone : bones) {
            if (!bone.hasWorldPosition || !pointIsFinite(bone.worldPosition)) {
                bone.hasPreviewPosition = false;
                bone.previewPositionSource = "no imported_global_0x50 position for ped overlay";
                continue;
            }

            bone.hasPreviewPosition = true;
            bone.hasComposedPosition = true;
            bone.composedPosition = bone.worldPosition;
            bone.previewPosition = CModelPoint{
                fitAxis(bone.worldPosition.x, boneMin.x, boneMax.x, meshMin.x, meshMax.x),
                fitAxis(bone.worldPosition.y, boneMin.y, boneMax.y, meshMin.y, meshMax.y),
                fitAxis(bone.worldPosition.z, boneMin.z, boneMax.z, meshMin.z, meshMax.z)
            };
            bone.previewPositionSource = "actual RslTAnim frame imported_global_0x50 fitted to robust decoded mesh bounds";
        }
    }

}

void CModelFile::collectTextureNameHints() {
    textureHints.clear();
    std::set<std::string> seen;

    for (size_t offset = 0; offset < data.size();) {
        unsigned char ch = data[offset];
        if (ch < 32 || ch >= 127) {
            ++offset;
            continue;
        }

        size_t start = offset;
        while (offset < data.size()) {
            unsigned char c = data[offset];
            if (c < 32 || c >= 127) break;
            ++offset;
        }

        size_t length = offset - start;
        if (length >= 3 && length <= 64) {
            std::string text(reinterpret_cast<const char*>(data.data() + start), length);
            text = modelLowerAscii(text);
            if (modelLooksLikeTextureName(text) && seen.insert(text).second) {
                textureHints.push_back(text);
            }
        }
    }
}

static void appendRenderWare2dfxLights(
    const std::vector<uint8_t>& bytes,
    size_t rangeStart,
    size_t rangeEnd,
    std::vector<CModelLight2dfx>& output,
    uint32_t expectedVersion = 0x310u
) {
    const uint32_t pluginId = 0x0253F2F8u;
    rangeStart = std::min(rangeStart, bytes.size());
    rangeEnd = std::min(rangeEnd, bytes.size());
    if (rangeStart >= rangeEnd) return;

    for (size_t offset = rangeStart; offset + 16u <= rangeEnd; ++offset) {
        if (modelReadU32(bytes, offset) != pluginId) continue;
        uint32_t pluginSize = modelReadU32(bytes, offset + 4u);
        uint32_t version = modelReadU32(bytes, offset + 8u);
        if (version != expectedVersion || pluginSize < 4u || pluginSize > 0x100000u || offset + 12u + pluginSize > rangeEnd) continue;

        size_t cursor = offset + 12u;
        size_t end = cursor + pluginSize;
        uint32_t effectCount = modelReadU32(bytes, cursor);
        cursor += 4u;
        if (effectCount > 65536u) continue;

        for (uint32_t effectIndex = 0u; effectIndex < effectCount && cursor + 20u <= end; ++effectIndex) {
            CModelPoint location{
                modelReadF32(bytes, cursor + 0u),
                modelReadF32(bytes, cursor + 4u),
                modelReadF32(bytes, cursor + 8u)
            };
            uint32_t effectType = modelReadU32(bytes, cursor + 12u);
            uint32_t effectSize = modelReadU32(bytes, cursor + 16u);
            cursor += 20u;
            if (effectSize > end - cursor) break;

            if (effectType == 0u && effectSize >= 76u &&
                std::isfinite(location.x) && std::isfinite(location.y) && std::isfinite(location.z)) {
                CModelLight2dfx light;
                light.position = location;
                light.red = bytes[cursor + 0u];
                light.green = bytes[cursor + 1u];
                light.blue = bytes[cursor + 2u];
                light.alpha = bytes[cursor + 3u];
                light.coronaFarClip = modelReadF32(bytes, cursor + 4u);
                light.pointLightRange = modelReadF32(bytes, cursor + 8u);
                light.coronaSize = modelReadF32(bytes, cursor + 12u);
                light.shadowSize = modelReadF32(bytes, cursor + 16u);
                light.coronaShowMode = bytes[cursor + 20u];
                light.coronaEnableReflection = bytes[cursor + 21u];
                light.coronaFlareType = bytes[cursor + 22u];
                light.shadowColorMultiplier = bytes[cursor + 23u];
                light.flags1 = bytes[cursor + 24u];
                light.coronaTextureName = readModelCStringAt(bytes, cursor + 25u, 24u);
                light.shadowTextureName = readModelCStringAt(bytes, cursor + 49u, 24u);
                light.flags2 = bytes[cursor + 74u];
                if (effectSize >= 80u) {
                    light.lookDirectionX = static_cast<int8_t>(bytes[cursor + 75u]);
                    light.lookDirectionY = static_cast<int8_t>(bytes[cursor + 76u]);
                    light.lookDirectionZ = static_cast<int8_t>(bytes[cursor + 77u]);
                    light.hasLookDirection = true;
                }
                if (!std::isfinite(light.coronaSize) || light.coronaSize <= 0.0f) light.coronaSize = 1.0f;
                if (!std::isfinite(light.pointLightRange) || light.pointLightRange < 0.0f) light.pointLightRange = 0.0f;
                if (!std::isfinite(light.coronaFarClip) || light.coronaFarClip < 0.0f) light.coronaFarClip = 0.0f;
                output.push_back(std::move(light));
            }
            cursor += effectSize;
        }
    }
}

void CModelFile::collectRenderWare2dfxLights() {
    lights2dfx.clear();
    appendRenderWare2dfxLights(data, 0u, data.size(), lights2dfx);
}

static std::string modelReadBoundedAscii(const std::vector<uint8_t>& bytes, size_t offset, size_t maximumLength) {
    if (offset >= bytes.size()) return std::string();
    std::string value;
    for (size_t index = 0; index < maximumLength && offset + index < bytes.size(); ++index) {
        const uint8_t ch = bytes[offset + index];
        if (ch == 0u) break;
        if (ch < 0x20u || ch > 0x7Eu) return std::string();
        value.push_back(char(ch));
    }
    return value;
}

static bool modelRangeFits(size_t offset, size_t length, size_t limit) {
    return offset <= limit && length <= limit - offset;
}

struct CRwChunkView {
    uint32_t type = 0u;
    uint32_t size = 0u;
    uint32_t version = 0u;
    size_t offset = 0u;
    size_t payload = 0u;
    size_t end = 0u;
};

static bool readVcsRwChunk(const std::vector<uint8_t>& bytes, size_t offset, size_t limit, CRwChunkView& chunk) {
    if (limit > bytes.size() || !modelRangeFits(offset, 12u, limit)) return false;
    chunk.type = modelReadU32(bytes, offset + 0u);
    chunk.size = modelReadU32(bytes, offset + 4u);
    chunk.version = modelReadU32(bytes, offset + 8u);
    chunk.offset = offset;
    chunk.payload = offset + 12u;
    if (uint64_t(chunk.payload) + uint64_t(chunk.size) > uint64_t(limit)) return false;
    chunk.end = chunk.payload + size_t(chunk.size);
    return true;
}

static std::vector<CRwChunkView> RwChildren(const std::vector<uint8_t>& bytes, const CRwChunkView& parent) {
    std::vector<CRwChunkView> children;
    size_t cursor = parent.payload;
    while (cursor < parent.end) {
        CRwChunkView child;
        if (!readVcsRwChunk(bytes, cursor, parent.end, child)) break;
        children.push_back(child);
        if (child.end <= cursor) break;
        cursor = child.end;
    }
    return children;
}

static std::vector<std::string> RwGeometryMaterials(const std::vector<uint8_t>& bytes, const CRwChunkView& geometry) {
    for (const auto& list : RwChildren(bytes, geometry)) {
        if (list.type != 8u) continue;
        const auto children = RwChildren(bytes, list);
        if (children.empty() || children.front().type != 1u || children.front().size < 4u) continue;
        const auto& st = children.front();
        const uint32_t count = modelReadU32(bytes, st.payload);
        if (count > 65536u || !modelRangeFits(st.payload + 4u, size_t(count) * 4u, st.end)) continue;
        std::vector<std::string> materials;
        size_t nextChild = 1u;
        for (uint32_t index = 0; index < count; ++index) {
            const int32_t reference = int32_t(modelReadU32(bytes, st.payload + 4u + size_t(index) * 4u));
            if (reference >= 0 && uint32_t(reference) < index) {
                materials.push_back(materials[size_t(reference)]);
                continue;
            }
            std::string textureName;
            while (nextChild < children.size() && children[nextChild].type != 7u) ++nextChild;
            if (reference == -1 && nextChild < children.size()) {
                const auto& material = children[nextChild++];
                for (const auto& child : RwChildren(bytes, material)) {
                    if (child.type != 6u) continue;
                    for (const auto& textureChild : RwChildren(bytes, child)) {
                        if (textureChild.type == 2u) {
                            textureName = modelLowerAscii(modelReadBoundedAscii(bytes, textureChild.payload, textureChild.size));
                            break;
                        }
                    }
                    if (!textureName.empty()) break;
                }
            }
            materials.push_back(textureName.empty() ? "<material>" : textureName);
        }
        if (!materials.empty()) return materials;
    }
    return {"<material>"};
}

// # .DFF - Frame hierarchy
static bool DecodeRwFrameHierarchy(
    const std::vector<uint8_t>& bytes,
    const CRwChunkView& clump,
    std::vector<CModelBone>& bonesOut,
    uint32_t& hanimFrameCountOut,
    uint32_t& namedFrameCountOut,
    uint32_t& hierarchyNodeCountOut,
    std::vector<CModelMatrix>* worldMatricesOut = nullptr,
    std::map<uint32_t, uint32_t>* skinPaletteFramesOut = nullptr
) {
    bonesOut.clear();
    if (skinPaletteFramesOut) skinPaletteFramesOut->clear();
    hanimFrameCountOut = 0u;
    namedFrameCountOut = 0u;
    hierarchyNodeCountOut = 0u;

    CRwChunkView frameList;
    bool foundFrameList = false;
    for (const CRwChunkView& child : RwChildren(bytes, clump)) {
        if (child.type == 0x0Eu) {
            frameList = child;
            foundFrameList = true;
            break;
        }
    }
    if (!foundFrameList) return false;

    const auto frameChildren = RwChildren(bytes, frameList);
    if (frameChildren.empty() || frameChildren.front().type != 1u ||
        frameChildren.front().size < 4u) {
        return false;
    }

    const CRwChunkView& frameStruct = frameChildren.front();
    const uint32_t frameCount = modelReadU32(bytes, frameStruct.payload);
    if (frameCount == 0u || frameCount > 4096u) return false;

    const uint64_t requiredBytes = 4ull + uint64_t(frameCount) * 56ull;
    if (requiredBytes > frameStruct.size) return false;

    bonesOut.resize(frameCount);
    std::vector<CModelMatrix> localMatrices(frameCount);
    std::vector<CModelMatrix> worldMatrices(frameCount);

    for (uint32_t index = 0u; index < frameCount; ++index) {
        const size_t row = frameStruct.payload + 4u + size_t(index) * 56u;

        CModelMatrix local = identityModelMatrix();
        local.m[0]  = modelReadF32(bytes, row + 0u);
        local.m[1]  = modelReadF32(bytes, row + 4u);
        local.m[2]  = modelReadF32(bytes, row + 8u);
        local.m[4]  = modelReadF32(bytes, row + 12u);
        local.m[5]  = modelReadF32(bytes, row + 16u);
        local.m[6]  = modelReadF32(bytes, row + 20u);
        local.m[8]  = modelReadF32(bytes, row + 24u);
        local.m[9]  = modelReadF32(bytes, row + 28u);
        local.m[10] = modelReadF32(bytes, row + 32u);
        local.m[12] = modelReadF32(bytes, row + 36u);
        local.m[13] = modelReadF32(bytes, row + 40u);
        local.m[14] = modelReadF32(bytes, row + 44u);

        bool finiteMatrix = true;
        for (float value : local.m) {
            if (!std::isfinite(value) || std::fabs(value) > 100000.0f) {
                finiteMatrix = false;
                break;
            }
        }
        if (!finiteMatrix) return false;

        const int32_t parentSigned = static_cast<int32_t>(modelReadU32(bytes, row + 48u));
        const uint32_t parentIndex =
            parentSigned >= 0 && uint32_t(parentSigned) < frameCount
                ? uint32_t(parentSigned)
                : 0xFFFFFFFFu;

        CModelBone& bone = bonesOut[index];
        bone.index = index;
        bone.offset = uint32_t(row);
        bone.parentIndex = parentIndex;
        bone.parentOffset =
            parentIndex != 0xFFFFFFFFu
                ? uint32_t(frameStruct.payload + 4u + size_t(parentIndex) * 56u)
                : 0u;
        bone.nodeId = index;
        bone.boneId = 0xFFFFFFFFu;
        bone.name = "frame_" + std::to_string(index);
        bone.sectionKind = "RenderWare Frame";
        bone.localPosition = {local.m[12], local.m[13], local.m[14]};
        bone.hasLocalPosition =
            std::isfinite(bone.localPosition.x) &&
            std::isfinite(bone.localPosition.y) &&
            std::isfinite(bone.localPosition.z);

        bone.hasLocalRotation = matrixModelRotationToQuat(
            local,
            bone.localRotationX,
            bone.localRotationY,
            bone.localRotationZ,
            bone.localRotationW);

        localMatrices[index] = local;
        if (parentIndex != 0xFFFFFFFFu && parentIndex < index && worldMatrices[parentIndex].valid) {
            worldMatrices[index] = multiplyModelMatrix(worldMatrices[parentIndex], local);
        } else {
            worldMatrices[index] = local;
        }

        bone.worldPosition = matrixModelPosition(worldMatrices[index]);
        bone.hasWorldPosition = worldMatrices[index].valid;
        bone.composedPosition = bone.worldPosition;
        bone.hasComposedPosition = bone.hasWorldPosition;
        bone.previewPosition = bone.worldPosition;
        bone.hasPreviewPosition = bone.hasWorldPosition;
        bone.previewPositionSource = "RenderWare FrameList parent-composed matrix";
        bone.hasWorldRotation = matrixModelRotationToQuat(
            worldMatrices[index],
            bone.worldRotationX,
            bone.worldRotationY,
            bone.worldRotationZ,
            bone.worldRotationW);
    }

    std::map<uint32_t, uint32_t> paletteBoneIds;
    uint32_t extensionIndex = 0u;
    for (size_t childIndex = 1u;
         childIndex < frameChildren.size() && extensionIndex < frameCount;
         ++childIndex) {
        const CRwChunkView& extension = frameChildren[childIndex];
        if (extension.type != 3u) continue;

        CModelBone& bone = bonesOut[extensionIndex];
        for (const CRwChunkView& plugin : RwChildren(bytes, extension)) {
            if (plugin.type == 0x11Eu && plugin.size >= 12u) {
                const uint32_t hierarchyId = modelReadU32(bytes, plugin.payload + 4u);
                const uint32_t hierarchyNodes = modelReadU32(bytes, plugin.payload + 8u);
                if (hierarchyId != 0xFFFFFFFFu) {
                    bone.boneId = hierarchyId;
                    bone.sectionKind = "RenderWare Frame + HAnim";
                    ++hanimFrameCountOut;
                }
                if (hierarchyNodes > hierarchyNodeCountOut && hierarchyNodes <= 4096u) {
                    hierarchyNodeCountOut = hierarchyNodes;
                }
                if (skinPaletteFramesOut && hierarchyNodes != 0u && hierarchyNodes <= 4096u &&
                    uint64_t(plugin.size) >= 20ull + uint64_t(hierarchyNodes) * 12ull) {
                    for (uint32_t entry = 0u; entry < hierarchyNodes; ++entry) {
                        const size_t offset = plugin.payload + 20u + size_t(entry) * 12u;
                        const uint32_t paletteIndex = modelReadU32(bytes, offset + 4u);
                        if (paletteIndex < hierarchyNodes)
                            paletteBoneIds.emplace(paletteIndex, modelReadU32(bytes, offset));
                    }
                }
            } else if (plugin.type == 0x0253F2FEu && plugin.size != 0u) {
                const std::string name =
                    modelReadBoundedAscii(bytes, plugin.payload, plugin.size);
                if (!name.empty()) {
                    bone.name = name;
                    bone.nameOffset = uint32_t(plugin.payload);
                    ++namedFrameCountOut;
                }
            }
        }
        ++extensionIndex;
    }

    if (skinPaletteFramesOut) {
        std::map<uint32_t, uint32_t> frameByBoneId;
        for (uint32_t index = 0u; index < bonesOut.size(); ++index)
            if (bonesOut[index].boneId != 0xFFFFFFFFu)
                frameByBoneId.emplace(bonesOut[index].boneId, index);
        for (const auto& entry : paletteBoneIds) {
            const auto frame = frameByBoneId.find(entry.second);
            if (frame != frameByBoneId.end()) skinPaletteFramesOut->emplace(entry.first, frame->second);
        }
    }
    if (worldMatricesOut) *worldMatricesOut = std::move(worldMatrices);
    return !bonesOut.empty();
}

// # .DFF - Skin weights
static bool DecodeRwSkinWeights(
    const std::vector<uint8_t>& bytes,
    const CRwChunkView& geometry,
    uint32_t vertexCount,
    uint32_t baseVertex,
    std::vector<CModelSkinWeights>& skinWeights,
    uint32_t& skinBoneCountOut,
    uint32_t& usedBoneCountOut,
    uint32_t& maxWeightsOut,
    uint32_t& weightedVerticesOut
) {
    skinBoneCountOut = 0u;
    usedBoneCountOut = 0u;
    maxWeightsOut = 0u;
    weightedVerticesOut = 0u;

    CRwChunkView skinPlugin;
    bool foundSkin = false;
    for (const CRwChunkView& child : RwChildren(bytes, geometry)) {
        if (child.type != 3u) continue;
        for (const CRwChunkView& plugin : RwChildren(bytes, child)) {
            if (plugin.type == 0x116u && plugin.size >= 4u) {
                skinPlugin = plugin;
                foundSkin = true;
                break;
            }
        }
        if (foundSkin) break;
    }
    if (!foundSkin) return false;

    const size_t payload = skinPlugin.payload;
    const uint32_t boneCount = bytes[payload + 0u];
    const uint32_t usedBoneCount = bytes[payload + 1u];
    const uint32_t maxWeights = bytes[payload + 2u];
    const bool legacySkin = RwVersion(skinPlugin.version) < 0x34000u;

    if (boneCount == 0u || boneCount > 255u ||
        usedBoneCount > boneCount ||
        (legacySkin ? (usedBoneCount != 0u || maxWeights != 0u) :
            (usedBoneCount == 0u || maxWeights == 0u || maxWeights > 4u))) {
        return false;
    }

    const uint64_t indicesOffset64 =
        uint64_t(payload) + 4ull + uint64_t(usedBoneCount);
    const uint64_t weightsOffset64 =
        indicesOffset64 + uint64_t(vertexCount) * 4ull;
    const uint64_t matricesOffset64 =
        weightsOffset64 + uint64_t(vertexCount) * 16ull;
    const uint64_t matricesEnd64 =
        matricesOffset64 + uint64_t(boneCount) * (legacySkin ? 68ull : 64ull);

    if (matricesEnd64 > skinPlugin.end) return false;
    if (legacySkin) {
        for (uint32_t bone = 0u; bone < boneCount; ++bone) {
            if (modelReadU32(bytes, size_t(matricesOffset64 + uint64_t(bone) * 68ull)) != 0xDEADDEADu)
                return false;
        }
    }
    if (baseVertex > skinWeights.size() ||
        vertexCount > skinWeights.size() - baseVertex) {
        return false;
    }

    const size_t indicesOffset = size_t(indicesOffset64);
    const size_t weightsOffset = size_t(weightsOffset64);

    uint32_t weightedVertices = 0u;
    uint32_t decodedMaxWeights = 0u;
    for (uint32_t vertex = 0u; vertex < vertexCount; ++vertex) {
        CModelSkinWeights& out = skinWeights[size_t(baseVertex) + vertex];
        out = {};

        float totalWeight = 0.0f;
        uint32_t influenceCount = 0u;
        for (uint32_t slot = 0u; slot < 4u; ++slot) {
            const uint32_t matrixIndex = bytes[indicesOffset + size_t(vertex) * 4u + slot];
            float weight = modelReadF32(
                bytes,
                weightsOffset + size_t(vertex) * 16u + size_t(slot) * 4u);
            if (!std::isfinite(weight) || weight <= 0.000001f) continue;
            if (matrixIndex >= boneCount || influenceCount >= 4u) continue;

            CModelSkinInfluence& influence = out.influences[influenceCount++];
            influence.rawMatrixIndex = matrixIndex;
            influence.boneIndex = matrixIndex;
            influence.rawPackedWord = matrixIndex;
            influence.weight = weight;
            totalWeight += weight;
        }

        if (influenceCount == 0u || totalWeight <= 0.000001f) continue;
        for (uint32_t slot = 0u; slot < influenceCount; ++slot) {
            out.influences[slot].weight /= totalWeight;
        }
        out.valid = true;
        out.influenceCount = influenceCount;
        decodedMaxWeights = std::max(decodedMaxWeights, influenceCount);
        ++weightedVertices;
    }

    skinBoneCountOut = boneCount;
    usedBoneCountOut = usedBoneCount;
    maxWeightsOut = legacySkin ? decodedMaxWeights : maxWeights;
    weightedVerticesOut = weightedVertices;
    return true;
}

// # The index in the skin & the frame number can be two different things.
static void ResolveRwSkinBoneIndices(
    std::vector<CModelSkinWeights>& skinWeights,
    const std::vector<CModelBone>& bones,
    const std::map<uint32_t, uint32_t>* skinPaletteFrames = nullptr
) {
    if (skinWeights.empty() || bones.empty()) return;

    std::map<uint32_t, uint32_t> byHAnimId;
    for (uint32_t index = 0u; index < bones.size(); ++index) {
        const CModelBone& bone = bones[index];
        if (bone.boneId != 0xFFFFFFFFu) {
            byHAnimId.emplace(bone.boneId, index);
        }
    }

    for (CModelSkinWeights& weights : skinWeights) {
        if (!weights.valid) continue;
        const uint32_t count = std::min<uint32_t>(weights.influenceCount, CModelSkinWeights::MaxInfluences);
        for (uint32_t slot = 0u; slot < count; ++slot) {
            CModelSkinInfluence& influence = weights.influences[slot];
            if (skinPaletteFrames && !skinPaletteFrames->empty()) {
                const auto frame = skinPaletteFrames->find(influence.rawMatrixIndex);
                influence.boneIndex = frame != skinPaletteFrames->end() ? frame->second : 0xFFFFFFFFu;
                continue;
            }
            const auto found = byHAnimId.find(influence.rawMatrixIndex);
            if (found != byHAnimId.end()) {
                influence.boneIndex = found->second;
            } else if (influence.rawMatrixIndex < bones.size()) {
                influence.boneIndex = influence.rawMatrixIndex;
            } else {
                influence.boneIndex = 0xFFFFFFFFu;
            }
        }
    }
}

static bool DecodeStandardRwGeometry(
    const std::vector<uint8_t>& bytes,
    const CRwChunkView& geometry,
    uint32_t materialBase,
    std::vector<CModelPoint>& points,
    std::vector<CModelTriangle>& triangles,
    std::vector<CModelTexcoord>& texcoords,
    std::vector<CModelSkinWeights>& skinWeights,
    uint32_t& triangleCountOut,
    uint32_t& vertexCountOut
) {
    const auto children = RwChildren(bytes, geometry);
    if (children.empty() || children.front().type != 1u || children.front().size < 16u) return false;

    const CRwChunkView& geometryStruct = children.front();
    const uint32_t flags = modelReadU32(bytes, geometryStruct.payload + 0u);
    const uint32_t triangleCount = modelReadU32(bytes, geometryStruct.payload + 4u);
    const uint32_t vertexCount = modelReadU32(bytes, geometryStruct.payload + 8u);
    const uint32_t morphTargetCount = modelReadU32(bytes, geometryStruct.payload + 12u);

    // # rpGEOMETRYNATIVE belongs to the separate native decoder below.
    if ((flags & 0x01000000u) != 0u) return false;
    if (vertexCount == 0u || vertexCount > 4u * 1024u * 1024u ||
        triangleCount > 16u * 1024u * 1024u ||
        morphTargetCount == 0u || morphTargetCount > 4096u) {
        return false;
    }

    size_t cursor = geometryStruct.payload + 16u;
    if (RwVersion(geometryStruct.version) < 0x34000u) {
        if (!modelRangeFits(cursor, 12u, geometryStruct.end)) return false;
        cursor += 12u; // Older Geometry Structs store ambient/specular/diffuse here.
    }

    // # RenderWare 3.x Geometry flags.
    constexpr uint32_t kRwGeometryTextured  = 0x00000004u;
    constexpr uint32_t kRwGeometryPrelit    = 0x00000008u;
    constexpr uint32_t kRwGeometryTextured2 = 0x00000080u;

    if ((flags & kRwGeometryPrelit) != 0u) {
        const uint64_t colorBytes = uint64_t(vertexCount) * 4ull;
        if (colorBytes > uint64_t(geometryStruct.end - cursor)) return false;
        cursor += size_t(colorBytes);
    }

    uint32_t texcoordSets = (flags >> 16u) & 0xFFu;
    if (texcoordSets == 0u) {
        if ((flags & kRwGeometryTextured2) != 0u) texcoordSets = 2u;
        else if ((flags & kRwGeometryTextured) != 0u) texcoordSets = 1u;
    }
    if (texcoordSets > 8u) return false;

    std::vector<CModelTexcoord> firstUvSet;
    firstUvSet.resize(vertexCount);
    for (uint32_t setIndex = 0u; setIndex < texcoordSets; ++setIndex) {
        const uint64_t uvBytes = uint64_t(vertexCount) * 8ull;
        if (uvBytes > uint64_t(geometryStruct.end - cursor)) return false;
        if (setIndex < 2u) {
            for (uint32_t vertexIndex = 0u; vertexIndex < vertexCount; ++vertexIndex) {
                const size_t uvOffset = cursor + size_t(vertexIndex) * 8u;
                float u = modelReadF32(bytes, uvOffset + 0u);
                float v = modelReadF32(bytes, uvOffset + 4u);
                if (!std::isfinite(u)) u = 0.0f;
                if (!std::isfinite(v)) v = 0.0f;
                if (setIndex == 0u) firstUvSet[vertexIndex] = {u, v, u, v, false};
                else {
                    firstUvSet[vertexIndex].secondaryU = u;
                    firstUvSet[vertexIndex].secondaryV = v;
                    firstUvSet[vertexIndex].hasSecondary = true;
                }
            }
        }
        cursor += size_t(uvBytes);
    }

    // # RpTriangle disk order is vertex2, vertex1, material, vertex0.
    const size_t triangleTable = cursor;
    const uint64_t triangleBytes = uint64_t(triangleCount) * 8ull;
    if (triangleBytes > uint64_t(geometryStruct.end - cursor)) return false;
    cursor += size_t(triangleBytes);

    // # The first morph target containing positions is the bind/static preview geometry. A target begins with sphere[4], hasVertices, hasNormals.
    std::vector<CModelPoint> geometryPoints;
    geometryPoints.reserve(vertexCount);
    bool foundPositions = false;

    for (uint32_t morphIndex = 0u; morphIndex < morphTargetCount; ++morphIndex) {
        if (!modelRangeFits(cursor, 24u, geometryStruct.end)) return false;
        const uint32_t hasVertices = modelReadU32(bytes, cursor + 16u);
        const uint32_t hasNormals = modelReadU32(bytes, cursor + 20u);
        cursor += 24u;

        const bool selectedMorph=hasVertices!=0u&&!foundPositions;
        if (hasVertices != 0u) {
            const uint64_t positionBytes = uint64_t(vertexCount) * 12ull;
            if (positionBytes > uint64_t(geometryStruct.end - cursor)) return false;
            if (!foundPositions) {
                geometryPoints.resize(vertexCount);
                for (uint32_t vertexIndex = 0u; vertexIndex < vertexCount; ++vertexIndex) {
                    const size_t pointOffset = cursor + size_t(vertexIndex) * 12u;
                    CModelPoint point{
                        modelReadF32(bytes, pointOffset + 0u),
                        modelReadF32(bytes, pointOffset + 4u),
                        modelReadF32(bytes, pointOffset + 8u)
                    };
                    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) return false;
                    geometryPoints[vertexIndex] = point;
                }
                foundPositions = true;
            }
            cursor += size_t(positionBytes);
        }

        if (hasNormals != 0u) {
            const uint64_t normalBytes = uint64_t(vertexCount) * 12ull;
            if (normalBytes > uint64_t(geometryStruct.end - cursor)) return false;
            if(selectedMorph)for(uint32_t i=0;i<vertexCount;i++)storeNativeNormal(geometryPoints[i],
                modelReadF32(bytes,cursor+size_t(i)*12),modelReadF32(bytes,cursor+size_t(i)*12+4),modelReadF32(bytes,cursor+size_t(i)*12+8));
            cursor += size_t(normalBytes);
        }
    }

    if (!foundPositions || geometryPoints.size() != vertexCount) return false;

    const uint32_t baseVertex = uint32_t(points.size());
    points.insert(points.end(), geometryPoints.begin(), geometryPoints.end());

    if (texcoordSets != 0u) {
        texcoords.insert(texcoords.end(), firstUvSet.begin(), firstUvSet.end());
    } else {
        texcoords.resize(texcoords.size() + vertexCount);
    }
    skinWeights.resize(skinWeights.size() + vertexCount);

    uint32_t acceptedTriangles = 0u;
    for (uint32_t triangleIndex = 0u; triangleIndex < triangleCount; ++triangleIndex) {
        const size_t triOffset = triangleTable + size_t(triangleIndex) * 8u;
        const uint32_t vertex2 = modelReadU16(bytes, triOffset + 0u);
        const uint32_t vertex1 = modelReadU16(bytes, triOffset + 2u);
        const uint32_t material = modelReadU16(bytes, triOffset + 4u);
        const uint32_t vertex0 = modelReadU16(bytes, triOffset + 6u);
        if (vertex0 >= vertexCount || vertex1 >= vertexCount || vertex2 >= vertexCount) continue;
        if (vertex0 == vertex1 || vertex0 == vertex2 || vertex1 == vertex2) continue;
        triangles.push_back({
            baseVertex + vertex0,
            baseVertex + vertex1,
            baseVertex + vertex2,
            materialBase + material
        });
        ++acceptedTriangles;
    }

    if (acceptedTriangles == 0u) return false;
    triangleCountOut += acceptedTriangles;
    vertexCountOut += vertexCount;
    return true;
}

bool CModelFile::parseDesktopRwDff() {
    if (data.size() < 24u) return false;
    // # A dictionary is a sibling of the clump and can precede or follow it.
    std::map<std::string,CUVAnimationTrack> uvAnimationDictionary;
    CRwChunkView root;
    bool foundClump = false;
    size_t chunkOffset = 0u;
    for (size_t section = 0; section < 4096u && chunkOffset < data.size(); ++section) {
        CRwChunkView candidate;
        if (!readVcsRwChunk(data,chunkOffset,data.size(),candidate)) {
            if (foundClump) break;
            return false;
        }
        if (candidate.type == 0x2Bu) {
            RenderWareUV::Chunk dictionarySection{
                candidate.type,candidate.offset,candidate.payload,candidate.end};
            auto tracks=RenderWareUV::dictionary(data,dictionarySection);
            uvAnimationDictionary.insert(tracks.begin(),tracks.end());
        }
        if (candidate.type == 0x10u && !foundClump) {root=candidate;foundClump=true;}
        chunkOffset=candidate.end;
    }
    if (!foundClump) return false;

    // # Standard desktop Geometry is shared across III, VC and SA. Decode its actual library version rather than restricting it to one SA build stamp.
    if (RwGame(root.version) == eRwGame::Unknown) return false;

    std::vector<CModelPoint> decodedPoints;
    std::vector<CModelTriangle> decodedTriangles;
    std::vector<CModelTexcoord> decodedTexcoords;
    std::vector<CModelSkinWeights> decodedSkinWeights;
    std::vector<std::string> decodedMaterials;
    std::vector<CUVMaterialAnimation> decodedUVAnimations;

    uint32_t decodedGeometries = 0u;
    uint32_t decodedTrianglesCount = 0u;
    uint32_t decodedVerticesCount = 0u;
    uint32_t skinBoneCount = 0u;
    uint32_t skinUsedBoneCount = 0u;
    uint32_t skinMaxWeights = 0u;
    uint32_t skinWeightedVertices = 0u;
    bool hasSkinPlugin = false;

    std::vector<CModelMatrix> frameMatrices;
    std::map<uint32_t, uint32_t> skinPaletteFrames;
    uint32_t frameHanim = 0, frameNames = 0, frameNodes = 0;
    DecodeRwFrameHierarchy(data, root, bones, frameHanim, frameNames, frameNodes,
        &frameMatrices, &skinPaletteFrames);
    std::map<uint32_t, std::vector<uint32_t>> atomicFrames;
    for (const auto& atomic : RwChildren(data, root)) {
        if (atomic.type != 0x14u) continue;
        for (const auto& st : RwChildren(data, atomic)) {
            if (st.type != 1u || st.size < 16u) continue;
            const uint32_t frame = modelReadU32(data, st.payload);
            const uint32_t geometry = modelReadU32(data, st.payload + 4u);
            if (frame < frameMatrices.size()) atomicFrames[geometry].push_back(frame);
        }
    }
    std::vector<CModelLight2dfx> decodedLights;
    std::vector<CModelPrelight> decodedPrelights;
    uint32_t geometryIndex = 0;

    for (const CRwChunkView& child : RwChildren(data, root)) {
        if (child.type != 0x1Au) continue; // Geometry List

        for (const CRwChunkView& geometry : RwChildren(data, child)) {
            if (geometry.type != 0x0Fu) continue;

            const auto geometryChildren = RwChildren(data, geometry);
            if (geometryChildren.empty() ||
                geometryChildren.front().type != 1u ||
                geometryChildren.front().size < 16u) {
                continue;
            }

            auto frames = atomicFrames[geometryIndex++];
            if (frames.empty()) frames.push_back(0xFFFFFFFFu);
            for (const uint32_t frame : frames) {

                const uint32_t geometryFlags =
                    modelReadU32(data, geometryChildren.front().payload + 0u);

                // # Desktop DFF geometry is ordinary RenderWare geometry, not the PSP native 0x510 stream handled by the Stories parser.
                if ((geometryFlags & 0x01000000u) != 0u) continue;

                const std::vector<std::string> localMaterials =
                    RwGeometryMaterials(data, geometry);
                const uint32_t materialBase =
                    uint32_t(decodedMaterials.size());
                decodedMaterials.insert(
                    decodedMaterials.end(),
                    localMaterials.begin(),
                    localMaterials.end());
                RenderWareUV::Chunk uvGeometry{
                    geometry.type,geometry.offset,geometry.payload,geometry.end};
                auto localUVAnimations=RenderWareUV::materials(
                    data,uvGeometry,uvAnimationDictionary);
                localUVAnimations.resize(localMaterials.size());
                decodedUVAnimations.insert(decodedUVAnimations.end(),
                    localUVAnimations.begin(),localUVAnimations.end());

                for (const CRwChunkView& geometryChild : geometryChildren) {
                    if (geometryChild.type != 3u) continue;
                    for (const CRwChunkView& plugin :
                         RwChildren(data, geometryChild)) {
                        if (plugin.type == 0x116u) hasSkinPlugin = true;
                    }
                }

                const uint32_t geometryVertexCount =
                    modelReadU32(
                        data,
                        geometryChildren.front().payload + 8u);
                const uint32_t baseVertex =
                    uint32_t(decodedPoints.size());

                if (!DecodeStandardRwGeometry(
                        data,
                        geometry,
                        materialBase,
                        decodedPoints,
                        decodedTriangles,
                        decodedTexcoords,
                        decodedSkinWeights,
                        decodedTrianglesCount,
                        decodedVerticesCount)) {
                    continue;
                }

                bool geometrySkinned = false;
                for (const auto& extension : geometryChildren) {
                    if (extension.type != 3u) continue;
                    for (const auto& plugin : RwChildren(data, extension)) {
                        if (plugin.type == 0x116u) geometrySkinned = true;
                        if (plugin.type == 0x0253F2F8u) {
                            const size_t firstLight=decodedLights.size();
                            appendRenderWare2dfxLights(data,plugin.offset,plugin.end,decodedLights,plugin.version);
                            if(frame<frameMatrices.size()) for(size_t i=firstLight;i<decodedLights.size();++i)
                                decodedLights[i].position=transformModelPoint(frameMatrices[frame],decodedLights[i].position);
                        }
                    }
                }
                if (!geometrySkinned && frame < frameMatrices.size()) {
                    for (size_t index = baseVertex; index < decodedPoints.size(); ++index)
                        decodedPoints[index] = transformModelPoint(frameMatrices[frame], decodedPoints[index]);
                }
                const auto& st = geometryChildren.front();
                const size_t colors = st.payload + 16u + (RwVersion(st.version) < 0x34000u ? 12u : 0u);
                for (uint32_t index = 0; index < geometryVertexCount; ++index) {
                    CModelPrelight color;
                    if ((geometryFlags & 8u) && modelRangeFits(colors + size_t(index) * 4u, 4u, st.end)) {
                        const size_t offset = colors + size_t(index) * 4u;
                        color.red = data[offset]; color.green = data[offset+1u];
                        color.blue = data[offset+2u]; color.alpha = data[offset+3u];
                        color.fileOffset = uint32_t(offset); color.encoding = ePrelightEncoding::Rgba8888; color.valid = true;
                    }
                    decodedPrelights.push_back(color);
                }

                ++decodedGeometries;

                uint32_t geometrySkinBones = 0u;
                uint32_t geometryUsedBones = 0u;
                uint32_t geometryMaxWeights = 0u;
                uint32_t geometryWeightedVertices = 0u;
                if (DecodeRwSkinWeights(
                        data,
                        geometry,
                        geometryVertexCount,
                        baseVertex,
                        decodedSkinWeights,
                        geometrySkinBones,
                        geometryUsedBones,
                        geometryMaxWeights,
                        geometryWeightedVertices)) {
                    skinBoneCount =
                        std::max(skinBoneCount, geometrySkinBones);
                    skinUsedBoneCount =
                        std::max(skinUsedBoneCount, geometryUsedBones);
                    skinMaxWeights =
                        std::max(skinMaxWeights, geometryMaxWeights);
                    skinWeightedVertices += geometryWeightedVertices;
                }
            } // Atomic instances of this geometry.
        }
    }

    if (decodedGeometries == 0u ||
        decodedPoints.empty() ||
        decodedTriangles.empty()) {
        return false;
    }

    prelights = std::move(decodedPrelights);
    points = std::move(decodedPoints);
    triangles = std::move(decodedTriangles);
    texcoords = std::move(decodedTexcoords);
    skinWeights = std::move(decodedSkinWeights);
    materialTextureNames = std::move(decodedMaterials);
    materialUVAnimations = std::move(decodedUVAnimations);
    fieldRows.clear();
    lights2dfx=std::move(decodedLights);

    uint32_t hanimFrames = 0u;
    uint32_t namedFrames = 0u;
    uint32_t hierarchyNodes = 0u;
    DecodeRwFrameHierarchy(
        data,
        root,
        bones,
        hanimFrames,
        namedFrames,
        hierarchyNodes);
    ResolveRwSkinBoneIndices(skinWeights, bones, &skinPaletteFrames);

    previewUsesPspNativeSkinPalette = false;
    kind = hasSkinPlugin
        ? eModelKind::PedModel
        : eModelKind::SimpleModel;
    desktopRwDff = true;
    collectTextureNameHints();

    outputLines.push_back({"Format: Desktop RenderWare DFF (GTA III / Vice City / San Andreas)."});
    outputLines.push_back({"RenderWare build: " + modelHexOffset(root.version) + "."});
    outputLines.push_back({"Geometry: " +
                           std::to_string(decodedVerticesCount) +
                           " vertices, " +
                           std::to_string(decodedTrianglesCount) +
                           " triangles."});
    outputLines.push_back({"Materials: " +
                           std::to_string(materialTextureNames.size()) +
                           " texture references."});
    outputLines.push_back({"Frames: " +
                           std::to_string(bones.size()) +
                           ", named=" +
                           std::to_string(namedFrames) +
                           ", HAnim=" +
                           std::to_string(hanimFrames) + "."});
    if (hasSkinPlugin) {
        outputLines.push_back({"Skin: bones=" +
                               std::to_string(skinBoneCount) +
                               ", used=" +
                               std::to_string(skinUsedBoneCount) +
                               ", max weights=" +
                               std::to_string(skinMaxWeights) +
                               ", weighted vertices=" +
                               std::to_string(skinWeightedVertices) +
                               "/" +
                               std::to_string(skinWeights.size()) + "."});
    }
    return true;
}

static uint8_t expand5To8(uint32_t value) {
    value &= 31u;
    return uint8_t((value << 3u) | (value >> 2u));
}

void CModelFile::collectPreviewPrelights() {
    if (prelights.size() == points.size() &&
        (desktopRwDff || std::any_of(prelights.begin(), prelights.end(),
            [](const CModelPrelight& color) { return color.valid; }))) return;
    prelights.clear();
    if (points.empty()) return;

    auto appendWhite = [&](size_t count) {
        prelights.insert(prelights.end(), count, CModelPrelight{});
    };

    if (data.size() >= 12u && modelReadU32(data, 0u) == 0x10u) {
        CRwChunkView root;
        if (readVcsRwChunk(data, 0u, data.size(), root) && root.type == 0x10u) {
            for (const CRwChunkView& child : RwChildren(data, root)) {
                if (child.type != 0x1Au) continue;
                for (const CRwChunkView& geometry : RwChildren(data, child)) {
                    if (geometry.type != 0x0Fu) continue;
                    const auto geometryChildren = RwChildren(data, geometry);
                    if (geometryChildren.empty() || geometryChildren.front().type != 1u || geometryChildren.front().size < 16u) continue;
                    const CRwChunkView& st = geometryChildren.front();
                    const uint32_t flags = modelReadU32(data, st.payload + 0u);
                    const uint32_t vertexCount = modelReadU32(data, st.payload + 8u);
                    if (vertexCount == 0u || vertexCount > points.size()) continue;
                    if ((flags & 0x01000000u) != 0u) continue;
                    if ((flags & 0x00000008u) == 0u) {
                        appendWhite(vertexCount);
                        continue;
                    }
                    const size_t colors = st.payload + 16u +
                        (RwVersion(st.version) < 0x34000u ? 12u : 0u);
                    if (!modelRangeFits(colors, size_t(vertexCount) * 4u, st.end)) {
                        appendWhite(vertexCount);
                        continue;
                    }
                    for (uint32_t i = 0; i < vertexCount; ++i) {
                        const size_t off = colors + size_t(i) * 4u;
                        CModelPrelight c;
                        c.red = data[off + 0u]; c.green = data[off + 1u]; c.blue = data[off + 2u]; c.alpha = data[off + 3u];
                        c.fileOffset = uint32_t(off); c.encoding = ePrelightEncoding::Rgba8888; c.valid = true;
                        prelights.push_back(c);
                    }
                }
            }
            if (prelights.size() == points.size()) return;
            prelights.clear();
        }
    }

    std::vector<CModelPrelight> vifColors;
    size_t lastAcceptedEnd = 0u;
    for (size_t marker = 0; marker + 0x34u <= data.size(); marker += 4u) {
        if (modelReadU32(data, marker) != 0x6C018000u || marker < lastAcceptedEnd) continue;
        const uint8_t vertexCount = data[marker + 0x32u];
        if (vertexCount < 3u || vertexCount > 128u) continue;
        size_t cursor = alignModelOffset4(marker + 0x34u + size_t(vertexCount) * 6u);
        if (cursor + 0x20u > data.size() || modelReadU32(data, cursor) != 0x20000000u || modelReadU32(data, cursor + 8u) != 0x30000000u) continue;
        cursor += 0x1Cu;
        if (cursor + 4u > data.size() || data[cursor + 3u] != 0x76u) continue;
        uint8_t uvCount = data[cursor + 2u]; if (uvCount == 0u || uvCount > 128u) uvCount = vertexCount;
        cursor = alignModelOffset4(cursor + 4u + size_t(uvCount) * 2u);
        if (cursor + 4u > data.size() || data[cursor + 3u] != 0x6Au) continue;
        uint8_t normalCount = data[cursor + 2u]; if (normalCount == 0u || normalCount > 128u) normalCount = vertexCount;
        cursor = alignModelOffset4(cursor + 4u + size_t(normalCount) * 3u);

        std::vector<CModelPrelight> strip(vertexCount);
        if (cursor + 4u <= data.size() && (data[cursor + 3u] == 0x6Eu || data[cursor + 3u] == 0x7Eu)) {
            uint8_t colorCount = data[cursor + 2u]; if (colorCount == 0u || colorCount > 128u) colorCount = vertexCount;
            const size_t payload = cursor + 4u;
            if (colorCount >= vertexCount && modelRangeFits(payload, size_t(colorCount) * 4u, data.size())) {
                for (uint32_t i = 0u; i < vertexCount; ++i) {
                    const size_t off = payload + size_t(i) * 4u;
                    strip[i].red = data[off + 0u]; strip[i].green = data[off + 1u]; strip[i].blue = data[off + 2u]; strip[i].alpha = data[off + 3u];
                    strip[i].fileOffset = uint32_t(off); strip[i].encoding = ePrelightEncoding::Ps2VifRgba8888; strip[i].valid = true;
                }
                cursor = alignModelOffset4(payload + size_t(colorCount) * 4u);
            }
        }
        vifColors.insert(vifColors.end(), strip.begin(), strip.end());
        lastAcceptedEnd = marker + 0x34u + size_t(vertexCount) * 6u;
    }
    if (vifColors.size() == points.size()) {
        prelights.swap(vifColors);
        return;
    }

    std::vector<CModelPrelight> pspColors;
    for (size_t atomicOffset = 0; atomicOffset + 0x38u <= data.size(); atomicOffset += 4u) {
        const uint32_t sectionId = modelReadU32(data, atomicOffset);
        if (!modelIsNativeAtomicTag(sectionId)) continue;
        const uint32_t geometryOffset = modelReadU32(data, atomicOffset + 0x14u);
        uint32_t headerOffset = 0u;
        if (!modelPointerLooksValid(data, geometryOffset) || !pspNativeGeometryHeaderLooksValid(data, geometryOffset, headerOffset)) continue;
        const uint32_t flags = modelReadU32(data, headerOffset + 0x04u);
        const uint32_t numStrips = modelReadU32(data, headerOffset + 0x08u);
        const uint32_t vertexBaseOffset = modelReadU32(data, headerOffset + 0x40u);
        PspNativeVertexLayout layout;
        if (!buildPspNativeVertexLayout(flags, layout)) continue;
        for (uint32_t stripIndex = 0u; stripIndex < numStrips; ++stripIndex) {
            const size_t sh = size_t(headerOffset) + 0x48u + size_t(stripIndex) * 0x30u;
            if (sh + 0x30u > data.size()) continue;
            const uint32_t vertexCount = uint32_t(modelReadU16(data, sh + 0x04u)) + 2u;
            const size_t stream = size_t(headerOffset) + size_t(vertexBaseOffset) + size_t(modelReadU32(data, sh));
            if (vertexCount < 3u || stream >= data.size() || vertexCount > (data.size() - stream) / layout.stride) continue;
            for (uint32_t i = 0u; i < vertexCount; ++i) {
                CModelPrelight c;
                if (layout.colorOffset != SIZE_MAX) {
                    const size_t off = stream + size_t(i) * layout.stride + layout.colorOffset;
                    if (layout.colorFormat == 7u) {
                        c.red=data[off];c.green=data[off+1u];
                        c.blue=data[off+2u];c.alpha=data[off+3u];
                        c.encoding=ePrelightEncoding::Rgba8888;
                    } else {
                        const uint16_t packed = modelReadU16(data, off);
                        c.red = expand5To8(packed >> 0u); c.green = expand5To8(packed >> 5u);
                        c.blue = expand5To8(packed >> 10u); c.alpha = (packed & 0x8000u) ? 255u : 0u;
                        c.encoding=ePrelightEncoding::Psp5551;
                    }
                    c.fileOffset = uint32_t(off); c.valid = true;
                }
                pspColors.push_back(c);
            }
        }
    }
    if (pspColors.size() == points.size()) prelights.swap(pspColors);
}

bool CModelFile::setPreviewPrelightColor(size_t vertexIndex, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha, std::string& errorMessage) {
    if (vertexIndex >= prelights.size()) { errorMessage = "The selected vertex color does not exist."; return false; }
    CModelPrelight& c = prelights[vertexIndex];
    if (!c.valid || c.fileOffset == 0xFFFFFFFFu) { errorMessage = "This vertex has no saved color to edit."; return false; }
    const size_t off = c.fileOffset;
    if (c.encoding == ePrelightEncoding::Rgba8888 || c.encoding == ePrelightEncoding::Ps2VifRgba8888) {
        if (!modelRangeFits(off, 4u, data.size())) { errorMessage = "The saved vertex color points outside the model file."; return false; }
        data[off+0u]=red; data[off+1u]=green; data[off+2u]=blue; data[off+3u]=alpha;
    } else if ((c.encoding == ePrelightEncoding::Psp5551 || c.encoding == ePrelightEncoding::Ps2Vif5551)) {
        if (!modelRangeFits(off, 2u, data.size())) { errorMessage = "The saved PSP vertex color points outside the model file."; return false; }
        uint16_t packed = uint16_t((red >> 3u) | ((green >> 3u) << 5u) | ((blue >> 3u) << 10u) | (alpha >= 128u ? 0x8000u : 0u));
        data[off+0u]=uint8_t(packed & 0xFFu); data[off+1u]=uint8_t(packed >> 8u);
    } else { errorMessage = "reVCS cannot edit colors stored in this format."; return false; }
    c.red=red; c.green=green; c.blue=blue; c.alpha=alpha; errorMessage.clear(); return true;
}

void CModelFile::parseContents(eModelKind nativeKind) {
    nativePspBindPoseError.clear();
    nativePointFrames.clear();
    nativePointFramesApplied=false;
    residentMaterialColors.clear();
    materialUVAnimations.clear();
    outputLines.clear();
    fieldRows.clear();
    textureHints.clear();
    desktopRwDff = false;
    lights2dfx.clear();
    if (parseDesktopRwDff()) { collectPreviewPrelights(); return; }
    collectRenderWare2dfxLights();
    detectModelKind();
    if (nativeKind != eModelKind::Unknown) kind = nativeKind;
    collectPreviewPoints();
    textureHints.clear();
    if (data.size() >= 4u && modelReadU32(data, 0u) == 0x006D646Cu) {
        std::set<std::string> names;
        for (const auto& name : materialTextureNames) {
            if (!name.empty() && name.front() != '<' && names.insert(name).second)
                textureHints.push_back(name);
        }
    } else {
        collectTextureNameHints();
    }
    collectPreviewPrelights();
    collectArmatureBones();

    if (previewUsesPspNativeSkinPalette && !bones.empty()) {
        std::map<uint32_t, uint32_t> byHierarchyNodeId;
        for (uint32_t boneIndex = 0; boneIndex < bones.size(); ++boneIndex) {
            const CModelBone& bone = bones[boneIndex];
            if (bone.retailHierarchyOrdinal <= 255u) {
                const auto result = byHierarchyNodeId.emplace(bone.retailHierarchyOrdinal, boneIndex);
                if (!result.second) result.first->second = 0xFFFFFFFFu;
            }
        }

        for (CModelSkinWeights& weights : skinWeights) {
            const uint32_t count = std::min<uint32_t>(weights.influenceCount, CModelSkinWeights::MaxInfluences);
            for (uint32_t influenceIndex = 0; influenceIndex < count; ++influenceIndex) {
                CModelSkinInfluence& influence = weights.influences[influenceIndex];
                const uint32_t paletteNode = influence.rawMatrixIndex;
                auto node = byHierarchyNodeId.find(paletteNode);
                if (node != byHierarchyNodeId.end()) {
                    influence.boneIndex = node->second;
                    continue;
                }
                influence.boneIndex = 0xFFFFFFFFu;
            }
        }
    }

    std::ostringstream ss;
    ss << "MDL size: " << data.size() << " bytes / " << ((data.size() + 2047) / 2048) << " IMG sectors";
    outputLines.push_back({ss.str()});
    outputLines.push_back({std::string("Auto-detected model type: ") + modelKindName()});
    {
        std::ostringstream armatureLine;
        if (kind == eModelKind::PedModel || kind == eModelKind::CutsceneModel) {
            armatureLine << "Armature imported: " << bones.size() << " RslTAnim/RslNode frame-bone entries";
            if (!bones.empty()) {
                uint32_t parented = 0;
                for (const auto& bone : bones) {
                    if (bone.parentIndex != 0xFFFFFFFFu) parented++;
                }
                armatureLine << " (" << parented << " parent links resolved)";
            }
            armatureLine << ".";
            uint32_t rotationBasisCount = 0;
            uint32_t localRotationBasisCount = 0;
            uint32_t canonicalIdCount = 0;
            for (const auto& bone : bones) {
                if (bone.hasWorldRotation) rotationBasisCount++;
                if (bone.hasLocalRotation) localRotationBasisCount++;
                if (bone.boneId != 0xFFFFFFFFu && bone.boneId != 255u) canonicalIdCount++;
            }
            if (rotationBasisCount > 0) {
                armatureLine << " World bind rotation bases=" << rotationBasisCount << ".";
            }
            if (localRotationBasisCount > 0) {
                armatureLine << " Local bind rotation bases=" << localRotationBasisCount << ".";
            }
            armatureLine << " direct/skin-aware anim bone ids resolved=" << canonicalIdCount << "/" << bones.size() << ".";
        } else {
            armatureLine << "Armature import skipped: " << modelKindName() << " does not use the ped/cutscene RslTAnim skeleton path.";
        }
        outputLines.push_back({armatureLine.str()});
    }
    if (!textureHints.empty()) {
        std::ostringstream textureLine;
        textureLine << "Texture name hints embedded in MDL: ";
        for (size_t index = 0; index < textureHints.size() && index < 12; ++index) {
            if (index) textureLine << ", ";
            textureLine << textureHints[index];
        }
        if (textureHints.size() > 12) textureLine << ", ...";
        outputLines.push_back({textureLine.str()});
    } else {
        outputLines.push_back({"Texture name hints embedded in MDL: none found."});
    }
    outputLines.push_back({"Left pane is a named struct tree: model-family data, Clump/Atomic, RslGeometry/RslMaterial, RslTAnim/HAnim, RslNode frames, PS2/PSP stream headers, and pointer diagnostics."});

    if (data.size() >= 0x28) {
        for (size_t offset = 0; offset < 0x40 && offset + 4 <= data.size(); offset += 4) {
            uint32_t value = modelReadU32(data, offset);
            std::string group = offset < 0x20 ? "sChunkHeader" : "Top-level payload";
            std::string note;
            if (offset == 0x00) note = "Expected MDL_IDENT = 0x006D646C / bytes 'l d m 00'.";
            else if (offset == 0x08) note = "Full chunk size; should match the MDL file size.";
            else if (offset == 0x0C) note = "Local relocation table offset.";
            else if (offset == 0x10) note = "Global relocation/pointer table offset.";
            else if (offset == 0x14) note = "Number of relocation entries.";
            else if (offset == 0x1C) note = "Allocated memory budget from chunk header.";
            else if (offset == 0x20) note = "Top-level slot 0. PedData.colModel, direct ElementGroup pointer, Atomic pointer, or family-specific data.";
            else if (offset == 0x24) note = "Top-level slot 1. PedData.elementgroup for peds, or family-specific data.";
            if (modelPointerLooksValid(data, value)) {
                if (!note.empty()) note += " ";
                note += "Valid file offset -> first dword " + modelHex32(modelReadU32(data, value)) + ".";
            }
            addField(fieldRows, group, knownMdlHeaderName(offset), uint32_t(offset), value, note);
        }

        uint32_t slot0 = modelReadU32(data, 0x20);
        uint32_t slot1 = modelReadU32(data, 0x24);
        if (looksLikeClumpAt(data, slot1)) {
            addField(fieldRows, "Resolved model family", "LoadPed candidate", 0x24, slot1, "slot1 points to RslElementGroup / Clump. Treat top-level as PedData { colModel, elementgroup }.");
            addPointerField(data, fieldRows, "PedData @ 0x000020", "collision_model_ptr", 0x20,
                            "PedData.colModel; optional Leeds collision model.");
            addPointerField(data, fieldRows, "PedData @ 0x000020", "element_group_ptr", 0x24,
                            "PedData.elementgroup; owning RslElementGroup / Clump.");
        } else if (looksLikeClumpAt(data, slot0)) {
            addField(fieldRows, "Resolved model family", "LoadElementGroup candidate", 0x20, slot0, "slot0 points directly to RslElementGroup / Clump.");
            addPointerField(data, fieldRows, "ElementGroupModelData @ 0x000020", "element_group_ptr", 0x20,
                            "Top-level RslElementGroup / Clump.");
        } else if (looksLikeAtomicAt(data, slot0)) {
            addField(fieldRows, "Resolved model family", "LoadSimple candidate", 0x20, slot0, "slot0 points to an RslElement / Atomic entry.");
            addPointerField(data, fieldRows, "SimpleModelData @ 0x000020", "atomic_ptr", 0x20,
                            "Top-level RslElement / Atomic.");
        } else {
            addField(fieldRows, "Resolved model family", "unresolved top-level layout", 0x20, slot0, "reVCS could not resolve the first payload slots to a known Clump/Atomic layout yet.");
        }
    }

    uint32_t clumpIndex = 0;
    uint32_t atomicIndex = 0;
    uint32_t node1Index = 0;
    uint32_t node2Index = 0;
    uint32_t node3Index = 0;
    uint32_t genericAaIndex = 0;
    std::set<uint32_t> describedGeometries;
    std::set<uint32_t> describedHierarchies;
    std::set<uint32_t> describedMaterials;

    auto describeMaterialList = [&](uint32_t geometryOffset) {
        if (size_t(geometryOffset) + 0x14u > data.size()) return;
        uint32_t listPointer = modelReadU32(data, geometryOffset + 0x0Cu);
        uint32_t materialCount = modelReadU32(data, geometryOffset + 0x10u);
        if (!modelPointerLooksValid(data, listPointer) || materialCount == 0u || materialCount > 512u ||
            uint64_t(listPointer) + uint64_t(materialCount) * 4ull > data.size()) return;

        std::ostringstream listGroup;
        listGroup << "RslMaterialList @ " << modelHexOffset(listPointer);
        addField(fieldRows, listGroup.str(), "material_count", geometryOffset + 0x10u, materialCount,
                 "Number of material pointers referenced by this RslGeometry.");
        for (uint32_t materialIndex = 0; materialIndex < materialCount; ++materialIndex) {
            uint32_t pointerOffset = listPointer + materialIndex * 4u;
            uint32_t materialPointer = modelReadU32(data, pointerOffset);
            std::ostringstream pointerName;
            pointerName << "material_ptr[" << materialIndex << "]";
            addPointerField(data, fieldRows, listGroup.str(), pointerName.str(), pointerOffset,
                            "RslMaterial pointer table entry");
            if (!modelPointerLooksValid(data, materialPointer) || size_t(materialPointer) + 0x10u > data.size() ||
                !describedMaterials.insert(materialPointer).second) continue;

            std::ostringstream materialGroup;
            materialGroup << "RslMaterial #" << materialIndex << " @ " << modelHexOffset(materialPointer);
            uint32_t textureNamePointer = modelReadU32(data, materialPointer + 0x00u);
            std::string textureName = readModelCStringAt(data, textureNamePointer);
            std::string textureNote = "Texture-name pointer";
            if (!textureName.empty()) textureNote += "; name='" + textureName + "'";
            addPointerField(data, fieldRows, materialGroup.str(), "texture_name_ptr", materialPointer + 0x00u, textureNote);
            addField(fieldRows, materialGroup.str(), "rgba", materialPointer + 0x04u,
                     modelReadU32(data, materialPointer + 0x04u), "Packed material RGBA colour.");
            addField(fieldRows, materialGroup.str(), "surface_or_flags", materialPointer + 0x08u,
                     modelReadU32(data, materialPointer + 0x08u), "Leeds material surface/flag field.");
            addPointerField(data, fieldRows, materialGroup.str(), "specular_or_matfx_ptr", materialPointer + 0x0Cu,
                            "Optional material effect/specular block.");
        }
    };

    auto describeGeometry = [&](uint32_t geometryOffset, uint32_t atomicOffset) {
        if (!modelPointerLooksValid(data, geometryOffset) || size_t(geometryOffset) + 0x20u > data.size() ||
            !describedGeometries.insert(geometryOffset).second) return;

        std::ostringstream geometryGroup;
        geometryGroup << "RslGeometry @ " << modelHexOffset(geometryOffset);
        addField(fieldRows, geometryGroup.str(), "owner_atomic", atomicOffset + 0x14u, geometryOffset,
                 "Referenced by Atomic @ " + modelHexOffset(atomicOffset) + ".");
        addField(fieldRows, geometryGroup.str(), "geometry_field_00", geometryOffset + 0x00u,
                 modelReadU32(data, geometryOffset + 0x00u), "Geometry wrapper/runtime field.");
        addField(fieldRows, geometryGroup.str(), "geometry_field_04", geometryOffset + 0x04u,
                 modelReadU32(data, geometryOffset + 0x04u), "Geometry wrapper/runtime field.");
        addField(fieldRows, geometryGroup.str(), "geometry_field_08", geometryOffset + 0x08u,
                 modelReadU32(data, geometryOffset + 0x08u), "Geometry wrapper/runtime field.");
        addPointerField(data, fieldRows, geometryGroup.str(), "material_list_ptr", geometryOffset + 0x0Cu,
                        "Pointer to RslMaterial pointer array.");
        addField(fieldRows, geometryGroup.str(), "material_count", geometryOffset + 0x10u,
                 modelReadU32(data, geometryOffset + 0x10u), "Number of RslMaterial entries.");
        describeMaterialList(geometryOffset);

        uint32_t headerOffset = 0u;
        if (pspNativeGeometryHeaderLooksValid(data, geometryOffset, headerOffset)) {
            std::ostringstream headerGroup;
            headerGroup << "sPspGeometry @ " << modelHexOffset(headerOffset);
            uint32_t size = modelReadU32(data, headerOffset + 0x00u);
            uint32_t flags = modelReadU32(data, headerOffset + 0x04u);
            uint32_t numStrips = modelReadU32(data, headerOffset + 0x08u);
            uint32_t numVertices = modelReadU32(data, headerOffset + 0x2Cu);
            uint32_t vertexBufferOffset = modelReadU32(data, headerOffset + 0x40u);
            PspNativeVertexLayout layout;
            buildPspNativeVertexLayout(flags, layout);

            addField(fieldRows, headerGroup.str(), "size", headerOffset + 0x00u, size,
                     "Total PSP geometry header + strip descriptors + vertex data size.");
            std::ostringstream layoutNote;
            layoutNote << "PSP VTYPE; stride=" << layout.stride
                       << " weights=" << (layout.weightOffset == SIZE_MAX ? -1 : int(layout.weightOffset))
                       << " uv=" << (layout.uvOffset == SIZE_MAX ? -1 : int(layout.uvOffset))
                       << " colour=" << (layout.colorOffset == SIZE_MAX ? -1 : int(layout.colorOffset))
                       << " normal=" << (layout.normalOffset == SIZE_MAX ? -1 : int(layout.normalOffset))
                       << " position=" << int(layout.positionOffset)
                       << " weightCount=" << layout.numberOfWeights;
            addField(fieldRows, headerGroup.str(), "vertex_type_flags", headerOffset + 0x04u, flags, layoutNote.str());
            addField(fieldRows, headerGroup.str(), "num_strips", headerOffset + 0x08u, numStrips,
                     "Number of sPspGeometryMesh strip descriptors.");
            addField(fieldRows, headerGroup.str(), "unknown_0C", headerOffset + 0x0Cu,
                     modelReadU32(data, headerOffset + 0x0Cu), "PSP geometry header field.");
            addFloatField(data, fieldRows, headerGroup.str(), "bound.x", headerOffset + 0x10u);
            addFloatField(data, fieldRows, headerGroup.str(), "bound.y", headerOffset + 0x14u);
            addFloatField(data, fieldRows, headerGroup.str(), "bound.z", headerOffset + 0x18u);
            addFloatField(data, fieldRows, headerGroup.str(), "bound.radius", headerOffset + 0x1Cu);
            addFloatField(data, fieldRows, headerGroup.str(), "scale.x", headerOffset + 0x20u);
            addFloatField(data, fieldRows, headerGroup.str(), "scale.y", headerOffset + 0x24u);
            addFloatField(data, fieldRows, headerGroup.str(), "scale.z", headerOffset + 0x28u);
            addField(fieldRows, headerGroup.str(), "num_vertices", headerOffset + 0x2Cu, numVertices,
                     "Total vertices across all strips.");
            addFloatField(data, fieldRows, headerGroup.str(), "translation.x", headerOffset + 0x30u);
            addFloatField(data, fieldRows, headerGroup.str(), "translation.y", headerOffset + 0x34u);
            addFloatField(data, fieldRows, headerGroup.str(), "translation.z", headerOffset + 0x38u);
            addField(fieldRows, headerGroup.str(), "unknown_3C", headerOffset + 0x3Cu,
                     modelReadU32(data, headerOffset + 0x3Cu), "PSP geometry header field.");
            addField(fieldRows, headerGroup.str(), "vertex_buffer_offset", headerOffset + 0x40u,
                     vertexBufferOffset, "Relative to sPspGeometry; absolute=" + modelHexOffset(headerOffset + vertexBufferOffset) + ".");
            addFloatField(data, fieldRows, headerGroup.str(), "unknown_44", headerOffset + 0x44u);

            for (uint32_t stripIndex = 0; stripIndex < numStrips; ++stripIndex) {
                uint32_t stripOffset = headerOffset + 0x48u + stripIndex * 0x30u;
                if (size_t(stripOffset) + 0x30u > data.size()) break;
                std::ostringstream stripGroup;
                stripGroup << "sPspGeometryMesh #" << stripIndex << " @ " << modelHexOffset(stripOffset);
                uint32_t relativeOffset = modelReadU32(data, stripOffset + 0x00u);
                uint16_t triangleCount = modelReadU16(data, stripOffset + 0x04u);
                addField(fieldRows, stripGroup.str(), "vertex_stream_offset", stripOffset + 0x00u, relativeOffset,
                         "Relative to vertex buffer; absolute=" + modelHexOffset(headerOffset + vertexBufferOffset + relativeOffset) + ".");
                addU16Field(data, fieldRows, stripGroup.str(), "triangle_count", stripOffset + 0x04u,
                            "Triangle strip stores triangle_count + 2 vertices.");
                addU16Field(data, fieldRows, stripGroup.str(), "material_id", stripOffset + 0x06u,
                            "Index into RslMaterialList.");
                addFloatField(data, fieldRows, stripGroup.str(), "unknown_08", stripOffset + 0x08u);
                addFloatField(data, fieldRows, stripGroup.str(), "uv_scale.u", stripOffset + 0x0Cu);
                addFloatField(data, fieldRows, stripGroup.str(), "uv_scale.v", stripOffset + 0x10u);
                addFloatField(data, fieldRows, stripGroup.str(), "bounds_or_unknown_14", stripOffset + 0x14u);
                addFloatField(data, fieldRows, stripGroup.str(), "bounds_or_unknown_18", stripOffset + 0x18u);
                addFloatField(data, fieldRows, stripGroup.str(), "bounds_or_unknown_1C", stripOffset + 0x1Cu);
                addFloatField(data, fieldRows, stripGroup.str(), "bounds_or_unknown_20", stripOffset + 0x20u);
                addFloatField(data, fieldRows, stripGroup.str(), "unknown_24", stripOffset + 0x24u);
                std::ostringstream boneMapNote;
                boneMapNote << "PSP skin palette indices: [";
                for (uint32_t i = 0; i < 8u; ++i) {
                    if (i) boneMapNote << ", ";
                    boneMapNote << unsigned(data[stripOffset + 0x28u + i]);
                }
                boneMapNote << "]";
                addField(fieldRows, stripGroup.str(), "bone_map[0..3]", stripOffset + 0x28u,
                         modelReadU32(data, stripOffset + 0x28u), boneMapNote.str());
                addField(fieldRows, stripGroup.str(), "bone_map[4..7]", stripOffset + 0x2Cu,
                         modelReadU32(data, stripOffset + 0x2Cu), "Second half of the eight-entry strip bone palette.");
            }
        } else {
            uint32_t globalOffset = geometryOffset + 0x20u;
            if (size_t(globalOffset) + 0x40u <= data.size()) {
                uint32_t packedSizeAndMaterials = modelReadU32(data, globalOffset + 0x10u);
                uint32_t materialCount = (packedSizeAndMaterials >> 20u) & 0xFFFu;
                uint16_t firstStripOffset = modelReadU16(data, globalOffset + 0x1Au);
                if (materialCount > 0u && materialCount <= 512u && firstStripOffset != 0u) {
                    std::ostringstream ps2Group;
                    ps2Group << "sPs2GeometryGlobal @ " << modelHexOffset(globalOffset);
                    addFloatField(data, fieldRows, ps2Group.str(), "bound.x", globalOffset + 0x00u);
                    addFloatField(data, fieldRows, ps2Group.str(), "bound.y", globalOffset + 0x04u);
                    addFloatField(data, fieldRows, ps2Group.str(), "bound.z", globalOffset + 0x08u);
                    addFloatField(data, fieldRows, ps2Group.str(), "bound.radius", globalOffset + 0x0Cu);
                    addField(fieldRows, ps2Group.str(), "packed_size_material_count", globalOffset + 0x10u,
                             packedSizeAndMaterials, "size=" + std::to_string(packedSizeAndMaterials & 0x000FFFFFu) +
                             "; materialCount=" + std::to_string(materialCount) + ".");
                    addField(fieldRows, ps2Group.str(), "vertex_section_flags", globalOffset + 0x14u,
                             modelReadU32(data, globalOffset + 0x14u), "PS2 DMA/VIF vertex-section flags.");
                    addU16Field(data, fieldRows, ps2Group.str(), "total_vertex_count", globalOffset + 0x18u);
                    addU16Field(data, fieldRows, ps2Group.str(), "first_tristrip_offset", globalOffset + 0x1Au,
                                "Relative offset to first PS2 triangle-strip part.");
                    addFloatField(data, fieldRows, ps2Group.str(), "scale.x", globalOffset + 0x28u);
                    addFloatField(data, fieldRows, ps2Group.str(), "scale.y", globalOffset + 0x2Cu);
                    addFloatField(data, fieldRows, ps2Group.str(), "scale.z", globalOffset + 0x30u);
                    addFloatField(data, fieldRows, ps2Group.str(), "translation.x", globalOffset + 0x34u);
                    addFloatField(data, fieldRows, ps2Group.str(), "translation.y", globalOffset + 0x38u);
                    addFloatField(data, fieldRows, ps2Group.str(), "translation.z", globalOffset + 0x3Cu);
                }
            }
        }
    };

    auto describeRslTAnim = [&](uint32_t hierarchyOffset, uint32_t atomicOffset) {
        if (!modelPointerLooksValid(data, hierarchyOffset) || size_t(hierarchyOffset) + 0x38u > data.size() ||
            modelReadU32(data, hierarchyOffset + 0x00u) != 0x00003000u ||
            !describedHierarchies.insert(hierarchyOffset).second) return;
        uint32_t count = modelReadU32(data, hierarchyOffset + 0x04u);
        if (count == 0u || count > 512u) return;

        std::ostringstream group;
        group << "RslTAnim / HAnim hierarchy @ " << modelHexOffset(hierarchyOffset);
        addField(fieldRows, group.str(), "hierarchy_tag", hierarchyOffset + 0x00u,
                 modelReadU32(data, hierarchyOffset + 0x00u), "Expected RslTAnim tag 0x00003000.");
        addField(fieldRows, group.str(), "node_count", hierarchyOffset + 0x04u, count,
                 "Number of packed RslTAnim hierarchy entries.");
        for (uint32_t relative = 0x08u; relative < 0x30u; relative += 4u) {
            std::ostringstream name;
            name << "hierarchy_field_" << std::uppercase << std::hex << relative;
            addField(fieldRows, group.str(), name.str(), hierarchyOffset + relative,
                     modelReadU32(data, hierarchyOffset + relative), "RslTAnim runtime/header field.");
        }
        uint32_t entriesPointer = modelReadU32(data, hierarchyOffset + 0x30u);
        uint32_t anchorPointer = modelReadU32(data, hierarchyOffset + 0x34u);
        if (!modelPointerLooksValid(data, entriesPointer) ||
            uint64_t(entriesPointer) + uint64_t(count) * 8ull > data.size()) {
            uint32_t alternateEntries = modelReadU32(data, hierarchyOffset + 0x20u);
            uint32_t alternateAnchor = modelReadU32(data, hierarchyOffset + 0x24u);
            if (modelPointerLooksValid(data, alternateEntries) &&
                uint64_t(alternateEntries) + uint64_t(count) * 8ull <= data.size()) {
                entriesPointer = alternateEntries;
                anchorPointer = alternateAnchor;
            }
        }
        addPointerField(data, fieldRows, group.str(), "entries_ptr", hierarchyOffset + 0x30u,
                        "Packed hierarchy entry table (some variants store this at +0x20).");
        addPointerField(data, fieldRows, group.str(), "anchor_frame_ptr", hierarchyOffset + 0x34u,
                        "Root/anchor frame used for hierarchy traversal; owner Atomic=" + modelHexOffset(atomicOffset) + ".");
        if (!modelPointerLooksValid(data, entriesPointer) ||
            uint64_t(entriesPointer) + uint64_t(count) * 8ull > data.size()) return;

        for (uint32_t entryIndex = 0; entryIndex < count; ++entryIndex) {
            uint32_t entryOffset = entriesPointer + entryIndex * 8u;
            uint32_t packed = modelReadU32(data, entryOffset + 0x00u);
            uint32_t boneId = packed & 0xFFu;
            uint32_t nodeIndex = (packed >> 8u) & 0xFFu;
            uint32_t boneType = (packed >> 16u) & 0xFFu;
            uint32_t flags = (packed >> 24u) & 0xFFu;
            std::ostringstream entryName;
            entryName << "entry[" << entryIndex << "].packed";
            std::ostringstream note;
            note << "boneId=" << boneId << "; nodeIndex=" << nodeIndex
                 << "; boneType=" << boneType << "; flags=0x"
                 << std::uppercase << std::hex << flags;
            if (nodeIndex < bones.size()) note << "; decoded frame='" << bones[nodeIndex].name << "'";
            addField(fieldRows, group.str(), entryName.str(), entryOffset, packed, note.str());
            std::ostringstream zeroName;
            zeroName << "entry[" << entryIndex << "].reserved";
            addField(fieldRows, group.str(), zeroName.str(), entryOffset + 0x04u,
                     modelReadU32(data, entryOffset + 0x04u), "Normally zero/reserved.");
        }
    };

    for (size_t offset = 0; offset + 4 <= data.size(); offset += 4) {
        uint32_t value = modelReadU32(data, offset);
        std::string kindName = classifySectionId(value);
        if (kindName.empty()) continue;

        if (kindName == "Clump") {
            std::ostringstream group; group << "Clump #" << clumpIndex++ << " @ " << modelHexOffset(offset);
            addField(fieldRows, group.str(), "section_id", uint32_t(offset + 0x00), value, sectionValueBytes(value) + " / RslElementGroup Clump");
            addPointerField(data, fieldRows, group.str(), "root_frame_ptr", uint32_t(offset + 0x04), "Expected to point to root/scene_root RslNode1 for normal MDLs");
            addPointerField(data, fieldRows, group.str(), "clump_atomic_cycle_next", uint32_t(offset + 0x08), "Cycle link to first atomic");
            addPointerField(data, fieldRows, group.str(), "clump_atomic_cycle_prev", uint32_t(offset + 0x0C), "Cycle link to last/previous atomic");
            addField(fieldRows, group.str(), "object.type/subType/flags/privateFlags", uint32_t(offset + 0x00), value, "RslElementGroup is the Leeds/RSL Clump container.");
        } else if (kindName == "Atomic") {
            std::ostringstream group; group << "Atomic #" << atomicIndex++ << " @ " << modelHexOffset(offset);
            addField(fieldRows, group.str(), "section_id", uint32_t(offset + 0x00), value, sectionValueBytes(value) + " / RslElement Atomic");
            addPointerField(data, fieldRows, group.str(), "parent_frame_ptr", uint32_t(offset + 0x04), "Atomic parent frame");
            addPointerField(data, fieldRows, group.str(), "frame_atomic_cycle_next", uint32_t(offset + 0x08), "Frame atomic cycle next");
            addPointerField(data, fieldRows, group.str(), "frame_atomic_cycle_prev", uint32_t(offset + 0x0C), "Frame atomic cycle prev");
            addField(fieldRows, group.str(), "filler_or_flags", uint32_t(offset + 0x10), modelReadU32(data, offset + 0x10), "Often AAAAAAAA or runtime filler");
            addPointerField(data, fieldRows, group.str(), "geometry_ptr", uint32_t(offset + 0x14), "Pointer to Leeds geometry wrapper/header");
            addPointerField(data, fieldRows, group.str(), "clump_ptr", uint32_t(offset + 0x18), "Back pointer to clump");

            const bool directPs2SimpleAtomic =
                data.size() >= 0x24u &&
                modelReadU32(data, 0x20u) == uint32_t(offset) &&
                modelReadU32(data, offset + 0x18u) == 0u &&
                modelReadU32(data, offset + 0x2Cu) == 0u;
            if (directPs2SimpleAtomic) {
                addField(fieldRows, group.str(), "runtime_hash_a", uint32_t(offset + 0x1C),
                         modelReadU32(data, offset + 0x1C),
                         "PS2 SimpleModel runtime identity hash A; scalar value, not a relocatable pointer.");
                addField(fieldRows, group.str(), "runtime_hash_b", uint32_t(offset + 0x20),
                         modelReadU32(data, offset + 0x20),
                         "PS2 SimpleModel runtime identity hash B; scalar value, not a relocatable pointer.");
            } else {
                addPointerField(data, fieldRows, group.str(), "clump_atomic_cycle_next", uint32_t(offset + 0x1C), "Clump atomic cycle next");
                addPointerField(data, fieldRows, group.str(), "clump_atomic_cycle_prev", uint32_t(offset + 0x20), "Clump atomic cycle prev");
            }
            addField(fieldRows, group.str(), "render_callback_or_pipeline", uint32_t(offset + 0x24), modelReadU32(data, offset + 0x24), "Render callback/pipeline id field");
            addU16Field(data, fieldRows, group.str(), "model_info_id", uint32_t(offset + 0x28),
                        "Signed model-info/IDE id field; 0xFFFF commonly means unassigned.");
            addU16Field(data, fieldRows, group.str(), "visibility_id_flags", uint32_t(offset + 0x2A),
                        "Atomic visibility id/flag halfword.");
            addPointerField(data, fieldRows, group.str(), "hierarchy_ptr", uint32_t(offset + 0x2C),
                            "Pointer to RslTAnim/HAnim hierarchy header when skinned.");
            addField(fieldRows, group.str(), "unknown_0x30", uint32_t(offset + 0x30), modelReadU32(data, offset + 0x30), "Atomic trailing field");
            describeGeometry(modelReadU32(data, offset + 0x14u), uint32_t(offset));
            describeRslTAnim(modelReadU32(data, offset + 0x2Cu), uint32_t(offset));
        } else if (kindName == "RslNode1" || kindName == "RslNode2" || kindName == "RslNode3") {
            uint32_t index = 0;
            if (kindName == "RslNode1") index = node1Index++;
            else if (kindName == "RslNode2") index = node2Index++;
            else index = node3Index++;
            std::ostringstream group; group << kindName << " #" << index << " @ " << modelHexOffset(offset);
            addField(fieldRows, group.str(), "section_id", uint32_t(offset + 0x00), value, sectionValueBytes(value) + " / " + mdlSectionMeaning(value));
            addPointerField(data, fieldRows, group.str(), "parent_or_root_ptr", uint32_t(offset + 0x04), "Frame parent/root pointer candidate.");
            addPointerField(data, fieldRows, group.str(), "object_or_frame_cycle_next", uint32_t(offset + 0x08), "RslLinkList/objectList or child/cycle link candidate.");
            addPointerField(data, fieldRows, group.str(), "object_or_frame_cycle_prev", uint32_t(offset + 0x0C), "RslLinkList/objectList or sibling/cycle link candidate.");
            addMatrixFields(data, fieldRows, group.str(), uint32_t(offset + 0x10), "modelling");
            addMatrixFields(data, fieldRows, group.str(), uint32_t(offset + 0x50), "ltm_or_global");
            if (offset + 0xA0 <= data.size()) {
                addPointerField(data, fieldRows, group.str(), "child_ptr", uint32_t(offset + 0x90), "RslNode.child candidate after modelling/ltm matrices");
                addPointerField(data, fieldRows, group.str(), "next_ptr", uint32_t(offset + 0x94), "RslNode.next sibling candidate");
                addPointerField(data, fieldRows, group.str(), "root_ptr", uint32_t(offset + 0x98), "RslNode.root candidate");
                addField(fieldRows, group.str(), "nodeId", uint32_t(offset + 0x9C), modelReadU32(data, offset + 0x9C), "RwHAnim/RslTAnim node id or variant field");
                if (offset + 0xACu <= data.size()) {
                    addField(fieldRows, group.str(), "hierarchy_or_extension_0xA0", uint32_t(offset + 0xA0),
                             modelReadU32(data, offset + 0xA0), "RslNode/HAnim extension field.");
                    uint32_t ps2NamePointer = modelReadU32(data, offset + 0xA4u);
                    std::string ps2Name = readModelCStringAt(data, ps2NamePointer);
                    addPointerField(data, fieldRows, group.str(), "ps2_name_ptr", uint32_t(offset + 0xA4),
                                    ps2Name.empty() ? "PS2 frame-name pointer candidate." : "PS2 frame name='" + ps2Name + "'.");
                    uint32_t pspNamePointer = modelReadU32(data, offset + 0xA8u);
                    std::string pspName = readModelCStringAt(data, pspNamePointer);
                    addPointerField(data, fieldRows, group.str(), "psp_name_ptr", uint32_t(offset + 0xA8),
                                    pspName.empty() ? "PSP frame-name pointer candidate." : "PSP frame name='" + pspName + "'.");
                }
            }
        } else {
            genericAaIndex++;
        }
    }

    outputLines.push_back({""});
    std::ostringstream scanLine;
    scanLine << "Struct scan found clumps=" << clumpIndex
             << ", atomics=" << atomicIndex
             << ", RslNode1=" << node1Index
             << ", RslNode2=" << node2Index
             << ", RslNode3=" << node3Index
             << ". Hidden non-struct AA/padding words=" << genericAaIndex << ".";
    outputLines.push_back({scanLine.str()});

    uint32_t pointerCount = 0;
    for (size_t offset = 0; offset + 4 <= data.size(); offset += 4) {
        uint32_t value = modelReadU32(data, offset);
        if (modelPointerLooksValid(data, value)) {
            std::ostringstream group; group << "Pointer Table Candidates";
            std::ostringstream name; name << "ptr_at_" << modelHexOffset(offset);
            std::string note = "points to " + modelHexOffset(value) + ", first dword " + modelHex32(modelReadU32(data, value));
            addField(fieldRows, group.str(), name.str(), uint32_t(offset), value, note);
            pointerCount++;
            if (pointerCount >= 256) break;
        }
    }

    std::ostringstream pointLine;
    pointLine << "Geometry: " << points.size() << " vertices, " << triangles.size() << " triangles";
    outputLines.insert(outputLines.begin() + std::min<size_t>(2, outputLines.size()), {pointLine.str()});
    if (!lights2dfx.empty()) {
        outputLines.insert(outputLines.begin() + std::min<size_t>(3, outputLines.size()),
                           {"RenderWare 2DFX lights: " + std::to_string(lights2dfx.size()) + "."});
    }
}

const std::vector<CModelLine>& CModelFile::lines() const { return outputLines; }
const std::vector<CModelPoint>& CModelFile::previewPoints() const { return points; }

bool CModelFile::isEmptyDraft() const { return emptyDraft; }

bool CModelFile::splitPreviewTextureChart(float u, float v, float width, float height, const std::string& name) {
    if (materialTextureNames.size() != 1 || name.empty() || !(width > 0 && height > 0)) return false;
    auto colors = previewMaterialColors();
    if (colors.size() != 1 || triangles.empty()) return false;
    std::vector<bool> inside(texcoords.size());
    for (size_t index = 0; index < texcoords.size(); ++index) {
        const auto& uv = texcoords[index];
        inside[index] = uv.u >= u && uv.u <= u + width && uv.v >= v && uv.v <= v + height;
    }
    size_t selected = 0;
    for (const auto& triangle : triangles) {
        if (triangle.materialIndex != 0 || triangle.a >= inside.size() || triangle.b >= inside.size() ||
            triangle.c >= inside.size() || inside[triangle.a] != inside[triangle.b] ||
            inside[triangle.a] != inside[triangle.c]) return false;
        if (inside[triangle.a]) ++selected;
    }
    if (!selected || selected == triangles.size()) return false;
    for (auto& triangle : triangles)
        if (inside[triangle.a]) triangle.materialIndex = 1;
    for (size_t index = 0; index < texcoords.size(); ++index) {
        if (!inside[index]) continue;
        texcoords[index].u = (texcoords[index].u - u) / width;
        texcoords[index].v = (texcoords[index].v - v) / height;
    }
    colors.push_back(colors.front());
    residentMaterialColors = std::move(colors);
    materialTextureNames.push_back(name);
    return true;
}

const std::vector<CModelTriangle>& CModelFile::previewTriangles() const { return triangles; }
const std::vector<CModelTexcoord>& CModelFile::previewTexcoords() const { return texcoords; }
const std::vector<CModelPrelight>& CModelFile::previewPrelights() const { return prelights; }
const std::vector<CModelSkinWeights>& CModelFile::previewSkinWeights() const { return skinWeights; }
const std::vector<CModelBone>& CModelFile::armatureBones() const { return bones; }
const std::vector<CModelLight2dfx>& CModelFile::preview2dfxLights() const { return lights2dfx; }
const std::vector<std::string>& CModelFile::previewMaterialTextureNames() const { return materialTextureNames; }
const std::vector<CUVMaterialAnimation>& CModelFile::previewMaterialUVAnimations() const { return materialUVAnimations; }
const std::vector<RslUV::Material>& CModelFile::previewRslUVAnimations() const {
    return rslMaterialUVAnimations;
}
bool CModelFile::bindRslUVAnimation(size_t materialIndex,size_t channel,
                                          const RslUV::Track& animation,std::string& error) {
    if(channel>1u||materialIndex>=materialTextureNames.size()) {
        error="The selected material or texture animation setting does not exist.";
        return false;
    }
    if(!animation.valid()) {
        error="The texture animation has invalid frames, times or duration.";
        return false;
    }
    if(desktopRwDff) {
        error="This is a DFF model. RSL texture animations can only be added to Leeds MDL models.";
        return false;
    }
    rslMaterialUVAnimations.resize(materialTextureNames.size());
    rslMaterialUVAnimations[materialIndex].channels[channel]=animation;
    error.clear();
    return true;
}

const std::vector<std::string>& CModelFile::textureNameHints() const { return textureHints; }
const std::wstring& CModelFile::sourcePath() const { return path; }
size_t CModelFile::fileSize() const { return data.size(); }
const std::vector<uint8_t>& CModelFile::rawBytes() const { return data; }
bool CModelFile::isDesktopRwDff() const { return desktopRwDff; }
bool CModelFile::isGtaSaDff() const {
    return desktopRwDff && RwGame(RwStamp(data)) == eRwGame::SanAndreas;
}
bool CModelFile::saveToFile(const std::wstring& outputPath, std::string& errorMessage) const {
    if (outputPath.empty()) { errorMessage = "Output path is empty."; return false; }
    if (emptyDraft || data.empty()) { errorMessage = "The new MDL is still empty. Right-click and import valid MDL data before exporting."; return false; }
    return VcsWriteFilesTransaction({{std::filesystem::path(outputPath), &data}}, errorMessage);
}
const std::vector<CModelField>& CModelFile::fields() const { return fieldRows; }
eModelKind CModelFile::modelKind() const { return kind; }
std::string CModelFile::modelKindName() const {
    switch (kind) {
    case eModelKind::SimpleModel: return "SimpleModel";
    case eModelKind::PedModel: return "PedModel";
    case eModelKind::CutsceneModel: return "CutsceneModel";
    case eModelKind::VehicleModel: return "VehicleModel";
    case eModelKind::WorldModel: return "WorldModel";
    default: return "Unknown";
    }
}

const std::vector<uint32_t>& CModelFile::previewFrameIndices() const { return pointFrameIndices; }

bool CModelFile::skinWeightsUseBoneIndices() const {
    return previewUsesPspNativeSkinPalette || desktopRwDff;
}

static std::vector<uint32_t> PreviewMaterialOffsets(const std::vector<uint8_t>& data,
    const std::vector<std::string>& materialTextureNames, bool vehicleComponents = false) {
    std::vector<std::string> pspNames;
    std::vector<uint32_t> pspOffsets;
    const auto vehicleAtomics = vehicleComponents ? nativeVehicleAtomics(data) : std::set<uint32_t>{};
    for (size_t atomic = 0; atomic + 0x38u <= data.size(); atomic += 4u) {
        if (vehicleComponents && !vehicleAtomics.empty() && !vehicleAtomics.count(uint32_t(atomic))) continue;
        if (!modelIsNativeAtomicTag(modelReadU32(data, atomic)) &&
            !(vehicleComponents && vehicleAtomics.count(uint32_t(atomic)))) continue;
        const uint32_t geometry = modelReadU32(data, atomic + 0x14u);
        uint32_t header = 0;
        if (!modelPointerLooksValid(data, geometry) ||
            !pspNativeGeometryHeaderLooksValid(data, geometry, header)) continue;
        const uint32_t frame = modelReadU32(data, atomic + 4u);
        if (vehicleComponents && vehicleFrameIsAlternatePreviewGeometry(readLeedsFrameName(data, frame)))
            continue;
        const uint32_t table = modelReadU32(data, size_t(geometry) + 0x0Cu);
        const uint32_t count = modelReadU32(data, size_t(geometry) + 0x10u);
        if (!count || count > 512u || !modelPointerLooksValid(data, table) ||
            uint64_t(table) + uint64_t(count) * 4u > data.size()) continue;
        for (uint32_t index = 0; index < count; ++index) {
            const uint32_t material = modelReadU32(data, size_t(table) + size_t(index) * 4u);
            const bool valid = modelPointerLooksValid(data, material) && uint64_t(material) + 16u <= data.size();
            pspNames.push_back(valid ? modelLowerAscii(readModelCStringAt(data, modelReadU32(data, material))) : std::string());
            pspOffsets.push_back(valid ? material : UINT32_MAX);
        }
    }
    if (!pspNames.empty() && pspNames == materialTextureNames) return pspOffsets;
    std::vector<std::string> names;
    std::vector<uint32_t> colors;
    const auto layouts=collectLeedsGeometryLayouts(data);
    for(const auto& layout:layouts) {
        if(vehicleFrameIsAlternatePreviewGeometry(layout.frameName)) continue;
        const uint32_t table=modelReadU32(data,size_t(layout.geometryOffset)+0x0C);
        for(size_t index=0;index<layout.materialTextureNames.size();++index) {
            const uint32_t material=modelReadU32(data,size_t(table)+index*4);
            names.push_back(layout.materialTextureNames[index]);
            colors.push_back(modelPointerLooksValid(data,material)?material:UINT32_MAX);
        }
    }
    if(names==materialTextureNames) return colors;
    CGeometryLayout single;
    if(findLeedsGeometryLayout(data,single)&&single.materialTextureNames==materialTextureNames) {
        colors.clear();const uint32_t table=modelReadU32(data,size_t(single.geometryOffset)+0x0C);
        for(size_t index=0;index<single.materialTextureNames.size();++index) {
            const uint32_t material=modelReadU32(data,size_t(table)+index*4);
            colors.push_back(modelPointerLooksValid(data,material)?material:UINT32_MAX);
        }
        return colors;
    }
    std::vector<uint32_t> matched(materialTextureNames.size(),UINT32_MAX);
    size_t cursor=0;
    for(size_t target=0;target<materialTextureNames.size();++target) {
        for(size_t source=cursor;source<names.size();++source) {
            if(names[source]!=materialTextureNames[target]) continue;
            matched[target]=colors[source];cursor=source+1;break;
        }
    }
    return matched;
}

std::vector<uint32_t> CModelFile::previewMaterialColors() const {
    if(!residentMaterialColors.empty())return residentMaterialColors;
    auto offsets=PreviewMaterialOffsets(data,materialTextureNames,kind==eModelKind::VehicleModel);
    for(auto& offset:offsets)offset=offset==UINT32_MAX?0xFFFFFFFFu:modelReadU32(data,size_t(offset)+4);
    return offsets;
}
void CModelFile::parse(eModelKind nativeKind) {
    materialEffects.clear();
    materialEnvironmentNames.clear();
    rslMaterialUVAnimations.clear();
    parseContents(nativeKind);
    if(materialTextureNames.empty())return;
    const auto offsets=PreviewMaterialOffsets(data,materialTextureNames,kind==eModelKind::VehicleModel);
    materialEffects.reserve(offsets.size());
    materialEnvironmentNames.reserve(offsets.size());
    for(uint32_t material:offsets) {
        const auto environment=ReadNativeMaterialEnvironment(data,material);
        materialEffects.push_back(environment.intensity);
        materialEnvironmentNames.push_back(environment.texture);
    }
}
const std::vector<float>& CModelFile::previewMaterialEffects() const {
    return materialEffects;
}
const std::vector<std::string>& CModelFile::previewMaterialEnvironmentNames() const {
    return materialEnvironmentNames;
}
std::vector<int8_t> CModelFile::vehicleMaterialPaintSlots(bool vcs) const {
    if(kind!=eModelKind::VehicleModel)return {};
    const uint32_t clump=modelReadU32(data,0x20);
    const bool native=data.size()>=(0x108u)&&modelReadU32(data,0)==0x006D646Cu&&
        modelPointerLooksValid(data,clump)&&classifySectionId(modelReadU32(data,clump))=="Clump";

    std::map<uint32_t,int8_t> slots;
    for(unsigned slot=0;native&&slot<2;++slot) {
        const size_t first=slot?(0xA4u):0x2Cu;
        const size_t count=slot?25u:(30u);
        for(size_t i=0;i<count;++i) {
            const uint32_t material=modelReadU32(data,uint32_t(first+i*4));
            if(material&&uint64_t(material)+16<=data.size())slots[material]=int8_t(slot);
        }
    }
    const auto offsets=PreviewMaterialOffsets(data,materialTextureNames,true);
    std::vector<int8_t> result(offsets.size(),-1);
    for(size_t i=0;i<offsets.size();++i) {
        const auto found=slots.find(offsets[i]);if(found!=slots.end())result[i]=found->second;
    }
    auto colors=residentMaterialColors;
    if(colors.empty())for(auto offset:offsets)
        colors.push_back(offset==UINT32_MAX?0xffffffffu:modelReadU32(data,size_t(offset)+4));
    LeedsVehiclePaint::complete(result,materialTextureNames,colors,previewTriangles());
    return result;
}

std::array<float,16> CModelFile::vehiclePreviewRootMatrix() const {
    return vehiclePreviewRootMatrix(false);
}

std::array<float,16> CModelFile::vehiclePreviewRootMatrix(bool authoritativeNativeBoat) const {
    std::array<float,16> result{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    if((kind!=eModelKind::VehicleModel&&
        !(authoritativeNativeBoat&&kind==eModelKind::SimpleModel))||data.size()<0x24u)return result;
    const auto rootMatrix=[&](uint32_t frame) {
        std::set<uint32_t> seen;
        while(frame&&seen.size()<128&&seen.insert(frame).second) {
            if(uint64_t(frame)+0x50u>data.size())return false;
            const auto type=classifySectionId(modelReadU32(data,frame));
            if(type!="RslNode1"&&type!="RslNode2"&&type!="RslNode3")return false;
            const uint32_t parent=modelReadU32(data,size_t(frame)+4u);
            if(!parent) {
                const auto matrix=readModelMatrix(data,size_t(frame)+0x10u);
                if(!matrix.valid)return false;
                for(size_t i=0;i<16;++i)result[i]=matrix.m[i];
                result[3]=result[7]=result[11]=0;result[15]=1;return true;
            }
            frame=parent;
        }
        return false;
    };
    // # Detached component atomics do not define the vehicle's root frame.
    const uint32_t clump=modelReadU32(data,0x20u);
    if(uint64_t(clump)+8u<=data.size()&&classifySectionId(modelReadU32(data,clump))=="Clump"&&
        rootMatrix(modelReadU32(data,size_t(clump)+4u)))return result;
    for(const auto& layout:collectLeedsGeometryLayouts(data))if(rootMatrix(layout.frameOffset))return result;
    return result;
}

bool CModelFile::vehicleComponentFrame(uint32_t componentId,
    std::array<float,16>& localMatrix, std::string& name,
    std::array<float,16>* previewParent, std::vector<uint8_t>* pointMask, bool vcs) const {
    if (kind != eModelKind::VehicleModel || data.size() < 0x24u) return false;
    const uint32_t clump = modelReadU32(data, 0x20u);
    if (!clump || uint64_t(clump) + 8u > data.size() ||
        classifySectionId(modelReadU32(data, clump)) != "Clump") return false;
    const uint32_t rootFrame = modelReadU32(data, size_t(clump) + 4u);
    const auto isVehicleFrame = [&](uint32_t frame) {
        if (!frame || uint64_t(frame) + 4u > data.size()) return false;
        const uint32_t tag = modelReadU32(data, frame);
        const auto type = classifySectionId(tag);
        if (type == "RslNode1" || type == "RslNode2" || type == "RslNode3") return true;
        if (frame != rootFrame || uint64_t(frame) + 0xACu > data.size() ||
            modelReadU32(data, size_t(frame) + 4u) != 0 ||
            (tag & 0xFF8000FFu) != 0x00800000u) return false;
        return !readLeedsFrameName(data,frame).empty() &&
            readModelMatrix(data, size_t(frame) + 0x10u).valid;
    };
    std::vector<uint32_t> pending{rootFrame};
    std::set<uint32_t> visited;
    const size_t identifierOffset=0xACu;
    const size_t nameOffset=0xA8u;
    while (!pending.empty() && visited.size() < 512u) {
        const uint32_t frame = pending.back();
        pending.pop_back();
        if (!frame || uint64_t(frame) + identifierOffset + 4u > data.size() || !visited.insert(frame).second) continue;
        if (!isVehicleFrame(frame)) continue;
        pending.push_back(modelReadU32(data, size_t(frame) + 0x94u));
        pending.push_back(modelReadU32(data, size_t(frame) + 0x90u));
        // # VCS reads the frame name at +0xAC.
        if (modelReadU32(data, size_t(frame) + identifierOffset) != componentId) continue;
        const auto matrix = readModelMatrix(data, size_t(frame) + 0x10u);
        if (!matrix.valid) return false;
        auto frameName = modelLowerAscii(readModelCStringAt(data,
            modelReadU32(data, size_t(frame) + nameOffset)));
        if (frameName.empty()) return false;
        std::array<float,16> result{};
        for (size_t index = 0; index < result.size(); ++index) result[index] = float(matrix.m[index]);
        result[3] = result[7] = result[11] = 0;
        result[15] = 1;
        if (!std::all_of(result.begin(), result.end(), [](float value) { return std::isfinite(value); }))
            return false;
        auto parentMatrix = identityModelMatrix();
        if (previewParent) {
            uint32_t parent = modelReadU32(data, size_t(frame) + 4u);
            std::set<uint32_t> ancestors;
            while (parent) {
                if (uint64_t(parent) + 0x50u > data.size() || ancestors.size() >= 128u ||
                    !ancestors.insert(parent).second) return false;
                if (!isVehicleFrame(parent)) return false;
                auto local = readModelMatrix(data, size_t(parent) + 0x10u);
                if (!local.valid) return false;
                local.m[3] = local.m[7] = local.m[11] = 0; local.m[15] = 1;
                parentMatrix = multiplyModelMatrix(local, parentMatrix);
                parent = modelReadU32(data, size_t(parent) + 4u);
            }
            if (!std::all_of(parentMatrix.m.begin(), parentMatrix.m.end(),
                [](float value) { return std::isfinite(value); })) return false;
        }
        std::vector<uint8_t> selectedPoints;
        if (pointMask) {
            if (!nativePointFramesApplied || nativePointFrames.size() != points.size()) return false;
            selectedPoints.resize(points.size());
            for (size_t index = 0; index < nativePointFrames.size(); ++index) {
                uint32_t owner = nativePointFrames[index];
                std::set<uint32_t> ancestors;
                while (owner) {
                    if (uint64_t(owner) + 8u > data.size() || ancestors.size() >= 128u ||
                        !ancestors.insert(owner).second) return false;
                    if (!isVehicleFrame(owner)) return false;
                    if (owner == frame) { selectedPoints[index] = 1; break; }
                    owner = modelReadU32(data, size_t(owner) + 4u);
                }
            }
            if (std::none_of(selectedPoints.begin(), selectedPoints.end(),
                [](uint8_t value) { return value != 0; })) return false;
        }
        localMatrix = result;
        name = std::move(frameName);
        if (previewParent) for (size_t index = 0; index < 16; ++index)
            (*previewParent)[index] = float(parentMatrix.m[index]);
        if (pointMask) *pointMask = std::move(selectedPoints);
        return true;
    }
    return false;
}

// # Vehicle models - Wheel frames
std::vector<CVehicleWheelFrame> CModelFile::vehicleWheelFrames(bool includeEmbedded) const {
    std::vector<CVehicleWheelFrame> result;
    if(kind!=eModelKind::VehicleModel)return result;
    const auto layouts=collectLeedsGeometryLayouts(data);
    uint32_t root=layouts.empty()?0u:layouts.front().frameOffset;
    std::set<uint32_t> ancestors;
    while(root&&ancestors.size()<128&&ancestors.insert(root).second) {
        if(uint64_t(root)+0xAC>data.size()) {root=0;break;}
        const uint32_t parent=modelReadU32(data,size_t(root)+4);
        if(!parent)break;
        root=parent;
    }
    if(root&&modelReadU32(data,size_t(root)+4))root=0;
    std::set<uint32_t> wheelFrames;
    auto addWheelFrame=[&](uint32_t frame) {
        if(!frame||uint64_t(frame)+0xAC>data.size()||wheelFrames.count(frame))return;
        const auto kindName=classifySectionId(modelReadU32(data,frame));
        if(kindName!="RslNode1"&&kindName!="RslNode2"&&kindName!="RslNode3")return;
        std::string name=readLeedsFrameName(data,frame);
        name=modelLowerAscii(name);
        const bool bike=name=="wheel_front"||name=="wheel_rear";
        const bool embedded=bike||(includeEmbedded&&(name=="wheel_lf"||name=="wheel_rf"||name=="wheel_lb"||name=="wheel_rb"));
        if(name.find("wheel_")!=0||(!embedded&&name.find("_dummy")==std::string::npos))return;
        const bool front=name.find("wheel_lf")==0||name.find("wheel_rf")==0||name=="wheel_front";
        const bool rear=name.find("wheel_lb")==0||name.find("wheel_rb")==0||
            name.find("wheel_lr")==0||name.find("wheel_rr")==0||
            name.find("wheel_lm")==0||name.find("wheel_rm")==0||name=="wheel_rear";
        if(!front&&!rear)return;
        auto matrix=identityModelMatrix();uint32_t parent=frame;std::set<uint32_t> chain;bool valid=true;
        while(parent) {
            if(uint64_t(parent)+0x50>data.size()||chain.size()>=128||!chain.insert(parent).second) {valid=false;break;}
            auto local=readModelMatrix(data,size_t(parent)+0x10);
            if(!local.valid) {valid=false;break;}
            local.m[3]=local.m[7]=local.m[11]=0;local.m[15]=1;
            matrix=multiplyModelMatrix(local,matrix);parent=modelReadU32(data,size_t(parent)+4);
        }
        if(!valid)return;
        CVehicleWheelFrame wheel;wheel.name=name;wheel.front=front;
        for(size_t axis=0;axis<16;++axis)wheel.matrix[axis]=float(matrix.m[axis]);
        wheel.pivot={float(matrix.m[12]),float(matrix.m[13]),float(matrix.m[14])};
        if(std::isfinite(wheel.pivot.x)&&std::isfinite(wheel.pivot.y)&&std::isfinite(wheel.pivot.z)) {
            result.push_back(wheel);
            wheelFrames.insert(frame);
        }
    };
    std::vector<uint32_t> pending;
    if(root)pending.push_back(root);
    std::set<uint32_t> visited;
    while(!pending.empty()&&visited.size()<512) {
        const uint32_t frame=pending.back();pending.pop_back();
        if(!frame||uint64_t(frame)+0xAC>data.size()||!visited.insert(frame).second)continue;
        const auto kindName=classifySectionId(modelReadU32(data,frame));
        if(kindName!="RslNode1"&&kindName!="RslNode2"&&kindName!="RslNode3")continue;
        pending.push_back(modelReadU32(data,size_t(frame)+0x90));
        pending.push_back(modelReadU32(data,size_t(frame)+0x94));
        addWheelFrame(frame);
    }
    for(size_t offset=0;offset+0xACu<=data.size();offset+=4u) {
        const auto nodeKind=classifySectionId(modelReadU32(data,offset));
        if(nodeKind=="RslNode1"||nodeKind=="RslNode2"||nodeKind=="RslNode3")
            addWheelFrame(uint32_t(offset));
    }
    return result;
}

// # Resident simple atomics (including shared wheels) live in GAME.DTZ, not gta3.img.
bool CModelFile::loadNativeSimpleModel(const std::vector<uint8_t>& source,uint32_t modelId,
    std::string& error,bool vcs) {
    *this=CModelFile{};
    const auto word=[&](size_t o){return o+4<=source.size()?modelReadU32(source,o):0u;};
    const uint32_t count=word(0x38),table=word(0x3C);
    if(!table||modelId>=count||uint64_t(table)+uint64_t(modelId)*4+4>source.size()) {error="The GAME.DTZ model list is invalid.";return false;}
    const uint32_t info=word(size_t(table)+modelId*4);
    if(!info||uint64_t(info)+0x40>source.size()||source[info+0x10]!=1) {error="This is not a simple model stored in GAME.DTZ.";return false;}
    const uint32_t objects=word(info+(0x28u));
    if(!objects||uint64_t(objects)+4u>source.size()) {
        error="The model stored in GAME.DTZ has no readable list of parts.";
        return false;
    }
    const uint32_t atomic=word(objects);
    if(!objects||!atomic||uint64_t(atomic)+0x38>source.size()) {error="The model stored in GAME.DTZ has no readable part.";return false;}
    const uint32_t nativeGeometry = word(atomic + 0x14u);
    uint32_t pspHeader = 0;
    if (!pspNativeGeometryHeaderLooksValid(source, nativeGeometry, pspHeader)) {
        CPs2ValidationOptions packets;
        for (const auto& layout : collectLeedsGeometryLayouts(source, atomic)) {
            for (const auto& part : layout.parts)
                packets.dmaRegions.push_back({size_t(layout.geoStart) + part.stripOffset, layout.geoEnd, false});
        }
        if (!packets.dmaRegions.empty()) {
            const auto execution = ExecutePs2DmaTlb(source,
                "GAME.DTZ resident model " + std::to_string(modelId), packets);
            if (!execution.report.safe()) {
                error = execution.report.firstError();
                return false;
            }
        }
    }
    uint32_t strips=0,rejected=0,parts=0;bool transformed=false;
    if(!appendLeedsVehicleAtomicGeometry(source,points,triangles,texcoords,skinWeights,
        materialTextureNames,strips,rejected,parts,transformed,atomic)) {error="reVCS cannot read the mesh for this model part in GAME.DTZ.";return false;}
    const uint32_t geometry=word(atomic+0x14),materials=word(geometry+0x0C),materialCount=word(geometry+0x10);
    if(materialCount!=materialTextureNames.size()||materialCount>512) {error="The material list does not match the model stored in GAME.DTZ.";return false;}
    for(uint32_t i=0;i<materialCount;++i) {
        const uint32_t material=word(size_t(materials)+i*4),texture=word(material);
        if(!material||uint64_t(material)+8>source.size()) {error="A material stored in GAME.DTZ is invalid.";return false;}
        materialTextureNames[i]=texture?modelLowerAscii(readModelCStringAt(source,size_t(texture)+0x10)):"";
        residentMaterialColors.push_back(word(material+4));
        const auto environment=ReadNativeMaterialEnvironment(source,material,true);
        materialEffects.push_back(environment.intensity);
        materialEnvironmentNames.push_back(environment.texture);
    }
    kind=eModelKind::SimpleModel;path=L"resident-shared-wheel";
    for(auto& triangle:triangles) {triangle.vehicleWheel=false;triangle.damagedPart=false;}
    error.clear();return true;
}

bool CModelFile::selectSimpleModelAtomic(size_t index,std::string& errorMessage) {
    // # Streamed native SimpleModels store their atomic pointer array immediately after the 0x20-byte MDL header. Select a preview without rewriting it.
    if(kind!=eModelKind::SimpleModel||data.size()<0x24||
        modelReadU32(data,0)!=0x006D646Cu||index>=(data.size()-0x20)/4) {
        errorMessage="The selected file has no readable simple model part.";return false;
    }
    const uint32_t atomic=modelReadU32(data,0x20+index*4);
    if(!modelPointerLooksValid(data,atomic)||uint64_t(atomic)+0x38>data.size()) {
        errorMessage="The simple model part points outside the MDL file.";return false;
    }
    const uint32_t geometry = modelReadU32(data, size_t(atomic) + 0x14u);
    uint32_t pspHeader = 0;
    const bool psp = pspNativeGeometryHeaderLooksValid(data, geometry, pspHeader);
    if (!psp && collectLeedsGeometryLayouts(data, atomic).size() != 1u) {
        errorMessage = "reVCS cannot read this simple model part.";
        return false;
    }
    const uint32_t materialCount = modelReadU32(data, size_t(geometry) + 0x10u);
    std::vector<CModelPoint> selectedPoints;
    std::vector<CModelTriangle> selectedTriangles;
    std::vector<CModelTexcoord> selectedTexcoords;
    std::vector<CModelSkinWeights> selectedWeights;
    std::vector<CModelPrelight> selectedColors;
    std::vector<std::string> selectedMaterials;
    uint32_t strips=0,rejected=0,parts=0;bool transformed=false;
    if(!appendLeedsVehicleAtomicGeometry(data,selectedPoints,selectedTriangles,selectedTexcoords,
        selectedWeights,selectedMaterials,strips,rejected,parts,transformed,atomic,&selectedColors)) {
        errorMessage="reVCS could not read a complete mesh for this simple model part.";return false;
    }
    const uint32_t materialList=modelReadU32(data,size_t(geometry)+0x0C);
    if(selectedMaterials.size()!=materialCount||selectedColors.size()!=selectedPoints.size()) {
        errorMessage="The selected model part has a mesh and material list that do not match.";return false;
    }
    std::vector<uint32_t> rgba;rgba.reserve(materialCount);
    std::vector<float> effects;effects.reserve(materialCount);
    std::vector<std::string> environmentNames;environmentNames.reserve(materialCount);
    for(uint32_t materialIndex=0;materialIndex<materialCount;++materialIndex) {
        const uint32_t material=modelReadU32(data,size_t(materialList)+size_t(materialIndex)*4);
        if(!modelPointerLooksValid(data,material)||uint64_t(material)+8>data.size()) {
            errorMessage="The selected model part points to an invalid material.";return false;
        }
        rgba.push_back(modelReadU32(data,size_t(material)+4));
        const auto environment=ReadNativeMaterialEnvironment(data,material);
        effects.push_back(environment.intensity);
        environmentNames.push_back(environment.texture);
    }
    for(auto& triangle:selectedTriangles) {
        triangle.vehiclePart.clear();triangle.damagedPart=false;
        triangle.vehicleWheel=false;triangle.vehicleFrontWheel=false;
    }
    points=std::move(selectedPoints);triangles=std::move(selectedTriangles);
    texcoords=std::move(selectedTexcoords);skinWeights=std::move(selectedWeights);
    prelights=std::move(selectedColors);materialTextureNames=std::move(selectedMaterials);
    materialEffects=std::move(effects);materialEnvironmentNames=std::move(environmentNames);
    residentMaterialColors=std::move(rgba);pointFrameIndices.clear();
    errorMessage.clear();return true;
}

bool CModelFile::loadNativeClump(const std::vector<uint8_t>& source, uint32_t clumpOffset,
    bool vcs, std::string& errorMessage) {
    *this = CModelFile{};
    if (uint64_t(clumpOffset) + 0x10u > source.size() || !looksLikeClumpAt(source, clumpOffset)) {
        errorMessage = "The stored model is invalid.";
        return false;
    }
    const uint32_t head = clumpOffset + 8u;
    uint32_t link = modelReadU32(source, head);
    uint32_t previous = head;
    std::set<uint32_t> visited;
    while (link != head) {
        if (link < 0x1cu || uint64_t(link) + 8u > source.size() ||
            !visited.insert(link).second || visited.size() > 4096u) {
            errorMessage = "The stored model has an invalid list of parts.";
            *this = CModelFile{};
            return false;
        }
        const uint32_t atomic = link - 0x1cu;
        if (!looksLikeAtomicAt(source, atomic) || modelReadU32(source, atomic + 0x18u) != clumpOffset ||
            (modelReadU32(source, link + 4u) != previous)) {
            errorMessage = "The stored model has an invalid link between parts.";
            *this = CModelFile{};
            return false;
        }
        const size_t materialBase = materialTextureNames.size();
        uint32_t strips = 0, rejected = 0, parts = 0;
        bool transformed = false;
        if (!appendLeedsVehicleAtomicGeometry(source, points, triangles, texcoords, skinWeights,
                materialTextureNames, strips, rejected, parts, transformed, atomic, &prelights,
                modelReadU32(source, clumpOffset + 4u)) || rejected) {
            errorMessage = "The stored model has damaged mesh data or uses a format reVCS cannot read.";
            *this = CModelFile{};
            return false;
        }
        const uint32_t geometry = modelReadU32(source, atomic + 0x14u);
        const uint32_t materials = modelReadU32(source, geometry + 0x0cu);
        const uint32_t count = modelReadU32(source, geometry + 0x10u);
        if (count != materialTextureNames.size() - materialBase || uint64_t(materials) + count * 4u > source.size()) {
            errorMessage = "The stored model has an inconsistent material list.";
            *this = CModelFile{};
            return false;
        }
        for (uint32_t index = 0; index < count; ++index) {
            const uint32_t material = modelReadU32(source, size_t(materials) + index * 4u);
            if (uint64_t(material) + 8u > source.size()) {
                errorMessage = "The stored model points to a material outside the source file.";
                *this = CModelFile{};
                return false;
            }
            const uint32_t texture = modelReadU32(source, material);
            materialTextureNames[materialBase + index] = texture
                ? modelLowerAscii(readModelCStringAt(source, size_t(texture) + 0x10u)) : "";
            residentMaterialColors.push_back(modelReadU32(source, material + 4u));
            const auto environment = ReadNativeMaterialEnvironment(source, material, true);
            materialEffects.push_back(environment.intensity);
            materialEnvironmentNames.push_back(environment.texture);
        }
        previous = link;
        link = modelReadU32(source, link);
    }
    if (visited.empty() || modelReadU32(source, head + 4u) != previous || triangles.empty()) {
        errorMessage = "The stored model has no readable parts to display.";
        *this = CModelFile{};
        return false;
    }
    for (auto& triangle : triangles) {
        triangle.vehiclePart.clear();
        triangle.damagedPart = false;
        triangle.vehicleWheel = false;
        triangle.vehicleFrontWheel = false;
    }
    kind = eModelKind::SimpleModel;
    path = L"resident-vcs-clump";
    outputLines.push_back({"Resident native clump: " + std::to_string(visited.size()) + " atomics, " +
        std::to_string(points.size()) + " vertices, " + std::to_string(triangles.size()) + " triangles."});
    errorMessage.clear();
    return true;
}

bool CModelFile::loadNativeMarker(const std::vector<uint8_t>& source, bool vcs, uint8_t type,
    std::string& errorMessage) {
    *this = CModelFile{};
    const size_t tableOffset = 0xc8u;
    if (source.size() < tableOffset + 4u || modelReadU32(source, 0) != 0x47544147u ||
        type > (8u)) {
        errorMessage = "The marker data or marker type is invalid.";
        return false;
    }
    const uint32_t table = modelReadU32(source, tableOffset);
    if (!table || uint64_t(table) + (uint64_t(type) + 1u) * 4u > source.size()) {
        errorMessage = "The marker model list points outside GAME.DTZ.";
        return false;
    }
    const uint32_t clump = modelReadU32(source, size_t(table) + size_t(type) * 4u);
    if (!clump || uint64_t(clump) + 0x10u > source.size() || !looksLikeClumpAt(source, clump)) {
        errorMessage = "The selected marker type has no readable model.";
        return false;
    }
    const uint32_t head = clump + 8u;
    uint32_t link = modelReadU32(source, head);
    uint32_t previous = head;
    uint32_t atomic = 0;
    std::set<uint32_t> visited;
    while (link != head) {
        if (link < 0x1cu || uint64_t(link) + 8u > source.size() ||
            !visited.insert(link).second || visited.size() > 4096u) {
            errorMessage = "The marker model has an invalid list of parts.";
            return false;
        }
        atomic = link - 0x1cu;
        if (!looksLikeAtomicAt(source, atomic) || modelReadU32(source, atomic + 0x18u) != clump ||
            (modelReadU32(source, link + 4u) != previous)) {
            errorMessage = "The marker model has an invalid link between parts.";
            return false;
        }
        previous = link;
        link = modelReadU32(source, link);
    }
    if (!atomic || modelReadU32(source, head + 4u) != previous) {
        errorMessage = "The marker model has no readable parts.";
        return false;
    }
    uint32_t strips = 0, rejected = 0, parts = 0;
    bool transformed = false;
    const uint32_t originalFrame = modelReadU32(source, atomic + 4u);
    // # C3dMarker::Create clones the last atomic onto a new identity frame.
    if (!appendLeedsVehicleAtomicGeometry(source, points, triangles, texcoords, skinWeights,
            materialTextureNames, strips, rejected, parts, transformed, atomic, &prelights,
            originalFrame) || rejected) {
        errorMessage = "The marker model has damaged mesh data or uses a format reVCS cannot read.";
        *this = CModelFile{};
        return false;
    }
    const uint32_t geometry = modelReadU32(source, atomic + 0x14u);
    const uint32_t materials = modelReadU32(source, geometry + 0x0cu);
    const uint32_t count = modelReadU32(source, geometry + 0x10u);
    if (count != materialTextureNames.size() || uint64_t(materials) + count * 4u > source.size()) {
        errorMessage = "The marker model has an inconsistent material list.";
        *this = CModelFile{};
        return false;
    }
    for (uint32_t index = 0; index < count; ++index) {
        const uint32_t material = modelReadU32(source, size_t(materials) + index * 4u);
        if (!material || uint64_t(material) + 8u > source.size()) {
            errorMessage = "The marker model points to a material outside the source file.";
            *this = CModelFile{};
            return false;
        }
        const uint32_t texture = modelReadU32(source, material);
        materialTextureNames[index] = texture
            ? modelLowerAscii(readModelCStringAt(source, size_t(texture) + 0x10u)) : "";
        residentMaterialColors.push_back(modelReadU32(source, material + 4u));
        const auto environment = ReadNativeMaterialEnvironment(source, material, true);
        materialEffects.push_back(environment.intensity);
        materialEnvironmentNames.push_back(environment.texture);
    }
    for (auto& triangle : triangles) {
        triangle.vehiclePart.clear();
        triangle.damagedPart = false;
        triangle.vehicleWheel = false;
        triangle.vehicleFrontWheel = false;
    }
    kind = eModelKind::SimpleModel;
    path = L"resident-vcs-marker";
    outputLines.push_back({"Resident native marker: last clump atomic, identity frame, " +
        std::to_string(points.size()) + " vertices, " + std::to_string(triangles.size()) + " triangles."});
    errorMessage.clear();
    return true;
}
