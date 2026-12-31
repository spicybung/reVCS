// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/Archive.h"
#include <filesystem>
#include <fstream>
#include <ostream>

inline void WriteSceneryReport(std::ostream& output,
    const CNativeSceneryReport& report,const std::filesystem::path& source) {
    output << "reVCS vegetation and objects\n";
    output << "Source: " << source.u8string() << '\n';
    output << report.summary() << '\n';
    for(const auto& model:report.skippedModels)output << "Skipped model: " << model << '\n';
    for(const auto& texture:report.missingTextures)output << "Missing texture: " << texture << '\n';
}

inline bool SaveSceneryReport(const CNativeSceneryReport& report,
    const std::filesystem::path& source,const std::filesystem::path& destination) {
    std::ofstream output(destination,std::ios::binary|std::ios::trunc);
    if(!output)return false;
    WriteSceneryReport(output,report,source);
    output.flush();
    return bool(output);
}
