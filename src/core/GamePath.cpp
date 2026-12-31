// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "GamePath.h"
#include "FileMgr.h"

namespace fs = std::filesystem;

fs::path GameArchiveAt(const fs::path& path) {
    std::error_code error;
    if (path.empty())
        return {};
    if (fs::is_regular_file(path, error)) {
        const auto extension = NativePathLower(path.extension().u8string());
        if (extension == ".dtz" || extension == ".bin")
            return path;
        return {};
    }
    if (!fs::is_directory(path, error))
        return {};

    // # The archive is usually right beside the movies.
    const auto direct = path / "GAME.DTZ";
    if (fs::is_regular_file(direct, error)) {
        const auto absolute = fs::absolute(direct, error);
        if (!error) return absolute.lexically_normal();
    }

    fs::path alternate;
    for (const auto& folder : NativeGameFolders(path)) {
        error.clear();
        fs::directory_iterator file(folder, fs::directory_options::skip_permission_denied, error), end;
        for (; !error && file != end; file.increment(error)) {
            const auto name = NativePathLower(file->path().filename().u8string());
            if (name != "game.dtz" && name != "game.bin") continue;
            std::error_code fileError;
            if (!file->is_regular_file(fileError)) continue;
            if (name == "game.dtz") return file->path();
            if (alternate.empty()) alternate = file->path();
        }
    }
    return alternate;
}

fs::path FindGameArchive(const fs::path& requested, const fs::path& programDirectory) {
    // # A path on the command line takes priority.
    if (!requested.empty())
        return GameArchiveAt(requested);

    std::error_code error;
    const auto currentDirectory = fs::current_path(error);
    for (const auto& directory : {programDirectory, currentDirectory}) {
        if (directory.empty())
            continue;
        for (const auto& candidate : {directory / "VCS", directory / "vcs", directory}) {
            auto archive = GameArchiveAt(candidate);
            if (!archive.empty())
                return archive;
        }
    }
    return {};
}
