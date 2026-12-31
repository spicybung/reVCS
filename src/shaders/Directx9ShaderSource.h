// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Shaders.h"
#include "PSPDX.h"
#include "PS2Dx.h"

#include <string>

inline void ReplaceShaderText(std::string& text, const std::string& from,
    const std::string& to) {
    size_t position = 0;
    while ((position = text.find(from, position)) != std::string::npos) {
        text.replace(position, from.size(), to);
        position += to.size();
    }
}

inline bool DirectX9ShaderSource(bool vcs, eShaderKind kind,
    int consoleProfile, std::string& source) {
    if (consoleProfile == 3) {
        source = VcsPspShaderSource(kind);
        return true;
    }
    if (consoleProfile == 2) {
        source = Ps2ShaderSource(kind);
        return true;
    }
    const char* original = StoriesHlslSource(vcs, kind);
    if (!original) return false;
    source = original;
    const auto start = source.find("cbuffer StoriesFrame");
    const auto end = source.find("struct VertexInput");
    if (start == std::string::npos || end == std::string::npos || end <= start)
        return false;
    source.replace(start, end - start, R"HLSL(
row_major float4x4 modelView : register(c0);
row_major float4x4 modelViewProjection : register(c4);
float4 ambientColor : register(c8);
float4 directionalColor : register(c9);
float4 fogColor : register(c10);
float4 frameParameters : register(c11);
float4 surfaceParameters : register(c12);
float4 sunDirection : register(c13);
float4 dualParameters : register(c14);
float4 environmentParameters : register(c15);
float4 environmentViewRight : register(c16);
float4 environmentViewUp : register(c17);
float4 environmentViewBack : register(c18);
#define fogStart frameParameters.x
#define farClip frameParameters.y
#define useTexture frameParameters.z
#define renderMode frameParameters.w
#define prelightMode surfaceParameters.x
#define prelightScale surfaceParameters.y
#define alphaReference surfaceParameters.z
#define alphaTest surfaceParameters.w
sampler2D diffuseSampler : register(s0);
sampler2D environmentSampler : register(s1);
        )HLSL");
    ReplaceShaderText(source, "SV_POSITION", "POSITION");
    ReplaceShaderText(source, "SV_TARGET", "COLOR0");
    ReplaceShaderText(source, "diffuseTexture.Sample(diffuseSampler, input.uv)",
        "tex2D(diffuseSampler, input.uv)");
    ReplaceShaderText(source, "environmentTexture.Sample(environmentSampler, secondaryUv)",
        "tex2D(environmentSampler, secondaryUv)");
    return true;
}
