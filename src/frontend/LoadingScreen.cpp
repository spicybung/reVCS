// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "LoadingScreen.h"
#include "src/core/FileMgr.h"

#include <SDL.h>
#include <map>
#include <memory>
#include <set>

namespace {
constexpr size_t loadingFileLimit = 32u * 1024u * 1024u;
constexpr size_t loadingPixelLimit = 64u * 1024u * 1024u;

std::string loadingLowerName(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char character) { return char(std::tolower(character)); });
    return value;
}

std::filesystem::path loadingNamedFolder(const std::filesystem::path& root,
    const std::string& name) {
    if (loadingLowerName(root.filename().u8string()) == name) return root;
    std::error_code error;
    std::filesystem::directory_iterator cursor(root,
        std::filesystem::directory_options::skip_permission_denied, error), end;
    for (; !error && cursor != end; cursor.increment(error)) {
        if (loadingLowerName(cursor->path().filename().u8string()) != name) continue;
        std::error_code entryError;
        if (cursor->is_directory(entryError) && !entryError) return cursor->path();
    }
    return {};
}

bool loadingReadImage(const std::filesystem::path& path, RgbaImage& image,
    size_t availableBytes, LeedsPlatform platform = LeedsPlatform::Auto) {
    const auto filename = path.u8string();
    std::unique_ptr<SDL_RWops, decltype(&SDL_RWclose)> source(
        SDL_RWFromFile(filename.c_str(), "rb"), SDL_RWclose);
    if (!source) return false;
    const Sint64 length = SDL_RWsize(source.get());
    if (length <= 0 || uint64_t(length) > loadingFileLimit) return false;
    std::vector<uint8_t> bytes(size_t(length), 0);
    if (SDL_RWread(source.get(), bytes.data(), 1, bytes.size()) != bytes.size())
        return false;

    LeedsTextureArchive textures;
    std::string diagnostic;
    if (!textures.loadFromMemory(bytes, platform, diagnostic)) return false;
    size_t largest = SIZE_MAX;
    size_t area = 0;
    const auto& entries = textures.textures();
    for (size_t index = 0; index < entries.size(); ++index) {
        const auto& texture = entries[index];
        if (texture.width < 64 || texture.height < 64 ||
            texture.width > 2048 || texture.height > 2048) continue;
        const size_t pixels = size_t(texture.width) * size_t(texture.height);
        if (pixels > area) {
            area = pixels;
            largest = index;
        }
    }
    if (largest == SIZE_MAX || area * 4 > availableBytes) return false;
    if (!textures.decodeTexture(largest, image, diagnostic) || image.rgba.size() != area * 4)
        return false;
    return true;
}

}

std::vector<VcsLoadingScreen> VcsReadLoadingScreens(
    const std::filesystem::path& gamePath, bool vcs,
    const std::filesystem::path& artworkDirectory, bool) {
    std::set<std::filesystem::path> folders;
    if (!artworkDirectory.empty()) folders.insert(artworkDirectory);
    if (!gamePath.empty()) {
        for (const auto& folder : NativeGameFolders(gamePath)) {
            folders.insert(folder);
            const auto splash = loadingNamedFolder(folder, "splash");
            if (!splash.empty()) folders.insert(splash);
        }
    }

    std::map<std::pair<int, int>, std::vector<std::filesystem::path>> files;
    for (const auto& folder : folders) {
        std::error_code error;
        std::filesystem::directory_iterator cursor(folder,
            std::filesystem::directory_options::skip_permission_denied, error), end;
        for (; !error && cursor != end; cursor.increment(error)) {
            const auto& path = cursor->path();
            const auto order = VcsLoadingArtworkOrder(path.stem().u8string());
            if (order.first < 0) continue;
            const auto extension = loadingLowerName(path.extension().u8string());
            if (extension != ".xtx" && extension != ".chk" && extension != ".txd") continue;
            std::error_code entryError;
            if (cursor->is_regular_file(entryError)) files[order].push_back(path);
        }
    }

    std::vector<VcsLoadingScreen> result;
    std::set<int> selected;
    size_t decodedBytes = 0;
    for (auto& file : files) {
        if (result.size() >= 64 || decodedBytes >= loadingPixelLimit) break;
        const int number = file.first.second;
        if (selected.count(number)) continue;
        std::sort(file.second.begin(), file.second.end());
        for (const auto& path : file.second) {
            RgbaImage image;
            if (!loadingReadImage(path, image, loadingPixelLimit - decodedBytes)) continue;
            decodedBytes += image.rgba.size();
            selected.insert(number);
            result.push_back({path, "loadsc" + std::to_string(number), std::move(image), vcs});
            break;
        }
    }
    return result;
}
