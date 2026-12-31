// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "WorldPlacementIdentity.h"
#include "WorldTexture.h"
#include "src/renderer/TrunkGeometry.h"
#include "src/renderer/GrassGeometry.h"
#include "src/core/Camera.h"
#include "src/renderer/TextureIdentity.h"
#include "src/renderer/Renderer.h"
#include "Archive.h"
#include "src/modelinfo/HalfFloat.h"
#include "src/core/DynamicPlacement.h"
#include "src/core/AreaNames.h"
#include "src/core/VCSSectorSelection.h"
#include "src/validation/DmaValidator.h"
#include "src/modelinfo/ModelInfo.h"
#include "src/animation/AnimManager.h"
#include "src/textures/PSPTexture.h"
#include "src/textures/Texture.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cwctype>
#include <filesystem>
#include <cmath>
#include <cstring>
#include <limits>
#include <iterator>
#include <set>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>
#include <deque>

#include <zlib.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#endif

namespace {

static constexpr uint32_t TEX_IDENT  = 0x00746578; // "tex\0"
static constexpr uint32_t MDL_IDENT  = 0x006D646C; // "ldm\0" little endian bytes
static constexpr uint32_t WRLD_IDENT = 0x57524C44; // "DLRW"
static constexpr uint32_t AREA_IDENT = 0x41455241; // "AREA"
static constexpr uint32_t AERA_IDENT = 0x41524541; // "AERA" fallback for reversed/debug dumps
static constexpr uint32_t GTAG_IDENT = 0x47544147;
static constexpr uint64_t REVCS_MAX_ARCHIVE_FILE_BYTES = 2ull * 1024ull * 1024ull * 1024ull;
static constexpr size_t REVCS_MAX_LVZ_INFLATED_BYTES = 1024ull * 1024ull * 1024ull;

static std::string narrowForMessage(const std::wstring& text) {
    std::string out;
    out.reserve(text.size());
    for (wchar_t ch : text) {
        if (ch >= 32 && ch < 127) out.push_back(char(ch));
        else out.push_back('?');
    }
    return out;
}

static uint32_t readU32(const std::vector<uint8_t>& bytes, size_t offset) {
    if (offset + 4 > bytes.size()) return 0;
    return uint32_t(bytes[offset + 0]) |
           (uint32_t(bytes[offset + 1]) << 8) |
           (uint32_t(bytes[offset + 2]) << 16) |
           (uint32_t(bytes[offset + 3]) << 24);
}

static uint16_t readU16(const std::vector<uint8_t>& bytes, size_t offset) {
    if (offset + 2 > bytes.size()) return 0;
    return uint16_t(bytes[offset + 0]) |
           uint16_t(uint16_t(bytes[offset + 1]) << 8);
}

static void writeU32(std::vector<uint8_t>& bytes, size_t offset, uint32_t value) {
    if (offset + 4 > bytes.size()) return;
    bytes[offset + 0] = uint8_t(value & 0xFF);
    bytes[offset + 1] = uint8_t((value >> 8) & 0xFF);
    bytes[offset + 2] = uint8_t((value >> 16) & 0xFF);
    bytes[offset + 3] = uint8_t((value >> 24) & 0xFF);
}

static std::wstring lowerWide(const std::wstring& text) {
    std::wstring out = text;
    std::transform(out.begin(), out.end(), out.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
    return out;
}

static std::wstring getFileStemPart(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    size_t start = slash == std::wstring::npos ? 0 : slash + 1;
    size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos || dot < start) dot = path.size();
    return path.substr(start, dot - start);
}

static std::wstring getExtensionLower(const std::wstring& path) {
    size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) return L"";
    return lowerWide(path.substr(dot));
}

static bool isAreaIdent(uint32_t ident) {
    return ident == AREA_IDENT || ident == AERA_IDENT;
}

static bool isWorldLikeIdent(uint32_t ident) {
    return ident == WRLD_IDENT || isAreaIdent(ident);
}

static std::string extensionForIdent(uint32_t ident) {
    if (ident == MDL_IDENT) return ".mdl";
    if (ident == TEX_IDENT) return ".xtx";
    if (ident == WRLD_IDENT) return ".wrld";
    if (isAreaIdent(ident)) return ".area";
    if (ident == GTAG_IDENT) return ".dtz";
    return ".bin";
}

static bool knownChunkIdent(uint32_t ident) {
    return ident == MDL_IDENT || ident == TEX_IDENT || ident == WRLD_IDENT || isAreaIdent(ident) || ident == GTAG_IDENT;
}

struct CMasterResourceTableInfo {
    uint32_t tableOffset = 0;
    uint32_t count = 0;
    uint32_t stride = 12;
    uint32_t dataEnd = 0;
};

static uint32_t readWorldPointer(const std::vector<uint8_t>& bytes,size_t offset) {
    if(offset>bytes.size()||bytes.size()-offset<4u)return UINT32_MAX;

    return readU32(bytes,offset);
}

static bool locateMasterResourceTable(const std::vector<uint8_t>& bytes, CMasterResourceTableInfo& outInfo) {
    outInfo = {};
    if (bytes.size() < 0x28u || readU32(bytes, 0u) != WRLD_IDENT) return false;
    uint32_t dataEnd = readU32(bytes, 0x0Cu);
    if (dataEnd < 0x28u || dataEnd > bytes.size()) dataEnd = uint32_t(bytes.size());
    const uint32_t table = readWorldPointer(bytes, 0x20u);
    if (table < 0x40u || table >= dataEnd || (table & 3u) != 0u) return false;

    size_t directoryEnd = 0x24u;
    uint32_t rowCount = 0u;
    uint32_t tableEnd = dataEnd;
    while (directoryEnd + 8u <= dataEnd && rowCount < 256u) {

        const uint32_t header = readWorldPointer(bytes, directoryEnd);
        if (header < 0x20u || uint64_t(header) + 0x20u > dataEnd || (header & 3u) != 0u) break;
        const uint32_t tag = readU32(bytes, header);
        if (tag != WRLD_IDENT && tag != TEX_IDENT && !isAreaIdent(tag)) break;
        if (header > table) tableEnd = std::min(tableEnd, header);
        ++rowCount;
        directoryEnd += 8u;
    }
    const uint32_t declaredCount = readU32(bytes, directoryEnd);
    auto validTable = [&](uint32_t count, uint32_t stride) {
        if (count == 0u || count > 65536u ||
            uint64_t(table) + uint64_t(count) * stride > tableEnd) return false;
        const uint32_t samples = std::min(count, 256u);
        uint32_t good = 0u;
        for (uint32_t index = 0; index < samples; ++index) {
            const size_t row = size_t(table) + size_t(index) * stride;
            const uint32_t pointer = readWorldPointer(bytes, row);
            const bool pointerOk = (pointer == 0u || pointer == 0xFFFFFFFFu ||
                (pointer >= 0x40u && pointer < dataEnd && (pointer & 3u) == 0u));
            const bool idOk = (readU32(bytes, row + 8u) == index || readU32(bytes, row + 8u) == 0xFFFFFFFFu);
            if (pointerOk && idOk) ++good;
        }
        return (good * 5u >= samples * 4u);
    };
    constexpr uint32_t stride = 12u;
    uint32_t count = declaredCount;
    if (!validTable(count, stride)) {
        if (rowCount == 37u) return false;
        count = readU32(bytes, 0x14Cu);
        if (!validTable(count, stride)) return false;
    }
    outInfo.tableOffset = table;
    outInfo.count = count;
    outInfo.stride = stride;
    outInfo.dataEnd = dataEnd;
    return true;
}

static bool masterResourceRow(const std::vector<uint8_t>& bytes, uint32_t resourceId,
                              CMasterResourceTableInfo& tableInfo,
                              size_t& rowOffset, uint32_t& pointer) {
    if (!locateMasterResourceTable(bytes, tableInfo) || resourceId >= tableInfo.count) return false;
    rowOffset = size_t(tableInfo.tableOffset) + size_t(resourceId) * size_t(tableInfo.stride);
    if (rowOffset + tableInfo.stride > tableInfo.dataEnd) return false;
    pointer = readWorldPointer(bytes, rowOffset);
    return true;
}

static size_t masterResourcePayloadEnd(const std::vector<uint8_t>& bytes,
                                       const CMasterResourceTableInfo& tableInfo,
                                       uint32_t pointer) {
    size_t end = tableInfo.dataEnd;
    for (uint32_t i = 0; i < tableInfo.count; ++i) {
        const size_t row = size_t(tableInfo.tableOffset) + size_t(i) * size_t(tableInfo.stride);
        if (row + tableInfo.stride > tableInfo.dataEnd) break;
        const uint32_t candidate = readWorldPointer(bytes, row);
        if (candidate > pointer && candidate < end && candidate < tableInfo.dataEnd) end = candidate;
    }
    return end;
}

static float readF32(const std::vector<uint8_t>& bytes, size_t offset) {
    if (offset + 4 > bytes.size()) return 0.0f;
    float value = 0.0f;
    std::memcpy(&value, bytes.data() + offset, sizeof(float));
    return value;
}

static float halfToFloat(uint16_t value) {
    uint32_t sign = uint32_t(value & 0x8000) << 16;
    uint32_t exponent = (value >> 10) & 0x1F;
    uint32_t mantissa = value & 0x03FF;
    uint32_t out = 0;

    if (exponent == 0) {
        if (mantissa == 0) {
            out = sign;
        } else {
            exponent = 1;
            while ((mantissa & 0x0400) == 0) {
                mantissa <<= 1;
                exponent--;
            }
            mantissa &= 0x03FF;
            uint32_t fexp = exponent + (127 - 15);
            out = sign | (fexp << 23) | (mantissa << 13);
        }
    } else if (exponent == 0x1F) {
        out = sign | 0x7F800000 | (mantissa << 13);
    } else {
        uint32_t fexp = exponent + (127 - 15);
        out = sign | (fexp << 23) | (mantissa << 13);
    }

    float result = 0.0f;
    std::memcpy(&result, &out, sizeof(float));
    return result;
}

static bool finiteReasonable(float value, float limit) {
    return std::isfinite(value) && std::fabs(value) <= limit;
}

static bool readWorldInstanceMatrix(const std::vector<uint8_t>& bytes, size_t offset,
                                    uint32_t matrixOffset, bool psp, std::array<float,16>& matrix) {
    matrix = {};
    if (psp) {
        // A PSP instance embeds a GE world-matrix display list. Matrix words
        // retain the upper 24 bits of each IEEE float, below opcode 0x3B.
        if (offset > bytes.size() || bytes.size() - offset < 68u ||
            readU32(bytes, offset + 12u) != 0x3A000000u ||
            readU32(bytes, offset + 64u) != 0x0B000000u) return false;
        for (size_t component = 0; component < 12u; ++component) {
            const uint32_t command = readU32(bytes, offset + 16u + component * 4u);
            if ((command >> 24) != 0x3Bu) return false;
            const uint32_t bits = command << 8;
            float value = 0.0f;
            std::memcpy(&value, &bits, sizeof(value));
            matrix[(component / 3u) * 4u + component % 3u] = value;
        }
        matrix[15] = 1.0f;
    } else {
        if (offset > bytes.size() || uint64_t(offset) + matrixOffset + 64u > bytes.size()) return false;
        for (size_t component = 0; component < matrix.size(); ++component)
            matrix[component] = readF32(bytes, offset + matrixOffset + component * 4u);
    }
    for (float value : matrix) if (!finiteReasonable(value, 100000.0f)) return false;
    return true;
}

using PspPlacementIntervals = std::array<std::array<float,2>,3>;

static PspPlacementIntervals pspPlacementPositionIntervals(const std::vector<uint8_t>& bytes,
    size_t offset, const std::array<float,3>& origin) {
    PspPlacementIntervals intervals{};
    for (size_t axis = 0; axis < 3u; ++axis) {
        const uint32_t lowerBits = readU32(bytes, offset+52u+axis*4u) << 8;
        const uint32_t upperBits = lowerBits+0x100u;
        float lower = 0.0f, upper = 0.0f;
        std::memcpy(&lower, &lowerBits, sizeof(lower));
        std::memcpy(&upper, &upperBits, sizeof(upper));
        intervals[axis] = {std::min(lower,upper)+origin[axis], std::max(lower,upper)+origin[axis]};
    }
    return intervals;
}

static bool looksLikeImgInstanceRow(const std::vector<uint8_t>& img, size_t offset,
                                   uint32_t maxResourceId, uint32_t matrixOffset=0x10u, bool psp=false) {
    std::array<float,16> matrix;
    if (!readWorldInstanceMatrix(img, offset, matrixOffset, psp, matrix)) return false;
    const uint16_t resource = readU16(img, offset + 2u);
    if ((!psp && resource == 0u) || resource == 0xFFFFu || (maxResourceId > 0u && resource >= maxResourceId)) return false;
    for (size_t component = 0; component < 4u; ++component) {
        const float bound = halfToFloat(readU16(img, offset + 4u + component * 2u));
        if (!finiteReasonable(bound, 100000.0f)) return false;
    }
    for (size_t column = 0; column < 3u; ++column) {
        const size_t start = column * 4u;
        const float scale = std::sqrt(matrix[start] * matrix[start] +
            matrix[start+1u] * matrix[start+1u] + matrix[start+2u] * matrix[start+2u]);
        // PSP GE commands can encode a nearly flat or collapsed basis in an
        // authored instance. The display-list opcodes already identify its layout.
        if (!finiteReasonable(scale, 10000.0f) || (!psp && scale < 0.00001f)) return false;
    }
    return true;
}

static void sectorOriginForXY(uint32_t sectorX, uint32_t sectorY,
    float& outX, float& outY, float& outZ) {
    float xinc = 125.0f;
    // VCS serializes sector-local translations with a 108.25-unit row pitch.
    const float yinc = 108.25f;
    float xstart = -2400.0f;
    float ystart = -2000.0f;

    outX = xstart + (xinc * 0.5f) + (xinc * float(sectorX)) - ((sectorY & 1u) ? xinc * 0.5f : 0.0f);
    outY = (ystart + (yinc * 0.5f) + (yinc * float(sectorY)));
    outZ = 0.0f;
}

static const char* passNameForIndex(size_t passIndex) {
    static const char* vcsNames[] = {
        "SUPERLOD", "UNDERWATER", "LOD", "ROADS", "NORMAL", "NOZWRITE", "LIGHTS", "TRANSPARENT"
    };

    return passIndex < (sizeof(vcsNames) / sizeof(vcsNames[0])) ? vcsNames[passIndex] : "PASS";
}

static bool passIsLod(const char* name) {
    return std::strcmp(name, "SUPERLOD") == 0 || std::strcmp(name, "LOD") == 0;
}

static bool resolveWorldRowHeaderAddress(const std::vector<uint8_t>& lvz, uint32_t masterBase, uint32_t rawAddress, uint32_t& resolvedAddress) {
    if (rawAddress == 0 || rawAddress == 0xFFFFFFFFu) return false;

    uint32_t candidates[2] = {
        rawAddress,
        rawAddress <= 0x7FFFFFFFu && masterBase <= 0x7FFFFFFFu ? masterBase + rawAddress : rawAddress
    };

    for (uint32_t candidate : candidates) {
        if ((candidate & 3u) != 0) continue;
        if (uint64_t(candidate) + 0x20ull > lvz.size()) continue;

        uint32_t ident = readU32(lvz, candidate);
        if (!isWorldLikeIdent(ident)) continue;

        uint32_t fileSize = readU32(lvz, candidate + 0x08);
        if (fileSize < 0x20 || fileSize > 0x08000000u) continue;

        resolvedAddress = candidate;
        return true;
    }

    return false;
}

static bool tryReadSectorRowsFromWorldHeaderAt(const std::vector<uint8_t>& lvz, uint32_t masterBase, std::vector<std::pair<uint32_t, uint32_t>>& rows) {
    rows.clear();

    if (uint64_t(masterBase) + 0x24ull > lvz.size()) return false;
    uint32_t masterIdent = readU32(lvz, masterBase);
    if (!isWorldLikeIdent(masterIdent)) return false;

    size_t cursor = size_t(masterBase) + 0x24u;
    while (cursor + 8 <= lvz.size()) {
        uint32_t rawHeaderAddress = readU32(lvz, cursor + 0);
        uint32_t startOff = readU32(lvz, cursor + 4);

        uint32_t resolvedHeaderAddress = 0;
        if (!resolveWorldRowHeaderAddress(lvz, masterBase, rawHeaderAddress, resolvedHeaderAddress)) {
            // The terminal row is an end pointer, not another chunk header.
            // MALL places ordinary raster data immediately after its sector headers.
            const uint64_t terminal = uint64_t(masterBase) + rawHeaderAddress;
            const uint32_t resourceCount = readU32(lvz, cursor+8u);
            if ((rows.size() == 36u || rows.size() == 46u) && startOff == 0u &&
                cursor+12u <= lvz.size() && resourceCount > 0u && resourceCount <= 65536u &&
                terminal >= rows.back().first && terminal <= lvz.size() &&
                (terminal-rows.back().first)%32u == 0u) {
                rows.push_back({uint32_t(terminal), startOff});
            }
            break;
        }

        // VCS AREA may sit in the same header stream as WRLD.  Keep it in the
        // row list so sector traversal does not silently stop when the AREA
        // linked chunk is encountered before/around regular WRLD rows.
        rows.push_back({resolvedHeaderAddress, startOff});

        cursor += 8;
        if (rows.size() > 96) break;
    }

    return rows.size() >= 2;
}

static bool readSectorRowsFromLvz(const std::vector<uint8_t>& lvz, std::vector<std::pair<uint32_t, uint32_t>>& rows, uint32_t* masterOffset=nullptr) {
    rows.clear();
    if (lvz.size() < 0x24) return false;
    if(isWorldLikeIdent(readU32(lvz,0))&&tryReadSectorRowsFromWorldHeaderAt(lvz,0,rows)) {
        if(masterOffset)*masterOffset=0;
        return true;
    }

    std::vector<uint32_t> candidates;

    uint32_t topIdent = readU32(lvz, 0);
    if (isWorldLikeIdent(topIdent)) candidates.push_back(0);

    // VCS can wrap/precede normal WRLD data with AREA.  Do not assume the master
    // WRLD row table begins at offset zero; scan early LVZ memory for a valid
    // master-like WRLD/AREA header and validate by following its row directory.
    size_t scanLimit = std::min<size_t>(lvz.size(), 2u * 1024u * 1024u);
    for (size_t offset = 0; offset + 0x24 <= scanLimit; offset += 4) {
        uint32_t ident = readU32(lvz, offset);
        if (!isWorldLikeIdent(ident)) continue;

        uint32_t typeOrFlags = readU32(lvz, offset + 0x04);
        if (ident == WRLD_IDENT && typeOrFlags != 1u && offset != 0) {
            // Slave/triggered WRLD headers also appear everywhere.  Prioritize
            // master headers, but still allow offset 0 because old VCS LVZ
            // files start with the master WRLD there.
            continue;
        }

        candidates.push_back(uint32_t(offset));
    }

    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());

    for (uint32_t base : candidates) {
        if (tryReadSectorRowsFromWorldHeaderAt(lvz, base, rows)) {
            if(masterOffset)*masterOffset=base;
            return true;
        }
    }

    return false;
}

static int16_t readI16(const std::vector<uint8_t>& bytes, size_t offset) {
    return int16_t(readU16(bytes, offset));
}

static int32_t readI32(const std::vector<uint8_t>& bytes, size_t offset) {
    return int32_t(readU32(bytes, offset));
}

static size_t alignUp4Size(size_t value) {
    return (value + 3u) & ~size_t(3u);
}

static size_t alignDown4Size(size_t value) {
    return value & ~size_t(3u);
}

static size_t findUnpackNear(
    const std::vector<uint8_t>& bytes,
    size_t offset,
    size_t maxEnd,
    size_t window = 0x90u,
    bool allowBackward = true
) {
    const size_t n = std::min(maxEnd, bytes.size());
    if (n < 4u) return SIZE_MAX;
    const size_t requested = std::min(offset, n - 1u);

    auto validUnpack = [&](size_t position) -> bool {
        if (position + 4u > n || (position & 3u) != 0u) return false;
        if (!allowBackward && position < requested) return false;
        return readU32(bytes, position) == 0x6C018000u;
    };

    static const int preferredDeltas[] = {
        0,
        0x50, -0x50,
        0x4C, 0x54, 0x48, 0x58, 0x44, 0x5C, 0x40, 0x60,
        -12, 12, -16, 16, -8, 8, -4, 4,
        -20, 20, -24, 24, -28, 28, -32, 32, -36, 36, -40, 40
    };
    for (int delta : preferredDeltas) {
        if (!allowBackward && delta < 0) continue;
        const int64_t candidate64 = int64_t(requested) + int64_t(delta);
        if (candidate64 < 0) continue;
        const size_t candidate = size_t(candidate64);
        if (validUnpack(candidate)) return candidate;
    }

    const size_t searchWindow = std::max<size_t>(window, 0x90u);
    const size_t start = allowBackward && requested > searchWindow ? requested - searchWindow : requested;
    const size_t stop = std::min(n - 4u, requested + searchWindow);
    size_t best = SIZE_MAX;
    size_t bestDistance = (std::numeric_limits<size_t>::max)();
    for (size_t cursor = alignDown4Size(start); cursor <= stop; cursor += 4u) {
        if (!validUnpack(cursor)) {
            if (stop - cursor < 4u) break;
            continue;
        }
        const size_t distance = cursor > requested ? cursor - requested : requested - cursor;
        if (distance < bestDistance || (distance == bestDistance && cursor < best)) {
            best = cursor;
            bestDistance = distance;
        }
        if (stop - cursor < 4u) break;
    }
    return best;
}

static bool isPspCompiledWorld(const std::vector<uint8_t>& lvz, const std::vector<uint8_t>& img) {
    std::vector<std::pair<uint32_t,uint32_t>> rows;
    if (!readSectorRowsFromLvz(lvz, rows) || rows.size() != 37u) return false;
    for (size_t row = 0; row + 1u < rows.size(); ++row) {
        const uint32_t first = rows[row].first, end = rows[row+1u].first;
        if (end <= first || end > lvz.size() || (end-first) / 32u > 256u) continue;
        for (uint32_t header = first; uint64_t(header)+32u <= end; header += 32u) {
            const uint32_t base = readU32(lvz, size_t(header)+24u);
            const uint32_t size = readU32(lvz, size_t(header)+8u);
            if (size < 76u || uint64_t(base)+size-32u > img.size()) continue;
            for (size_t pass = 0; pass < 8u; ++pass) {
                const uint32_t start = readU32(img, size_t(base)+8u+pass*4u);
                const uint32_t stop = readU32(img, size_t(base)+12u+pass*4u);
                if (start < 32u || stop <= start || stop > size || (stop-start)%68u != 0u) continue;
                std::array<float,16> matrix;
                if (readWorldInstanceMatrix(img, size_t(base)+start-32u, 16u, true, matrix)) return true;
            }
        }
    }
    return false;
}

struct ParsedWorldMaterial {
    uint32_t textureId = 0xFFFFFFFFu;
    uint32_t stripByteBudget = 0;
    float uScale = 1.0f;
    float vScale = 1.0f;
};

struct ParsedWorldMaterialList {
    std::vector<ParsedWorldMaterial> materials;
    size_t streamStart = 0;
    size_t listEnd = 0;
    uint32_t rowLength = 0;
};

struct ParsedWorldStrip {
    std::vector<CWorldMeshVertex> vertices;
    uint32_t streamBytes = 0;
    uint32_t textureId = 0xFFFFFFFFu;
};

static bool parseWorldMaterialList(
    const std::vector<uint8_t>& bytes,
    size_t base,
    size_t maxEnd,
    ParsedWorldMaterialList& outList
) {
    outList = {};
    if (base + 4 > maxEnd || maxEnd > bytes.size()) return false;

    uint32_t count = readU16(bytes, base + 0);
    uint32_t sizeBytes = readU16(bytes, base + 2);
    constexpr uint32_t rowLength = 24u;
    if (!count || sizeBytes > 0x4000u || base + 4u + sizeBytes > maxEnd) return false;
    const uint32_t paddedSize = ((4u + count * rowLength + 15u) & ~15u) - 4u;
    if (sizeBytes != paddedSize && sizeBytes != count * rowLength) return false;

    size_t rowsBase = base + 4u;
    for (uint32_t index = 0; index < count; ++index) {
        size_t row = rowsBase + size_t(index) * rowLength;
        if (row + rowLength > maxEnd) return false;

        ParsedWorldMaterial material;
        material.stripByteBudget = readU32(bytes, row) >> 1;
        material.textureId = readU16(bytes, row + 4);
        material.uScale = halfToFloat(readU16(bytes, row + 6));
        material.vScale = halfToFloat(readU16(bytes, row + 8));
        if (!std::isfinite(material.uScale) || std::fabs(material.uScale) > 4096.0f || material.uScale == 0.0f) material.uScale = 1.0f;
        if (!std::isfinite(material.vScale) || std::fabs(material.vScale) > 4096.0f || material.vScale == 0.0f) material.vScale = 1.0f;
        outList.materials.push_back(material);
    }

    outList.rowLength = rowLength;
    outList.listEnd = base + 4u + sizeBytes;
    size_t cursor = outList.listEnd;
    while (cursor < maxEnd && bytes[cursor] == 0xAA && cursor - outList.listEnd < 0x1000u) cursor++;
    outList.streamStart = alignUp4Size(cursor);
    return !outList.materials.empty();
}

static bool parseOneWorldVifStrip(
    const std::vector<uint8_t>& bytes,
    size_t requestedOffset,
    size_t maxEnd,
    ParsedWorldStrip& outStrip,
    bool allowBackward = true
) {
    outStrip = {};
    size_t pos = findUnpackNear(bytes, alignDown4Size(requestedOffset), maxEnd, 0x90u, allowBackward);
    if (pos == SIZE_MAX || pos + 20 > maxEnd) return false;

    uint32_t vertexCount = readU32(bytes, pos + 16) & 0x7FFFu;
    if (vertexCount < 3 || vertexCount > 8192) return false;

    size_t cursor = pos + 20;
    if (cursor + 8 > maxEnd || readU32(bytes, cursor) != 0x20000000u) return false;
    cursor += 8;
    if (cursor + 20 > maxEnd || readU32(bytes, cursor) != 0x30000000u) return false;
    cursor += 20;
    uint32_t positionHeader = readU32(bytes, cursor);
    if (((positionHeader >> 24) & 0x7Fu) != 0x79u) return false;
    cursor += 4;

    size_t positionBytes = size_t(vertexCount) * 6u;
    if (cursor + positionBytes > maxEnd) return false;

    outStrip.vertices.resize(vertexCount);
    for (uint32_t vertexIndex = 0; vertexIndex < vertexCount; ++vertexIndex) {
        size_t vertexOffset = cursor + size_t(vertexIndex) * 6u;
        outStrip.vertices[vertexIndex].x = float(readI16(bytes, vertexOffset + 0)) / 32767.5f;
        outStrip.vertices[vertexIndex].y = float(readI16(bytes, vertexOffset + 2)) / 32767.5f;
        outStrip.vertices[vertexIndex].z = float(readI16(bytes, vertexOffset + 4)) / 32767.5f;
    }
    cursor = alignUp4Size(cursor + positionBytes);

    if (cursor + 8 > maxEnd || readU32(bytes, cursor) != 0x20000000u) return false;
    cursor += 8;
    if (cursor + 20 > maxEnd || readU32(bytes, cursor) != 0x30000000u) return false;
    cursor += 20;
    uint32_t uvHeader = readU32(bytes, cursor);
    if (((uvHeader >> 24) & 0x7Fu) != 0x76u) return false;
    cursor += 4;

    size_t uvBytes = size_t(vertexCount) * 2u;
    if (cursor + uvBytes > maxEnd) return false;
    for (uint32_t vertexIndex = 0; vertexIndex < vertexCount; ++vertexIndex) {
        size_t uvOffset = cursor + size_t(vertexIndex) * 2u;
        outStrip.vertices[vertexIndex].u = float(bytes[uvOffset + 0]) / 128.0f;
        outStrip.vertices[vertexIndex].v = float(bytes[uvOffset + 1]) / 128.0f;
    }
    cursor = alignUp4Size(cursor + uvBytes);

    if (cursor + 4 > maxEnd) return false;
    uint32_t colorHeader = readU32(bytes, cursor);
    if (((colorHeader >> 24) & 0x7Fu) != 0x6Fu) return false;
    cursor += 4;
    size_t colorBytes = size_t(vertexCount) * 2u;
    if (cursor + colorBytes > maxEnd) return false;
    for(uint32_t vertexIndex=0;vertexIndex<vertexCount;++vertexIndex) {
        const uint16_t packed=readU16(bytes,cursor+size_t(vertexIndex)*2);
        const auto color=GraphicsDecode5551(packed,eGraphicsPlatform::Ps2);
        auto& vertex=outStrip.vertices[vertexIndex];
        vertex.red=color[0];vertex.green=color[1];vertex.blue=color[2];vertex.alpha=color[3];vertex.hasPrelight=true;
        vertex.ps2Color={uint8_t((packed&31u)<<3u),uint8_t(((packed>>5u)&31u)<<3u),
            uint8_t(((packed>>10u)&31u)<<3u),uint8_t((packed&0x8000u)?128u:0u)};
        vertex.hasPs2Color=true;
    }
    cursor = alignUp4Size(cursor + colorBytes);

    if (cursor + 4 <= maxEnd && readU32(bytes, cursor) == 0x14000006u) {
        cursor += 4;
    } else if (cursor + 8 <= maxEnd && readU32(bytes, cursor + 4) == 0x14000006u) {
        cursor += 8;
    }
    while (cursor + 4 <= maxEnd && readU32(bytes, cursor) == 0) cursor += 4;

    outStrip.streamBytes = uint32_t(cursor - pos);
    return true;
}

static bool parseWorldOverlayMesh(
    const std::vector<uint8_t>& bytes,
    size_t rawOffset,
    size_t maxEnd,
    uint32_t sectorIndex,
    uint32_t resourceIndex,
    CWorldMesh& outMesh
) {
    outMesh = {};
    if (maxEnd > bytes.size()) return false;
    // Retail empty sBuildingGeometry records are 16 bytes including padding.
    // They represent a deliberate absence of geometry, not a failed decode.
    if (rawOffset + 16u <= maxEnd && readU16(bytes, rawOffset) == 0u &&
        readU16(bytes, rawOffset + 2u) == 12u &&
        std::all_of(bytes.begin() + rawOffset + 4u, bytes.begin() + rawOffset + 16u,
                    [](uint8_t byte) { return byte == 0xAAu; })) {
        outMesh.sectorIndex = sectorIndex; outMesh.resourceIndex = resourceIndex;
        outMesh.rawOffset = rawOffset; outMesh.emptyGeometry = true;
        return true;
    }
    ParsedWorldMaterialList materialList;
    if (!parseWorldMaterialList(bytes, rawOffset, maxEnd, materialList)) return false;

    std::vector<ParsedWorldStrip> strips;
    size_t cursor = materialList.streamStart;

    uint64_t totalStripBudget = 0;
    bool stripBudgetValid = !materialList.materials.empty();
    for (const ParsedWorldMaterial& material : materialList.materials) {
        if (material.stripByteBudget == 0u || material.stripByteBudget > 0x400000u) {
            stripBudgetValid = false;
            break;
        }
        totalStripBudget += material.stripByteBudget;
        if (totalStripBudget > 0x2000000ull) {
            stripBudgetValid = false;
            break;
        }
    }

    size_t stripSearchLimit = std::min(maxEnd, rawOffset + 0x200000u);
    if (stripBudgetValid && totalStripBudget > 0u) {
        const uint64_t budgetEnd64 = uint64_t(materialList.streamStart) + totalStripBudget;
        const size_t budgetEnd = size_t(std::min<uint64_t>(uint64_t(maxEnd), budgetEnd64));
        stripSearchLimit = std::min(stripSearchLimit, budgetEnd);
    }

    uint32_t totalVertices = 0;

    // SUBURB's actual resource 2786 has 713 VIF strips. Keep the independent
    // byte/vertex bounds below rather than truncating that resource at 512.
    for (uint32_t groupIndex = 0; groupIndex < 4096 && cursor < stripSearchLimit; ++groupIndex) {
        const bool allowBackward = groupIndex == 0u;
        size_t unpack = findUnpackNear(bytes, cursor, stripSearchLimit, 0x90u, allowBackward);
        if (unpack == SIZE_MAX) break;
        ParsedWorldStrip strip;
        if (!parseOneWorldVifStrip(bytes, unpack, stripSearchLimit, strip, false)) break;
        if (strip.vertices.empty()) break;
        if (unpack + strip.streamBytes > stripSearchLimit) break;
        totalVertices += uint32_t(strip.vertices.size());
        if (totalVertices > 250000u) break;
        strips.push_back(std::move(strip));
        cursor = unpack + strips.back().streamBytes;
    }
    if (strips.empty()) return false;

    uint32_t materialIndex = 0;
    uint32_t materialBudget = materialList.materials.empty() ? 0 : materialList.materials[0].stripByteBudget;
    uint32_t accumulatedBytes = 0;

    outMesh.sectorIndex = sectorIndex;
    outMesh.resourceIndex = resourceIndex;
    outMesh.rawOffset = rawOffset;
    outMesh.materialCount = uint32_t(materialList.materials.size());

    size_t vertexCount = 0;
    size_t triangleCount = 0;
    for (const ParsedWorldStrip& strip : strips) {
        vertexCount += strip.vertices.size();
        if (strip.vertices.size() >= 3u) triangleCount += strip.vertices.size() - 2u;
    }
    std::vector<CWorldMeshVertex>& meshVertices = outMesh.vertices;
    std::vector<CWorldMeshTriangle>& meshTriangles = outMesh.triangles;
    meshVertices.reserve(vertexCount);
    meshTriangles.reserve(triangleCount);

    for (const ParsedWorldStrip& strip : strips) {
        while (materialIndex + 1 < materialList.materials.size() && materialBudget > 0 && accumulatedBytes >= materialBudget) {
            materialIndex++;
            materialBudget = materialList.materials[materialIndex].stripByteBudget;
            accumulatedBytes = 0;
        }

        uint32_t textureId = 0xFFFFFFFFu;
        float uScale = 1.0f;
        float vScale = 1.0f;
        if (materialIndex < materialList.materials.size()) {
            textureId = materialList.materials[materialIndex].textureId;
            uScale = materialList.materials[materialIndex].uScale;
            vScale = materialList.materials[materialIndex].vScale;
        }

        uint32_t baseVertex = uint32_t(meshVertices.size());
        for (CWorldMeshVertex vertex : strip.vertices) {
            vertex.u *= uScale;
            vertex.v *= vScale;
            meshVertices.push_back(vertex);
        }

        if (strip.vertices.size() >= 3) {
            for (uint32_t index = 0; index + 2 < strip.vertices.size(); ++index) {
                CWorldMeshTriangle tri;
                if (index & 1u) {
                    tri.a = baseVertex + index + 1;
                    tri.b = baseVertex + index + 0;
                    tri.c = baseVertex + index + 2;
                } else {
                    tri.a = baseVertex + index + 0;
                    tri.b = baseVertex + index + 1;
                    tri.c = baseVertex + index + 2;
                }
                tri.textureId = textureId;
                meshTriangles.push_back(tri);
            }
        }

        accumulatedBytes += strip.streamBytes;
    }

    outMesh.bounds = MeshBounds(outMesh.vertices);
    return !outMesh.vertices.empty() && !outMesh.triangles.empty();
}

struct PspWorldGeometryLayout {
    uint32_t materialCount = 0;
    size_t materialBytes = 0;
    size_t verticesStart = 0;
    size_t vertexBytes = 0;
};

static bool readPspWorldGeometryLayout(const std::vector<uint8_t>& bytes, size_t start,
    size_t end, PspWorldGeometryLayout& layout) {
    layout = {};
    if (end > bytes.size() || start > end || end - start < 8u) return false;
    layout.materialCount = readU32(bytes, start);
    const float radius = readF32(bytes, start + 4u);
    if (!std::isfinite(radius) || radius < 0.0f || (radius != 0.0f) ||
        layout.materialCount > 4096u) return false;
    if (!layout.materialCount) return false;
    layout.materialBytes = 24u;
    if (size_t(layout.materialCount) * layout.materialBytes > end - start - 8u) return false;
    layout.verticesStart = start + 8u + size_t(layout.materialCount) * layout.materialBytes;
    for (uint32_t material = 0; material < layout.materialCount; ++material) {
        const size_t descriptor = start + 8u + size_t(material) * layout.materialBytes;
        const unsigned count = readU16(bytes, descriptor + 2u) & 0x7FFFu;
        const float uScale = halfToFloat(readU16(bytes, descriptor + 4u));
        const float vScale = halfToFloat(readU16(bytes, descriptor + 6u));
        const uint16_t slope = readU16(bytes, descriptor + 8u);
        if (count < 3u || !finiteReasonable(uScale, 4096.0f) || uScale == 0.0f ||
            !finiteReasonable(vScale, 4096.0f) || vScale == 0.0f ||
            (!std::isfinite(halfToFloat(slope)))) return false;
        if (layout.materialBytes == 24u) {
            const float extent = halfToFloat(readU16(bytes, descriptor + 10u));
            if (!std::isfinite(extent) || extent < 0.0f || (extent != 0.0f)) return false;
            for (size_t axis = 0; axis < 3u; ++axis)
                if (readI16(bytes, descriptor + 12u + axis * 2u) >
                    readI16(bytes, descriptor + 18u + axis * 2u)) return false;
        }
        layout.vertexBytes += size_t(count) * 10u;
        if (layout.vertexBytes > end - layout.verticesStart) return false;
    }
    return true;
}

static bool parsePspWorldOverlayMesh(const std::vector<uint8_t>& bytes, size_t rawOffset,
    size_t maxEnd, uint32_t sectorIndex, uint32_t resourceIndex, CWorldMesh& outMesh) {
    PspWorldGeometryLayout layout;
    if (!readPspWorldGeometryLayout(bytes, rawOffset, maxEnd, layout)) return false;
    CWorldMesh mesh;
    mesh.sectorIndex = sectorIndex;
    mesh.resourceIndex = resourceIndex;
    mesh.rawOffset = rawOffset;
    mesh.materialCount = layout.materialCount;
    mesh.emptyGeometry = layout.materialCount == 0u;
    mesh.vertices.reserve(layout.vertexBytes/10u);
    mesh.pspStrips.reserve(layout.materialCount);
    size_t cursor = layout.verticesStart;
    for (uint32_t material = 0; material < layout.materialCount; ++material) {
        const size_t descriptor = rawOffset+8u+size_t(material)*layout.materialBytes;
        const uint32_t texture = readU16(bytes, descriptor);
        const uint32_t count = readU16(bytes, descriptor+2u)&0x7FFFu;
        const float uScale = halfToFloat(readU16(bytes, descriptor+4u));
        const float vScale = halfToFloat(readU16(bytes, descriptor+6u));
        CWorldPspStripState state;
        const uint16_t slope = readU16(bytes, descriptor+8u);
        state.textureLodSlope = slope == 0x7C00u ? std::numeric_limits<float>::max() : halfToFloat(slope);
        state.cullBackFaces = (readU16(bytes, descriptor+2u) & 0x8000u) != 0;
        state.depthCenterOffset = state.cullBackFaces;
        mesh.pspStrips.push_back(state);
        const uint32_t first = uint32_t(mesh.vertices.size());
        for (uint32_t index = 0; index < count; ++index, cursor += 10u) {
            CWorldMeshVertex vertex;
            float* axes[] = {&vertex.x, &vertex.y, &vertex.z};
            for (size_t axis = 0; axis < 3u; ++axis) {
                const int16_t position = readI16(bytes, cursor+4u+axis*2u);
                if (layout.materialBytes == 24u &&
                    (position < readI16(bytes, descriptor+12u+axis*2u) ||
                     position > readI16(bytes, descriptor+18u+axis*2u))) return false;
                *axes[axis] = float(position)/32768.0f;
            }
            vertex.u = float(bytes[cursor])*uScale/128.0f;
            vertex.v = float(bytes[cursor+1u])*vScale/128.0f;
            const auto color = GraphicsDecode5551(readU16(bytes, cursor+2u), eGraphicsPlatform::Psp);
            vertex.red=color[0]; vertex.green=color[1]; vertex.blue=color[2]; vertex.alpha=color[3];
            vertex.hasPrelight=true;
            mesh.vertices.push_back(vertex);
        }
        for (uint32_t index = 0; index+2u < count; ++index) {
            CWorldMeshTriangle triangle;
            triangle.a = first+index+(index&1u);
            triangle.b = first+index+1u-(index&1u);
            triangle.c = first+index+2u;
            triangle.textureId = texture;
            triangle.pspStripIndex = material;
            mesh.triangles.push_back(triangle);
        }
    }
    mesh.bounds = MeshBounds(mesh.vertices);
    outMesh = std::move(mesh);
    return true;
}

static bool parseWorldOverlayMeshNear(
    const std::vector<uint8_t>& bytes,
    size_t rawOffset,
    size_t maxEnd,
    uint32_t sectorIndex,
    uint32_t resourceIndex,
    CWorldMesh& outMesh,
    size_t& descriptorOffset
) {
    descriptorOffset = rawOffset;

    if (parsePspWorldOverlayMesh(bytes, rawOffset, maxEnd, sectorIndex, resourceIndex, outMesh)) return true;
    if (parseWorldOverlayMesh(bytes, rawOffset, maxEnd, sectorIndex, resourceIndex, outMesh)) return true;
    size_t searchEnd = std::min(maxEnd, rawOffset + 0x180u);
    for (size_t offset = alignUp4Size(rawOffset + 4u); offset + 4u <= searchEnd; offset += 4u) {
        if (!parseWorldOverlayMesh(bytes, offset, maxEnd, sectorIndex, resourceIndex, outMesh)) continue;
        descriptorOffset = offset;
        return true;
    }
    return false;
}

static uint32_t directTextureSwizzlePs2Index(int x, int y, int logw) {
    uint32_t nx = uint32_t(x & 7) ^ (uint32_t(((y >> 1) ^ (y >> 2)) << 2));
    nx = (nx & 7) | (uint32_t((x >> 1) & ~7));
    uint32_t ny = uint32_t(y & 1) | uint32_t((y >> 1) & ~1);
    uint32_t n = uint32_t((y >> 1) & 1) | (uint32_t((x >> 3) & 1) << 1);
    return n | (nx << 2) | (ny << uint32_t(logw - 1 + 2));
}

static int directTextureLog2Width(int width) {
    int logw = 0;
    int value = 1;
    while (value < width) {
        value <<= 1;
        ++logw;
    }
    return logw;
}

static std::vector<uint8_t> directTextureExpandNibblesLoFirst(const uint8_t* bytes, size_t byteCount, size_t pixelCount) {
    std::vector<uint8_t> indices(pixelCount, 0);
    for (size_t i = 0; i < pixelCount; ++i) {
        if (i / 2 >= byteCount) break;
        uint8_t b = bytes[i / 2];
        indices[i] = (i & 1) ? uint8_t(b >> 4) : uint8_t(b & 0x0F);
    }
    return indices;
}

static std::vector<uint8_t> directTextureUnswizzlePs2Indices(const std::vector<uint8_t>& indices, int width, int height) {
    std::vector<uint8_t> out(size_t(width) * size_t(height), 0);
    if (indices.empty()) return out;
    int logw = directTextureLog2Width(width);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            uint32_t source = directTextureSwizzlePs2Index(x, y, logw);
            out[size_t(y) * size_t(width) + size_t(x)] = indices[source % indices.size()];
        }
    }
    return out;
}

struct CDirectTextureLayout {
    size_t dataStart = 0;
    size_t rasterBytes = 0;
    size_t paletteBytes = 0;
    size_t paletteOffset = 0;
    int width = 0;
    int height = 0;
    int bpp = 0;
    bool swizzled = false;
    unsigned mipCount = 1;
    uint8_t swizzleMask = 0;
    CPspTextureLayout psp;
};

static bool directPaletteLooksUseful(const std::vector<uint8_t>& bytes, size_t paletteStart, size_t paletteBytes) {
    if (paletteBytes == 0) return true;
    if (paletteStart + paletteBytes > bytes.size()) return false;

    uint32_t first = readU32(bytes, paletteStart);
    int meaningful = 0;
    int varied = 0;

    for (size_t offset = 0; offset + 4 <= paletteBytes; offset += 4) {
        uint32_t value = readU32(bytes, paletteStart + offset);
        if (value != 0x00000000u && value != 0xAAAAAAAAu && value != 0xCCCCCCCCu && value != 0xFFFFFFFFu) {
            meaningful++;
        }
        if (value != first) {
            varied++;
        }
    }

    // This deliberately rejects filler/padding blobs that matched the small
    // direct-texture header pattern by accident and showed up as coloured lines.
    return meaningful >= 2 && varied >= 2;
}

static bool directRasterLooksUseful(const std::vector<uint8_t>& bytes, size_t rasterStart, size_t rasterBytes) {
    if (rasterBytes == 0) return false;
    if (rasterStart + rasterBytes > bytes.size()) return false;

    uint8_t first = bytes[rasterStart];
    int nonPad = 0;
    int varied = 0;
    size_t sampleBytes = std::min<size_t>(rasterBytes, 4096);

    for (size_t offset = 0; offset < sampleBytes; ++offset) {
        uint8_t value = bytes[rasterStart + offset];
        if (value != 0x00 && value != 0xAA && value != 0xCC && value != 0xFF) nonPad++;
        if (value != first) varied++;
    }

    return nonPad > 0 || varied > 0;
}

static bool resolveDirectTextureLayout(
    const std::vector<uint8_t>& bytes,
    size_t addr,
    size_t baseStart,
    size_t baseEnd,
    CDirectTextureLayout& outLayout,
    bool omittedWorldHeader = false
) {
    if (baseEnd > bytes.size()) baseEnd = bytes.size();
    outLayout = {};
    if (addr < baseStart || addr > baseEnd || baseEnd - addr < 8u || (addr & 3u)) return false;
    const uint32_t compactFlags = readU32(bytes, addr);
    const unsigned pspFormat = compactFlags & 7u;
    if ((pspFormat == 4u || pspFormat == 5u) && ((((compactFlags >> 16u) & 15u) == 2u && !(compactFlags & 0xFFE00000u)))) {
        // The GE address is aligned. VCS uses its low nibble for world UV modes.
        const uint32_t pointer = readU32(bytes, addr + 4u) & ~15u;
        if (pointer < (omittedWorldHeader ? 0x20u : 1u)) return false;
        const uint64_t dataOffset = uint64_t(baseStart) + pointer - (omittedWorldHeader ? 0x20u : 0u);
        if ((dataOffset < addr + 8u) || dataOffset < baseStart ||
            dataOffset > baseEnd || (dataOffset & 15u)) return false;
        const uint32_t flags = compactFlags;
        if (!ResolvePspCompactTextureLayout(size_t(dataOffset), flags,
                baseEnd, outLayout.psp)) return false;
        outLayout.dataStart = outLayout.psp.dataOffset;
        outLayout.rasterBytes = outLayout.psp.pixelBytes;
        outLayout.paletteBytes = outLayout.psp.bpp == 4u ? 64u : 1024u;
        outLayout.paletteOffset = outLayout.psp.paletteOffset - outLayout.psp.dataOffset;
        outLayout.width = outLayout.psp.width;
        outLayout.height = outLayout.psp.height;
        outLayout.bpp = int(outLayout.psp.bpp);
        outLayout.swizzled = outLayout.psp.swizzled;
        return true;
    }

    const size_t headerBytes = 16u;
    if (addr < baseStart || addr + headerBytes > baseEnd || (addr & 3u) != 0) return false;
    if (readU32(bytes, addr + 0) != 0xCCCCCCCCu) return false;

    uint16_t widthHalf = readU16(bytes, addr + 4);
    uint16_t formatFlags = readU16(bytes, addr + 6);
    uint32_t dataPointer = readU32(bytes, addr + (8u));
    uint32_t rasterFlags = readU32(bytes, addr + (12u));

    uint16_t lowFlag = formatFlags & 0x00FFu;
    uint16_t highFlag = formatFlags & 0xFF00u;
    if (lowFlag != 0x25u && lowFlag != 0x45u) return false;
    if ((highFlag & 0xC000u) != 0xC000u) return false;

    int logw = int(rasterFlags & 0x3Fu);
    int logh = int((rasterFlags >> 6) & 0x3Fu);
    int depth = int((rasterFlags >> 12) & 0x3Fu);
    int mipmaps = int((rasterFlags >> 20) & 0x0Fu);
    int swizzleMask = int((rasterFlags >> 24) & 0xFFu);

    if (logw < 1 || logh < 1 || logw > 12 || logh > 12) return false;
    if (depth != 4 && depth != 8 && depth != 16 && depth != 32) return false;
    if (mipmaps > 8) return false;

    int width = 1 << logw;
    int height = 1 << logh;
    if (width <= 0 || height <= 0 || width > 2048 || height > 2048) return false;
    if (depth == 4 && widthHalf != 0 && width != int(widthHalf) && width != int(widthHalf) * 2) return false;

    size_t pixelCount = size_t(width) * size_t(height);
    size_t rasterBytes = (pixelCount * size_t(depth) + 7u) / 8u;
    size_t paletteBytes = depth == 4 ? 64 : depth == 8 ? 1024 : 0;
    // PS2 stores all mip levels before the CLUT.
    // A zero mip count is retained for authored single-level resources.
    size_t paletteOffset = 0u;
    for (int level = 0; level < std::max(1, mipmaps); ++level) {
        const size_t pixels = size_t(std::max(1, width >> level)) * size_t(std::max(1, height >> level));
        paletteOffset += (pixels * size_t(depth) + 7u) / 8u;
    }
    if (paletteOffset < rasterBytes) return false;

    struct DirectTextureDataCandidate {
        size_t offset = 0;
        bool pointerBacked = false;
    };
    std::vector<DirectTextureDataCandidate> candidates;
    auto addCandidate = [&](size_t value, bool pointerBacked) {
        for (const DirectTextureDataCandidate& existing : candidates) {
            if (existing.offset == value) return;
        }
        candidates.push_back({value, pointerBacked});
    };

    if (dataPointer != 0) {
        // AERA stores this pointer relative to the AERA chunk base.  Master LVZ
        // direct textures usually store an absolute decompressed-LVZ offset.
        // A pointer-backed raster is allowed to be a single palette index across
        // the entire image.  Zero-filled indexed rasters are valid solid-colour
        // textures; rejecting them made newly-added emissive/blank textures
        // impossible to rediscover after insertion.
        if (omittedWorldHeader) {
            if (dataPointer >= 0x20u) addCandidate(baseStart + size_t(dataPointer) - 0x20u, true);
        } else {
            addCandidate(baseStart + size_t(dataPointer), true);
        }
    }
    addCandidate(addr + headerBytes, false);

    for (const DirectTextureDataCandidate& candidate : candidates) {
        const size_t dataStart = candidate.offset;
        if (dataStart < addr + headerBytes) continue;
        if (dataStart < baseStart || dataStart + paletteOffset + paletteBytes > baseEnd) continue;
        if (!candidate.pointerBacked && !directRasterLooksUseful(bytes, dataStart, rasterBytes)) continue;
        if (!candidate.pointerBacked && !directPaletteLooksUseful(bytes, dataStart + paletteOffset, paletteBytes)) continue;

        outLayout.dataStart = dataStart;
        outLayout.rasterBytes = rasterBytes;
        outLayout.paletteBytes = paletteBytes;
        outLayout.paletteOffset = paletteOffset;
        outLayout.width = width;
        outLayout.height = height;
        outLayout.bpp = depth;
        outLayout.swizzled = (swizzleMask & 1) != 0;
        outLayout.mipCount = unsigned(std::max(1, mipmaps));
        outLayout.swizzleMask = uint8_t(swizzleMask);
        return true;
    }

    return false;
}

static bool looksLikeDirectLvzTextureCandidate(
    const std::vector<uint8_t>& bytes,
    size_t addr,
    size_t baseStart,
    size_t baseEnd
) {
    CDirectTextureLayout layout;
    return resolveDirectTextureLayout(bytes, addr, baseStart, baseEnd, layout);
}

template<class Image> static void writeDirectTexturePixel(
    Image& outTexture,
    int x,
    int y,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t a
) {
    int width = outTexture.width;
    int height = outTexture.height;
    if (x < 0 || y < 0 || x >= width || y >= height) return;
    size_t dst = size_t(y) * size_t(width) + size_t(x);
    outTexture.rgba[dst * 4 + 0] = r;
    outTexture.rgba[dst * 4 + 1] = g;
    outTexture.rgba[dst * 4 + 2] = b;
    outTexture.rgba[dst * 4 + 3] = uint8_t(std::min(255u, unsigned(a) * 255u / 128u));
    outTexture.ps2Alpha[dst] = a;
}

template<bool packedNibbles, bool swizzled> static void decodeDirectIndexedTextureMip(
    const std::vector<uint8_t>& bytes,
    size_t dataStart,
    const std::array<std::array<uint8_t, 4>, 256>& palette,
    const std::array<uint8_t, 256>& rawAlpha,
    RgbaMipLevel& mip
) {
    const size_t width = size_t(mip.width);
    const size_t pixelCount = width * size_t(mip.height);
    const int logWidth = directTextureLog2Width(mip.width);
    const uint8_t* raster = bytes.data() + dataStart;
    uint8_t* rgba = mip.rgba.data();
    uint8_t* alpha = mip.ps2Alpha.data();
    for (int y = 0; y < mip.height; ++y) {
        const size_t destinationRow = size_t(y) * width;
        for (int x = 0; x < mip.width; ++x) {
            size_t source = size_t(y) * width + size_t(x);
            if constexpr (swizzled) {
                source = directTextureSwizzlePs2Index(x, y, logWidth) & (pixelCount - 1u);
            }
            uint8_t index;
            if constexpr (packedNibbles) {
                index = uint8_t((raster[source / 2u] >> ((source & 1u) * 4u)) & 15u);
            } else {
                index = raster[source];
            }
            const size_t destination = destinationRow + size_t(x);
            std::copy_n(palette[index].data(), 4u, rgba + destination * 4u);
            alpha[destination] = rawAlpha[index];
        }
    }
}

static bool decodeDirectTexture(
    const std::vector<uint8_t>& bytes,
    size_t addr,
    size_t baseStart,
    size_t baseEnd,
    CDirectTextureResource& outTexture,
    bool omittedWorldHeader = false
) {
    CDirectTextureLayout layout;
    if (!resolveDirectTextureLayout(bytes, addr, baseStart, baseEnd, layout, omittedWorldHeader)) return false;

    outTexture.mipLevels.clear();
    outTexture.ps2Alpha.clear();
    outTexture.ps2FiveBitColor = false;
    outTexture.pspWorldUvModes = 0;
    outTexture.pspClampU = false;
    outTexture.pspClampV = false;
    if (layout.psp.width) {
        RgbaImage image = DecodePspTexture(bytes, layout.psp);
        if (image.rgba.empty()) return false;
        outTexture.headerOffset = uint32_t(addr);
        outTexture.dataOffset = uint32_t(layout.dataStart);
        outTexture.rasterFlags = readU32(bytes, addr);
        outTexture.widthHalf = 0;
        outTexture.formatFlags = 0;
        outTexture.width = image.width;
        outTexture.height = image.height;
        outTexture.bpp = layout.bpp;
        outTexture.storageBytes = uint32_t(layout.psp.storageBytes);
        outTexture.pspRaster = image.pspRaster;
        outTexture.pspWorldUvModes = uint8_t(readU32(bytes, addr + 4u) & 15u);
        outTexture.pspClampU = image.pspClampU;
        outTexture.pspClampV = image.pspClampV;
        outTexture.rgba = std::move(image.rgba);
        outTexture.mipLevels = std::move(image.mipLevels);
        return true;
    }

    uint16_t widthHalf = readU16(bytes, addr + 4);
    uint16_t formatFlags = readU16(bytes, addr + 6);
    uint32_t rasterFlags = readU32(bytes, addr + (12u));

    outTexture.headerOffset = uint32_t(addr);
    outTexture.dataOffset = uint32_t(layout.dataStart);
    outTexture.rasterFlags = rasterFlags;
    outTexture.widthHalf = widthHalf;
    outTexture.formatFlags = formatFlags;
    outTexture.width = layout.width;
    outTexture.height = layout.height;
    outTexture.bpp = layout.bpp;
    outTexture.storageBytes = uint32_t(layout.paletteOffset + layout.paletteBytes);
    outTexture.pspRaster = false;
    outTexture.mipLevels.reserve(layout.mipCount - 1u);
    size_t dataStart = layout.dataStart;
    const size_t paletteStart = layout.dataStart + layout.paletteOffset;
    std::array<std::array<uint8_t, 4>, 256> palette{};
    std::array<uint8_t, 256> rawAlpha{};
    const size_t paletteCount = layout.bpp == 4 ? 16u : layout.bpp == 8 ? 256u : 0u;
    for (size_t index = 0; index < paletteCount; ++index) {
        const size_t nativeIndex = layout.bpp == 8
            ? (index & 0xE7u) | ((index & 0x08u) << 1u) | ((index & 0x10u) >> 1u)
            : index;
        const size_t source = paletteStart + nativeIndex * 4u;
        const uint8_t alpha = bytes[source + 3u];
        palette[index] = {bytes[source], bytes[source + 1u], bytes[source + 2u],
            uint8_t(std::min(255u, unsigned(alpha) * 255u / 128u))};
        rawAlpha[index] = alpha;
    }
    for (unsigned level = 0; level < layout.mipCount; ++level) {
        RgbaMipLevel mip;
        mip.width = std::max(1, layout.width >> level);
        mip.height = std::max(1, layout.height >> level);
        const size_t pixelCount = size_t(mip.width) * size_t(mip.height);
        const size_t rasterBytes = (pixelCount * size_t(layout.bpp) + 7u) / 8u;
        const bool swizzled = (unsigned(layout.swizzleMask) & (1u << level)) != 0;
        mip.rgba.resize(pixelCount * 4u);
        mip.ps2Alpha.resize(pixelCount);
        if (layout.bpp == 4) {
            if (swizzled) decodeDirectIndexedTextureMip<true, true>(bytes, dataStart, palette, rawAlpha, mip);
            else decodeDirectIndexedTextureMip<true, false>(bytes, dataStart, palette, rawAlpha, mip);
        } else if (layout.bpp == 8) {
            if (swizzled) decodeDirectIndexedTextureMip<false, true>(bytes, dataStart, palette, rawAlpha, mip);
            else decodeDirectIndexedTextureMip<false, false>(bytes, dataStart, palette, rawAlpha, mip);
        } else if (layout.bpp == 16) {
            mip.ps2FiveBitColor = true;
            for (int y = 0; y < mip.height; ++y) {
                for (int x = 0; x < mip.width; ++x) {
                    const size_t source = dataStart + (size_t(y) * size_t(mip.width) + size_t(x)) * 2u;
                    const uint16_t value = readU16(bytes, source);
                    writeDirectTexturePixel(mip, x, y,
                        uint8_t((value & 31u) * 255u / 31u),
                        uint8_t(((value >> 5u) & 31u) * 255u / 31u),
                        uint8_t(((value >> 10u) & 31u) * 255u / 31u),
                        value & 0x8000u ? 128u : 0u);
                }
            }
        } else if (layout.bpp == 32) {
            for (int y = 0; y < mip.height; ++y) {
                for (int x = 0; x < mip.width; ++x) {
                    const size_t source = dataStart + (size_t(y) * size_t(mip.width) + size_t(x)) * 4u;
                    writeDirectTexturePixel(mip, x, y,
                        bytes[source], bytes[source + 1u], bytes[source + 2u], bytes[source + 3u]);
                }
            }
        } else return false;
        if (level == 0) {
            outTexture.rgba = std::move(mip.rgba);
            outTexture.ps2Alpha = std::move(mip.ps2Alpha);
            outTexture.ps2FiveBitColor = mip.ps2FiveBitColor;
        } else outTexture.mipLevels.push_back(std::move(mip));
        dataStart += rasterBytes;
    }
    return true;
}

static bool decodeLegacyTextureReference(
    const std::vector<uint8_t>& bytes,
    size_t start,
    size_t end,
    CDirectTextureResource& outTexture
) {
    if (end > bytes.size()) end = bytes.size();
    if (start + 64 >= end || end - start > 32u * 1024u * 1024u) return false;
    size_t indexBytes = end - start - 64u;
    size_t pixels = indexBytes * 2u;
    int chosenW = 0, chosenH = 0;
    const int dims[] = {16, 32, 64, 128, 256, 512, 1024};
    for (int width : dims) {
        if (pixels % size_t(width) != 0) continue;
        size_t height = pixels / size_t(width);
        if (height > 1024) continue;
        bool supportedHeight = std::find(std::begin(dims), std::end(dims), int(height)) != std::end(dims);
        if (!supportedHeight) continue;
        if (chosenW == 0 || std::abs(width - int(height)) < std::abs(chosenW - chosenH)) {
            chosenW = width;
            chosenH = int(height);
        }
    }
    if (chosenW <= 0 || chosenH <= 0) return false;
    if (!directRasterLooksUseful(bytes, start, indexBytes) || !directPaletteLooksUseful(bytes, end - 64u, 64u)) return false;

    std::vector<uint8_t> indices = directTextureExpandNibblesLoFirst(bytes.data() + start, indexBytes, pixels);
    indices = directTextureUnswizzlePs2Indices(indices, chosenW, chosenH);
    outTexture.headerOffset = uint32_t(start);
    outTexture.dataOffset = uint32_t(start);
    outTexture.width = chosenW;
    outTexture.height = chosenH;
    outTexture.bpp = 4;
    outTexture.legacyRaw4bpp = true;
    outTexture.mipLevels.clear();
    outTexture.ps2FiveBitColor = false;
    outTexture.ps2Alpha.resize(size_t(chosenW) * size_t(chosenH));
    outTexture.rgba.assign(size_t(chosenW) * size_t(chosenH) * 4u, 255);
    size_t palette = end - 64u;
    for (int y = 0; y < chosenH; ++y) {
        for (int x = 0; x < chosenW; ++x) {
            size_t pixel = size_t(y) * size_t(chosenW) + size_t(x);
            size_t pal = palette + size_t(indices[pixel] & 0x0Fu) * 4u;
            writeDirectTexturePixel(outTexture, x, y,
                bytes[pal], bytes[pal + 1], bytes[pal + 2], bytes[pal + 3]);
        }
    }
    return true;
}

}

void CArchiveBrowser::clear() {
    nativeScenery = false;
    currentImgPath.clear();
    currentLvzPath.clear();
    currentImgSize = 0;
    currentLevelSummary.clear();
    worldPacketError.clear();
    currentImgKind = eImgKind::None;
    currentLvzBytes.clear();
    currentImgBytes.clear();
    archiveEntries.clear();
    ++worldViewerRevision;
    worldPlacements.clear();
    warehouseRows.clear();
    worldSectors.clear();
    compiledSectorLod=false;
    worldBuildingSwaps.clear();
    placementConditions.clear();
    decodedWorldMeshKeys.clear();
    resetBuildingSwaps();
    worldMeshCache.clear();
    masterMeshResourceIdCache.clear();
    directTextureCache.clear();
    imgResourceRowCache.clear();
    resourceResolutionCache.clear();
    archiveNameOverrides.clear();
    masterResourceNameOverrides.clear();
    verifiedWorldResourceNames.clear();
}

bool CArchiveBrowser::readWholeFile(const std::wstring& path, std::vector<uint8_t>& outBytes, std::string& errorMessage) const {
    FILE* file = nullptr;
#ifdef _WIN32
    if (_wfopen_s(&file, path.c_str(), L"rb") != 0 || file == nullptr) {
        errorMessage = "Could not open file.";
        return false;
    }
    if (_fseeki64(file, 0, SEEK_END) != 0) {
        fclose(file);
        errorMessage = "Could not seek file.";
        return false;
    }
    const __int64 signedFileSize = _ftelli64(file);
    if (signedFileSize < 0 || _fseeki64(file, 0, SEEK_SET) != 0) {
        fclose(file);
        errorMessage = "Could not read file size.";
        return false;
    }
    const uint64_t fileSize = static_cast<uint64_t>(signedFileSize);
#else
    file = fopen(std::filesystem::path(path).u8string().c_str(), "rb");
    if (file == nullptr) {
        errorMessage = "Could not open file.";
        return false;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        errorMessage = "Could not seek file.";
        return false;
    }
    const long signedFileSize = ftell(file);
    if (signedFileSize < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        errorMessage = "Could not read file size.";
        return false;
    }
    const uint64_t fileSize = static_cast<uint64_t>(signedFileSize);
#endif

    if (fileSize > REVCS_MAX_ARCHIVE_FILE_BYTES || fileSize > uint64_t((std::numeric_limits<size_t>::max)())) {
        fclose(file);
        errorMessage = "File is too large to load safely.";
        return false;
    }

    outBytes.assign(static_cast<size_t>(fileSize), uint8_t(0));
    if (!outBytes.empty()) {
        const size_t readCount = fread(outBytes.data(), 1, outBytes.size(), file);
        if (readCount != outBytes.size()) {
            fclose(file);
            outBytes.clear();
            errorMessage = "Could not read complete file.";
            return false;
        }
    }

    fclose(file);
    return true;
}

bool CArchiveBrowser::inflateLvzBytes(
    const std::vector<uint8_t>& packed,
    std::vector<uint8_t>& unpacked,
    std::string& errorMessage
) const {
    unpacked.clear();
    errorMessage.clear();
    if (packed.empty()) {
        errorMessage = "LVZ is empty.";
        return false;
    }

    if (packed.size() >= 4 &&
        packed[0] == 'D' && packed[1] == 'L' && packed[2] == 'R' && packed[3] == 'W') {
        if (packed.size() > REVCS_MAX_LVZ_INFLATED_BYTES) {
            errorMessage = "LVZ is too large (1 GiB limit).";
            return false;
        }
        unpacked = packed;
        return true;
    }

    auto hasZlibHeader = [&packed](size_t offset) {
        if (offset > packed.size() || packed.size() - offset < 2) return false;
        const unsigned cmf = packed[offset];
        const unsigned flg = packed[offset + 1];
        return (cmf & 0x0Fu) == 8u && (cmf >> 4u) <= 7u &&
               ((cmf << 8u) | flg) % 31u == 0u;
    };

    size_t startOffset = 0;
    if (!hasZlibHeader(0)) {
        if (hasZlibHeader(4)) {
            startOffset = 4;
        } else {
            errorMessage = "LVZ has no valid zlib header. The file may be damaged or not an LVZ.";
            return false;
        }
    }

    z_stream stream = {};
    int status = inflateInit(&stream);
    if (status != Z_OK) {
        errorMessage = "Couldn't start the LVZ decompressor (" + std::to_string(status) + ").";
        return false;
    }

    std::array<uint8_t, 65536> buffer{};
    size_t inputOffset = startOffset;
    while (status != Z_STREAM_END) {
        if (stream.avail_in == 0u && inputOffset < packed.size()) {
            const size_t available = packed.size() - inputOffset;
            const size_t feed = std::min<size_t>(available, (std::numeric_limits<uInt>::max)());
            stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(packed.data() + inputOffset));
            stream.avail_in = static_cast<uInt>(feed);
            inputOffset += feed;
        }

        stream.next_out = reinterpret_cast<Bytef*>(buffer.data());
        stream.avail_out = static_cast<uInt>(buffer.size());
        const uLong previousInput = stream.total_in;
        const uLong previousOutput = stream.total_out;
        status = inflate(&stream, Z_NO_FLUSH);

        const size_t produced = buffer.size() - size_t(stream.avail_out);
        if (produced != 0u) {
            if (produced > REVCS_MAX_LVZ_INFLATED_BYTES ||
                unpacked.size() > REVCS_MAX_LVZ_INFLATED_BYTES - produced) {
                inflateEnd(&stream);
                unpacked.clear();
                errorMessage = "LVZ is too large after unpacking (1 GiB limit).";
                return false;
            }
            unpacked.insert(unpacked.end(), buffer.data(), buffer.data() + produced);
        }

        if (status != Z_OK && status != Z_STREAM_END) {
            const std::string detail = stream.msg ? stream.msg : zError(status);
            const size_t failedAt = inputOffset - size_t(stream.avail_in);
            inflateEnd(&stream);
            unpacked.clear();
            errorMessage = "Can't unpack LVZ at byte " + std::to_string(failedAt) +
                " (zlib " + std::to_string(status) + ": " + detail + ").";
            return false;
        }

        const bool advanced = stream.total_in != previousInput || stream.total_out != previousOutput;
        if (status != Z_STREAM_END && !advanced && stream.avail_in == 0u && inputOffset == packed.size()) {
            inflateEnd(&stream);
            unpacked.clear();
            errorMessage = "LVZ ended before it was fully unpacked. Check the original file.";
            return false;
        }
    }

    inflateEnd(&stream);
    if (unpacked.empty()) {
        errorMessage = "LVZ is empty after unpacking.";
        return false;
    }
    return true;
}

bool CArchiveBrowser::autoFindCompanionImgForLvz(const std::wstring& lvzPath, std::wstring& outImgPath) {
    std::error_code ec;
    std::filesystem::path lvz(lvzPath);
    std::filesystem::path folder = lvz.parent_path();
    std::wstring stem = lvz.stem().wstring();

    std::vector<std::filesystem::path> candidates;
    candidates.push_back(folder / (stem + L".img"));
    candidates.push_back(folder / (stem + L".IMG"));
    for (const auto& base : {folder, folder.parent_path(), folder.parent_path().parent_path()}) {
        if (base.empty()) continue;
        for (const wchar_t* imageFolder : {L"IMG", L"img", L"IMAGES", L"images"}) {
            candidates.push_back(base / imageFolder / (stem + L".img"));
            candidates.push_back(base / imageFolder / (stem + L".IMG"));
        }
    }

    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate, ec) && std::filesystem::is_regular_file(candidate, ec)) {
            outImgPath = candidate.wstring();
            return true;
        }
    }

    for (const auto& item : std::filesystem::directory_iterator(folder, ec)) {
        if (ec) break;
        if (!item.is_regular_file(ec)) continue;
        if (getExtensionLower(item.path().wstring()) == L".img") {
            if (lowerWide(item.path().stem().wstring()) == lowerWide(stem)) {
                outImgPath = item.path().wstring();
                return true;
            }
        }
    }

    std::filesystem::path renamedMatch;
    const auto canonical=AreaStem(stem);
    if(canonical==L"mainla"||canonical==L"beach"||canonical==L"mall") {
        ec.clear();
        for(const auto& item:std::filesystem::directory_iterator(folder,ec)) {
            if(ec)break;
            if(!item.is_regular_file(ec)||getExtensionLower(item.path().wstring())!=L".img")continue;
            if(AreaStem(item.path().stem().wstring())!=canonical)continue;
            if(!renamedMatch.empty())return false;
            renamedMatch=item.path();
        }
        if(!renamedMatch.empty()) {outImgPath=renamedMatch.wstring();return true;}
    }
    return false;
}

bool CArchiveBrowser::autoFindCompanionLvzForImg(const std::wstring& imgPath, std::wstring& outLvzPath) {
    std::error_code ec;
    std::filesystem::path img(imgPath);
    std::filesystem::path folder = img.parent_path();
    std::wstring stem = img.stem().wstring();

    std::vector<std::filesystem::path> candidates;
    candidates.push_back(folder / (stem + L".lvz"));
    candidates.push_back(folder / (stem + L".LVZ"));
    for (const auto& base : {folder, folder.parent_path(), folder.parent_path().parent_path()}) {
        if (base.empty()) continue;
        for (const wchar_t* lvzFolder : {L"LVZ", L"lvz", L"LEVELS", L"levels"}) {
            candidates.push_back(base / lvzFolder / (stem + L".lvz"));
            candidates.push_back(base / lvzFolder / (stem + L".LVZ"));
        }
    }

    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate, ec) && std::filesystem::is_regular_file(candidate, ec)) {
            outLvzPath = candidate.wstring();
            return true;
        }
    }

    for (const auto& item : std::filesystem::directory_iterator(folder, ec)) {
        if (ec) break;
        if (!item.is_regular_file(ec)) continue;
        if (getExtensionLower(item.path().wstring()) == L".lvz") {
            if (lowerWide(item.path().stem().wstring()) == lowerWide(stem)) {
                outLvzPath = item.path().wstring();
                return true;
            }
        }
    }

    const auto canonical=AreaStem(stem);
    std::filesystem::path renamedMatch;
    if(canonical==L"mainla"||canonical==L"beach"||canonical==L"mall") {
        ec.clear();
        for(const auto& item:std::filesystem::directory_iterator(folder,ec)) {
            if(ec)break;
            if(!item.is_regular_file(ec)||getExtensionLower(item.path().wstring())!=L".lvz")continue;
            if(AreaStem(item.path().stem().wstring())!=canonical)continue;
            if(!renamedMatch.empty())return false;
            renamedMatch=item.path();
        }
        if(!renamedMatch.empty()) {outLvzPath=renamedMatch.wstring();return true;}
    }
    return false;
}

void CArchiveBrowser::buildDirectTexturesFromLvz() {
    directTextureCache.clear();

    const char* standaloneTextureExtension = ".xtx";

    std::set<TextureStorageKey> seenHeaders;
    std::set<std::pair<TextureStorageKey,int32_t>> seenBindings;
    std::map<TextureStorageKey,size_t> decodedHeaders;
    std::vector<std::pair<int32_t, uint32_t>> legacyTextureReferences;
    std::vector<uint32_t> masterAllocationStarts;
    size_t masterTextureDataEnd = currentLvzBytes.size();

    // Deduplicate each raster before retaining it, bounding peak decode memory.
    std::map<size_t, std::vector<size_t>> rastersByHash;
    const auto internRaster = [&](CDirectTextureResource& texture) {
        const auto& pixels = std::as_const(texture).rgba;
        if (pixels.empty()) return;
        const size_t hash = std::hash<std::string_view>{}(std::string_view(
            reinterpret_cast<const char*>(pixels.data()), pixels.size()));
        auto& candidates = rastersByHash[hash];
        for (const size_t previous : candidates) {
            const auto& existing = std::as_const(directTextureCache)[previous];
            if (SameDirectTextureImage(texture, existing)) {
                texture.rgba = existing.rgba;
                texture.mipLevels = existing.mipLevels;
                texture.ps2Alpha = existing.ps2Alpha;
                return;
            }
        }
        candidates.push_back(directTextureCache.size());
    };

    auto appendTexture = [&](const std::vector<uint8_t>& bytes, size_t offset, size_t baseStart, size_t baseEnd,
                             const char* prefix, int32_t materialId, const char* source,
                             int32_t scopeCellX = 0, int32_t scopeCellY = 0, bool hasScopeCell = false, bool omittedWorldHeader = false) {
        const auto key=VcsTextureStorageKey(&bytes==&currentImgBytes,baseStart,offset);
        if (materialId >= 0) {
            if (seenBindings.find({key, materialId}) != seenBindings.end()) return;
        } else if (seenHeaders.find(key) != seenHeaders.end()) {
            return;
        }

        CDirectTextureResource texture;
        const auto decoded = decodedHeaders.find(key);
        if (decoded != decodedHeaders.end()) texture = directTextureCache[decoded->second];
        else if (!decodeDirectTexture(bytes, offset, baseStart, baseEnd, texture, omittedWorldHeader)) return;

        texture.index = uint32_t(directTextureCache.size());
        texture.materialId = materialId;
        texture.storedInImg = (&bytes == &currentImgBytes);
        texture.baseOffset = uint32_t(baseStart);
        texture.scopeCellX = scopeCellX;
        texture.scopeCellY = scopeCellY;
        texture.hasScopeCell = hasScopeCell;
        texture.source = source != nullptr ? source : "scan";
        if (materialId >= 0) texture.name = "texture" + std::to_string(materialId) + standaloneTextureExtension;
        else texture.name = "texture" + std::to_string(texture.index) + standaloneTextureExtension;

        if (decoded == decodedHeaders.end()) internRaster(texture);
        directTextureCache.push_back(std::move(texture));
        decodedHeaders.emplace(key,directTextureCache.size()-1u);
        seenHeaders.insert(key);
        if (materialId >= 0) seenBindings.insert({key, materialId});
    };

    // Retail master WRLD Resource[] recovery.  The Resource[] count is stored
    // after the game-specific sector directory; +0x14 is the relocation-entry
    // count and must not be used as a resource count.
    CMasterResourceTableInfo masterTableInfo;
    if (locateMasterResourceTable(currentLvzBytes, masterTableInfo)) {
        const uint32_t table = masterTableInfo.tableOffset;
        const uint32_t count = masterTableInfo.count;
        const uint32_t stride = masterTableInfo.stride;
        masterTextureDataEnd = masterTableInfo.dataEnd;

        for (uint32_t i = 0; i < count; ++i) {
            const size_t row = size_t(table) + size_t(i) * stride;
            const uint32_t pointer = readWorldPointer(currentLvzBytes, row);
            if (pointer < 0x40u || uint64_t(pointer) + 16ull > masterTableInfo.dataEnd) continue;

            masterAllocationStarts.push_back(pointer);
            appendTexture(currentLvzBytes, pointer, 0, masterTableInfo.dataEnd,
                          "lvz_res_texture", int32_t(i), "master Resource[]", 0, 0, false, false);

            if ((!directTextureCache.empty() &&
                directTextureCache.back().headerOffset == pointer &&
                !directTextureCache.back().storedInImg && directTextureCache.back().pspRaster)) continue;

            // TEX_REF rows point at a shared texture record and retain the
            // referring Resource[] index as the material binding id.
            const uint32_t referenced = readU32(currentLvzBytes, pointer);
            if (referenced >= 0x40u && uint64_t(referenced) + 16ull <= masterTableInfo.dataEnd) {
                if (looksLikeDirectLvzTextureCandidate(currentLvzBytes, referenced, 0, masterTableInfo.dataEnd)) {
                    appendTexture(currentLvzBytes, referenced, 0, masterTableInfo.dataEnd,
                                  "lvz_ref_texture", int32_t(i), "master Resource[] TEX_REF");
                } else {
                    legacyTextureReferences.push_back({int32_t(i), referenced});
                }
            }
        }
    }

    if (!legacyTextureReferences.empty()) {
        std::vector<uint32_t> starts = masterAllocationStarts;
        for (const auto& reference : legacyTextureReferences) starts.push_back(reference.second);
        std::sort(starts.begin(), starts.end());
        starts.erase(std::unique(starts.begin(), starts.end()), starts.end());
        for (const auto& reference : legacyTextureReferences) {
            uint32_t materialId = uint32_t(reference.first);
            uint32_t start = reference.second;
            auto next = std::upper_bound(starts.begin(), starts.end(), start);
            size_t end = next == starts.end() ? masterTextureDataEnd : size_t(*next);
            CDirectTextureResource texture;
            if (!decodeLegacyTextureReference(currentLvzBytes, start, end, texture)) continue;
            texture.index = uint32_t(directTextureCache.size());
            texture.materialId = int32_t(materialId);
            texture.storedInImg = false;
            texture.baseOffset = 0u;
            texture.storageBytes = uint32_t((size_t(texture.width) * size_t(texture.height) + 1u) / 2u + 64u);
            texture.source = "master Resource[] TEX_REF legacy 4bpp";
            texture.name = "texture" + std::to_string(materialId) + standaloneTextureExtension;
            internRaster(texture);
        directTextureCache.push_back(std::move(texture));
        }
    }

    // Slave WRLD Resource[] bindings are independent of the master/AREA pools.
    std::vector<CWorldSector> textureContainers = worldSectors;
    std::set<uint64_t> textureContainerStarts;
    for (const auto& sector : worldSectors) textureContainerStarts.insert(sector.imgOffset);
    for (size_t header = 0x20u; header + 0x20u <= currentLvzBytes.size(); header += 4u) {
        if (readU32(currentLvzBytes, header) != WRLD_IDENT) continue;
        const uint32_t size = readU32(currentLvzBytes, header + 8u);
        const uint32_t dataEnd = readU32(currentLvzBytes, header + 12u);
        const uint32_t reloc = readU32(currentLvzBytes, header + 16u);
        const uint32_t relocCount = readU32(currentLvzBytes, header + 20u);
        const uint64_t base = readU32(currentLvzBytes, header + 24u);
        if (size < 0x28u || size > 0x04000000u || dataEnd < 0x20u || dataEnd > size ||
            reloc < dataEnd || uint64_t(reloc) + uint64_t(relocCount) * 4u > size ||
            base + size - 0x20u > currentImgBytes.size()) continue;
        if (!textureContainerStarts.insert(base).second) continue;
        CWorldSector sector;
        sector.sectorIndex = 0xB0000000u + uint32_t(header);
        sector.imgOffset = base; sector.byteSize = dataEnd - 0x20u;
        textureContainers.push_back(sector);
    }
    for (const auto& sector : textureContainers) {
        const size_t base = size_t(sector.imgOffset);
        const size_t end = size_t(std::min<uint64_t>(currentImgBytes.size(), sector.imgOffset + sector.byteSize));
        if (base + 8u > end) continue;
        const uint32_t pointer = readWorldPointer(currentImgBytes, base);
        const uint32_t count = readU16(currentImgBytes, base + (4u));
        const size_t stride = 8u; // OverlayResource is {id, pointer}.
        if (pointer < 0x20u || count == 0u || count > 4096u) continue;
        const uint64_t table64 = uint64_t(base) + pointer - 0x20u;
        if (table64 < base || table64 + uint64_t(count) * stride > end) continue;
        const size_t table = size_t(table64);
        std::vector<std::pair<int32_t, size_t>> bindings;
        std::vector<size_t> starts;
        for (uint32_t index = 0; index < count; ++index) {
            const size_t row = table + size_t(index) * stride;
            const int32_t id = readI32(currentImgBytes, row);
            const uint32_t resourcePointer = readWorldPointer(currentImgBytes, row + 4u);
            if (id < 0 || resourcePointer < 0x20u) continue;
            const uint64_t offset = uint64_t(base) + resourcePointer - 0x20u;
            if (offset < base || offset + 4u > end || (offset & 3u) != 0u) continue;
            bindings.push_back({id, size_t(offset)});
            starts.push_back(size_t(offset));
        }
        std::sort(starts.begin(), starts.end());
        starts.erase(std::unique(starts.begin(), starts.end()), starts.end());
        for (const auto& binding : bindings) {
            const auto next = std::upper_bound(starts.begin(), starts.end(), binding.second);
            const size_t allocationEnd = next == starts.end() ? end : *next;
            const size_t before = directTextureCache.size();
            // Slave pointers include the 0x20-byte header omitted from IMG.
            // Raster pointers use the same omitted-header coordinate system.
            appendTexture(currentImgBytes, binding.second, base, allocationEnd,
                          "sector_texture", binding.first, "sector Resource[]", 0, 0, false, true);
            if (directTextureCache.size() > before) {
                directTextureCache.back().scopeSectorIndex = sector.sectorIndex;
            }
        }
    }

    // Bind direct textures stored in official AreaInfo[] -> AERA Resource[]
    // rows.  A raw AREA scan can decode their pixels, but only this table keeps
    // the RES id required by world-mesh materials.
    std::vector<std::tuple<uint32_t, int16_t, int16_t, uint32_t, uint32_t>> bestTextureAreas;
    int bestTextureAreaScore = -1;
    for (size_t pairOffset = 0x150; pairOffset + 8 <= std::min<size_t>(currentLvzBytes.size(), 0x508); pairOffset += 4) {
        uint32_t count = readU32(currentLvzBytes, pairOffset);
        uint32_t table = readU32(currentLvzBytes, pairOffset + 4);
        if (count == 0 || count > 1024 || table < 0x20 || uint64_t(table) + uint64_t(count) * 16ull > currentLvzBytes.size()) continue;
        std::vector<std::tuple<uint32_t, int16_t, int16_t, uint32_t, uint32_t>> areas;
        for (uint32_t i = 0; i < count; ++i) {
            size_t row = size_t(table) + size_t(i) * 16u;
            int16_t cellX = readI16(currentLvzBytes, row + 0);
            int16_t cellY = readI16(currentLvzBytes, row + 2);
            uint32_t base = readU32(currentLvzBytes, row + 4);
            uint32_t fileSize = readU32(currentLvzBytes, row + 8);
            if (fileSize < 0x28 || uint64_t(base) + fileSize > currentImgBytes.size()) continue;
            if (!isAreaIdent(readU32(currentImgBytes, base))) continue;
            areas.emplace_back(i, cellX, cellY, base, fileSize);
        }
        if (areas.size() < std::min<size_t>(count, 3u)) continue;
        int score = int(areas.size() * 1000u) - std::abs(int(count) - int(areas.size()));
        if (pairOffset == 0x2F0) score += 100;
        if (score > bestTextureAreaScore) { bestTextureAreaScore = score; bestTextureAreas = std::move(areas); }
    }
    for (const auto& area : bestTextureAreas) {
        uint32_t areaIndex, base, fileSize;
        int16_t cellX, cellY;
        std::tie(areaIndex, cellX, cellY, base, fileSize) = area;
        int32_t resourceCount = readI32(currentImgBytes, size_t(base) + 0x20);
        uint32_t resourcePointer = readU32(currentImgBytes, size_t(base) + 0x24);
        if (resourceCount <= 0 || resourceCount > 4096) continue;
        uint64_t table = uint64_t(base) + resourcePointer;
        uint32_t reloc = readU32(currentImgBytes, size_t(base) + 0x10);
        size_t dataEnd = size_t(base) + ((reloc >= 0x20 && reloc <= fileSize) ? reloc : fileSize);
        dataEnd = std::min(dataEnd, currentImgBytes.size());
        if (table + uint64_t(resourceCount) * 8ull > uint64_t(base) + fileSize) continue;

        struct AreaResourcePointer {
            int16_t resourceId = -1;
            size_t rawOffset = 0;
        };
        std::vector<AreaResourcePointer> resourcePointers;
        resourcePointers.reserve(size_t(resourceCount));
        for (int32_t rowIndex = 0; rowIndex < resourceCount; ++rowIndex) {
            const size_t row = size_t(table) + size_t(rowIndex) * 8u;
            const int16_t resourceId = readI16(currentImgBytes, row);
            const uint32_t pointer = readU32(currentImgBytes, row + 4);
            if (resourceId < 0 || pointer < 0x20) continue;
            const size_t rawOffset = size_t(base) + size_t(pointer);
            if (rawOffset >= dataEnd) continue;
            resourcePointers.push_back({resourceId, rawOffset});
        }
        std::sort(resourcePointers.begin(), resourcePointers.end(), [](const AreaResourcePointer& a, const AreaResourcePointer& b) {
            if (a.rawOffset != b.rawOffset) return a.rawOffset < b.rawOffset;
            return a.resourceId < b.resourceId;
        });

        for (size_t pointerIndex = 0; pointerIndex < resourcePointers.size(); ++pointerIndex) {
            const int16_t resourceId = resourcePointers[pointerIndex].resourceId;
            const size_t rawOffset = resourcePointers[pointerIndex].rawOffset;
            const auto nextPointer = std::upper_bound(resourcePointers.begin(), resourcePointers.end(), rawOffset,
                [](size_t value, const AreaResourcePointer& pointer) { return value < pointer.rawOffset; });
            const size_t nextOffset = nextPointer == resourcePointers.end() ? dataEnd : nextPointer->rawOffset;
            if (rawOffset + 16u > dataEnd || nextOffset <= rawOffset) continue;

            const size_t before = directTextureCache.size();
            char prefix[64] = {};
            std::snprintf(prefix, sizeof(prefix), "aera_%04u_RES_%d_texture", areaIndex, int(resourceId));
            appendTexture(currentImgBytes, rawOffset, base, dataEnd, prefix, resourceId, "official AERA Resource[]",
                          int32_t(cellX), int32_t(cellY), true);

        }
    }

    for (size_t offset = 0x40; offset + 80 <= currentLvzBytes.size(); offset += 4) {
        if (readU32(currentLvzBytes, offset) != 0xCCCCCCCCu) continue;
        appendTexture(currentLvzBytes, offset, 0, currentLvzBytes.size(), "lvz_direct_texture", -1, "unbound LVZ scan");
        if (directTextureCache.size() > 8192) break;
    }

    // VCS AREA chunks are stored in the IMG as AERA headers referenced by a
    // master-WRLD table.  Their texture blobs use the same 0xCCCCCCCC direct
    // texture header, but the data pointer is relative to the AERA chunk base.
    for (const CArchiveEntry& entry : archiveEntries) {
        if (!isAreaIdent(entry.chunkIdent)) continue;
        size_t baseStart = size_t(entry.byteOffset);
        size_t baseEnd = size_t(std::min<uint64_t>(currentImgBytes.size(), entry.byteOffset + entry.byteSize));
        if (baseStart >= currentImgBytes.size() || baseStart + 0x20 > baseEnd) continue;

        char prefix[64] = {};
        std::snprintf(prefix, sizeof(prefix), "area_%04u_direct_texture", entry.index);

        for (size_t offset = baseStart + 0x20; offset + 80 <= baseEnd; offset += 4) {
            if (readU32(currentImgBytes, offset) != 0xCCCCCCCCu) continue;
            appendTexture(currentImgBytes, offset, baseStart, baseEnd, prefix, -1, "unbound AREA scan");
            if (directTextureCache.size() > 16384) break;
        }
    }
    std::map<int32_t, std::vector<size_t>> texturesByMaterial;
    for (size_t index = 0; index < directTextureCache.size(); ++index) {
        if (directTextureCache[index].materialId >= 0) {
            texturesByMaterial[directTextureCache[index].materialId].push_back(index);
        }
    }
    for (const auto& binding : texturesByMaterial) {
        const auto& first = directTextureCache[binding.second.front()];
        bool identical = true;
        for (size_t index : binding.second) {
            const auto& texture = directTextureCache[index];
            if (!SameDirectTextureImage(texture, first)) {
                identical = false;
                break;
            }
        }
        for (size_t index : binding.second) directTextureCache[index].unambiguousMaterialBinding = identical;
    }

}

void CArchiveBrowser::buildWorldSectorsAndPlacements() {
    worldSectors.clear();
    compiledSectorLod=false;
    worldBuildingSwaps.clear();
    placementConditions.clear();
    resetBuildingSwaps();
    ++worldViewerRevision;
    worldPlacements.clear();
    warehouseRows.clear();

    std::vector<std::pair<uint32_t, uint32_t>> rows;
    uint32_t masterOffset=0;
    if (!readSectorRowsFromLvz(currentLvzBytes, rows, &masterOffset)) return;

    const size_t rowCount = rows.size();
    const uint32_t pointerBytes=4u,passTableOffset=8u;
    const bool psp = isPspCompiledWorld(currentLvzBytes, currentImgBytes);
    const uint32_t instanceBytes=(psp?68u:80u),matrixOffset=16u;
    // Do not clamp sGeomInstance.resId to the archive browser entry count here.
    // The WRLD Resource[] table index space is not the same thing as the sorted
    // browser entry index space, and clamping it made valid map rows disappear.
    uint32_t maxResourceId = 0;

    // Native managers populate Resource[] before rewriting instance visibility.
    // Serialised 0x8000 bits are initial runtime state, not permanent hiding.
    CMasterResourceTableInfo nativeResources;
    const bool hasNativeResources=locateMasterResourceTable(currentLvzBytes,nativeResources);
    compiledSectorLod=hasNativeResources&&(rowCount==37);
    std::vector<uint8_t> masterAvailable;
    std::map<std::pair<uint32_t,uint32_t>,std::vector<uint32_t>> areaResources;
    if(compiledSectorLod) {
        masterAvailable.resize(nativeResources.count,0);
        for(uint32_t resource=0;resource<nativeResources.count;++resource) {
            const size_t row=size_t(nativeResources.tableOffset)+size_t(resource)*nativeResources.stride;
            const uint32_t pointer=readU32(currentLvzBytes,row);
            masterAvailable[resource]=pointer>=0x40u&&pointer<nativeResources.dataEnd;
        }
    }
    if(compiledSectorLod&&rowCount==37) {
        const uint32_t count=readU32(currentLvzBytes,size_t(masterOffset)+0x2F0u);
        const uint64_t table=uint64_t(masterOffset)+readU32(currentLvzBytes,size_t(masterOffset)+0x2F4u);
        if(count<=1024u&&table+uint64_t(count)*16u<=currentLvzBytes.size())
            for(uint32_t index=0;index<count;++index) {
                const size_t row=size_t(table)+size_t(index)*16u;
                const int32_t x=readI16(currentLvzBytes,row),y=readI16(currentLvzBytes,row+2u);
                const uint32_t base=readU32(currentLvzBytes,row+4u),size=readU32(currentLvzBytes,row+8u);
                if(x<0||y<0||size<0x28u||uint64_t(base)+size>currentImgBytes.size()||
                    !isAreaIdent(readU32(currentImgBytes,base)))continue;
                const uint32_t resources=readU32(currentImgBytes,size_t(base)+0x20u);
                const uint64_t entries=uint64_t(base)+readU32(currentImgBytes,size_t(base)+0x24u);
                if(resources>4096u||entries<uint64_t(base)+0x20u||
                    entries+uint64_t(resources)*8u>uint64_t(base)+size)continue;
                auto& available=areaResources[{uint32_t(x),uint32_t(y)}];
                for(uint32_t resource=0;resource<resources;++resource) {
                    const size_t entry=size_t(entries)+size_t(resource)*8u;
                    const int32_t id=readI16(currentImgBytes,entry);
                    const uint32_t pointer=readU32(currentImgBytes,entry+4u);
                    if(id>=0&&uint32_t(id)<nativeResources.count&&pointer>=0x20u&&pointer<size)
                        available.push_back(uint32_t(id));
                }
            }
        const uint32_t conditions=readU32(currentLvzBytes,size_t(masterOffset)+0x2D8u);
        const uint64_t conditionTable=uint64_t(masterOffset)+readU32(currentLvzBytes,size_t(masterOffset)+0x2DCu);
        if(conditions<=32768u&&conditionTable+uint64_t(conditions)*4u<=currentLvzBytes.size())
            for(uint32_t index=0;index<conditions;++index) {
                const size_t row=size_t(conditionTable)+size_t(index)*4u;
                const uint32_t id=readU16(currentLvzBytes,row+2u)&0x7FFFu;
                placementConditions[id]={currentLvzBytes[row],currentLvzBytes[row+1u]};
            }
    }

    std::map<std::array<uint32_t, 17>,size_t> seenPlacements;
    struct PspPlacementIdentity {
        size_t index = 0;
        PspPlacementIntervals intervals{};
    };
    std::map<std::array<uint32_t,17>,std::vector<PspPlacementIdentity>> seenPspPlacements;
    uint32_t sectorIndex = 0;

    const auto parseSector = [&](uint32_t headerAddress, uint32_t sectorX, uint32_t sectorY,
        float originX, float originY, float originZ, bool conditional=false, uint8_t group=0, uint8_t state=0) {
        uint32_t fileSize = readU32(currentLvzBytes, headerAddress + 0x08);
        uint32_t globalTab = readU32(currentLvzBytes, headerAddress + 0x18);
        if (fileSize < 0x20) return;
        if (globalTab >= currentImgBytes.size()) return;

        uint64_t sectorEnd = uint64_t(globalTab) + uint64_t(fileSize - 0x20u);
        if (sectorEnd > currentImgBytes.size()) sectorEnd = currentImgBytes.size();
        if (sectorEnd <= globalTab + 0x30u) return;

        CWorldSector sector;
        sector.hasPspDrawList = psp && compiledSectorLod;
        sector.conditional=conditional;sector.swapGroup=group;sector.swapState=state;
        sector.sectorIndex = sectorIndex;
        sector.sectorX = sectorX;
        sector.sectorY = sectorY;
        sector.headerOffset = headerAddress;
        sector.imgOffset = globalTab;
        sector.byteSize = uint64_t(fileSize - 0x20u);
        sector.originX = originX;
        sector.originY = originY;
        sector.originZ = originZ;
        worldSectors.push_back(sector);

        int passCount = 9;
        if (globalTab + passTableOffset + uint32_t(passCount) * pointerBytes > currentImgBytes.size()) {
            sectorIndex++;
            return;
        }

        std::vector<uint32_t> passPointers;
        passPointers.reserve(size_t(passCount));
        bool validPointers = true;
        for (int passIndex = 0; passIndex < passCount; ++passIndex) {
            uint32_t pointer = readWorldPointer(currentImgBytes, globalTab + passTableOffset + uint32_t(passIndex) * pointerBytes);
            if (pointer < 0x20 || (pointer & 3u) != 0) validPointers = false;
            if (!passPointers.empty() && pointer < passPointers.back()) validPointers = false;
            if((psp)&&!passPointers.empty()&&(pointer-passPointers.back())%instanceBytes!=0u)validPointers=false;
            if (uint64_t(globalTab) + uint64_t(pointer) - 0x20ull > sectorEnd) validPointers = false;
            passPointers.push_back(pointer);
        }

        if (!validPointers) {
            sectorIndex++;
            return;
        }

        std::vector<uint8_t> available=masterAvailable;
        std::map<uint32_t,std::vector<WorldSwapCondition>> conditionalResources;
        if(compiledSectorLod) {
            const auto area=areaResources.find({sectorX/3u,sectorY/3u});
            if(area!=areaResources.end())for(uint32_t id:area->second)available[id]=1;
            const uint32_t pointer=readU32(currentImgBytes,globalTab);
            const uint32_t count=readU16(currentImgBytes,size_t(globalTab)+4u);
            const uint64_t entries=uint64_t(globalTab)+pointer-0x20u;
            if(pointer>=0x20u&&count<=4096u&&entries>=globalTab&&entries+uint64_t(count)*8u<=sectorEnd)
                for(uint32_t index=0;index<count;++index) {
                    const size_t row=size_t(entries)+size_t(index)*8u;
                    const uint32_t id=readU32(currentImgBytes,row),resource=readU32(currentImgBytes,row+4u);
                    if(id<available.size()&&resource>=0x20u&&uint64_t(globalTab)+resource-0x20u<sectorEnd)
                        available[id]=1;
                }

        }

        const auto addMembership=[&](CWorldPlacement& placement, size_t placementIndex) {
            const uint32_t resource=placement.resourceIndex;
            // Capture each actual MAINLA draw row before the residency filter
            // discards it. The same deduplicated placement spans several cells.
            if (compiledSectorLod && !worldSectors.back().conditional &&
                std::fabs(placement.x + 1210.1035f) < .25f &&
                std::fabs(placement.y + 267.1805f) < .25f &&
                std::fabs(placement.z - 16.64615f) < .25f) {
                if (placement.iplId == 6285u && placement.passName == "NORMAL")
                    warehouseRows[sectorIndex].shell = placementIndex;
                else if (placement.iplId == 6285u && placement.passName == "TRANSPARENT")
                    warehouseRows[sectorIndex].glass = placementIndex;
                else if (placement.iplId == 3167u && placement.passName == "NORMAL")
                    warehouseRows[sectorIndex].exterior = placementIndex;
            }
            if(!compiledSectorLod||(resource<available.size()&&available[resource])) {
                if (worldSectors.back().hasPspDrawList)
                    worldSectors.back().pspDrawList.push_back(uint32_t(placementIndex));
                auto& memberships=placement.visibilitySectors;
                if(std::find(memberships.begin(),memberships.end(),sectorIndex)==memberships.end())
                    memberships.push_back(sectorIndex);
                return;
            }
            const auto conditions=conditionalResources.find(resource);
            if(conditions!=conditionalResources.end())for(const auto& condition:conditions->second)
                placement.conditionalVisibilitySectors.push_back({sectorIndex,condition.selector,condition.state});
        };

        for (int passIndex = 0; passIndex + 1 < passCount; ++passIndex) {
            uint32_t startPointer = passPointers[size_t(passIndex)];
            uint32_t stopPointer = passPointers[size_t(passIndex + 1)];
            if (stopPointer <= startPointer) continue;

            uint64_t spanStart64 = std::max<uint64_t>(globalTab, uint64_t(globalTab) + uint64_t(startPointer) - 0x20ull);
            uint64_t spanStop64 = std::min<uint64_t>(sectorEnd, uint64_t(globalTab) + uint64_t(stopPointer) - 0x20ull);
            if (spanStop64 <= spanStart64) continue;

            const char* passName = passNameForIndex(size_t(passIndex));

            uint64_t rowOffset64 = spanStart64;
            while (rowOffset64 + instanceBytes <= spanStop64) {
                size_t rowOffset = size_t(rowOffset64);
                if (!looksLikeImgInstanceRow(currentImgBytes, rowOffset, maxResourceId,matrixOffset,psp)) {
                    rowOffset64 += instanceBytes;
                    continue;
                }

                uint16_t iplRaw = readU16(currentImgBytes, rowOffset + 0x00);
                uint16_t resourceId = readU16(currentImgBytes, rowOffset + 0x02);
                uint32_t iplId = uint32_t(iplRaw & 0x7FFFu);

                float boundX = halfToFloat(readU16(currentImgBytes, rowOffset + 0x04));
                float boundY = halfToFloat(readU16(currentImgBytes, rowOffset + 0x06));
                float boundZ = halfToFloat(readU16(currentImgBytes, rowOffset + 0x08));
                float boundR = halfToFloat(readU16(currentImgBytes, rowOffset + 0x0A));

                std::array<float,16> identityMatrix;
                if (!readWorldInstanceMatrix(currentImgBytes, rowOffset, matrixOffset, psp, identityMatrix)) {
                    rowOffset64 += instanceBytes;
                    continue;
                }
                const float rightX=identityMatrix[0], rightY=identityMatrix[1], rightZ=identityMatrix[2];
                const float upX=identityMatrix[4], upY=identityMatrix[5], upZ=identityMatrix[6];
                const float atX=identityMatrix[8], atY=identityMatrix[9], atZ=identityMatrix[10];

                // Retail rows repeat across sectors; retain the complete basis
                // and world position when identifying the same instance.
                auto dedupeKey=WorldPlacementKey(iplId,resourceId,uint32_t(passIndex),
                    readU32(currentImgBytes,rowOffset+4),readU32(currentImgBytes,rowOffset+8),
                    identityMatrix.data(),{originX,originY,originZ});
                size_t existingIndex = SIZE_MAX;
                PspPlacementIntervals intervals{};
                if (psp) {
                    // The same instance is quantized independently in each sector.
                    // Merge only intersecting native float24 position intervals.
                    dedupeKey[14]=dedupeKey[15]=dedupeKey[16]=0u;
                    intervals=pspPlacementPositionIntervals(currentImgBytes,rowOffset,{originX,originY,originZ});
                    const auto candidates=seenPspPlacements.find(dedupeKey);
                    if (candidates!=seenPspPlacements.end()) for (auto& candidate:candidates->second) {
                        bool overlaps=true;
                        for(size_t axis=0;axis<3u;++axis)
                            overlaps=overlaps&&intervals[axis][0]<=candidate.intervals[axis][1]&&
                                candidate.intervals[axis][0]<=intervals[axis][1];
                        if (!overlaps) continue;
                        existingIndex=candidate.index;
                        for(size_t axis=0;axis<3u;++axis) {
                            candidate.intervals[axis][0]=std::max(candidate.intervals[axis][0],intervals[axis][0]);
                            candidate.intervals[axis][1]=std::min(candidate.intervals[axis][1],intervals[axis][1]);
                        }
                        break;
                    }
                } else {
                    const auto existing=seenPlacements.find(dedupeKey);
                    if(existing!=seenPlacements.end()) existingIndex=existing->second;
                }
                if(existingIndex!=SIZE_MAX) {
                    addMembership(worldPlacements[existingIndex], existingIndex);
                    rowOffset64 += instanceBytes;
                    continue;
                }

                float posX = identityMatrix[12] + originX;
                float posY = identityMatrix[13] + originY;
                float posZ = identityMatrix[14] + originZ;

                if (!finiteReasonable(posX, 1000000.0f) ||
                    !finiteReasonable(posY, 1000000.0f) ||
                    !finiteReasonable(posZ, 1000000.0f)) {
                    rowOffset64 += instanceBytes;
                    continue;
                }

                CWorldPlacement placement;
                placement.resourceIndex = resourceId;
                placement.iplId = iplId;
                placement.iplRaw = iplRaw;
                placement.sectorIndex = sectorIndex;
                placement.sectorX = sectorX;
                placement.sectorY = sectorY;
                placement.passIndex = uint32_t(passIndex);
                placement.imgOffset = rowOffset64;
                placement.x = posX;
                placement.y = posY;
                placement.z = posZ;
                placement.boundX = boundX;
                placement.boundY = boundY;
                placement.boundZ = boundZ;
                placement.boundRadius = std::isfinite(boundR) && boundR > 0.01f ? boundR : 1.0f;
                placement.scaleX = std::sqrt(rightX * rightX + rightY * rightY + rightZ * rightZ);
                placement.scaleY = std::sqrt(upX * upX + upY * upY + upZ * upZ);
                placement.scaleZ = std::sqrt(atX * atX + atY * atY + atZ * atZ);
                for (int matrixIndex = 0; matrixIndex < 16; ++matrixIndex) {
                    placement.matrix[matrixIndex] = identityMatrix[size_t(matrixIndex)];
                }
                placement.matrix[12] += originX;
                placement.matrix[13] += originY;
                placement.matrix[14] += originZ;
                placement.passName = passName;
                placement.compiledSectorVisibility=compiledSectorLod;
                addMembership(placement, worldPlacements.size());
                if (psp) seenPspPlacements[dedupeKey].push_back({worldPlacements.size(),intervals});
                else seenPlacements.emplace(dedupeKey,worldPlacements.size());
                worldPlacements.push_back(std::move(placement));

                rowOffset64 += instanceBytes;
            }
        }

        sectorIndex++;
    };
    std::set<uint32_t> parsedHeaders;
    for (size_t rowIndex = 0; rowIndex + 1 < rows.size(); ++rowIndex) {
        const uint32_t firstHeader = rows[rowIndex].first;
        const uint32_t nextHeader = rows[rowIndex + 1].first;
        if (nextHeader <= firstHeader) continue;
        const uint32_t count = (nextHeader - firstHeader) / 0x20u;
        if (count > 256u) continue;
        for (uint32_t index = 0; index < count; ++index) {
            const uint32_t header = firstHeader + index * 0x20u;
            if (uint64_t(header) + 0x20u > currentLvzBytes.size() ||
                !isWorldLikeIdent(readU32(currentLvzBytes, header))) break;
            float x = 0, y = 0, z = 0;
            sectorOriginForXY(rows[rowIndex].second + index, uint32_t(rowIndex),
                x, y, z);
            parseSector(header, rows[rowIndex].second + index, uint32_t(rowIndex), x, y, z);
            parsedHeaders.insert(header);
        }
    }

    // VCS master tables: 28-byte building swaps and six-byte sector selectors.
    if(rowCount!=37||uint64_t(masterOffset)+0x2E8u>currentLvzBytes.size())return;
    const auto tableAddress=[&](uint32_t raw,uint64_t length) -> size_t {
        const uint64_t address=uint64_t(masterOffset)+raw;
        return raw>=0x20u&&address+length<=currentLvzBytes.size()?size_t(address):SIZE_MAX;
    };
    const uint32_t swapCount=readU32(currentLvzBytes,size_t(masterOffset)+0x2D0u);
    const size_t swapTable=tableAddress(readU32(currentLvzBytes,size_t(masterOffset)+0x2D4u),uint64_t(swapCount)*28u);
    if(swapCount<=65536u&&swapTable!=SIZE_MAX)for(uint32_t index=0;index<swapCount;++index) {
        const size_t row=swapTable+size_t(index)*28u;
        CBuildingSwap swap;
        swap.buildingIndex=readU32(currentLvzBytes,row);
        swap.hash=readU32(currentLvzBytes,row+4u);
        swap.state=readU32(currentLvzBytes,row+8u);
        swap.originalModel=readU32(currentLvzBytes,row+12u);
        swap.replacementModel=readU32(currentLvzBytes,row+16u);
        swap.group=readU32(currentLvzBytes,row+20u);
        if(swap.buildingIndex<200000u&&swap.state<=255u&&swap.group<256u&&
            swap.originalModel<65536u&&swap.replacementModel<65536u)worldBuildingSwaps.push_back(swap);
    }
    const uint32_t selectorCount=readU32(currentLvzBytes,size_t(masterOffset)+0x2E0u);
    const size_t selectors=tableAddress(readU32(currentLvzBytes,size_t(masterOffset)+0x2E4u),uint64_t(selectorCount)*6u);
    if(selectorCount>65536u||selectors==SIZE_MAX)return;
    const uint32_t firstHeader=rows.front().first;
    for(uint32_t index=0;index<selectorCount;++index) {
        const size_t row=selectors+size_t(index)*6u;
        const uint32_t x=currentLvzBytes[row],y=currentLvzBytes[row+1u];
        const uint8_t group=currentLvzBytes[row+2u],state=currentLvzBytes[row+3u];
        const uint32_t nativeSector=readU16(currentLvzBytes,row+4u);
        const uint64_t header=uint64_t(firstHeader)+uint64_t(nativeSector)*0x20u;
        if(y>=uint32_t(rowCount-1)||header+0x20u>currentLvzBytes.size()||
            readU32(currentLvzBytes,size_t(header))!=WRLD_IDENT||parsedHeaders.count(uint32_t(header)))continue;
        float xOrigin=0,yOrigin=0,zOrigin=0;
        sectorOriginForXY(x,y,xOrigin,yOrigin,zOrigin);
        parseSector(uint32_t(header),x,y,xOrigin,yOrigin,zOrigin,true,group,state);
        parsedHeaders.insert(uint32_t(header));
    }
}

void CArchiveBrowser::resetBuildingSwaps() {
    ++worldViewerRevision;
    for(const auto& entry:originalScriptPlacements)
        if(entry.first<worldPlacements.size())worldPlacements[entry.first]=entry.second;
    originalScriptPlacements.clear();hiddenScriptPlacements.clear();
    if(nativeDynamicBasePlacementCount!=SIZE_MAX&&nativeDynamicBasePlacementCount<worldPlacements.size())
        worldPlacements.resize(nativeDynamicBasePlacementCount);
    if(nativeDynamicBaseMeshCount!=SIZE_MAX&&nativeDynamicBaseMeshCount<worldMeshCache.size()) {
        worldMeshCache.resize(nativeDynamicBaseMeshCount);
        // Runtime props must not leave successful-decode entries behind after
        // their geometry is removed on exiting Game.
        decodedWorldMeshKeys.clear();
        for(const auto& mesh:worldMeshCache)
            if(mesh.emptyGeometry||(!mesh.vertices.empty()&&!mesh.triangles.empty()))
                decodedWorldMeshKeys.insert((uint64_t(mesh.sectorIndex)<<32)|mesh.resourceIndex);
    }
    nativeDynamicBasePlacementCount=nativeDynamicBaseMeshCount=SIZE_MAX;
    worldSwapGroups.fill(0);
    activeSwapSector=-1;
    placementModelSwaps.clear();
}

const std::vector<uint8_t>& CArchiveBrowser::lvzBytes() const { return currentLvzBytes; }
const std::vector<uint8_t>& CArchiveBrowser::imgBytes() const { return currentImgBytes; }

uint32_t CArchiveBrowser::nativeWorldMasterOffset(bool includeVcs) const {
    std::vector<std::pair<uint32_t,uint32_t>> rows;
    uint32_t offset=0;
    if(!readSectorRowsFromLvz(currentLvzBytes,rows,&offset))return UINT32_MAX;
    const size_t count=rows.size();
    return (includeVcs&&count==37)?offset:UINT32_MAX;
}

bool CArchiveBrowser::decodeDynamicModel(uint32_t model,CDynamicGeometry& geometry,
    std::string& error) const {
    geometry={};
    if(nativeWorldMasterOffset(true)==UINT32_MAX) {
        error="Open a valid Stories world archive to read these objects.";return false;
    }
    std::vector<CDynamicModel> definitions;
    if(!DecodeDynamicModels(*this,definitions,error))return false;
    const auto definition=std::find_if(definitions.begin(),definitions.end(),
        [model](const auto& candidate){return candidate.model==model;});
    if(definition==definitions.end()) {
        error="No movable object mesh was found for model "+std::to_string(model)+".";return false;
    }
    CDynamicGeometry decoded;
    decoded.scale=definition->scale;decoded.offset=definition->offset;
    for(unsigned pass=0;pass<2;++pass) {
        const int32_t resource=pass?definition->transparentResource:definition->resource;
        if(resource<=0)continue;
        CMasterResourceTableInfo master;size_t row=0;uint32_t pointer=0;
        if(!masterResourceRow(currentLvzBytes,uint32_t(resource),master,row,pointer)||
            pointer<0x40||pointer>=master.dataEnd) {
            error="Movable object model "+std::to_string(model)+" has no mesh in the main resource list.";return false;
        }
        const size_t end=masterResourcePayloadEnd(currentLvzBytes,master,pointer);size_t descriptor=pointer;
        CWorldMesh mesh;
        if(!parseWorldOverlayMeshNear(currentLvzBytes,pointer,end,UINT32_MAX,uint32_t(resource),mesh,descriptor)||
            (!mesh.emptyGeometry&&(mesh.vertices.empty()||mesh.triangles.empty()))) {
            error="Movable object model "+std::to_string(model)+" has mesh data reVCS could not read.";return false;
        }
        mesh.rawOffset=descriptor;mesh.textureScopeOffset=0;mesh.textureScopeInImg=false;
        mesh.nativeModelInfoId=int32_t(model);
        decoded.parts.push_back({std::move(mesh),pass!=0});
    }
    if(decoded.parts.empty()) {error="The movable object model has no mesh to display.";return false;}
    geometry=std::move(decoded);error.clear();return true;
}

bool CArchiveBrowser::setPlacementVisibility(size_t index,bool visible) {
    if(index>=worldPlacements.size())return false;
    if(visible)hiddenScriptPlacements.erase(index);else hiddenScriptPlacements.insert(index);
    return true;
}

bool CArchiveBrowser::setPlacementTransform(size_t index,const std::array<float,16>& matrix) {
    ++worldViewerRevision;
    if(index>=worldPlacements.size())return false;
    for(float value:matrix)if(!std::isfinite(value))return false;
    auto& placement=worldPlacements[index];
    originalScriptPlacements.emplace(index,placement);
    const auto& original=originalScriptPlacements.at(index);
    const float* m=original.matrix;
    // Normalize each orthogonal basis independently. Native dynamic geometry
    // can contain a zero-scale axis; its bound has no extent on that axis.
    std::array<float,3> center{};
    const std::array<float,3> relative{original.boundX-m[12],original.boundY-m[13],original.boundZ-m[14]};
    float largestRatio=1;
    for(size_t axis=0;axis<3;++axis) {
        float square=0,dot=0,newSquare=0;
        for(size_t row=0;row<3;++row) {
            square+=m[axis*4+row]*m[axis*4+row];dot+=relative[row]*m[axis*4+row];
            newSquare+=matrix[axis*4+row]*matrix[axis*4+row];
        }
        center[axis]=square>1.0e-12f?dot/square:0;
        if(square>1.0e-12f)largestRatio=std::max(largestRatio,std::sqrt(newSquare/square));
    }
    std::array<float,3> bound{};
    for(size_t row=0;row<3;++row)bound[row]=matrix[12+row]+matrix[row]*center[0]+matrix[4+row]*center[1]+matrix[8+row]*center[2];
    std::copy(matrix.begin(),matrix.end(),placement.matrix);
    placement.x=matrix[12];placement.y=matrix[13];placement.z=matrix[14];
    placement.boundX=bound[0];placement.boundY=bound[1];placement.boundZ=bound[2];
    placement.boundRadius=original.boundRadius*largestRatio;
    placement.scaleX=std::hypot(matrix[0],matrix[1],matrix[2]);
    placement.scaleY=std::hypot(matrix[4],matrix[5],matrix[6]);
    placement.scaleZ=std::hypot(matrix[8],matrix[9],matrix[10]);
    return true;
}

bool CArchiveBrowser::setPlacementModelSwap(size_t placementIndex,size_t meshIndex) {
    if(placementIndex>=worldPlacements.size()||meshIndex>=worldMeshCache.size())return false;
    placementModelSwaps[placementIndex]=meshIndex;
    return true;
}

const CWorldMesh* CArchiveBrowser::placementModelSwap(size_t placementIndex) const {
    const auto found=placementModelSwaps.find(placementIndex);
    return found!=placementModelSwaps.end()&&found->second<worldMeshCache.size()?
        &worldMeshCache[found->second]:nullptr;
}

void CArchiveBrowser::setBuildingSwap(uint32_t hash,uint32_t state) {
    for(const auto& swap:worldBuildingSwaps)
        if(swap.hash==hash&&(state==0||state==swap.state))setBuildingSwapGroup(swap.group,state);
}

void CArchiveBrowser::setBuildingSwapGroup(uint32_t group,uint32_t state) {
    if(group>=worldSwapGroups.size()||state>255||worldSwapGroups[group]==state)return;
    worldSwapGroups[group]=state;

    activeSwapSector=-1;
    // VCS 0x23D0B8 gives the newly selected group priority.
    for(size_t index=0;index<worldSectors.size();++index) {
        const auto& sector=worldSectors[index];
        if(!sector.conditional||worldSwapGroups[sector.swapGroup]!=sector.swapState)continue;
        if(activeSwapSector<0)activeSwapSector=int32_t(index);
        else if(sector.swapGroup==group) {
            worldSwapGroups[worldSectors[size_t(activeSwapSector)].swapGroup]=0;
            activeSwapSector=int32_t(index);
        }
    }
}

std::vector<bool> CArchiveBrowser::visibleSectors(bool scripted) const {
    std::set<std::pair<uint32_t,uint32_t>> replaced;
    std::vector<bool> result(worldSectors.size(),true);
    for(size_t index=0;index<worldSectors.size();++index) {
        const auto& sector=worldSectors[index];
        if(!sector.conditional)continue;
        result[index]=scripted&&((int32_t(index)==activeSwapSector));
        if(result[index])replaced.emplace(sector.sectorX,sector.sectorY);
    }
    for(size_t index=0;index<worldSectors.size();++index) {
        const auto& sector=worldSectors[index];
        if(!sector.conditional&&replaced.count({sector.sectorX,sector.sectorY}))result[index]=false;
    }
    return result;
}

CWorldPlacementRange CArchiveBrowser::placementRange(const std::vector<bool>& visible) const {
    // Each PSP WRLD carries its own ordered instance list. Keep full-archive
    // iteration for editors displaying multiple cells and other game formats.
    const CWorldPlacementRange all{nullptr, worldPlacements.size()};
    if (worldSectors.empty() || !worldSectors.front().hasPspDrawList || visible.size() != worldSectors.size())
        return all;
    const auto first = std::find(visible.begin(), visible.end(), true);
    if (first == visible.end()) return {};
    if (std::find(first + 1, visible.end(), true) != visible.end()) return all;
    const auto& order = worldSectors[size_t(first - visible.begin())].pspDrawList;
    return {&order, order.size()};
}

uint32_t CArchiveBrowser::authoredSectorLevel() const {
    if(!hasAuthoredSectorLod())return 0;
    const auto name=lowerWide(std::filesystem::path(currentLvzPath).stem().wstring());

    // Native VCS world-loader switch at 0x23BB3C.
    if(name==L"beach")return 1;
    if(name==L"mainla")return 2;
    if(name==L"mall")return 3;
    return 0;
}

std::vector<bool> CArchiveBrowser::visibleSectorsAt(float x,float y,bool scripted,int radius) const {
    if(!hasAuthoredSectorLod())return visibleSectors(scripted);
    std::vector<bool> result(worldSectors.size(),false);
    if(!std::isfinite(x)||!std::isfinite(y))return result;
    // A WRLD contains the complete NORMAL/LOD/SUPERLOD view for its camera
    // cell, including models beyond that cell. Combining neighbouring WRLDs
    // mixes different authored detail choices for the same buildings.
    (void)radius;
    if(scripted&&activeSwapSector>=0&&size_t(activeSwapSector)<worldSectors.size()) {
        result[size_t(activeSwapSector)]=true;
        return result;
    }
    int32_t column=0,row=0;
    {
        const auto cell=VcsCameraSector(x,y,-2400.0f);
        if(!cell.valid)return result;
        column=cell.column;row=cell.row;
    }
    for(size_t index=0;index<worldSectors.size();++index) {
        const auto& sector=worldSectors[index];
        if(!sector.conditional&&sector.sectorX==uint32_t(column)&&sector.sectorY==uint32_t(row)) {
            result[index]=true;
            break;
        }
    }
    return result;
}

bool CArchiveBrowser::swapConditionEnabled(const WorldSwapCondition& condition,float hour) const {

    if(condition.selector==0xFF)return false;
    if(condition.selector&0x80u) {
        const int32_t on=condition.state,off=condition.selector&0x7F;
        return std::isfinite(hour) && NativeModelTimeVisible(
            {true, uint8_t(on), uint8_t(off)}, hour);
    }
    return worldSwapGroups[condition.selector]==condition.state;
}

bool CArchiveBrowser::placementEnabled(const CWorldPlacement& placement,float hour) const {
    if (!NativeModelCanRender(placement.nativeModelTime, hour, true, placement.nativeTimePartnerResident)) return false;
    if(!hiddenScriptPlacements.empty()) {
        const uintptr_t address=reinterpret_cast<uintptr_t>(&placement);
        const uintptr_t first=reinterpret_cast<uintptr_t>(worldPlacements.data());
        if(address>=first) {
            const size_t index=(address-first)/sizeof(CWorldPlacement);
            if(index<worldPlacements.size()&&&placement==&worldPlacements[index]&&
                hiddenScriptPlacements.count(index))return false;
        }
    }
    return placementWorldConditionsEnabled(placement, hour, false);
}

bool CArchiveBrowser::placementWorldConditionsEnabled(const CWorldPlacement& placement,
    float hour, bool clockOnly) const {
    if (placement.nativeInstanceIndex != UINT32_MAX) return true;
    const auto enabled = [&](const WorldSwapCondition& condition) {
        const bool timed = (condition.selector & 0x80u) != 0 && condition.selector != 0xffu;
        return (clockOnly && !timed) || swapConditionEnabled(condition, hour);
    };
    if (!placementConditions.empty()) {
        const auto row = placementConditions.find(placement.iplId);
        if (row != placementConditions.end() && !enabled(row->second)) return false;
    }
    return true;
}

bool CArchiveBrowser::worldStreamingComplete(float hour) const {
    if(worldPlacements.empty()||worldMeshCache.empty())return false;
    const auto visible=visibleSectors(true);
    for(const auto& placement:worldPlacements) {
        if(!NativeModelTimeVisible(placement.nativeModelTime,hour)||
            !placementVisible(placement,visible,hour)||!placementEnabled(placement,hour))continue;
        if(!decodedWorldMeshKeys.count((uint64_t(placement.sectorIndex)<<32)|placement.resourceIndex))return false;
    }
    return true;
}

bool CArchiveBrowser::placementVisible(const CWorldPlacement& placement,const std::vector<bool>& sectors) {
    if(placement.visibilitySectors.empty())return !placement.compiledSectorVisibility;
    for(uint32_t index:placement.visibilitySectors)if(index<sectors.size()&&sectors[index])return true;
    return false;
}

bool CArchiveBrowser::placementVisible(const CWorldPlacement& placement,
    const std::vector<bool>& sectors,float hour) const {
    if (!NativeModelCanRender(placement.nativeModelTime, hour, true, placement.nativeTimePartnerResident))
        return false;
    if(placementVisible(placement,sectors))return placementWorldConditionsEnabled(placement,hour,true);
    for(const auto& membership:placement.conditionalVisibilitySectors)
        if(membership.sectorIndex<sectors.size()&&sectors[membership.sectorIndex]&&
            swapConditionEnabled({membership.selector,membership.state},hour))
            return placementWorldConditionsEnabled(placement,hour,true);
    return false;
}

bool CArchiveBrowser::placementInSector(const CWorldPlacement& placement,uint32_t sector) {
    return placement.sectorIndex==sector||std::find(placement.visibilitySectors.begin(),
        placement.visibilitySectors.end(),sector)!=placement.visibilitySectors.end()||
        std::any_of(placement.conditionalVisibilitySectors.begin(),placement.conditionalVisibilitySectors.end(),
            [sector](const auto& membership){return membership.sectorIndex==sector;});
}

void CArchiveBrowser::prepareCompiledGrass(const CWorld* world) {
    if(worldMeshCache.empty()||worldPlacements.empty())return;
    using Raster=eGrassRaster;
    using Texture=CDirectTextureResource;
    using Slots=std::map<uint32_t,CGrassSlot>;
    const bool probe=world&&!world->instances.empty()&&!world->collisionModels.empty();
    std::map<int32_t,std::vector<const Texture*>> textures;
    std::map<const uint8_t*,Raster> imageClass;
    std::map<const Texture*,Raster> classes;
    std::set<uint32_t> candidateIds;
    for(const auto& t:directTextureCache)if(t.materialId>=0) {
        textures[t.materialId].push_back(&t);
        auto found=imageClass.emplace(t.rgba.data(),Raster::None);
        if(found.second)found.first->second=GrassRaster(t,Raster::None);
        auto kind=found.first->second;
        // Distinct aliases can give a shared diffuse different authored material names.
        const auto authored=NamedGrass(t.name);
        if(authored!=Raster::None)kind=GrassRaster(t,authored);
        classes[&t]=kind;
        if(kind==Raster::Pure||kind==Raster::Blend||(probe&&kind==Raster::Candidate))candidateIds.insert(t.materialId);
    }
    if(candidateIds.empty())return;
    std::map<uint64_t,const CWorldPlacement*> placements;
    for(const auto& p:worldPlacements)placements.emplace((uint64_t(p.sectorIndex)<<32)|p.resourceIndex,&p);
    std::map<uint32_t,Raster> named;
    struct Job { CWorldMesh* mesh;const CWorldPlacement* placement;Slots slots; };
    std::vector<Job> jobs;
    struct Evidence {unsigned attempts=0,hits=0;std::array<CVector,10> samples{};};
    std::map<const uint8_t*,Evidence> evidence;
    std::map<const Texture*,std::set<size_t>> unconfirmed;
    unsigned attempts=0;
    size_t usedBudget=0;
    for(auto& m:worldMeshCache) {
        if(m.grassTerrain){usedBudget+=m.grassTerrain->triangles.size()-m.triangles.size();continue;}
        if(m.nativeVegetation||m.triangles.empty()||m.vertices.empty())continue;
        auto where=placements.find((uint64_t(m.sectorIndex)<<32)|m.resourceIndex);
        if(where==placements.end())continue;
        const auto& p=*where->second;
        const auto& mesh=std::as_const(m);
        std::map<uint32_t,std::pair<Raster,const Texture*>> resolved;
        Slots slots;
        for(const auto& f:mesh.triangles) {
            if(!candidateIds.count(f.textureId))continue;
            auto slot=resolved.emplace(f.textureId,std::make_pair(Raster::None,nullptr));
            if(slot.second) {
                Raster native=Raster::None;

                const Texture* texture=nullptr;
                const auto tex=textures.find(int32_t(f.textureId));
                if(tex!=textures.end())texture=ResolveWorldTexture(tex->second,mesh,p);
                auto kind=texture?classes.at(texture):Raster::None;
                if(native!=Raster::None)kind=texture?GrassRaster(*texture,native):native;
                slot.first->second={kind,texture};
                if(kind==Raster::Pure||(kind==Raster::Blend&&texture))slots.emplace(f.textureId,CGrassSlot{texture,kind==Raster::Blend});
            }
            const auto [kind,texture]=slot.first->second;
            if(kind!=Raster::Candidate||!probe||!texture)continue;
            auto& proof=evidence[texture->rgba.data()];
            if(proof.hits>=2||proof.attempts>=proof.samples.size()||attempts>=640)continue;
            if(f.a>=mesh.vertices.size()||f.b>=mesh.vertices.size()||f.c>=mesh.vertices.size())continue;
            const auto& a=mesh.vertices[f.a];const auto& b=mesh.vertices[f.b];const auto& c=mesh.vertices[f.c];
            auto transform=[&](const CWorldMeshVertex& v) {
                const auto* m=p.matrix;
                return CVector{m[0]*v.x+m[4]*v.y+m[8]*v.z+m[12],
                    m[1]*v.x+m[5]*v.y+m[9]*v.z+m[13],m[2]*v.x+m[6]*v.y+m[10]*v.z+m[14]};
            };
            const auto u=transform(a),v=transform(b),w=transform(c);
            const float x=(v.y-u.y)*(w.z-u.z)-(v.z-u.z)*(w.y-u.y),
                y=(v.z-u.z)*(w.x-u.x)-(v.x-u.x)*(w.z-u.z),z=(v.x-u.x)*(w.y-u.y)-(v.y-u.y)*(w.x-u.x);
            if(std::fabs(z)<.8f||std::fabs(z)<std::hypot(x,y,z)*.83f)continue;
            const CVector center{(u.x+v.x+w.x)/3,(u.y+v.y+w.y)/3,(u.z+v.z+w.z)/3};
            bool distinct=true;
            for(unsigned i=0;i<proof.attempts;++i)
                if(std::hypot(proof.samples[i].x-center.x,proof.samples[i].y-center.y)<2){distinct=false;break;}
            if(!distinct)continue;
            proof.samples[proof.attempts++]=center;++attempts;
            uint8_t surface=255;
            const float hit=TraceNativeGround(*world,{center.x,center.y,center.z+.45f},
                {center.x,center.y,center.z-.45f},surface);
            if(surface==2&&hit>.04f&&hit<.96f)++proof.hits;
        }
        const size_t index=jobs.size();
        for(const auto& [id,value]:resolved)if(probe&&value.first==Raster::Candidate&&value.second) {
            unconfirmed[value.second].insert(index);slots.emplace(id,CGrassSlot{value.second,true});
        }
        if(!slots.empty())jobs.push_back({&m,&p,std::move(slots)});
    }
    // Native anonymous rasters require both a grass-like diffuse and two separate
    // ground contacts on retail grass surface 2. A green wall alone never qualifies.
    for(const auto& [texture,indices]:unconfirmed)if(evidence[texture->rgba.data()].hits<2)
        for(const auto index:indices)jobs[index].slots.erase(uint32_t(texture->materialId));
    jobs.erase(std::remove_if(jobs.begin(),jobs.end(),[](const Job& job){return job.slots.empty();}),jobs.end());
    // Whole-area worst case is bounded even when a modified level uses grass everywhere.
    // Keep half of the no-DTZ budget available for collision-verified blends after attachment.
    const size_t areaLimit=probe?65536:32768;
    if(jobs.empty()||usedBudget>=areaLimit)return;
    const size_t budget=std::min<size_t>(1536,(areaLimit-usedBudget)/jobs.size());
    for(auto& job:jobs)job.mesh->grassTerrain=TessellateGrass(*job.mesh,*job.placement,job.slots,budget);
}

void CArchiveBrowser::prepareCompiledTrunks() {
    // Native 32-bit LVZ/IMG raster slots often have numeric display names.
    // Trust a verified tree owner there, then require an actual root-spanning
    // ring structure before replacing any triangle. Named textures (e.g. the
    // wide-format native raster) can instead identify individual bark slots.
    std::map<int32_t,std::vector<const CDirectTextureResource*>> textures;
    std::set<uint32_t> namedBark;
    for(const auto& texture:directTextureCache)if(texture.materialId>=0) {
        textures[texture.materialId].push_back(&texture);
        if(TrunkMaterial("tree",texture.name))namedBark.insert(uint32_t(texture.materialId));
    }
    if(verifiedWorldResourceNames.empty()&&namedBark.empty())return;
    std::map<uint64_t,const CWorldPlacement*> placement;
    for(const auto& p:worldPlacements)placement.emplace((uint64_t(p.sectorIndex)<<32)|p.resourceIndex,&p);
    std::map<uint32_t,std::string> rasterNames;
    using Key=std::tuple<std::uintptr_t,std::uintptr_t,bool,std::vector<unsigned>>;
    std::map<Key,std::shared_ptr<const CWorldMesh>> prepared;
    for(auto& mesh:worldMeshCache) {
        if(mesh.roundedTrunk||mesh.vertices.empty()||mesh.triangles.empty())continue;
        const auto label=verifiedWorldResourceNames.find(mesh.resourceIndex);
        const std::string owner=label!=verifiedWorldResourceNames.end()?label->second:std::string{};
        const bool tree=!owner.empty()&&TrunkMaterial(owner,"bark");
        if(!tree&&namedBark.empty())continue;
        const auto location=placement.find((uint64_t(mesh.sectorIndex)<<32)|mesh.resourceIndex);
        if(location==placement.end())continue;
        std::set<unsigned> slots;
        if(!tree||!namedBark.empty())for(const auto& f:std::as_const(mesh).triangles)slots.insert(f.textureId);
        std::vector<unsigned> bark;
        for(unsigned id:slots) {

            if(!namedBark.count(id))continue;
            const auto& material=textures.at(int32_t(id));
            const auto* texture=ResolveWorldTexture(material,mesh,*location->second);
            if(texture&&TrunkMaterial(owner,texture->name))bark.push_back(id);
        }
        if(!tree&&bark.empty())continue;
        const auto& original=std::as_const(mesh);
        const Key key{reinterpret_cast<std::uintptr_t>(original.vertices.data()),
            reinterpret_cast<std::uintptr_t>(original.triangles.data()),tree,bark};
        auto found=prepared.emplace(key,nullptr);
        if(found.second)found.first->second=bark.empty()?RoundTrunk(original):
            RoundTrunkMaterials(original,bark);
        const auto& shape=found.first->second;
        if(!shape)continue;
        // Equal buffers can be placed in different texture scopes. Share the
        // generated vertices/indices but retain each sector's own lookup keys.
        auto scoped=std::make_shared<CWorldMesh>(mesh);
        scoped->vertices=shape->vertices;scoped->triangles=shape->triangles;scoped->bounds=shape->bounds;
        mesh.roundedTrunk=std::move(scoped);
    }
}

void CArchiveBrowser::buildWorldMeshes() {
    ++worldViewerRevision;
    worldPacketError.clear();
    verifiedWorldResourceNames.clear();
    worldMeshCache.clear();
    decodedWorldMeshKeys.clear();
    masterMeshResourceIdCache.clear();
    imgResourceRowCache.clear();
    resourceResolutionCache.clear();
    if (currentImgBytes.empty() || currentLvzBytes.empty()) return;

    const bool psp = isPspCompiledWorld(currentLvzBytes, currentImgBytes);
    const auto validatePackets = [&](const std::vector<uint8_t>& bytes, size_t start,
                                     size_t end, uint32_t resource, const char* source) {
        if (psp || !worldPacketError.empty()) return worldPacketError.empty();
        ParsedWorldMaterialList materials;
        if (!parseWorldMaterialList(bytes, start, end, materials)) return true;
        const std::string label = std::string(source) + " RES " + std::to_string(resource);
        const auto packets = ValidatePs2WorldResource(bytes, start, end, materials.rowLength, label, false);
        if (packets.safe()) return true;
        worldPacketError = packets.firstError();
        return false;
    };
    const uint32_t slaveStride = 8u; // OverlayResource {id, pointer}.

    std::set<uint64_t> neededKeys;
    std::set<std::tuple<int32_t, int32_t, uint32_t>> neededAreaKeys;
    for (const CWorldPlacement& placement : worldPlacements) {
        uint64_t key = (uint64_t(placement.sectorIndex) << 32) | uint64_t(placement.resourceIndex);
        neededKeys.insert(key);
        neededAreaKeys.emplace(int32_t(placement.sectorX / 3u),
            int32_t(placement.sectorY / 3u), placement.resourceIndex);
    }
    std::set<uint32_t> neededResourceIds;
    std::map<uint64_t, uint32_t> placementCounts;
    std::map<uint64_t, const CWorldPlacement*> firstPlacementByKey;
    for (const CWorldPlacement& placement : worldPlacements) {
        neededResourceIds.insert(placement.resourceIndex);
        uint64_t key = (uint64_t(placement.sectorIndex) << 32) | uint64_t(placement.resourceIndex);
        placementCounts[key]++;
        if (firstPlacementByKey.find(key) == firstPlacementByKey.end()) firstPlacementByKey[key] = &placement;
    }
    for (const auto& namedResource : masterResourceNameOverrides) {
        neededResourceIds.insert(namedResource.first);
    }
    if (neededResourceIds.empty()) return;

    struct CandidateMesh {
        CWorldMesh mesh;
        uint64_t payloadOffset = 0;
        std::string source;
        uint64_t textureScopeOffset = uint64_t(-1);
        int32_t scopeCellX = 0;
        int32_t scopeCellY = 0;
        bool hasScopeCell = false;
    };
    // Stable ownership stores each decoded geometry once; lookup tables carry pointers.
    std::deque<CandidateMesh> candidateStorage;
    using GeometryKey = std::tuple<bool, uint64_t, size_t, size_t>;
    using GeometryBuffers = std::pair<CSharedBuffer<CWorldMeshVertex>,
        CSharedBuffer<CWorldMeshTriangle>>;
    std::map<GeometryKey, GeometryBuffers> geometryByPayload;
    const auto shareGeometry = [&](CWorldMesh& mesh, bool inImg) {
        const GeometryKey key{inImg, mesh.rawOffset, mesh.vertices.size(), mesh.triangles.size()};
        const auto existing = geometryByPayload.find(key);
        if (existing == geometryByPayload.end()) {
            geometryByPayload.emplace(key, GeometryBuffers{mesh.vertices, mesh.triangles});
        } else {
            mesh.vertices = existing->second.first;
            mesh.triangles = existing->second.second;
        }
    };
    std::map<uint64_t, std::vector<const CandidateMesh*>> exactMeshes;
    std::map<uint32_t, std::vector<const CandidateMesh*>> meshesByResource;
    std::map<uint64_t, std::vector<const CandidateMesh*>> meshesByRowResource;
    std::map<uint32_t, std::vector<const CandidateMesh*>> officialAreaMeshes;
    std::map<uint32_t, std::vector<const CandidateMesh*>> masterLvzMeshes;
    std::map<uint32_t, std::vector<const CandidateMesh*>> continuationMeshes;
    std::set<std::tuple<uint32_t, uint32_t, uint64_t>> parsedPayloads;

    auto rememberCandidate = [&](uint32_t sectorIndex, uint32_t sectorY, uint32_t resourceId,
                                 uint64_t rawOffset, uint64_t maxEnd, const std::string& source,
                                 bool sameSector, CImgResourceRow* record,
                                 uint64_t textureScopeOffset = uint64_t(-1),
                                 int32_t scopeCellX = 0, int32_t scopeCellY = 0, bool hasScopeCell = false) {
        if (neededResourceIds.find(resourceId) == neededResourceIds.end()) return;
        if (sameSector && !neededKeys.count((uint64_t(sectorIndex) << 32) | resourceId)) return;
        // AREA resource IDs are local to their streaming cell. The resolver
        // rejects other cells later; avoid decoding those unusable candidates.
        if (hasScopeCell && !neededAreaKeys.count({scopeCellX, scopeCellY, resourceId})) return;
        if (rawOffset + 4 > currentImgBytes.size() || maxEnd <= rawOffset + 4) return;
        if (parsedPayloads.find({sectorIndex, resourceId, rawOffset}) != parsedPayloads.end()) return;
        if (!validatePackets(currentImgBytes, size_t(rawOffset), size_t(maxEnd), resourceId, "IMG")) return;
        CWorldMesh mesh;
        size_t descriptorOffset = size_t(rawOffset);
        if (!parseWorldOverlayMeshNear(currentImgBytes, size_t(rawOffset), size_t(maxEnd), sectorIndex, resourceId, mesh, descriptorOffset) ||
            !mesh.emptyGeometry && (mesh.vertices.empty() || mesh.triangles.empty())) return;
        if (descriptorOffset != rawOffset &&
            !validatePackets(currentImgBytes, descriptorOffset, size_t(maxEnd), resourceId, "IMG")) return;
        parsedPayloads.insert({sectorIndex, resourceId, rawOffset});
        mesh.rawOffset = descriptorOffset;
        mesh.textureScopeOffset = textureScopeOffset;
        mesh.textureScopeInImg = true;
        mesh.textureScopeCellX = scopeCellX;
        mesh.textureScopeCellY = scopeCellY;
        mesh.hasTextureScopeCell = hasScopeCell;
        shareGeometry(mesh, true);
        candidateStorage.push_back({std::move(mesh), uint64_t(descriptorOffset), source,
                                textureScopeOffset, scopeCellX, scopeCellY, hasScopeCell});
        const CandidateMesh* candidate = &candidateStorage.back();
        if (record != nullptr) {
            record->decodedAsMesh = true;
            record->payloadOffset = descriptorOffset;
            if (record->layout == "AERA s16_RES/s16_modelInfo/u32_ptr" &&
                record->secondaryId >= 0) {
                candidateStorage.back().mesh.nativeModelInfoId = record->secondaryId;
            }
        }
        uint64_t key = (uint64_t(sectorIndex) << 32) | uint64_t(resourceId);
        if (sameSector) exactMeshes[key].push_back(candidate);
        uint64_t rowKey = (uint64_t(sectorY) << 32) | uint64_t(resourceId);
        meshesByRowResource[rowKey].push_back(candidate);
        meshesByResource[resourceId].push_back(candidate);
    };

    std::vector<uint64_t> containerStarts;
    for (const auto& sector : worldSectors) containerStarts.push_back(sector.imgOffset);
    std::sort(containerStarts.begin(), containerStarts.end());
    containerStarts.erase(std::unique(containerStarts.begin(), containerStarts.end()), containerStarts.end());

    for (const CWorldSector& sector : worldSectors) {
        uint64_t cont = sector.imgOffset;
        uint64_t declaredEnd = std::min<uint64_t>(currentImgBytes.size(), sector.imgOffset + sector.byteSize);
        // Resource payloads end before the WRLD relocation list. In SUBURB
        // the final resident allocation can be a complete eight-byte mesh.
        const uint32_t dataEnd = readU32(currentLvzBytes, size_t(sector.headerOffset) + 12u);
        if (dataEnd >= 0x20u) declaredEnd = std::min(declaredEnd, cont + dataEnd - 0x20u);
        auto nextContainer = std::upper_bound(containerStarts.begin(), containerStarts.end(), cont);
        uint64_t hardEnd = nextContainer == containerStarts.end() ? currentImgBytes.size() : *nextContainer;
        uint64_t end = std::min<uint64_t>(declaredEnd, hardEnd);
        if (cont + 8 > end) continue;

        uint32_t resourcesPointer = readWorldPointer(currentImgBytes, size_t(cont));
        uint32_t resourceCount = readU16(currentImgBytes, size_t(cont) + (4u));
        if (resourceCount == 0 || resourceCount > 4096) continue;

        uint64_t listStart = cont + uint64_t(resourcesPointer) - 0x20ull;
        if (listStart < cont || listStart + 8ull > end) continue;

        std::vector<uint64_t> resourceStarts{listStart};
        if (listStart + uint64_t(resourceCount) * slaveStride > end) continue;
        for (uint32_t index = 0; index < resourceCount; ++index) {
            const size_t row = size_t(listStart) + size_t(index) * slaveStride;
            const uint32_t pointer = readWorldPointer(currentImgBytes, row + (4u));
            if (pointer < 0x20u) continue;
            const uint64_t offset = cont + uint64_t(pointer) - 0x20u;
            if (offset >= cont && offset < end && (offset & 3u) == 0u) resourceStarts.push_back(offset);
        }
        std::sort(resourceStarts.begin(), resourceStarts.end());
        resourceStarts.erase(std::unique(resourceStarts.begin(), resourceStarts.end()), resourceStarts.end());

        auto processRow = [&](uint32_t rowIndex, uint32_t resourceId, uint32_t rawPointer,
                              uint64_t rowOffset, const char* layout) {
            if (neededResourceIds.find(resourceId) == neededResourceIds.end()) return;
            uint64_t key = (uint64_t(sector.sectorIndex) << 32) | uint64_t(resourceId);
            std::vector<uint64_t> offsets;
            auto pushOffset = [&](int64_t value) {
                if (value < 0 || uint64_t(value) + 4 > currentImgBytes.size()) return;
                uint64_t offset = uint64_t(value);
                if ((offset & 3ull) != 0) return;
                if (std::find(offsets.begin(), offsets.end(), offset) == offsets.end()) offsets.push_back(offset);
            };
            pushOffset(int64_t(cont) + int64_t(rawPointer) - 0x20ll);

            CImgResourceRow record;
            record.sectorIndex = sector.sectorIndex;
            record.sectorX = sector.sectorX;
            record.sectorY = sector.sectorY;
            record.rowIndex = rowIndex;
            record.resourceId = resourceId;
            record.tableOffset = rowOffset;
            record.layout = layout;
            record.usedByPlacement = neededKeys.find(key) != neededKeys.end();
            if (!offsets.empty()) record.payloadOffset = offsets.front();
            record.payloadSize = end > record.payloadOffset ? end - record.payloadOffset : 0;

            for (uint64_t offset : offsets) {
                if (offset < cont || offset >= end) continue;
                const auto nextResource = std::upper_bound(resourceStarts.begin(), resourceStarts.end(), offset);
                const uint64_t parseEnd = nextResource == resourceStarts.end() ? end : *nextResource;
                record.payloadSize = parseEnd - offset;
                size_t before = meshesByResource[resourceId].size();
                rememberCandidate(sector.sectorIndex, sector.sectorY, resourceId, offset, parseEnd,
                                  std::string("sector ") + layout, true, &record, cont);
                if (meshesByResource[resourceId].size() > before) break;
            }
            imgResourceRowCache.push_back(std::move(record));
        };

        // OverlayResource layout in both games: s32 RES, u32 pointer.
        if (listStart + uint64_t(resourceCount) * slaveStride <= end) {
            for (uint32_t rowIndex = 0; rowIndex < resourceCount; ++rowIndex) {
                uint64_t row = listStart + uint64_t(rowIndex) * slaveStride;
                int32_t id = readI32(currentImgBytes, size_t(row)+(0u));
                if (id < 0) continue;
                processRow(rowIndex, uint32_t(id), readWorldPointer(currentImgBytes, size_t(row)+(4u)), row, "id_ptr/8");
            }
        }

    }

    // Master WRLD Resource[] contains normal model payloads.  Parse the IDs
    // required by placements plus any resources added during this editing
    // session. VCS uses 12-byte rows.
    CMasterResourceTableInfo masterTableInfo;
    if (locateMasterResourceTable(currentLvzBytes, masterTableInfo)) {
        std::vector<uint32_t> starts;
        starts.reserve(masterTableInfo.count);
        for (uint32_t i = 0; i < masterTableInfo.count; ++i) {
            const size_t row = size_t(masterTableInfo.tableOffset) + size_t(i) * masterTableInfo.stride;
            const uint32_t pointer = readWorldPointer(currentLvzBytes, row);
            if (pointer >= 0x40u && pointer < masterTableInfo.dataEnd) starts.push_back(pointer);
        }
        std::sort(starts.begin(), starts.end());
        starts.erase(std::unique(starts.begin(), starts.end()), starts.end());

        // Discover master model resources independently of world placement.  A
        // Resource[] model can legitimately exist without any sGeomInstance yet
        // (for example, a newly-added mod resource).  This lightweight probe
        // validates one material list and one Leeds VIF strip instead of fully
        // decoding every unplaced resource.
        for (uint32_t i = 0; i < masterTableInfo.count; ++i) {
            const size_t row = size_t(masterTableInfo.tableOffset) + size_t(i) * masterTableInfo.stride;
            const uint32_t pointer = readWorldPointer(currentLvzBytes, row);
            if (pointer < 0x40u || pointer >= masterTableInfo.dataEnd) continue;

            auto next = std::upper_bound(starts.begin(), starts.end(), pointer);
            const size_t payloadEnd = next == starts.end() ? size_t(masterTableInfo.dataEnd) : size_t(*next);
            if (payloadEnd <= pointer + 4u) continue;

            if (psp) {
                PspWorldGeometryLayout layout;
                if (readPspWorldGeometryLayout(currentLvzBytes, pointer, payloadEnd, layout))
                    masterMeshResourceIdCache.push_back(i);
                continue;
            }
            const size_t searchEnd = std::min(payloadEnd, size_t(pointer) + 0x180u);
            bool isMesh = false;
            for (size_t candidate = pointer; candidate + 4u <= searchEnd; candidate += 4u) {
                ParsedWorldMaterialList materialList;
                if (!parseWorldMaterialList(currentLvzBytes, candidate, payloadEnd, materialList)) continue;
                const size_t unpack = findUnpackNear(currentLvzBytes, materialList.streamStart, payloadEnd, 32u);
                if (unpack == SIZE_MAX) continue;
                ParsedWorldStrip firstStrip;
                if (!parseOneWorldVifStrip(currentLvzBytes, unpack, payloadEnd, firstStrip) || firstStrip.vertices.size() < 3u) continue;
                isMesh = true;
                break;
            }
            if (isMesh) masterMeshResourceIdCache.push_back(i);
        }

        for (uint32_t i : neededResourceIds) {
            if (i >= masterTableInfo.count) continue;
            const size_t row = size_t(masterTableInfo.tableOffset) + size_t(i) * masterTableInfo.stride;
            const uint32_t pointer = readWorldPointer(currentLvzBytes, row);
            if (pointer < 0x40u || pointer >= masterTableInfo.dataEnd) continue;

            auto next = std::upper_bound(starts.begin(), starts.end(), pointer);
            const size_t payloadEnd = next == starts.end() ? size_t(masterTableInfo.dataEnd) : size_t(*next);
            if (payloadEnd <= pointer) continue;

            if (!validatePackets(currentLvzBytes, pointer, payloadEnd, i, "LVZ")) continue;
            CWorldMesh mesh;
            size_t descriptorOffset = pointer;
            if (!parseWorldOverlayMeshNear(currentLvzBytes, pointer, payloadEnd, 0xFFFFFFFFu, i, mesh, descriptorOffset) ||
                !mesh.emptyGeometry && (mesh.vertices.empty() || mesh.triangles.empty())) continue;

            mesh.rawOffset = descriptorOffset;
            mesh.textureScopeOffset = 0u;
            mesh.textureScopeInImg = false;
            shareGeometry(mesh, false);
            candidateStorage.push_back({std::move(mesh), uint64_t(descriptorOffset), "master LVZ", 0u, 0, 0, false});
            const CandidateMesh* candidate = &candidateStorage.back();
            masterLvzMeshes[i].push_back(candidate);
            meshesByResource[i].push_back(candidate);
        }
    }

    std::set<uint64_t> sectorContainerOffsets;
    for (const auto& sector : worldSectors) sectorContainerOffsets.insert(sector.imgOffset);

    // Authoritative VCS AreaInfo[] -> AERA AreaResource[] path.  These rows are
    // s16 RES, s16 CBaseModelInfo id, u32 chunk-relative pointer and account for
    // many high-number streamed models absent from sector-local tables.
    std::vector<std::tuple<uint32_t, int16_t, int16_t, uint32_t, uint32_t, uint32_t>> bestAreas;
    int bestAreaScore = -1;
    for (size_t pairOffset = 0x150; pairOffset + 8 <= std::min<size_t>(currentLvzBytes.size(), 0x508); pairOffset += 4) {
        uint32_t count = readU32(currentLvzBytes, pairOffset);
        uint32_t table = readU32(currentLvzBytes, pairOffset + 4);
        if (count == 0 || count > 1024 || table < 0x20 || uint64_t(table) + uint64_t(count) * 16ull > currentLvzBytes.size()) continue;
        std::vector<std::tuple<uint32_t, int16_t, int16_t, uint32_t, uint32_t, uint32_t>> areas;
        for (uint32_t i = 0; i < count; ++i) {
            size_t row = size_t(table) + size_t(i) * 16u;
            int16_t cellX = readI16(currentLvzBytes, row);
            int16_t cellY = readI16(currentLvzBytes, row + 2);
            uint32_t fileOffset = readU32(currentLvzBytes, row + 4);
            uint32_t fileSize = readU32(currentLvzBytes, row + 8);
            uint32_t declaredResources = readU32(currentLvzBytes, row + 12);
            if (fileSize < 0x28 || uint64_t(fileOffset) + fileSize > currentImgBytes.size()) continue;
            if (!isAreaIdent(readU32(currentImgBytes, fileOffset))) continue;
            areas.emplace_back(i, cellX, cellY, fileOffset, fileSize, declaredResources);
        }
        if (areas.size() < std::min<size_t>(count, 3u)) continue;
        int score = int(areas.size() * 1000u) - std::abs(int(count) - int(areas.size()));
        if (pairOffset == 0x2F0) score += 100;
        if (score > bestAreaScore) { bestAreaScore = score; bestAreas = std::move(areas); }
    }

    for (const auto& area : bestAreas) {
        uint32_t areaIndex, base, fileSize, declaredResources;
        int16_t cellX, cellY;
        std::tie(areaIndex, cellX, cellY, base, fileSize, declaredResources) = area;
        int32_t resourceCount = readI32(currentImgBytes, size_t(base) + 0x20);
        uint32_t resourcesPointer = readU32(currentImgBytes, size_t(base) + 0x24);
        if (resourceCount <= 0 || resourceCount > 4096) continue;
        if (declaredResources <= 4096 && declaredResources != uint32_t(resourceCount)) {
            // Mismatch is diagnostic only; the validated AERA header is authoritative.
        }
        uint64_t table = uint64_t(base) + resourcesPointer;
        uint32_t reloc = readU32(currentImgBytes, size_t(base) + 0x10);
        uint64_t dataEnd = uint64_t(base) + ((reloc >= 0x20 && reloc <= fileSize) ? reloc : fileSize);
        dataEnd = std::min<uint64_t>(dataEnd, currentImgBytes.size());
        if (table < uint64_t(base) + 0x20ull || table + uint64_t(resourceCount) * 8ull > uint64_t(base) + fileSize) continue;

        std::vector<uint64_t> allocationStarts;
        for (int32_t rowIndex = 0; rowIndex < resourceCount; ++rowIndex) {
            const uint32_t pointer = readU32(currentImgBytes, size_t(table) + size_t(rowIndex) * 8u + 4u);
            const uint64_t offset = uint64_t(base) + pointer;
            if (pointer >= 0x20u && offset < dataEnd) allocationStarts.push_back(offset);
        }
        std::sort(allocationStarts.begin(), allocationStarts.end());
        allocationStarts.erase(std::unique(allocationStarts.begin(), allocationStarts.end()), allocationStarts.end());

        for (int32_t rowIndex = 0; rowIndex < resourceCount; ++rowIndex) {
            uint64_t row = table + uint64_t(rowIndex) * 8ull;
            int16_t resourceId = readI16(currentImgBytes, size_t(row));
            int16_t secondaryId = readI16(currentImgBytes, size_t(row) + 2);
            uint32_t pointer = readU32(currentImgBytes, size_t(row) + 4);
            if (resourceId < 0 || neededResourceIds.find(uint32_t(resourceId)) == neededResourceIds.end()) continue;
            uint64_t rawOffset = uint64_t(base) + pointer;
            if (pointer < 0x20 || rawOffset + 8 > dataEnd) continue;

            CImgResourceRow record;
            record.sectorIndex = 0x80000000u + areaIndex;
            record.sectorX = uint32_t(int32_t(cellX));
            record.sectorY = uint32_t(int32_t(cellY));
            record.rowIndex = uint32_t(rowIndex);
            record.resourceId = uint32_t(resourceId);
            record.secondaryId = secondaryId;
            record.tableOffset = row;
            record.payloadOffset = rawOffset;
            const auto nextAllocation = std::upper_bound(allocationStarts.begin(), allocationStarts.end(), rawOffset);
            const uint64_t payloadEnd = nextAllocation == allocationStarts.end() ? dataEnd : *nextAllocation;
            record.payloadSize = payloadEnd - rawOffset;
            record.layout = "AERA s16_RES/s16_modelInfo/u32_ptr";
            record.usedByPlacement = true;

            size_t before = meshesByResource[uint32_t(resourceId)].size();
            rememberCandidate(record.sectorIndex, uint32_t(int32_t(cellY)), uint32_t(resourceId), rawOffset, payloadEnd,
                              "official AERA", false, &record, uint64_t(base), int32_t(cellX), int32_t(cellY), true);
            if (meshesByResource[uint32_t(resourceId)].size() > before) {
                officialAreaMeshes[uint32_t(resourceId)].push_back(meshesByResource[uint32_t(resourceId)].back());
            }
            imgResourceRowCache.push_back(std::move(record));
        }
    }

    // Additional WRLD headers (including interior and linked stream chunks)
    // need the same OverlayResource rules as the sector directory. Never treat
    // the master header as an IMG chunk, and never try absolute pointer forms.
    std::set<uint64_t> linkedContainers = sectorContainerOffsets;
    for (size_t header = 0x20u; header + 0x20u <= currentLvzBytes.size(); header += 4u) {
        if (readU32(currentLvzBytes, header) != WRLD_IDENT) continue;
        const uint32_t size = readU32(currentLvzBytes, header + 8u);
        const uint32_t dataEnd = readU32(currentLvzBytes, header + 12u);
        const uint32_t reloc = readU32(currentLvzBytes, header + 16u);
        const uint32_t relocCount = readU32(currentLvzBytes, header + 20u);
        const uint64_t base = readU32(currentLvzBytes, header + 24u);
        if (size < 0x28u || size > 0x04000000u || dataEnd < 0x20u || dataEnd > size ||
            reloc < dataEnd || uint64_t(reloc) + uint64_t(relocCount) * 4u > size ||
            base + size - 0x20u > currentImgBytes.size()) continue;
        if (!linkedContainers.insert(base).second) continue;
        const uint64_t end = base + dataEnd - 0x20u;
        if (base + 8u > end) continue;
        const uint32_t tablePointer = readWorldPointer(currentImgBytes, size_t(base));
        const uint32_t count = readU16(currentImgBytes, size_t(base) + (4u));
        if (tablePointer < 0x20u || count == 0u || count > 4096u) continue;
        const uint64_t table = base + tablePointer - 0x20u;
        if (table < base || table + uint64_t(count) * slaveStride > end) continue;
        std::vector<std::pair<uint32_t, uint64_t>> rows;
        std::vector<uint64_t> starts{table};
        for (uint32_t index = 0u; index < count; ++index) {
            const uint32_t id = readU32(currentImgBytes, size_t(table) + size_t(index) * slaveStride+(0u));
            const uint32_t pointer = readWorldPointer(currentImgBytes, size_t(table) + size_t(index) * slaveStride+(4u));
            if (pointer < 0x20u) continue;
            const uint64_t offset = base + pointer - 0x20u;
            if (offset < base || offset + 4u > end || (offset & 3u)) continue;
            rows.emplace_back(id, offset); starts.push_back(offset);
        }
        std::sort(starts.begin(), starts.end());
        starts.erase(std::unique(starts.begin(), starts.end()), starts.end());
        for (const auto& row : rows) {
            const auto next = std::upper_bound(starts.begin(), starts.end(), row.second);
            const uint64_t allocationEnd = next == starts.end() ? end : *next;
            rememberCandidate(0xB0000000u + uint32_t(header), 0xFFFFFFFFu, row.first, row.second,
                              allocationEnd, "linked WRLD OverlayResource", false, nullptr, base);
        }
    }
    // Material IDs identify textures, never the containing model. Headerless
    // strips without a Resource[] binding remain unresolved instead of being
    // assigned to RES or RES-1 by resemblance.

    for (const auto& count : placementCounts) {
        uint32_t sectorIndex = uint32_t(count.first >> 32);
        uint32_t resourceId = uint32_t(count.first & 0xFFFFFFFFu);
        CResourceResolution resolution;
        resolution.sectorIndex = sectorIndex;
        resolution.resourceId = resourceId;
        resolution.placementCount = count.second;
        if (sectorIndex < worldSectors.size()) {
            resolution.sectorX = worldSectors[sectorIndex].sectorX;
            resolution.sectorY = worldSectors[sectorIndex].sectorY;
        }

        auto official = officialAreaMeshes.find(resourceId);
        auto master = masterLvzMeshes.find(resourceId);
        auto continuation = continuationMeshes.find(resourceId);
        auto exact = exactMeshes.find(count.first);
        uint64_t rowKey = (uint64_t(resolution.sectorY) << 32) | uint64_t(resourceId);
        auto rowCandidates = meshesByRowResource.find(rowKey);
        auto placementFitScore = [&](const CandidateMesh& candidate, const CWorldPlacement& placement,
                                     double& outRadiusRatio, double& outCenterError) -> double {
            outRadiusRatio = std::numeric_limits<double>::infinity();
            outCenterError = std::numeric_limits<double>::infinity();
            if (candidate.mesh.vertices.empty()) return std::numeric_limits<double>::infinity();

            float minX = candidate.mesh.vertices.front().x;
            float maxX = minX;
            float minY = candidate.mesh.vertices.front().y;
            float maxY = minY;
            float minZ = candidate.mesh.vertices.front().z;
            float maxZ = minZ;
            if (candidate.mesh.bounds.valid) {
                minX = float(candidate.mesh.bounds.minimum[0]);
                minY = float(candidate.mesh.bounds.minimum[1]);
                minZ = float(candidate.mesh.bounds.minimum[2]);
                maxX = float(candidate.mesh.bounds.maximum[0]);
                maxY = float(candidate.mesh.bounds.maximum[1]);
                maxZ = float(candidate.mesh.bounds.maximum[2]);
            } else {
                for (const auto& vertex : candidate.mesh.vertices) {
                    minX = std::min(minX, vertex.x); maxX = std::max(maxX, vertex.x);
                    minY = std::min(minY, vertex.y); maxY = std::max(maxY, vertex.y);
                    minZ = std::min(minZ, vertex.z); maxZ = std::max(maxZ, vertex.z);
                }
            }

            double wx0 = std::numeric_limits<double>::infinity();
            double wy0 = wx0;
            double wz0 = wx0;
            double wx1 = -wx0;
            double wy1 = -wx0;
            double wz1 = -wx0;
            for (float x : {minX, maxX}) {
                for (float y : {minY, maxY}) {
                    for (float z : {minZ, maxZ}) {
                        const double wx = placement.matrix[0] * x + placement.matrix[4] * y + placement.matrix[8] * z + placement.matrix[12];
                        const double wy = placement.matrix[1] * x + placement.matrix[5] * y + placement.matrix[9] * z + placement.matrix[13];
                        const double wz = placement.matrix[2] * x + placement.matrix[6] * y + placement.matrix[10] * z + placement.matrix[14];
                        wx0 = std::min(wx0, wx); wx1 = std::max(wx1, wx);
                        wy0 = std::min(wy0, wy); wy1 = std::max(wy1, wy);
                        wz0 = std::min(wz0, wz); wz1 = std::max(wz1, wz);
                    }
                }
            }

            const double cx = (wx0 + wx1) * 0.5;
            const double cy = (wy0 + wy1) * 0.5;
            const double cz = (wz0 + wz1) * 0.5;
            const double radius = std::sqrt((wx1 - cx) * (wx1 - cx) +
                                            (wy1 - cy) * (wy1 - cy) +
                                            (wz1 - cz) * (wz1 - cz));
            const double targetRadius = std::max(0.0001, double(std::fabs(placement.boundRadius)));
            outCenterError = std::sqrt((cx - placement.boundX) * (cx - placement.boundX) +
                                       (cy - placement.boundY) * (cy - placement.boundY) +
                                       (cz - placement.boundZ) * (cz - placement.boundZ));
            outRadiusRatio = radius / targetRadius;
            if (!std::isfinite(outCenterError) || !std::isfinite(outRadiusRatio) || outRadiusRatio <= 0.0) {
                return std::numeric_limits<double>::infinity();
            }
            return outCenterError / targetRadius + std::fabs(std::log(outRadiusRatio));
        };

        auto candidateFitsPlacement = [&](const CandidateMesh& candidate, const CWorldPlacement& placement,
                                          double* outScore = nullptr) -> bool {
            double radiusRatio = 0.0;
            double centerError = 0.0;
            const double score = placementFitScore(candidate, placement, radiusRatio, centerError);
            if (outScore != nullptr) *outScore = score;
            if (!std::isfinite(score)) return false;

            const double targetRadius = std::max(0.0001, double(std::fabs(placement.boundRadius)));
            const double normalizedCenterError = centerError / targetRadius;

            // Retail WRLD placements carry a world-space bounding sphere.  A
            // decoded payload which becomes only a tiny fraction of that sphere,
            // or explodes far beyond it, is almost certainly a false mesh parse
            // or a RES collision from another container.  This is especially
            // visible on VCS UNDERWATER/seabed resources because their legitimate
            // matrices intentionally use large 256/512 basis scales.
            if (radiusRatio < 0.18 || radiusRatio > 2.75) return false;
            if (normalizedCenterError > 1.75) return false;
            return score <= 2.65;
        };

        auto scopeMatchesPlacement = [&](const CandidateMesh& candidate) {
            if (!candidate.hasScopeCell) return true;
            return candidate.scopeCellX == int32_t(resolution.sectorX / 3u) &&
                   candidate.scopeCellY == int32_t(resolution.sectorY / 3u);
        };

        auto chooseByPlacement = [&](const std::vector<const CandidateMesh*>& candidates) -> const CandidateMesh* {
            if (candidates.empty()) return nullptr;
            auto placementIt = firstPlacementByKey.find(count.first);
            if (placementIt == firstPlacementByKey.end() || placementIt->second == nullptr) return nullptr;
            const CWorldPlacement& placement = *placementIt->second;
            const CandidateMesh* best = nullptr;
            double bestScore = std::numeric_limits<double>::infinity();
            for (const CandidateMesh* candidatePointer : candidates) {
                const CandidateMesh& candidate = *candidatePointer;
                if (!scopeMatchesPlacement(candidate)) continue;
                if (candidate.mesh.emptyGeometry) return &candidate;
                double score = std::numeric_limits<double>::infinity();
                if (!candidateFitsPlacement(candidate, placement, &score)) continue;
                if (score < bestScore) {
                    bestScore = score;
                    best = &candidate;
                }
            }
            return best;
        };

        auto chooseAreaLocalCandidate = [&](const std::vector<const CandidateMesh*>& candidates) -> const CandidateMesh* {
            if (candidates.empty()) return nullptr;
            auto placementIt = firstPlacementByKey.find(count.first);
            if (placementIt == firstPlacementByKey.end() || placementIt->second == nullptr) return nullptr;
            const CWorldPlacement& placement = *placementIt->second;
            const int32_t expectedCellX = int32_t(placement.sectorX / 3u);
            const int32_t expectedCellY = int32_t(placement.sectorY / 3u);

            if (psp) {
                const CandidateMesh* authoritative = nullptr;
                size_t matchingResources = 0;
                for (const CandidateMesh* candidate : candidates) {
                    if (!candidate->hasScopeCell || candidate->scopeCellX != expectedCellX ||
                        candidate->scopeCellY != expectedCellY) continue;
                    authoritative = candidate;
                    ++matchingResources;
                }
                // An exact AERA cell/Resource[] binding is authoritative. Light
                // submeshes legitimately cover only part of the instance sphere.
                if (matchingResources == 1u) return authoritative;
            }
            const CandidateMesh* best = nullptr;
            int bestCellDistance = (std::numeric_limits<int>::max)();
            double bestGeometryScore = std::numeric_limits<double>::infinity();
            for (const CandidateMesh* candidatePointer : candidates) {
                const CandidateMesh& candidate = *candidatePointer;
                if (!scopeMatchesPlacement(candidate)) continue;
                if (!candidate.hasScopeCell) continue;
                const int cellDistance = std::abs(candidate.scopeCellX - expectedCellX) +
                                         std::abs(candidate.scopeCellY - expectedCellY);
                if (cellDistance != 0) continue;
                double geometryScore = std::numeric_limits<double>::infinity();
                // The AREA resource id is only local to its streaming cell.
                // A cell match alone does not prove that a decoded mesh belongs
                // to this placement; refuse geometry with incompatible bounds.
                if (!candidateFitsPlacement(candidate, placement, &geometryScore)) continue;
                if (cellDistance < bestCellDistance ||
                    (cellDistance == bestCellDistance && geometryScore < bestGeometryScore)) {
                    best = &candidate;
                    bestCellDistance = cellDistance;
                    bestGeometryScore = geometryScore;
                }
            }
            return best;
        };

        auto chooseBestExactByPlacement = [&](const std::vector<const CandidateMesh*>& candidates) -> const CandidateMesh* {
            if (candidates.empty()) return nullptr;
            auto placementIt = firstPlacementByKey.find(count.first);
            if (placementIt == firstPlacementByKey.end() || placementIt->second == nullptr) return candidates.front();
            const CWorldPlacement& placement = *placementIt->second;
            const CandidateMesh* best = nullptr;
            double bestScore = std::numeric_limits<double>::infinity();
            for (const CandidateMesh* candidatePointer : candidates) {
                const CandidateMesh& candidate = *candidatePointer;
                if (!scopeMatchesPlacement(candidate)) continue;
                double radiusRatio = 0.0;
                double centerError = 0.0;
                const double score = placementFitScore(candidate, placement, radiusRatio, centerError);
                if (!std::isfinite(score)) continue;
                if (score < bestScore) { bestScore = score; best = &candidate; }
            }
            return best;
        };

        const CandidateMesh* officialChoice = official == officialAreaMeshes.end() ? nullptr : chooseAreaLocalCandidate(official->second);

        if (exact != exactMeshes.end() && !exact->second.empty()) {
            // Several structurally-valid parses can exist for the same exact
            // (sector, RES) pair because retail tables are probed through more
            // than one row layout.  Choose the best geometric fit instead of
            // trusting the first decoded candidate unconditionally.
            resolution.candidateCount = uint32_t(exact->second.size());
            const CandidateMesh* choice = chooseByPlacement(exact->second);
            if (choice == nullptr && exact->second.size() == 1u &&
                scopeMatchesPlacement(*exact->second.front())) {
                choice = exact->second.front();
            }
            if (choice != nullptr) {
                resolution.source = exact->second.size() == 1u ? "same-sector" : "same-sector verified";
                resolution.payloadOffset = choice->payloadOffset;
                CWorldMesh linked = choice->mesh;
                linked.sectorIndex = sectorIndex;
                worldMeshCache.push_back(std::move(linked));
            } else {
                resolution.source = "conflict";
            }
        } else if (officialChoice != nullptr) {
            resolution.source = "official AERA";
            resolution.candidateCount = uint32_t(official->second.size());
            resolution.payloadOffset = officialChoice->payloadOffset;
            CWorldMesh linked = officialChoice->mesh;
            linked.sectorIndex = sectorIndex;
            worldMeshCache.push_back(std::move(linked));
        } else if (rowCandidates != meshesByRowResource.end() && !rowCandidates->second.empty()) {
            resolution.candidateCount = uint32_t(rowCandidates->second.size());
            const CandidateMesh* choice = chooseByPlacement(rowCandidates->second);
            if (choice == nullptr && rowCandidates->second.size() == 1u && scopeMatchesPlacement(*rowCandidates->second.front())) {
                // A single same-row candidate is deterministic.  Do not manufacture
                // a Missing/Conflict state merely because its retail placement sphere
                // is a poor geometric fit for reVCS's decoded bounds.
                choice = rowCandidates->second.front();
            }
            if (choice != nullptr) {
                resolution.source = rowCandidates->second.size() == 1u ? "same-row" : "same-row verified";
                resolution.payloadOffset = choice->payloadOffset;
                CWorldMesh linked = choice->mesh;
                linked.sectorIndex = sectorIndex;
                worldMeshCache.push_back(std::move(linked));
            } else {
                // Same-row resource ids can be reused by different streamed
                // sectors. Do not substitute geometry with an invalid fit.
                resolution.source = "conflict";
            }
        } else if (master != masterLvzMeshes.end() && !master->second.empty()) {
            resolution.candidateCount = uint32_t(master->second.size());
            const CandidateMesh* choice = chooseByPlacement(master->second);
            if (choice == nullptr && master->second.size() == 1u) {
                // Master Resource[] is an authoritative ID->payload table.  If it has
                // exactly one valid decoded model for this ID, use it regardless of
                // placement-bound heuristics.
                choice = master->second.front();
            }
            if (choice != nullptr) {
                resolution.source = "master LVZ";
                resolution.payloadOffset = choice->payloadOffset;
                CWorldMesh linked = choice->mesh;
                linked.sectorIndex = sectorIndex;
                worldMeshCache.push_back(std::move(linked));
            } else {
                // Multiple master candidates without a valid placement match
                // are ambiguous; selecting one at random distorts the world.
                resolution.source = "conflict";
            }
        } else if (continuation != continuationMeshes.end() && !continuation->second.empty()) {
            resolution.candidateCount = uint32_t(continuation->second.size());
            const CandidateMesh* choice = chooseByPlacement(continuation->second);
            if (choice == nullptr && continuation->second.size() == 1u) {
                choice = continuation->second.front();
            }
            if (choice != nullptr) {
                resolution.source = "IMG continuation";
                resolution.payloadOffset = choice->payloadOffset;
                CWorldMesh linked = choice->mesh;
                linked.sectorIndex = sectorIndex;
                worldMeshCache.push_back(std::move(linked));
            } else {
                resolution.source = "conflict";
            }
        } else {
            auto candidates = meshesByResource.find(resourceId);
            resolution.candidateCount = candidates == meshesByResource.end() ? 0u : uint32_t(candidates->second.size());
            if (candidates == meshesByResource.end() || candidates->second.empty()) {
                // A WRLD placement does not imply that its model payload must live
                // in this LVZ/IMG pair. VCS legitimately references models from
                // other streamed archives and the global model pool. Calling those
                // references "missing" made healthy retail data look corrupt.
                bool hasLocalRow = false;
                for (const CImgResourceRow& row : imgResourceRowCache) {
                    if (row.resourceId == resourceId) {
                        hasLocalRow = true;
                        break;
                    }
                }
                resolution.source = hasLocalRow ? "local unsupported" : "external reference";
            } else {
                const CandidateMesh* choice = chooseByPlacement(candidates->second);
                if (choice == nullptr && candidates->second.size() == 1u && scopeMatchesPlacement(*candidates->second.front())) {
                    // One structurally valid payload for a used RES is deterministic.
                    // Keep placement-fit scoring for genuine duplicate-ID cases only.
                    choice = candidates->second.front();
                }
                if (choice != nullptr) {
                    resolution.source = candidates->second.size() == 1u
                        ? "unique linked sector"
                        : "placement-fit exact RES";
                    resolution.payloadOffset = choice->payloadOffset;
                    CWorldMesh linked = choice->mesh;
                    linked.sectorIndex = sectorIndex;
                    worldMeshCache.push_back(std::move(linked));
                } else {
                    std::vector<const CandidateMesh*> structuredCandidates;
                    for (const CandidateMesh* candidatePointer : candidates->second) {
                        const CandidateMesh& candidate = *candidatePointer;
                        if (candidate.source == "IMG continuation") continue;
                        structuredCandidates.push_back(&candidate);
                    }
                    const CandidateMesh* fallback = chooseBestExactByPlacement(structuredCandidates);
                    if (fallback != nullptr) {
                        resolution.source = "exact RES fit fallback";
                        resolution.payloadOffset = fallback->payloadOffset;
                        CWorldMesh linkedMesh = fallback->mesh;
                        linkedMesh.sectorIndex = sectorIndex;
                        worldMeshCache.push_back(std::move(linkedMesh));
                    } else {
                        resolution.source = "conflict";
                    }
                }
            }
        }
        const bool linked=!worldMeshCache.empty()&&worldMeshCache.back().sectorIndex==sectorIndex&&
            worldMeshCache.back().resourceIndex==resourceId;
        if(!linked) {
            const CandidateMesh* recovered=officialChoice;
            if(!recovered&&master!=masterLvzMeshes.end()) {
                recovered=chooseByPlacement(master->second);
                if(!recovered&&master->second.size()==1)recovered=master->second.front();
            }
            if(recovered&&!recovered->mesh.emptyGeometry) {
                resolution.source=officialChoice?"recovered official AERA":"recovered master LVZ";
                resolution.payloadOffset=recovered->payloadOffset;
                CWorldMesh mesh=recovered->mesh;mesh.sectorIndex=sectorIndex;
                worldMeshCache.push_back(std::move(mesh));
            }
        }
        if (!worldMeshCache.empty() && worldMeshCache.back().sectorIndex == sectorIndex &&
            worldMeshCache.back().resourceIndex == resourceId && worldMeshCache.back().emptyGeometry) {
            resolution.source = "empty geometry";
        }
        resourceResolutionCache.push_back(std::move(resolution));
    }

    // Keep newly-added master Resource[] models visible even before they have a
    // world placement.  Retail resource availability and placement are separate
    // concepts; a resource does not need a WRLD instance merely to exist.
    for (const auto& namedResource : masterResourceNameOverrides) {
        const uint32_t resourceId = namedResource.first;
        bool alreadyVisible = false;
        for (const CWorldMesh& mesh : worldMeshCache) {
            if (mesh.resourceIndex == resourceId) { alreadyVisible = true; break; }
        }
        if (alreadyVisible) continue;
        auto master = masterLvzMeshes.find(resourceId);
        if (master == masterLvzMeshes.end() || master->second.empty()) continue;
        CWorldMesh unplaced = master->second.front()->mesh;
        unplaced.sectorIndex = 0xFFFFFFFFu;
        worldMeshCache.push_back(std::move(unplaced));
    }
    for(const auto& mesh:worldMeshCache)
        if(mesh.emptyGeometry||(!mesh.vertices.empty()&&!mesh.triangles.empty()))
            decodedWorldMeshKeys.insert((uint64_t(mesh.sectorIndex)<<32)|mesh.resourceIndex);

    // The compiled VCS Resource[] availability map describes the initially
    // resident streaming allocation, not whether an authored instance exists.
    // Recover only static, non-light instances for which the actual sector/RES
    // geometry was decoded successfully.  Keep the real owner sector as the
    // membership so streaming and conditional building swaps still work.
    // Without this recovery, parts of MAINLA's Fort Baxter ground and several
    // NORMAL/ROADS meshes have no membership and can never be rendered.
    // PSP resource pointers at draw time come from the master, active AERA,
    // and active WRLD. A model decoded for the browser in a different cell
    // cannot make an otherwise nonresident instance drawable here.
    if (compiledSectorLod && !psp) {
        for (CWorldPlacement& placement : worldPlacements) {
            if (!placement.compiledSectorVisibility ||
                !placement.visibilitySectors.empty() ||
                placement.passName == "LIGHTS" ||
                placement.sectorIndex >= worldSectors.size()) continue;
            const uint64_t key = (uint64_t(placement.sectorIndex) << 32) |
                uint64_t(placement.resourceIndex);
            if (decodedWorldMeshKeys.count(key) != 0)
                placement.visibilitySectors.push_back(placement.sectorIndex);
        }

    }

    // Select the best decoded version authored for this cell. The master
    // availability table can omit both versions even with valid geometry.
    if (!warehouseRows.empty()) {
        const auto drawable = [&](size_t index) {
            if (index >= worldPlacements.size()) return false;
            const auto& p = worldPlacements[index];
            return std::any_of(worldMeshCache.begin(), worldMeshCache.end(), [&](const auto& mesh) {
                return mesh.sectorIndex == p.sectorIndex && mesh.resourceIndex == p.resourceIndex &&
                    !mesh.emptyGeometry && !mesh.vertices.empty() && !mesh.triangles.empty();
            });
        };
        for (const auto& entry : warehouseRows) {
            const uint32_t cell = entry.first;
            auto& sector = worldSectors.at(cell);
            const auto& rows = entry.second;
            const auto update = [&](size_t index, bool show) {
                if (index >= worldPlacements.size()) return;
                const auto setMember = [show](auto& list, uint32_t value) {
                    const auto it = std::find(list.begin(), list.end(), value);
                    if (show && it == list.end()) list.push_back(value);
                    if (!show && it != list.end()) list.erase(std::remove(it, list.end(), value), list.end());
                };
                setMember(worldPlacements[index].visibilitySectors, cell);
                if (sector.hasPspDrawList) setMember(sector.pspDrawList, uint32_t(index));
            };
            const bool detailed = drawable(rows.shell);
            update(rows.shell, detailed);
            update(rows.glass, detailed && drawable(rows.glass));
            update(rows.exterior, !detailed && drawable(rows.exterior));
        }
    }
}

bool CArchiveBrowser::buildEntriesFromRawStoriesImg(std::string& errorMessage) {
    archiveEntries.clear();
    ++worldViewerRevision;
    worldPlacements.clear();
    warehouseRows.clear();
    worldSectors.clear();
    compiledSectorLod=false;
    worldBuildingSwaps.clear();
    resetBuildingSwaps();
    worldMeshCache.clear();
    masterMeshResourceIdCache.clear();
    directTextureCache.clear();
    imgResourceRowCache.clear();
    resourceResolutionCache.clear();

    if (currentImgBytes.size() < 2048u) {
        errorMessage = "IMG is too small to be a Stories streaming archive.";
        return false;
    }

    struct RawStart {
        uint32_t sector = 0;
        uint32_t ident = 0;
        const char* ext = nullptr;
        const char* label = nullptr;
    };
    std::vector<RawStart> starts;
    uint32_t xtxCount = 0, mdlCount = 0, animCount = 0, col2Count = 0;
    uint32_t pspTextureEvidence = 0, ps2TextureEvidence = 0;
    const size_t sectorCount = currentImgBytes.size() / 2048u;
    starts.reserve(sectorCount / 8u);

    for (size_t sector = 0; sector < sectorCount; ++sector) {
        const size_t off = sector * 2048u;
        const uint32_t ident = readU32(currentImgBytes, off);
        RawStart start;
        start.sector = static_cast<uint32_t>(sector);
        start.ident = ident;
        if (ident == 0x00746578u) { // Shared PSP/PS2 XTX/XET signature.
            start.ext = ".xtx"; start.label = "xtx"; ++xtxCount;
            const uint32_t size = readU32(currentImgBytes, off + 8u);
            if (size >= 0x30u && size <= currentImgBytes.size() - off) {
                const uint32_t marker = readU32(currentImgBytes, off + 0x20u);
                const uint32_t link = readU32(currentImgBytes, off + 0x2Cu);
                if (link >= 0x38u && uint64_t(link) + 0x48u <= size) {
                    const uint32_t header = readU32(currentImgBytes, off + link - 8u);
                    if (header >= 0x30u && uint64_t(header) + 16u <= size) {
                        const size_t h = off + header;
                        const uint32_t raster = readU32(currentImgBytes, h + 4u);
                        const uint16_t pitch = uint16_t(currentImgBytes[h+8u]) | uint16_t(currentImgBytes[h+9u]) << 8u;
                        const uint16_t flags = uint16_t(currentImgBytes[h+14u]) | uint16_t(currentImgBytes[h+15u]) << 8u;
                        CPspTextureLayout layout;
                        if ((marker == 0x106u || marker == 0xCC06u) && raster >= 0x30u &&
                            ResolvePspNativeTextureLayout(raster, currentImgBytes[h+10u],
                                currentImgBytes[h+11u], currentImgBytes[h+12u], currentImgBytes[h+13u],
                                pitch, flags, size, layout)) ++pspTextureEvidence;
                        else if (marker == 0x8606u || marker == 0xCC06u) ++ps2TextureEvidence;
                    }
                }
            }
        } else if (ident == 0x006d646cu) { // Leeds MDL
            start.ext = ".mdl"; start.label = "mdl"; ++mdlCount;
        } else if (ident == 0x616e696du) { // PS2 Leeds ANIM: bytes "mina"
            start.ext = ".anim"; start.label = "anim"; ++animCount;
        } else if (ident == 0x636f6c32u) { // COL2
            start.ext = ".col2"; start.label = "col2"; ++col2Count;
        } else {
            continue;
        }
        starts.push_back(start);
    }

    // A raw PS2 Stories IMG has many sector-aligned Leeds MDL/XTX resources.
    // Requiring both families prevents isolated bytes inside some other GTA IMG
    // from being mistaken for a VCS PS2 streaming archive.
    if (xtxCount < 4u || mdlCount < 4u) {
        errorMessage = "reVCS could not recognize this IMG as a Stories model and texture archive.";
        return false;
    }

    const bool psp = pspTextureEvidence >= 4u && pspTextureEvidence > ps2TextureEvidence;
    std::sort(starts.begin(), starts.end(), [](const RawStart& a, const RawStart& b) {
        return a.sector < b.sector;
    });
    for (size_t i = 0; i < starts.size(); ++i) {
        const uint32_t startSector = starts[i].sector;
        const uint32_t nextSector = i + 1u < starts.size()
            ? starts[i + 1u].sector
            : static_cast<uint32_t>(sectorCount);
        if (nextSector <= startSector) continue;

        CArchiveEntry entry;
        entry.index = static_cast<uint32_t>(archiveEntries.size());
        entry.startSector = startSector;
        entry.sectorCount = nextSector - startSector;
        entry.byteOffset = uint64_t(startSector) * 2048ull;
        entry.byteSize = uint64_t(entry.sectorCount) * 2048ull;
        entry.chunkIdent = starts[i].ident;
        entry.usesLvzChunkHeader = false;
        char name[96] = {};
        std::snprintf(name, sizeof(name), "raw_%s_%s_s%05u%s", psp ? "psp" : "ps2", starts[i].label, startSector, starts[i].ext);
        entry.name = name;
        archiveEntries.push_back(std::move(entry));
    }

    currentImgKind = psp ? eImgKind::PspStoriesRaw : eImgKind::Ps2StoriesRaw;
    currentLevelSummary = std::string(psp ? "PSP" : "PS2") + " Stories IMG scan: " + std::to_string(xtxCount) +
        " possible XTX files, " + std::to_string(mdlCount) + " possible MDL files, " + std::to_string(animCount) +
        " possible ANIM files, " + std::to_string(col2Count) +
        " possible COL2 files. Open the matching GAME.DTZ/LVZ for the original file names and stored sizes.";
    currentImgSize = currentImgBytes.size();
    errorMessage.clear();
    return true;
}

bool CArchiveBrowser::buildEntriesFromLvzAndImg(std::string& errorMessage) {
    archiveEntries.clear();

    if (currentLvzBytes.size() < 0x20) {
        errorMessage = "The unpacked LVZ file is too small.";
        return false;
    }

    if (currentImgSize == 0) {
        errorMessage = "Companion IMG is empty or missing.";
        return false;
    }

    uint32_t topIdent = readU32(currentLvzBytes, 0);
    uint32_t topFileSize = readU32(currentLvzBytes, 8);
    uint32_t topDataSize = readU32(currentLvzBytes, 12);
    std::vector<std::pair<uint32_t, uint32_t>> sectorRows;
    uint32_t masterOffset = 0;
    const bool hasSectorRows = readSectorRowsFromLvz(currentLvzBytes, sectorRows, &masterOffset);

    uint32_t worldCount = 0;
    uint32_t areaCount = 0;
    uint32_t mdlCount = 0;
    uint32_t texCount = 0;
    uint32_t otherCount = 0;
    uint32_t scannedAreaHeaderCount = 0;
    std::set<std::tuple<uint64_t, uint64_t, uint32_t>> entryRanges;
    std::set<std::pair<uint64_t, uint32_t>> entryLocations;

    auto setImgRange = [](CArchiveEntry& entry, uint32_t start, uint32_t size) {
        entry.byteOffset = start;
        entry.byteSize = size;
        entry.startSector = start / 2048u;
        entry.sectorCount = size
            ? uint32_t((uint64_t(start) + size - 1u) / 2048u) - entry.startSector + 1u
            : 0u;
    };

    for (size_t offset = 0; offset + 0x20 <= currentLvzBytes.size(); offset += 4) {
        // The master describes the LVZ itself. Only slave chunks borrow their
        // headers from the LVZ and obtain their payload from the companion IMG.
        if (hasSectorRows && offset == masterOffset) continue;
        if (isAreaIdent(readU32(currentLvzBytes, offset))) scannedAreaHeaderCount++;
        uint32_t ident = readU32(currentLvzBytes, offset + 0);
        if (!knownChunkIdent(ident)) continue;

        uint32_t fileSize = readU32(currentLvzBytes, offset + 8);
        uint32_t globalTab = readU32(currentLvzBytes, offset + 0x18);

        if (fileSize < 0x20 || fileSize > 0x08000000) continue;
        if (globalTab >= currentImgSize) continue;
        if (uint64_t(globalTab) + uint64_t(fileSize - 0x20) > currentImgSize) continue;

        CArchiveEntry entry;
        entry.index = uint32_t(archiveEntries.size());
        setImgRange(entry, globalTab, fileSize - 0x20u);
        entry.lvzHeaderOffset = uint32_t(offset);
        entry.chunkIdent = ident;
        entry.usesLvzChunkHeader = true;

        uint32_t typeIndex = 0;
        if (ident == WRLD_IDENT) typeIndex = worldCount++;
        else if (isAreaIdent(ident)) typeIndex = areaCount++;
        else if (ident == MDL_IDENT) typeIndex = mdlCount++;
        else if (ident == TEX_IDENT) typeIndex = texCount++;
        else typeIndex = otherCount++;

        char name[96] = {};
        if (ident == WRLD_IDENT) std::snprintf(name, sizeof(name), "world%u.wrld", typeIndex);
        else if (isAreaIdent(ident)) std::snprintf(name, sizeof(name), "area%u.area", typeIndex);
        else if (ident == MDL_IDENT) std::snprintf(name, sizeof(name), "model%u.mdl", typeIndex);
        else if (ident == TEX_IDENT) std::snprintf(name, sizeof(name), "texture%u%s", typeIndex, ".xtx");
        else std::snprintf(name, sizeof(name), "resource%u%s", typeIndex, extensionForIdent(ident).c_str());
        entry.name = name;

        if (entryRanges.emplace(entry.byteOffset, entry.byteSize, entry.chunkIdent).second) {
            entryLocations.emplace(entry.byteOffset, entry.chunkIdent);
            archiveEntries.push_back(std::move(entry));
        }
    }

    // VCS AREA is not stored as ASCII "AREA" records in the inflated LVZ.
    // The master WRLD has count/table pairs that point to 16-byte descriptors:
    //   u32 area_id, u32 img_offset, u32 file_size, u32 unknown/resource_count
    // The actual chunk in IMG starts with "AERA" and contains models/textures.
    uint32_t areaDescriptorTableCount = 0;
    uint32_t areaDescriptorEntryCount = 0;
    std::set<std::pair<int16_t, int16_t>> namedAreaCoordinates;
    for (size_t meta = 0x20; meta + 8 <= std::min<size_t>(currentLvzBytes.size(), 0x380); meta += 4) {
        uint32_t descriptorCount = readU32(currentLvzBytes, meta + 0);
        uint32_t descriptorTable = readU32(currentLvzBytes, meta + 4);
        if (descriptorCount == 0 || descriptorCount > 4096) continue;
        if (descriptorTable < 0x40 || descriptorTable + uint64_t(descriptorCount) * 16ull > currentLvzBytes.size()) continue;

        uint32_t validRows = 0;
        uint32_t sampleRows = std::min<uint32_t>(descriptorCount, 16u);
        for (uint32_t i = 0; i < sampleRows; ++i) {
            size_t row = size_t(descriptorTable) + size_t(i) * 16u;
            uint32_t imgOffset = readU32(currentLvzBytes, row + 4);
            uint32_t fileSize = readU32(currentLvzBytes, row + 8);
            if (fileSize < 0x20 || fileSize > 0x02000000) continue;
            if (uint64_t(imgOffset) + uint64_t(fileSize) > currentImgBytes.size()) continue;
            if (isAreaIdent(readU32(currentImgBytes, imgOffset))) validRows++;
        }

        if (validRows == 0) continue;
        if (descriptorCount > 3 && validRows < std::min<uint32_t>(sampleRows, 3u)) continue;

        areaDescriptorTableCount++;
        for (uint32_t i = 0; i < descriptorCount; ++i) {
            size_t row = size_t(descriptorTable) + size_t(i) * 16u;
            uint32_t imgOffset = readU32(currentLvzBytes, row + 4);
            uint32_t tableFileSize = readU32(currentLvzBytes, row + 8);
            uint32_t areaIdent = imgOffset + 4 <= currentImgBytes.size() ? readU32(currentImgBytes, imgOffset) : 0;
            if (!isAreaIdent(areaIdent)) continue;

            uint32_t headerFileSize = readU32(currentImgBytes, size_t(imgOffset) + 8);
            uint32_t fileSize = headerFileSize >= 0x20 && headerFileSize <= tableFileSize + 0x1000 ? headerFileSize : tableFileSize;
            if (fileSize < 0x20 || uint64_t(imgOffset) + uint64_t(fileSize) > currentImgBytes.size()) continue;

            if (!entryLocations.emplace(imgOffset, areaIdent).second) continue;

            CArchiveEntry entry;
            entry.index = uint32_t(archiveEntries.size());
            setImgRange(entry, imgOffset, fileSize);
            entry.lvzHeaderOffset = uint32_t(row);
            entry.chunkIdent = areaIdent;
            entry.usesLvzChunkHeader = false;

            char name[128] = {};
            {
                // VCS AERA descriptors encode grid coordinates as two signed
                // 16-bit values. These are labels, not stored filenames.
                const int16_t areaX = readI16(currentLvzBytes, row);
                const int16_t areaY = readI16(currentLvzBytes, row + 2u);
                if (namedAreaCoordinates.emplace(areaX, areaY).second)
                    std::snprintf(name, sizeof(name), "area_x%d_y%d.area", int(areaX), int(areaY));
                else
                    std::snprintf(name, sizeof(name), "area_x%d_y%d_offset%08x.area",
                        int(areaX), int(areaY), imgOffset);
            }
            ++areaCount;
            entry.name = name;
            archiveEntries.push_back(entry);
            areaDescriptorEntryCount++;
        }
    }

    if (archiveEntries.empty()) {
        errorMessage = "No LVZ/IMG world, AREA, model, or texture entries were found.";
        return false;
    }

    std::sort(archiveEntries.begin(), archiveEntries.end(), [](const CArchiveEntry& a, const CArchiveEntry& b) {
        if (a.byteOffset != b.byteOffset) return a.byteOffset < b.byteOffset;
        return a.lvzHeaderOffset < b.lvzHeaderOffset;
    });

    for (size_t i = 0; i < archiveEntries.size(); ++i) {
        archiveEntries[i].index = uint32_t(i);
        auto overrideIt = archiveNameOverrides.find(archiveEntries[i].byteOffset);
        if (overrideIt != archiveNameOverrides.end()) archiveEntries[i].name = overrideIt->second;
    }

    currentImgKind = eImgKind::LvzPair;
    currentLevelSummary.clear();
    return true;
}

bool CArchiveBrowser::buildEntriesFromClassicDir(
    const std::vector<uint8_t>& dirBytes,
    std::string& errorMessage
) {
    archiveEntries.clear();
    ++worldViewerRevision;
    worldPlacements.clear();
    warehouseRows.clear();
    worldSectors.clear();
    compiledSectorLod=false;
    worldBuildingSwaps.clear();
    resetBuildingSwaps();
    worldMeshCache.clear();
    masterMeshResourceIdCache.clear();
    directTextureCache.clear();
    imgResourceRowCache.clear();
    resourceResolutionCache.clear();

    if (dirBytes.empty() || (dirBytes.size() % 32u) != 0u) {
        errorMessage = "Classic GTA DIR size is not a multiple of 32 bytes.";
        return false;
    }
    if (currentImgBytes.empty()) {
        errorMessage = "Companion IMG is empty.";
        return false;
    }

    const size_t rowCount = dirBytes.size() / 32u;
    if (rowCount == 0u || rowCount > 200000u) {
        errorMessage = "Classic GTA DIR entry count is invalid.";
        return false;
    }

    // Native Stories directories can look like classic DIR files even when
    // their sector offsets belong to a different revision of the IMG.  Only
    // apply native validation when several rows independently identify this
    // format, so ordinary classic and mobile IMG archives retain their loader.
    size_t nativeHeaderMatches = 0u;
    size_t nativeHeaderMismatches = 0u;
    for (size_t rowIndex = 0u; rowIndex < rowCount; ++rowIndex) {
        const size_t row = rowIndex * 32u;
        std::string name;
        for (size_t c = 0u; c < 24u && dirBytes[row + 8u + c] != 0u; ++c)
            name.push_back(char(std::tolower(static_cast<unsigned char>(dirBytes[row + 8u + c]))));
        const size_t dot = name.find_last_of('.');
        const std::string extension = dot == std::string::npos ? std::string() : name.substr(dot);
        uint32_t expected = 0u;
        if (extension == ".mdl") expected = 0x006d646cu;
        else if (extension == ".xtx") expected = 0x00746578u;
        else if (extension == ".col2") expected = 0x636f6c32u;
        else if (extension == ".anim") expected = 0x616e696du;
        else continue;

        const uint64_t start = uint64_t(readU32(dirBytes, row)) * 2048ull;
        const uint64_t length = uint64_t(readU32(dirBytes, row + 4u)) * 2048ull;
        if (length < 4u || start > currentImgBytes.size() ||
            length > uint64_t(currentImgBytes.size()) - start ||
            readU32(currentImgBytes, size_t(start)) != expected) {
            ++nativeHeaderMismatches;
        } else {
            ++nativeHeaderMatches;
        }
    }
    if (nativeHeaderMatches >= 8u && nativeHeaderMismatches != 0u) {
        errorMessage = "Native Stories IMG/DIR mismatch: " +
            std::to_string(nativeHeaderMismatches) +
            " directory entries do not match the IMG resource headers or bounds. "
            "Use a matching directory for this IMG.";
        return false;
    }

    archiveEntries.reserve(rowCount);
    size_t validRows = 0u;
    size_t mdlRows = 0u;
    size_t rwRows = 0u;

    for (size_t rowIndex = 0u; rowIndex < rowCount; ++rowIndex) {
        const size_t row = rowIndex * 32u;
        const uint32_t startSector = readU32(dirBytes, row + 0u);
        const uint32_t sectorCount = readU32(dirBytes, row + 4u);
        if (sectorCount == 0u) continue;

        const uint64_t byteOffset = uint64_t(startSector) * 2048ull;
        const uint64_t sectorBytes = uint64_t(sectorCount) * 2048ull;
        if (byteOffset > currentImgBytes.size() ||
            sectorBytes > uint64_t(currentImgBytes.size()) - byteOffset) {
            continue;
        }

        std::string name;
        for (size_t c = 0u; c < 24u; ++c) {
            const unsigned char ch = dirBytes[row + 8u + c];
            if (ch == 0u) break;
            if (ch < 32u || ch >= 127u) { name.clear(); break; }
            name.push_back(char(ch));
        }
        if (name.empty()) name = "entry_" + std::to_string(rowIndex) + ".bin";

        CArchiveEntry entry;
        entry.index = uint32_t(archiveEntries.size());
        entry.startSector = startSector;
        entry.sectorCount = sectorCount;
        entry.byteOffset = byteOffset;
        entry.byteSize = sectorBytes;
        entry.usesLvzChunkHeader = false;
        entry.name = name;

        const size_t off = size_t(byteOffset);
        if (sectorBytes >= 12u) {
            const uint32_t magic = readU32(currentImgBytes, off + 0u);
            const uint32_t declared = readU32(currentImgBytes, off + 4u);
            const uint32_t version = readU32(currentImgBytes, off + 8u);

            if (magic == 0x4B504E41u && uint64_t(declared) + 8ull <= sectorBytes) {
                entry.chunkIdent = magic;
            } else if (magic == 0x006D646Cu) { // "mdl\0"
                const uint32_t mdlSize = declared;
                if (mdlSize >= 0x20u && mdlSize <= sectorBytes) {
                    entry.byteSize = mdlSize;
                }
                const size_t dot = entry.name.find_last_of('.');
                if (dot != std::string::npos) entry.name.resize(dot);
                entry.name += ".mdl";
                entry.chunkIdent = MDL_IDENT;
                ++mdlRows;
            } else if ((magic == 0x10u || magic == 0x16u) &&
                       (version == 0x00000310u || version == 0x1003FFFFu) &&
                       uint64_t(declared) + 12ull <= sectorBytes) {
                entry.byteSize = uint64_t(declared) + 12ull;
                entry.chunkIdent = magic;
                ++rwRows;
            }
        }

        archiveEntries.push_back(std::move(entry));
        ++validRows;
    }

    if (archiveEntries.empty()) {
        errorMessage = "The matching DIR file has no valid entries for this IMG.";
        return false;
    }

    currentImgKind = eImgKind::ClassicDir;
    currentLevelSummary =
        (std::string("Classic GTA IMG + DIR: ")) + std::to_string(validRows) +
        " files, " + std::to_string(mdlRows) +
        " MDL models, " + std::to_string(rwRows) +
        " RenderWare models or texture collections. File locations in the DIR use blocks of 2048 bytes.";
    currentImgSize = currentImgBytes.size();
    errorMessage.clear();
    return true;
}

bool CArchiveBrowser::loadDirWithCompanionImg(
    const std::wstring& dirPath,
    std::string& errorMessage
) {
    clear();

    std::vector<uint8_t> dirBytes;
    if (!readWholeFile(dirPath, dirBytes, errorMessage)) return false;

    std::filesystem::path dir(dirPath);
    std::filesystem::path folder = dir.parent_path();
    const std::wstring stem = dir.stem().wstring();
    std::vector<std::filesystem::path> candidates = {
        folder / (stem + L".img"),
        folder / (stem + L".IMG"),
        folder / L"GTA3.IMG",
        folder / L"gta3.img",
        folder / L"GTA3PSPHR.IMG",
        folder / L"gta3psphr.img"
    };

    std::error_code ec;
    std::filesystem::path chosen;
    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate, ec) && std::filesystem::is_regular_file(candidate, ec)) {
            chosen = candidate;
            break;
        }
        ec.clear();
    }
    if (chosen.empty()) {
        errorMessage = "Could not find a companion IMG for this beta/classic DIR.";
        return false;
    }

    currentImgPath = chosen.wstring();
    if (!readWholeFile(currentImgPath, currentImgBytes, errorMessage)) {
        clear();
        return false;
    }
    currentImgSize = currentImgBytes.size();

    if (!buildEntriesFromClassicDir(dirBytes, errorMessage)) {
        clear();
        return false;
    }
    return true;
}

std::filesystem::path CArchiveBrowser::resolveLvzCompanionImg(const std::filesystem::path& lvzPath,
    std::filesystem::path* effectiveLvz) {
    if (effectiveLvz) *effectiveLvz = lvzPath;
    std::wstring imgPath;
    autoFindCompanionImgForLvz(lvzPath.wstring(), imgPath);
    return imgPath;
}

bool CArchiveBrowser::loadLvzWithCompanionImg(const std::wstring& lvzPath, std::string& errorMessage) {
    clear();
    std::vector<uint8_t> packedLvz;
    const auto imgPath = resolveLvzCompanionImg(lvzPath).wstring();
    if (imgPath.empty()) {
        errorMessage = "IMG not found for " + std::filesystem::path(lvzPath).string() +
            ". Supply its matching IMG file.";
        return false;
    }
    if (!readWholeFile(lvzPath, packedLvz, errorMessage)) return false;
    if (!inflateLvzBytes(packedLvz, currentLvzBytes, errorMessage)) return false;
    compressedLvzInput = packedLvz != currentLvzBytes;
    std::vector<uint8_t>().swap(packedLvz);

    std::error_code ec;
    currentImgSize = std::filesystem::file_size(std::filesystem::path(imgPath), ec);
    currentImgPath = imgPath;
    currentLvzPath = lvzPath;
    if (!readWholeFile(imgPath, currentImgBytes, errorMessage)) return false;
    currentImgSize = currentImgBytes.size();

    if (!buildEntriesFromLvzAndImg(errorMessage)) return false;
    buildWorldSectorsAndPlacements();
    buildWorldMeshes();
    if (!worldPacketError.empty()) { errorMessage = worldPacketError; return false; }
    buildDirectTexturesFromLvz();
    prepareCompiledTrunks();
    prepareCompiledGrass();
    return true;
}

// # .IMG - Loading the directory
bool CArchiveBrowser::loadImgFromFile(const std::wstring& imgPath, std::string& errorMessage) {
    {
        std::filesystem::path img(imgPath);
        std::filesystem::path folder = img.parent_path();
        const std::wstring stemLower = lowerWide(img.stem().wstring());
        std::vector<std::filesystem::path> dirCandidates = {
            folder / (img.stem().wstring() + L".dir"),
            folder / (img.stem().wstring() + L".DIR")
        };
        if (stemLower == L"gta3" || stemLower == L"gta3psphr") {
            dirCandidates.push_back(folder / L"GTA3.DIR");
            dirCandidates.push_back(folder / L"gta3.dir");
        }

        std::error_code ec;
        for (const auto& candidate : dirCandidates) {
            if (!std::filesystem::exists(candidate, ec) || !std::filesystem::is_regular_file(candidate, ec)) {
                ec.clear();
                continue;
            }

            std::vector<uint8_t> dirBytes;
            std::vector<uint8_t> imgBytes;
            std::string probeError;
            if (!readWholeFile(candidate.wstring(), dirBytes, probeError) ||
                !readWholeFile(imgPath, imgBytes, probeError) ||
                dirBytes.empty() || (dirBytes.size() % 32u) != 0u) {
                continue;
            }

            size_t checked = 0u;
            size_t fitting = 0u;
            const size_t rows = std::min<size_t>(dirBytes.size() / 32u, 128u);
            for (size_t i = 0u; i < rows; ++i) {
                const uint32_t startSector = readU32(dirBytes, i * 32u + 0u);
                const uint32_t count = readU32(dirBytes, i * 32u + 4u);
                if (count == 0u) continue;
                ++checked;
                const uint64_t begin = uint64_t(startSector) * 2048ull;
                const uint64_t bytes = uint64_t(count) * 2048ull;
                if (begin <= imgBytes.size() && bytes <= uint64_t(imgBytes.size()) - begin) ++fitting;
            }
            if (checked >= 8u && fitting * 100u >= checked * 95u) {
                clear();
                currentImgPath = imgPath;
                currentImgBytes = std::move(imgBytes);
                currentImgSize = currentImgBytes.size();
                if (buildEntriesFromClassicDir(dirBytes, errorMessage)) return true;
                const bool nativeMismatch = errorMessage.rfind("Native Stories IMG/DIR mismatch:", 0u) == 0u;
                clear();
                if (nativeMismatch) return false;
            }
        }
    }

    std::wstring lvzPath;
    if (autoFindCompanionLvzForImg(imgPath, lvzPath)) {
        if (!loadLvzWithCompanionImg(lvzPath, errorMessage)) return false;
        std::filesystem::path requested(imgPath);
        std::filesystem::path loaded(currentImgPath);
        if (lowerWide(requested.wstring()) != lowerWide(loaded.wstring())) currentImgPath = imgPath;
        return true;
    }

    clear();
    currentImgPath = imgPath;
    if (!readWholeFile(imgPath, currentImgBytes, errorMessage)) {
        clear();
        return false;
    }
    currentImgSize = currentImgBytes.size();

    std::string ps2Error;
    if (buildEntriesFromRawStoriesImg(ps2Error)) return true;

    clear();
    errorMessage = ps2Error;
    return false;
}

const std::vector<CArchiveEntry>& CArchiveBrowser::entries() const { return archiveEntries; }
const std::vector<CWorldPlacement>& CArchiveBrowser::placements() const { return worldPlacements; }
const std::vector<CWorldSector>& CArchiveBrowser::sectors() const { return worldSectors; }
const std::vector<CWorldMesh>& CArchiveBrowser::worldMeshes() const { return worldMeshCache; }
const std::vector<uint32_t>& CArchiveBrowser::masterMeshResourceIds() const { return masterMeshResourceIdCache; }
const std::vector<CDirectTextureResource>& CArchiveBrowser::directTextures() const { return directTextureCache; }
const std::vector<CImgResourceRow>& CArchiveBrowser::imgResourceRows() const { return imgResourceRowCache; }
const std::vector<CResourceResolution>& CArchiveBrowser::resourceResolutions() const { return resourceResolutionCache; }
const std::wstring& CArchiveBrowser::imgPath() const { return currentImgPath; }
const std::wstring& CArchiveBrowser::lvzPath() const { return currentLvzPath; }
bool CArchiveBrowser::hasLvzContext() const { return !currentLvzPath.empty(); }
bool CArchiveBrowser::hasImgContext() const { return !currentImgPath.empty(); }
uint64_t CArchiveBrowser::imgFileSize() const { return currentImgSize; }
std::string CArchiveBrowser::levelSummary() const { return currentLevelSummary; }
eImgKind CArchiveBrowser::imgKind() const { return currentImgKind; }
bool CArchiveBrowser::isPs2StoriesRawImg() const { return currentImgKind == eImgKind::Ps2StoriesRaw; }
bool CArchiveBrowser::isPspStoriesRawImg() const { return currentImgKind == eImgKind::PspStoriesRaw; }
bool CArchiveBrowser::hasClassicDirContext() const { return currentImgKind == eImgKind::ClassicDir; }

std::string CArchiveBrowser::resourceDisplayName(uint32_t resourceId) const {
    auto found = masterResourceNameOverrides.find(resourceId);
    if (found != masterResourceNameOverrides.end() && !found->second.empty()) return found->second;
    const auto verified = verifiedWorldResourceNames.find(resourceId);
    if (verified != verifiedWorldResourceNames.end()) return verified->second;
    return "model" + std::to_string(resourceId) + ".mdl";
}

bool CArchiveBrowser::extractEntryBytes(size_t index, std::vector<uint8_t>& outBytes, std::string& errorMessage) const {
    if (index >= archiveEntries.size()) {
        errorMessage = "The selected archive entry does not exist.";
        return false;
    }

    const CArchiveEntry& entry = archiveEntries[index];
    if (entry.byteOffset > currentImgBytes.size() ||
        entry.byteSize > uint64_t(currentImgBytes.size()) - entry.byteOffset) {
        errorMessage = "The selected archive entry points outside the IMG or ZMG file.";
        return false;
    }

    const size_t begin = size_t(entry.byteOffset);
    const size_t size = size_t(entry.byteSize);
    std::vector<uint8_t> payload(
        currentImgBytes.begin() + begin,
        currentImgBytes.begin() + begin + size);

    if (entry.usesLvzChunkHeader) {
        if (entry.lvzHeaderOffset > currentLvzBytes.size() ||
            currentLvzBytes.size() - entry.lvzHeaderOffset < 0x20u) {
            errorMessage = "LVZ chunk header offset is invalid.";
            return false;
        }
        outBytes.resize(0x20u + payload.size());
        std::copy(
            currentLvzBytes.begin() + entry.lvzHeaderOffset,
            currentLvzBytes.begin() + entry.lvzHeaderOffset + 0x20u,
            outBytes.begin());
        if (!payload.empty()) {
            std::copy(payload.begin(), payload.end(), outBytes.begin() + 0x20u);
        }
        writeU32(outBytes, 8u, uint32_t(outBytes.size()));
        return true;
    }

    outBytes = std::move(payload);
    return true;
}

bool CArchiveBrowser::findEntryByStemAndExtension(const std::wstring& stem, const std::initializer_list<std::wstring>& extensions, size_t& outIndex) const {
    std::wstring stemLower = lowerWide(stem);

    for (size_t i = 0; i < archiveEntries.size(); ++i) {
        std::wstring wideName(archiveEntries[i].name.begin(), archiveEntries[i].name.end());
        std::wstring nameStem = lowerWide(getFileStemPart(wideName));
        if (nameStem != stemLower) continue;

        std::wstring ext = getExtensionLower(wideName);
        for (const auto& wanted : extensions) {
            if (ext == lowerWide(wanted)) {
                outIndex = i;
                return true;
            }
        }
    }

    return false;
}

