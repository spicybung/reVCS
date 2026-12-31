// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <d3d12.h>
#include <nvsdk_ngx.h>

namespace NrContract {
constexpr unsigned bridgeVersion = 1;
constexpr int featureNumber = 18;
// # The supplied working caller uses 0x15; the snippet export reports base ABI 0x13.
constexpr NVSDK_NGX_Version callerVersion = static_cast<NVSDK_NGX_Version>(0x15);
using Init = NVSDK_NGX_Result(NVSDK_CONV*)(unsigned long long, const wchar_t*,
    ID3D12Device*, NVSDK_NGX_Version, const NVSDK_NGX_Parameter*);
using Populate = NVSDK_NGX_Result(NVSDK_CONV*)(NVSDK_NGX_Parameter*);
using Create = NVSDK_NGX_Result(NVSDK_CONV*)(ID3D12GraphicsCommandList*, int,
    NVSDK_NGX_Parameter*, NVSDK_NGX_Handle**);
using Evaluate = NVSDK_NGX_Result(NVSDK_CONV*)(ID3D12GraphicsCommandList*,
    const NVSDK_NGX_Handle*, const NVSDK_NGX_Parameter*, PFN_NVSDK_NGX_ProgressCallback_C);
using Release = NVSDK_NGX_Result(NVSDK_CONV*)(NVSDK_NGX_Handle*);
using Shutdown = NVSDK_NGX_Result(NVSDK_CONV*)(ID3D12Device*);
using BridgeVersion = unsigned(__cdecl*)();
using BridgeInit = NVSDK_NGX_Result(NVSDK_CONV*)(Init, unsigned long long,
    const wchar_t*, ID3D12Device*, NVSDK_NGX_Version, const NVSDK_NGX_Parameter*);
using BridgePopulate = NVSDK_NGX_Result(NVSDK_CONV*)(Populate, NVSDK_NGX_Parameter*);
using BridgeCreate = NVSDK_NGX_Result(NVSDK_CONV*)(Create, ID3D12GraphicsCommandList*,
    int, NVSDK_NGX_Parameter*, NVSDK_NGX_Handle**);
using BridgeEvaluate = NVSDK_NGX_Result(NVSDK_CONV*)(Evaluate, ID3D12GraphicsCommandList*,
    const NVSDK_NGX_Handle*, const NVSDK_NGX_Parameter*, PFN_NVSDK_NGX_ProgressCallback_C);
using BridgeRelease = NVSDK_NGX_Result(NVSDK_CONV*)(Release, NVSDK_NGX_Handle*);
using BridgeShutdown = NVSDK_NGX_Result(NVSDK_CONV*)(Shutdown, ID3D12Device*);
}
