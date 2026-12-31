// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "DLSS.h"

#include <filesystem>
#include <memory>
#include <string>

struct ID3D11Device;
struct ID3D11Texture2D;

struct DlssNrFrameDx11 {
    ID3D11Texture2D* color = nullptr;
    ID3D11Texture2D* depth = nullptr;
    ID3D11Texture2D* motionX = nullptr;
    ID3D11Texture2D* motionY = nullptr;
    ID3D11Texture2D* output = nullptr;
    CNeuralRenderingSettings settings;
    bool reset = false;
    float elapsedMilliseconds = 0.0f;
};

class DlssNrDx11 {
public:
    DlssNrDx11();
    ~DlssNrDx11();
    DlssNrDx11(const DlssNrDx11&) = delete;
    DlssNrDx11& operator=(const DlssNrDx11&) = delete;

    bool initialize(ID3D11Device* device, const std::filesystem::path& writableAppData,
        const std::filesystem::path& runtimeDirectory);
    bool evaluate(const DlssNrFrameDx11& frame);
    // # A timeout retains all GPU resources. Retry shutdown after the GPU retires them.
    bool shutdown();
    bool available() const;
    bool retryable() const;
    const std::string& status() const;

private:
    struct Implementation;
    std::unique_ptr<Implementation> implementation;
};
