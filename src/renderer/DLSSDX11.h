// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "DLSS.h"

#include <filesystem>
#include <memory>
#include <string>

struct ID3D11Device;
struct ID3D11Texture2D;

struct DlssFrameDx11 {
    ID3D11Texture2D* color = nullptr;
    ID3D11Texture2D* depth = nullptr;
    ID3D11Texture2D* motionVectors = nullptr;
    ID3D11Texture2D* output = nullptr;
    ID3D11Texture2D* exposure = nullptr;
    unsigned inputX = 0;
    unsigned inputY = 0;
    unsigned outputX = 0;
    unsigned outputY = 0;
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    float frameTimeMilliseconds = 0.0f;
    float preExposure = 1.0f;
    float exposureScale = 1.0f;
    bool reset = false;
};

class DlssDx11 {
public:
    DlssDx11();
    ~DlssDx11();
    DlssDx11(const DlssDx11&) = delete;
    DlssDx11& operator=(const DlssDx11&) = delete;

    bool initialize(ID3D11Device* device, const std::filesystem::path& writableAppData);
    bool optimalDimensions(DlssMode mode, unsigned outputWidth, unsigned outputHeight,
        unsigned& renderWidth, unsigned& renderHeight);
    bool configure(DlssMode mode, unsigned renderWidth, unsigned renderHeight,
        unsigned outputWidth, unsigned outputHeight, bool autoExposure = true);
    bool evaluate(const DlssFrameDx11& frame);
    bool releaseFeature();
    bool shutdown();

    bool available() const;
    DlssMode mode() const;
    const std::string& status() const;

private:
    struct Implementation;
    std::unique_ptr<Implementation> implementation;
};
