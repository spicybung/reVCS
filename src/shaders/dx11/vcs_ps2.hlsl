/*
# # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # #
#       ▄▄▄      ▄▄▄▄          ▄▄▄     ▄   ▄▄▄      ▄   ▐▄▄   ▄            ▄▄▄      ▄▄▄▄  ▄▄▄           ▄▄▄
#     ▄▒▀▀█▄▄▄   ▐███        ▄▀▀▀█▄▄   ▐▄■▀▀▀█▄▄  ▄▄▌   ▐█▀▀ ▓▄▄         ▄▀▀▀█▄▄    ▐███■▀▀██▄▄         ▀██▄▄
#   ▄▄█▌  ▐█▀▀█ ▀▄██▄ ▄▄▄  ▄▄▌   ▐█▀▀  ██    ▀▀   █▓    ▓▓▌   ▀█▄▄     ▄▄▌   ▐█▀▀    ██▌   ▐██▌        ▄ ▐██▌
#  ▐███  ▐▓▓█▀   ▀▓█▀▀▀▀   █▓    ▓▓▌  ▐█▓        ▀▀█▌  █▄█▌    ▐█▀▀    █▓    ▓▓▌     ▓█    ███       ▄▀▀▄███
#  ▄  ▀██▄▄        ▓▓      ▐█▓   ▐▓█   ▐▐▓▌         ▀░▄▀▐██▌    ▓▓▌    ▐█▓   ▐▓█      ▓▓   ▐██▓     ▄▄▌  ▐██▓
#  ▄▓▌  ▐██▓▌      ▐▓▓   ▄  ▀▀█▌  ▐▀▀   ░■██           ▄▄ ▓██▌  ▐▓█     ▀▀█▌  ▐▀█░▄▄▄ ▐▓▓   ▐██▓▌    █▓   ▐██▓▌
#  ▓█▌  ▄████      ▐▐▓▌  ▐▌   ▀░▄▄▀      ▀▀▀▀       ▄█▀  ▐▓██▌  ▐▀█░▄▄▄   ▀░▄▄▀ ▀▀▀▀  ▐▐▓▌  ▐░█▓▓   ▐█▓   ▐░█▓▓
# ▀█▄▄▄███▀       ░■█▓░▄▀                          █    ▓▓█░▌    ▀▀▀▀                ░■█▓   █░▀▀▓▄ ▀▀█▌   █░▀▀▓▄
#  ▀▀▀░▀▀▀         ▀▀▀▀                             ▀▄▄▓▀▀░█                          ▀▀▀▀   ▀▀      ▀░▄▄▀ ▀▀
#                                                     ▀▀▀▀
# # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # #
# Author: spicybung
# From: 2025-2027
# SPDX-License-Identifier: GPL-3.0-or-later

# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.

# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.

# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

cbuffer ConsoleState : register(b0) {
    row_major float4x4 modelView : packoffset(c0);
    row_major float4x4 modelViewProjection : packoffset(c4);
    float4 ambientColor : packoffset(c8);
    float4 directionalColor : packoffset(c9);
    float4 fogColor : packoffset(c10);
    float4 frameParameters : packoffset(c11);
    float4 surfaceParameters : packoffset(c12);
    float4 lightEye : packoffset(c13);
    float4 dualParameters : packoffset(c14);
    float4 environmentParameters : packoffset(c15);
    float4 environmentViewRight : packoffset(c16);
    float4 environmentViewUp : packoffset(c17);
    float4 environmentViewBack : packoffset(c18);
    float4 worldMultiplier : packoffset(c19);
    float4 worldAdditive : packoffset(c20);
    float4 colorCeiling : packoffset(c21);
    float4 actorAmbient : packoffset(c22);
    float4 actorDirectional : packoffset(c23);
    float4 fogParameters : packoffset(c24);
    float4 environmentS : packoffset(c25);
    float4 environmentT : packoffset(c26);
    float4 extraLightEye0 : packoffset(c27);
    float4 extraLightColor0 : packoffset(c28);
    float4 extraLightEye1 : packoffset(c29);
    float4 extraLightColor1 : packoffset(c30);
    float4 extraLightEye2 : packoffset(c31);
    float4 extraLightColor2 : packoffset(c32);
    float4 textureParameters : packoffset(c33);
    float4 reflectionParameters : packoffset(c34);
    float4 consoleDraw : packoffset(c35);
    float4 constantVertexColor : packoffset(c36);
};

#include "revcs_console_draw.hlsli"

#define useTexture frameParameters.z
#define renderMode frameParameters.w
#define prelightMode surfaceParameters.x
#define textureFunction textureParameters.x
#define textureAlpha textureParameters.y
#define nativeTextureAlpha textureParameters.z
#define prelitModel textureParameters.w

Texture2D<float4> diffuseMap : register(t0);
SamplerState diffuseSampler : register(s0);
Texture2D<float4> environmentMap : register(t1);
SamplerState environmentSampler : register(s1);

struct VertexInput {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
    float2 uv1 : TEXCOORD1;
};

struct VertexOutput {
    float4 position : SV_Position;
    float4 ps2Color : TEXCOORD0;
    float4 inspectionColor : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float2 uv1 : TEXCOORD3;
    float2 fogAndClipW : TEXCOORD4;
    float2 environmentUv : TEXCOORD5;
    float3 reflectionNormal : TEXCOORD6;
    float3 reflectionView : TEXCOORD7;
};

float3 ps2BudokaiNormal(float3 sourceNormal) {
    float3 axisX = modelView[0].xyz;
    float3 axisY = modelView[1].xyz;
    float3 axisZ = modelView[2].xyz;
    float3 cofactorX = cross(axisY, axisZ);
    float3 normal = cofactorX * sourceNormal.x + cross(axisZ, axisX) * sourceNormal.y +
        cross(axisX, axisY) * sourceNormal.z;
    if (dot(axisX, cofactorX) < 0.0) normal = -normal;
    float normalLength = length(normal);
    return normalLength > 0.0 ? normal / normalLength : float3(0.0, 0.0, 1.0);
}

VertexOutput VSStoriesPs2(VertexInput input) {
    VertexOutput output = (VertexOutput)0;
    input.color = constantVertexColor.a < 0.0 ? input.color.bgra : constantVertexColor;
    float4 position = float4(input.position, 1.0);
    float4 eyePosition = mul(position, modelView);
    output.position = mul(position, modelViewProjection);
    output.position.z = 0.5 * (output.position.z + output.position.w);
    float4 material = floor(saturate(input.color) * 255.0 + 0.5);
    float4 primary = material;
    bool lightingVisible = prelightMode != 1.0 && prelightMode != 2.0 &&
        renderMode != 1.0 && renderMode != 3.0;
    bool directionalLighting = false;
    directionalLighting = !consoleWorld() && prelitModel == 0.0 && lightingVisible;
    bool environmentVisible = prelightMode == 0.0 && (renderMode == 0.0 || renderMode == 2.0);
    bool nativeEnvironment = environmentVisible && dualParameters.x == 2.0 &&
        reflectionParameters.x >= 2.0;
    bool enhancedEnvironment = consoleBudokai() && environmentVisible && reflectionParameters.y != 0.0 &&
        (dualParameters.x == 2.0 || dualParameters.x == 4.0) && dualParameters.y > 0.0;
    nativeEnvironment = nativeEnvironment && (!consoleBudokai() || reflectionParameters.y == 0.0);
    float3 normal = float3(0.0, 0.0, 0.0);
    if (directionalLighting || nativeEnvironment) {
        float3 axisX = modelView[0].xyz;
        float3 axisY = modelView[1].xyz;
        float3 axisZ = modelView[2].xyz;
        axisX /= max(length(axisX), 0.000001);
        axisY /= max(length(axisY), 0.000001);
        axisZ /= max(length(axisZ), 0.000001);
        normal = axisX * input.normal.x + axisY * input.normal.y + axisZ * input.normal.z;
    }

    if (consoleWorld() || prelitModel != 0.0) {
        primary = floor(clamp(material * worldMultiplier + worldAdditive, 0.0, colorCeiling));
    } else {
        if (directionalLighting) {
            float3 materialScale = material.rgb * (1.0 / 510.0);
            float3 color = (actorDirectional.rgb * materialScale) * max(dot(normal, lightEye.xyz), 0.0);
            color += (extraLightColor0.rgb * materialScale) * max(dot(normal, extraLightEye0.xyz), 0.0);
            color += (extraLightColor1.rgb * materialScale) * max(dot(normal, extraLightEye1.xyz), 0.0);
            color += (extraLightColor2.rgb * materialScale) * max(dot(normal, extraLightEye2.xyz), 0.0);
            color += actorAmbient.rgb * materialScale;
            primary.rgb = floor(clamp(color, 0.0, colorCeiling.rgb));
        }
        primary.a = floor((material.a + 1.0) * 0.5);
    }

    if (prelightMode == 2.0 || renderMode == 1.0 || renderMode == 3.0)
        primary.rgb = float3(128.0, 128.0, 128.0);
    output.ps2Color = primary * output.position.w;
    output.inspectionColor = input.color * output.position.w;
    output.uv = input.uv;
    output.uv1 = input.uv1;
    output.environmentUv = float2(0.5, 0.5);
    if (nativeEnvironment)
        output.environmentUv += float2(dot(normal, environmentS.xyz), dot(normal, environmentT.xyz)) * 0.5;
    output.reflectionNormal = float3(0.0, 0.0, 1.0);
    output.reflectionView = float3(0.0, 0.0, 1.0);
    if (enhancedEnvironment) {
        output.reflectionNormal = ps2BudokaiNormal(input.normal);
        output.reflectionView = normalize(-eyePosition.xyz + float3(0.00001, 0.00001, 0.00001));
        if (dualParameters.x == 2.0) {
            float3 reflected = reflect(-output.reflectionView, output.reflectionNormal);
            output.environmentUv = reflected.xy * 0.5 + float2(0.5, 0.5);
        }
    }
    output.fogAndClipW = float2(255.0, 1.0) * output.position.w;
    if (fogParameters.z != 0.0 && prelightMode != 1.0) {
        float depth = -eyePosition.z;
        float fogFixed = floor(clamp(depth * fogParameters.x + fogParameters.y, 0.0, 255.0) * 16.0);
        output.fogAndClipW.x = floor(fogFixed / 16.0) * output.position.w;
    }
    return output;
}

float2 ps2BudokaiEnvironmentAtlasUv(float3 eyeDirection) {
    float3 direction = environmentViewRight.xyz * eyeDirection.x +
        environmentViewUp.xyz * eyeDirection.y + environmentViewBack.xyz * eyeDirection.z;
    float3 magnitude = abs(direction);
    float2 faceUv;
    float face;
    if (magnitude.x >= magnitude.y && magnitude.x >= magnitude.z) {
        face = direction.x >= 0.0 ? 0.0 : 1.0;
        faceUv = float2(direction.x >= 0.0 ? -direction.z : direction.z, -direction.y)
            / max(magnitude.x, 0.00001);
    } else if (magnitude.y >= magnitude.z) {
        face = direction.y >= 0.0 ? 2.0 : 3.0;
        faceUv = float2(direction.x, direction.y >= 0.0 ? direction.z : -direction.z)
            / max(magnitude.y, 0.00001);
    } else {
        face = direction.z >= 0.0 ? 4.0 : 5.0;
        faceUv = float2(direction.z >= 0.0 ? direction.x : -direction.x, -direction.y)
            / max(magnitude.z, 0.00001);
    }
    float inset = 0.5 / max(environmentParameters.y, 1.0);
    faceUv = clamp(faceUv * 0.5 + float2(0.5, 0.5), inset, 1.0 - inset);
    float2 uv = (float2(fmod(face, 3.0), floor(face / 3.0)) + faceUv) / float2(3.0, 2.0);
    uv.y = 1.0 - uv.y;
    return uv;
}

float3 ps2BudokaiEnvironmentReflection(float3 base, float4 environment,
        float strength, float nativeAlphaScale) {
    float alpha = clamp(environment.a * nativeAlphaScale, 0.0, 1.0);
    float3 reflected = environment.rgb * alpha * clamp(strength, 0.0, 1.0);
    return clamp(base + reflected * 255.0, 0.0, 255.0);
}

float ps2EnvironmentFix(float coefficient) {
    float fix = floor(clamp(coefficient, 0.0, 255.0) * 0.5);
    if (consoleGlossMaterial()) fix += min(10.0, floor(fix * (127.0 - fix) * (0.32 / 127.0) + 0.5));
    return fix;
}

float3 ps2EnvironmentReflection(float3 base, float3 environment, float3 primary, float coefficient) {
    float3 reflected = clamp(floor(environment * primary / 128.0), 0.0, 255.0);
    float fix = ps2EnvironmentFix(coefficient);
    return clamp(floor((reflected - base) * fix / 128.0) + base, 0.0, 255.0);
}

float4 ps2TextureFunction(float4 texel, float4 fragment) {
    float4 result = floor(texel * fragment / 128.0);
    if (textureFunction == 1.0) result = texel;
    else if (textureFunction == 2.0 || textureFunction == 3.0) {
        result.rgb += fragment.a;
        result.a = textureFunction == 2.0 ? texel.a + fragment.a : texel.a;
    }
    if (textureAlpha == 0.0) result.a = fragment.a;
    return clamp(result, 0.0, 255.0);
}

float4 PSStoriesPs2(VertexOutput input) : SV_Target {
    float clipW = input.fogAndClipW.y;
    float4 texel = float4(128.0, 128.0, 128.0, 128.0);
    if (useTexture != 0.0) {
        texel = floor(diffuseMap.Sample(diffuseSampler, input.uv) * 255.0 + 0.5);
        if (nativeTextureAlpha == 0.0) texel.a = floor(texel.a * (128.0 / 255.0) + 0.5);
    }
    if (prelightMode == 1.0) {
        float4 inspection = saturate(input.inspectionColor / clipW);
        if (useTexture != 0.0) inspection *= float4(texel.rgb / 255.0, min(texel.a / 128.0, 1.0));
        return consoleOutput(inspection);
    }
    float4 primary = floor(clamp(input.ps2Color / clipW, 0.0, 255.0) + 0.0001);
    float4 color = useTexture != 0.0 ? ps2TextureFunction(texel, primary) : primary;
    if (consoleBudokai() && reflectionParameters.y != 0.0 && (dualParameters.x == 2.0 || dualParameters.x == 4.0) &&
            dualParameters.y > 0.0 &&
            prelightMode == 0.0 && (renderMode == 0.0 || renderMode == 2.0)) {
        float2 environmentUv = dualParameters.x == 4.0
            ? ps2BudokaiEnvironmentAtlasUv(reflect(-normalize(input.reflectionView),
                normalize(input.reflectionNormal)))
            : input.environmentUv * dualParameters.zw;
        float4 environment = environmentMap.Sample(environmentSampler, environmentUv);
        float nativeAlphaScale = dualParameters.x == 2.0 ? 255.0 / 128.0 : 1.0;
        color.rgb = ps2BudokaiEnvironmentReflection(color.rgb, environment,
            dualParameters.y, nativeAlphaScale);
    }
    if (fogParameters.z != 0.0) {
        float fog = floor(clamp(input.fogAndClipW.x / clipW, 0.0, 255.0) + 0.0001);
        float3 fogBytes = floor(saturate(fogColor.rgb) * 255.0 + 0.0001);
        color.rgb = floor(color.rgb * fog / 256.0) + floor(fogBytes * (255.0 - fog) / 256.0);
    }
    if (dualParameters.x == 2.0 && reflectionParameters.x >= 2.0 &&
            prelightMode == 0.0 && (renderMode == 0.0 || renderMode == 2.0)
            && (!consoleBudokai() || reflectionParameters.y == 0.0)
            ) {
        float4 environment = floor(environmentMap.Sample(environmentSampler, input.environmentUv * dualParameters.zw) * 255.0 + 0.5);
        color.rgb = ps2EnvironmentReflection(color.rgb, environment.rgb, primary.rgb, reflectionParameters.x);
    }
    if (reflectionParameters.z > 0.0 && prelightMode == 0.0 &&
            (renderMode == 0.0 || renderMode == 2.0)) {
        float luminance = dot(color.rgb, float3(0.2126, 0.7152, 0.0722));
        color.rgb = lerp(color.rgb, float3(luminance, luminance, luminance),
            saturate(reflectionParameters.z));
    }
    return consoleOutput(float4(color.rgb / 255.0, saturate(color.a / 128.0)));
}
