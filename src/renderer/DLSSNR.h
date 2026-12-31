// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <memory>
#include <string>

struct ID3D12Device;
struct ID3D12GraphicsCommandList;
struct ID3D12Resource;

struct DlssNrFrameDx12 {
    ID3D12Resource* color = nullptr;
    ID3D12Resource* depth = nullptr;
    ID3D12Resource* motionVectors = nullptr;
    ID3D12Resource* output = nullptr;
    unsigned width = 0;
    unsigned height = 0;
    bool reset = false;
    float elapsedMilliseconds = 0.0f;
    float intensity = 0.5f;
    float tone = 0.5f;
    float structure = 0.5f;
    unsigned style = 0;
};

class DlssNrDx12 {
public:
    DlssNrDx12();
    ~DlssNrDx12();
    DlssNrDx12(const DlssNrDx12&) = delete;
    DlssNrDx12& operator=(const DlssNrDx12&) = delete;

    bool initialize(ID3D12Device* device, const std::filesystem::path& writableAppData,
        const std::filesystem::path& runtimeDirectory);
    // # Drain the caller's queue before replacing a feature or its resources.
    bool configure(ID3D12GraphicsCommandList* commandList, unsigned width, unsigned height, unsigned passes=1);
    bool record(ID3D12GraphicsCommandList* commandList, const DlssNrFrameDx12& frame, unsigned index=0);
    // # The caller must complete all recorded GPU work before either call.
    bool releaseFeature();
    bool shutdown();

    bool available() const;
    bool configured() const;
    const std::string& status() const;

private:
    struct Implementation;
    std::unique_ptr<Implementation> implementation;
};
