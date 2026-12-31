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

cbuffer MotionState : register(b0) {
    row_major float4x4 currentClip,previousClip,modelView,previousModelView;
    float4 motionParameters; // world scale, textured, material class, alpha reference
};
Texture2D<float4> diffuseMap : register(t0);
SamplerState diffuseSampler : register(s0);
struct MotionVertex {
    float3 current:POSITION0;
    float3 previous:POSITION1;
    float2 uv:TEXCOORD0;
    float alpha:COLOR0;
    float valid:TEXCOORD1;
};
struct MotionFragment {
    float4 position:SV_Position;
    float4 current:TEXCOORD0;
    float4 previous:TEXCOORD1;
    float3 eye:TEXCOORD2;
    float2 uv:TEXCOORD3;
    float3 parameters:TEXCOORD4;
};
MotionFragment VSMotion(MotionVertex vertex) {
    MotionFragment output;
    output.current=mul(float4(vertex.current,1),currentClip);
    output.previous=mul(float4(vertex.previous,1),previousClip);
    output.eye=mul(float4(vertex.current,1),modelView).xyz;
    output.uv=vertex.uv;
    output.parameters=float3(-mul(float4(vertex.previous,1),previousModelView).z,
        vertex.valid,vertex.alpha);
    output.position=output.current;
    output.position.z=ClipZ(output.position.z,output.position.w);
    return output;
}
struct MotionOutput {float4 velocity:SV_Target0;float4 metadata:SV_Target1;};
MotionOutput PSMotion(MotionFragment fragment) {
    if(fragment.parameters.z*(motionParameters.y>.5?diffuseMap.Sample(diffuseSampler,fragment.uv).a:1)<motionParameters.w)discard;
    float2 currentUv=fragment.current.xy/max(fragment.current.w,.00001)*float2(.5,-.5)+.5;
    float previousDepth=fragment.parameters.x*motionParameters.x;
    float2 velocity=(0.0).xx;
    // Do not construct enormous vectors for new objects or vertices behind
    // the previous camera. Invalid history retains current geometry depth.
    if(fragment.parameters.y>=.999&&fragment.previous.w>.00001&&previousDepth>0.0) {
        float2 previousUv=fragment.previous.xy/fragment.previous.w*float2(.5,-.5)+.5;
        velocity=previousUv-currentUv;
        if(any((asuint(velocity)&0x7F800000u)==0x7F800000u)) {
            velocity=(0.0).xx;
            previousDepth=-1.0;
        }
    } else previousDepth=-1.0;
    float3 normal=VcsSurfaceNormal(ddx(fragment.eye),ddy(fragment.eye),float3(0,0,0));
    if(dot(normal,-fragment.eye)<0)normal=-normal;
    MotionOutput output;
    output.velocity=float4(velocity,previousDepth,fragment.position.z);
    output.metadata=float4(normal,motionParameters.z);
    return output;
}
