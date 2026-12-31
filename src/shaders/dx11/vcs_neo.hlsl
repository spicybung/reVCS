// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#ifdef VCS_DX9
#define NEO_REGISTER(index) register(index)
#define NEO_POSITION POSITION
#define NEO_COLOUR COLOR0
sampler2D baseSampler : register(s0);
sampler2D detailSampler : register(s1);
#define SAMPLE_BASE(uv) tex2D(baseSampler, uv)
#define SAMPLE_DETAIL(uv) tex2D(detailSampler, uv)
#else
#define NEO_REGISTER(index) packoffset(index)
#define NEO_POSITION SV_POSITION
#define NEO_COLOUR SV_TARGET
Texture2D<float4> baseMap : register(t0);
Texture2D<float4> detailMap : register(t1);
SamplerState baseSampler : register(s0);
SamplerState detailSampler : register(s1);
#define SAMPLE_BASE(uv) baseMap.Sample(baseSampler, uv)
#define SAMPLE_DETAIL(uv) detailMap.Sample(detailSampler, uv)
cbuffer NeoFrame : register(b0) {
#endif
    row_major float4x4 modelView : NEO_REGISTER(c0);
    row_major float4x4 modelViewProjection : NEO_REGISTER(c4);
    float4 ambient : NEO_REGISTER(c8);
    float4 sunlight : NEO_REGISTER(c9);
    float4 fog : NEO_REGISTER(c10);
    float4 frame : NEO_REGISTER(c11);
    float4 surface : NEO_REGISTER(c12);
    float4 sunDirection : NEO_REGISTER(c13);
    float4 detail : NEO_REGISTER(c14);
    float4 environment : NEO_REGISTER(c15);
    float4 cameraRight : NEO_REGISTER(c16);
    float4 cameraUp : NEO_REGISTER(c17);
    float4 cameraBack : NEO_REGISTER(c18);
    float4 lighting : NEO_REGISTER(c19);
    float4 reflection : NEO_REGISTER(c20);
#ifndef VCS_DX9
    float4 consoleDraw : packoffset(c35);
    float4 constantVertexColor : packoffset(c36);
};
#include "revcs_console_draw.hlsli"
#endif

struct NeoInput {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
    float2 uv1 : TEXCOORD1;
};

struct NeoVertex {
    float4 position : NEO_POSITION;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
    float2 uv1 : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float3 view : TEXCOORD3;
    float visibility : TEXCOORD4;
};

float3 neoUnit(float3 direction) {
    return direction * rsqrt(max(dot(direction, direction), 0.0000001));
}

NeoVertex VSVcsNeo(NeoInput input) {
    NeoVertex output;
    float4 position = float4(input.position, 1.0);
    float3 eye = mul(position, modelView).xyz;
    output.position = mul(position, modelViewProjection);
#ifdef VCS_DX9
    output.color = input.color;
#else
    output.position.z = 0.5 * (output.position.z + output.position.w);
    output.color = constantVertexColor.a < 0.0 ? input.color.bgra : constantVertexColor;
#endif
    output.uv = input.uv;
    output.uv1 = input.uv1;
    output.normal = neoUnit(mul(float4(input.normal, 0.0), modelView).xyz);
    output.view = neoUnit(-eye);
    output.visibility = saturate((frame.y - length(eye)) / max(frame.y - frame.x, 0.001));
    return output;
}

float2 neoReflectionUv(float3 eyeDirection) {
    float3 d = cameraRight.xyz * eyeDirection.x + cameraUp.xyz * eyeDirection.y +
               cameraBack.xyz * eyeDirection.z;
    float3 a = abs(d);
    float face;
    float2 uv;
    if (a.x >= a.y && a.x >= a.z) {
        face = d.x >= 0.0 ? 0.0 : 1.0;
        uv = float2(d.x >= 0.0 ? -d.z : d.z, -d.y) / max(a.x, 0.00001);
    } else if (a.y >= a.z) {
        face = d.y >= 0.0 ? 2.0 : 3.0;
        uv = float2(d.x, d.y >= 0.0 ? d.z : -d.z) / max(a.y, 0.00001);
    } else {
        face = d.z >= 0.0 ? 4.0 : 5.0;
        uv = float2(d.z >= 0.0 ? d.x : -d.x, -d.y) / max(a.z, 0.00001);
    }
    float inset = 0.5 / max(environment.y, 1.0);
    uv = clamp(uv * 0.5 + 0.5, inset, 1.0 - inset);
    uv = (float2(fmod(face, 3.0), floor(face / 3.0)) + uv) / float2(3.0, 2.0);
    return float2(uv.x, 1.0 - uv.y);
}

float4 PSVcsNeo(NeoVertex input) : NEO_COLOUR {
    float4 base = frame.z != 0.0 ? SAMPLE_BASE(input.uv) : float4(1.0, 1.0, 1.0, 1.0);
    float alpha = base.a * input.color.a;
    clip(alpha - 0.045);
    float3 normal = neoUnit(input.normal);
    float3 view = neoUnit(input.view);
    float diffuse = saturate(dot(normal, neoUnit(sunDirection.xyz)));
    float3 direct = max(sunlight.rgb, 0.0);
    float3 sky = max(ambient.rgb, 0.0);
    float3 lit = clamp(sky + direct * diffuse, 0.0, 1.35);
    float3 colour = base.rgb * input.color.rgb;
    bool vehicle = lighting.x != 0.0;
    if (lighting.y == 2.0) colour *= lit;
    else if (lighting.y != 1.0) {
        if (surface.x == 2.0) colour = base.rgb * lit;
        else if (surface.x != 1.0)
            colour *= vehicle ? lit : clamp(sky * 2.0 + direct * diffuse * 0.28, 0.0, 1.4);
    }

    float edge = 1.0 - saturate(abs(dot(normal, view)));
    colour += edge * edge * edge * lighting.z * (sky * 0.2 + direct * 0.4);
    if (vehicle && lighting.w != 0.0) {
        colour = lerp(colour, float3(0.32, 0.54, 0.61) * sky, 0.55);
        alpha *= 0.38 + edge * edge * 0.5;
    }
    if (detail.x != 0.0) {
        float2 uv = (environment.x != 0.0 ? input.uv1 : input.uv) * detail.zw;
        bool reflected = detail.x == 2.0 || detail.x == 4.0;
        if (reflected) {
            float3 ray = reflect(-view, normal);
            if (reflection.y != 0.0) ray.x = -ray.x;
            uv = detail.x == 4.0 ? neoReflectionUv(ray) : (ray.xy * 0.5 + 0.5) * detail.zw;
        }
        float4 second = SAMPLE_DETAIL(uv);
        if (detail.x == 1.0)
            colour *= lerp(float3(1.0, 1.0, 1.0), second.rgb, detail.y);
        else if (detail.x == 3.0)
            colour = lerp(colour, second.rgb, second.a * detail.y);
        else {
            if (reflection.x != 0.0) second.rgb *= lit;
            if (reflection.z != 0.0) second.rgb *= input.color.rgb;
            colour = reflection.w != 0.0 ? second.rgb : colour + second.rgb * second.a * detail.y;
        }
    }
    float4 result = float4(lerp(fog.rgb, saturate(colour), input.visibility), alpha);
#ifdef VCS_DX9
    return result;
#else
    return consoleOutput(result);
#endif
}
