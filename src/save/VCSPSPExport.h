// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "VCSPSPSave.h"
#include <filesystem>
#include <fstream>

namespace revcs_vcs_psp_save {

inline void stagePayload(const std::filesystem::path& inputPath,
                         const std::filesystem::path& newFolder) {
    std::ifstream input(inputPath, std::ios::binary | std::ios::ate);
    const std::streamoff length = input.tellg();
    if (length <= 0 || length > 2097152)
        throw std::runtime_error("Cannot read the VCS PSP payload or it exceeds 2 MiB.");
    std::vector<uint8_t> bytes(static_cast<size_t>(length));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(bytes.data()), length))
        throw std::runtime_error("Incomplete VCS PSP payload.");
    const auto payload = decodePayload(std::move(bytes));
    const auto outputPath = newFolder / "payload.bin";
    if (!std::filesystem::create_directory(newFolder))
        throw std::runtime_error("Staging folder already exists. Choose a new folder name.");
    try {
        std::ofstream output;
        output.exceptions(std::ios::badbit | std::ios::failbit);
        output.open(outputPath, std::ios::binary);
        output.write(reinterpret_cast<const char*>(payload.bytes.data()), length);
        output.close();
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(outputPath, ignored);
        std::filesystem::remove(newFolder, ignored);
        throw;
    }
}

}
