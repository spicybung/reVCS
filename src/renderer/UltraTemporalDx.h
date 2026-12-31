// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "UltraTemporal.h"
#include "DLSS.h"
#include <filesystem>
#include <string>
namespace VcsDx {
#ifdef REVCS_ENABLE_DIRECTX
bool beginUltraFrame(int& width,int& height,float budgetMilliseconds,bool dynamicResolution=false);
bool beginDirectNeuralFrame();
bool setUltraCamera(const float* view,const float* projection,double seconds,const void* scene);
bool finishUltraFrame(const CUltraFrame& frame);
void resetUltraFrame();
std::string ultraFrameStatus();
void captureDirectSceneProbe(bool beforeEffects,double seconds);
std::string directSceneProbeStatus();
void resetDirectSceneProbe();
bool ultraFrameResolved();
float ultraFrameScale();
void setUltraDlss(DlssMode mode,const std::filesystem::path& writableAppData);
std::string ultraDlssStatus();
bool ultraDlssResolved();
float ultraDlssMipBias();
void setUltraNeuralRendering(const CNeuralRenderingSettings& settings,
    const std::filesystem::path& writableAppData,const std::filesystem::path& runtimeDirectory);
std::string ultraNeuralRenderingStatus();
bool ultraNeuralRenderingResolved();
#else
inline bool beginUltraFrame(int&,int&,float,bool=false) {return false;}
inline bool beginDirectNeuralFrame() {return false;}
inline bool setUltraCamera(const float*,const float*,double,const void*) {return false;}
inline bool finishUltraFrame(const CUltraFrame&) {return false;}
inline void resetUltraFrame() {}
inline std::string ultraFrameStatus() {return "Direct3D 11 is not included in this build.";}
inline void captureDirectSceneProbe(bool,double) {}
inline std::string directSceneProbeStatus() {return {};}
inline void resetDirectSceneProbe() {}
inline bool ultraFrameResolved() {return false;}
inline float ultraFrameScale() {return 1.f;}
inline void setUltraDlss(DlssMode,const std::filesystem::path&) {}
inline std::string ultraDlssStatus() {return "DLSS requires DirectX 11.";}
inline bool ultraDlssResolved() {return false;}
inline float ultraDlssMipBias() {return 0.f;}
inline void setUltraNeuralRendering(const CNeuralRenderingSettings&,
    const std::filesystem::path&,const std::filesystem::path&) {}
inline std::string ultraNeuralRenderingStatus() {return "Neural rendering requires DirectX 11.";}
inline bool ultraNeuralRenderingResolved() {return false;}
#endif
}
