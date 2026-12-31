// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PcAssets.h"

#include "src/platform/windows/Resource.h"

#include <set>
#include <utility>
#include <zlib.h>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {
constexpr size_t pcArtworkDecodedLimit = 64u * 1024u * 1024u;

struct PcArtworkFile {
    ePcTexturePack pack;
    const char* group;
    int resource;
};

constexpr PcArtworkFile pcArtworkFiles[] = {
    {ePcTexturePack::Frontend, "fronten_pc", IDR_VCS_FRONTEN_PC},
    {ePcTexturePack::Frontend, "fronten1", IDR_VCS_FRONTEN1},
    {ePcTexturePack::Frontend, "fronten2", IDR_VCS_FRONTEN2},
    {ePcTexturePack::Frontend, "usertracks", IDR_VCS_USERTRACKS},
    {ePcTexturePack::Fonts, "fonts", IDR_VCS_FONTS},
    {ePcTexturePack::Buttons, "pcbtns", IDR_VCS_BUTTONS},
};

#if defined(__linux__) && defined(VCS_RESOURCE_DIR)
#define VCS_MENU_FILE(name) \
    extern "C" const uint8_t Vcs_##name[], Vcs_##name##_end[]; \
    asm(".pushsection .rodata\n" \
        "Vcs_" #name ":\n" \
        ".incbin \"" VCS_RESOURCE_DIR "/" #name ".xtx.z\"\n" \
        "Vcs_" #name "_end:\n" \
        ".popsection\n")
VCS_MENU_FILE(fronten_pc);
VCS_MENU_FILE(fronten1);
VCS_MENU_FILE(fronten2);
VCS_MENU_FILE(usertracks);
VCS_MENU_FILE(fonts);
VCS_MENU_FILE(pcbtns);
#undef VCS_MENU_FILE
#endif

// # Each menu pack starts with the size of the original XTX.
std::vector<uint8_t> unpackPcArtwork(const uint8_t* bytes, size_t size) {
    if (!bytes || size < 6 || size > pcArtworkDecodedLimit) return {};
    const uint32_t length = uint32_t(bytes[0]) | uint32_t(bytes[1]) << 8 |
        uint32_t(bytes[2]) << 16 | uint32_t(bytes[3]) << 24;
    if (length < 0x30 || length > pcArtworkDecodedLimit) return {};
    std::vector<uint8_t> data(length);
    uLongf written = length;
    if (uncompress(data.data(), &written, bytes + 4, uLong(size - 4)) != Z_OK ||
        written != length) return {};
    return data;
}

std::vector<uint8_t> pcArtworkBytes(int resource) {
#ifdef _WIN32
    const auto handle = FindResource(nullptr, MAKEINTRESOURCE(resource), RT_RCDATA);
    if (!handle) return {};
    const DWORD size = SizeofResource(nullptr, handle);
    const auto loaded = LoadResource(nullptr, handle);
    if (!loaded || !size) return {};
    const auto* bytes = static_cast<const uint8_t*>(LockResource(loaded));
    return unpackPcArtwork(bytes, size);
#elif defined(__linux__) && defined(VCS_RESOURCE_DIR)
    switch (resource) {
    case IDR_VCS_FRONTEN_PC: return unpackPcArtwork(Vcs_fronten_pc, Vcs_fronten_pc_end - Vcs_fronten_pc);
    case IDR_VCS_FRONTEN1: return unpackPcArtwork(Vcs_fronten1, Vcs_fronten1_end - Vcs_fronten1);
    case IDR_VCS_FRONTEN2: return unpackPcArtwork(Vcs_fronten2, Vcs_fronten2_end - Vcs_fronten2);
    case IDR_VCS_USERTRACKS: return unpackPcArtwork(Vcs_usertracks, Vcs_usertracks_end - Vcs_usertracks);
    case IDR_VCS_FONTS: return unpackPcArtwork(Vcs_fonts, Vcs_fonts_end - Vcs_fonts);
    case IDR_VCS_BUTTONS: return unpackPcArtwork(Vcs_pcbtns, Vcs_pcbtns_end - Vcs_pcbtns);
    }
#endif
    return {};
}
}

bool VcsReadPcTextures(ePcTexturePack pack,
    std::vector<CPcTexture>& textures, std::string& diagnostic) {
    textures.clear();
    diagnostic.clear();
    bool complete = true;
    size_t decodedBytes = 0;
    std::set<std::pair<std::string, std::string>> identities;
    const auto failed = [&](const char* path, const std::string& detail) {
        complete = false;
        if (diagnostic.empty()) diagnostic = std::string("PC artwork ") + path + ": " + detail;
    };
    for (const auto& file : pcArtworkFiles) {
        if (file.pack != pack) continue;
        const auto bytes = pcArtworkBytes(file.resource);
        if (bytes.empty()) {
            failed(file.group, "could not read the menu artwork.");
            continue;
        }
        LeedsTextureArchive archive;
        std::string error;
        if (!archive.loadFromMemory(bytes, LeedsPlatform::Auto, error,
                std::filesystem::path(file.group).wstring() + L".xtx") || archive.textures().empty() ||
            archive.textures().size() > 256) {
            failed(file.group, error.empty() ? "could not read the pictures." : error);
            continue;
        }
        for (size_t index = 0; index < archive.textures().size(); ++index) {
            const auto& entry = archive.textures()[index];
            const size_t availableBytes = pcArtworkDecodedLimit - decodedBytes;
            if (entry.width <= 0 || entry.height <= 0 || entry.width > 2048 || entry.height > 2048 ||
                uint64_t(entry.width) * uint64_t(entry.height) * 4u > availableBytes || entry.name.empty()) {
                failed(file.group, "picture is too large or has no name.");
                continue;
            }
            RgbaImage image;
            if (!archive.decodeTexture(index, image, error) ||
                image.rgba.size() != size_t(image.width) * size_t(image.height) * 4u ||
                rgbaImageDecodedBytes(image) > availableBytes) {
                failed(file.group, error.empty() ? "could not load the picture." : error);
                continue;
            }
            if (!identities.emplace(file.group, entry.name).second) {
                failed(file.group, "duplicate picture name.");
                continue;
            }
            decodedBytes += rgbaImageDecodedBytes(image);
            textures.push_back({file.group, entry.name, std::move(image)});
        }
    }
    if (textures.empty() && diagnostic.empty()) {
        diagnostic = "No textures are defined for this PC artwork pack.";
        complete = false;
    }
    return complete;
}
