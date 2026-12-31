// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

struct CCutsceneArchivePaths {
    std::filesystem::path directory;
    std::filesystem::path image;

    bool valid() const { return !directory.empty() && !image.empty(); }
};

inline std::string CutsceneFilenameLower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
        return char(std::tolower(character));
    });
    return value;
}

inline CCutsceneArchivePaths FindCutsceneArchive(
    const std::vector<std::filesystem::path>& files, bool vcs, bool psp=false) {
    const std::vector<std::string> archiveNames = std::vector<std::string>{psp ? "mocappsp" : "mocapps2", "mocap", psp ? "mocapps2" : "mocappsp"};

    for (const auto& name : archiveNames) {
        for (const auto& directory : files) {
            if (CutsceneFilenameLower(directory.filename().string()) != name + ".dir") continue;
            for (const auto& image : files) {
                if (directory.parent_path() == image.parent_path() &&
                    CutsceneFilenameLower(image.filename().string()) == name + ".img")
                    return {directory, image};
            }
        }
    }
    return {};
}
