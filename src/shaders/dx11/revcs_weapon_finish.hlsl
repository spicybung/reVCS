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

#include "revcs_projection.hlsli"

cbuffer FinishState : register(b0) {
    row_major float4x4 modelView : packoffset(c0);
    row_major float4x4 modelViewProjection : packoffset(c4);
    float4 rightWorld : packoffset(c8);
    float4 upWorld : packoffset(c9);
    float4 backWorld : packoffset(c10);
    float4 horizon : packoffset(c11);
    float4 zenith : packoffset(c12);
    float4 groundColor : packoffset(c13);
    float4 sun : packoffset(c14);
    float4 lightDirection : packoffset(c15);
    float4 settings : packoffset(c16);
};
Texture2D<float4> environment : register(t0);
SamplerState environmentSampler : register(s0);

struct FinishVaryings {
    float4 position : SV_Position;
    float3 positionEye : TEXCOORD0;
    float3 normalEye : TEXCOORD1;
    float mask : TEXCOORD2;
};
FinishVaryings VSWeaponFinish(float3 position : POSITION, float3 normal : NORMAL, float mask : TEXCOORD0) {
    FinishVaryings result;
    result.position = mul(float4(position,1.0),modelViewProjection);
    result.position.z = ClipZ(result.position.z,result.position.w);
    result.positionEye = mul(float4(position,1.0),modelView).xyz;
    float3 x = modelView[0].xyz, y = modelView[1].xyz, z = modelView[2].xyz;
    float3 nx = cross(y,z), ny = cross(z,x), nz = cross(x,y);
    result.normalEye = (nx*normal.x + ny*normal.y + nz*normal.z) * sign(dot(x,nx));
    result.mask = mask;
    return result;
}
float2 atlasUv(float3 ray) {
    float3 a = abs(ray);
    float2 uv;
    float face;
    if (a.x >= a.y && a.x >= a.z) {
        face = ray.x >= 0.0 ? 0.0 : 1.0;
        uv = float2(ray.x >= 0.0 ? -ray.z : ray.z,-ray.y) / max(a.x,.00001);
    } else if (a.y >= a.z) {
        face = ray.y >= 0.0 ? 2.0 : 3.0;
        uv = float2(ray.x,ray.y >= 0.0 ? ray.z : -ray.z) / max(a.y,.00001);
    } else {
        face = ray.z >= 0.0 ? 4.0 : 5.0;
        uv = float2(ray.z >= 0.0 ? ray.x : -ray.x,-ray.y) / max(a.z,.00001);
    }
    float inset = .5/max(settings.z,1.0);
    uv = clamp(uv*.5+.5,inset,1.0-inset);
    uv = (float2(fmod(face,3.0),floor(face/3.0))+uv)/float2(3.0,2.0);
    // The captured Direct3D render target has its origin at the upper left.
    return float2(uv.x,1.0-uv.y);
}
float4 PSWeaponFinish(FinishVaryings input) : SV_Target {
    if (input.mask <= .001) discard;
    float3 n = normalize(input.normalEye), v = normalize(-input.positionEye);
    float3 eyeRay = reflect(-v,n);
    float3 ray = normalize(rightWorld.xyz*eyeRay.x + upWorld.xyz*eyeRay.y + backWorld.xyz*eyeRay.z);
    float3 sky = lerp(groundColor.rgb,horizon.rgb,smoothstep(-.45,.08,ray.z));
    sky = lerp(sky,zenith.rgb,smoothstep(.08,.88,ray.z));
    float3 radiance = sky;
    if (settings.y > 1.5) {
        radiance = lerp(sky,environment.Sample(environmentSampler,atlasUv(ray)).rgb,.78);
    } else if (settings.y > .5) {
        float3 sampleColor = environment.Sample(environmentSampler,saturate(eyeRay.xy*.5+.5)).rgb;
        radiance = sky*.65+sampleColor*(.13+.52*sky);
    }
    float fresnel = .22+.65*pow(1.0-saturate(abs(dot(n,v))),4.0);
    float specular = pow(max(dot(ray,normalize(lightDirection.xyz)),0.0),lerp(12.0,96.0,input.mask));
    return float4(radiance*fresnel+sun.rgb*specular*.9,saturate(input.mask*settings.x));
}
