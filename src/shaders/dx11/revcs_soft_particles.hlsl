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

#include "revcs_material.hlsl"

Texture2D<float> particleSceneDepth : register(t10);
cbuffer SoftParticleState : register(b4) {
    float4 particleProjection; // projection A/B, world units per eye unit, fade distance
    float4 particleFade; // RGB fade, particle index, computed flow available
};
StructuredBuffer<float4> particleFlowOffsets : register(t11);

Fragment VSSoftParticles(Vertex input) {
    if(particleFade.z>.5)input.position+=particleFlowOffsets[uint(particleFade.y)].xyz;
    return VSMain(input);
}

float particleHeight(float4 texel) {
    return texel.a*(.55+.45*dot(texel.rgb,float3(.2126,.7152,.0722)));
}

float particleRelief(Fragment input,float4 texel) {
    float2 dx=ddx(input.uv),dy=ddy(input.uv);
    float2 stepX=dx*.85,stepY=dy*.85;
    float left=particleHeight(diffuseMap.SampleGrad(diffuseSampler,input.uv-stepX,dx,dy));
    float right=particleHeight(diffuseMap.SampleGrad(diffuseSampler,input.uv+stepX,dx,dy));
    float top=particleHeight(diffuseMap.SampleGrad(diffuseSampler,input.uv-stepY,dx,dy));
    float bottom=particleHeight(diffuseMap.SampleGrad(diffuseSampler,input.uv+stepY,dx,dy));
    float3 normal=normalize(float3((left-right)*1.8,(bottom-top)*1.8,1));
    float3 light=unitOr(lightDirection.xyz,float3(-.42,.58,.69));
    float diffuse=dot(normal,light)-light.z;
    float rim=1-normal.z;
    float relief=clamp(.44*diffuse+.13*rim,-.28,.32);
    // Preserve hot cores and avoid lighting the transparent outer texels.
    float weight=smoothstep(.04,.46,texel.a)*(particleFade.x>.5?.28:1);
    return 1+weight*relief;
}


float4 PSSoftParticles(Fragment fragment) : SV_Target {
    float4 color=fragment.color;
    if(materialParameters.x>.5) {
        float4 texel=diffuseMap.Sample(diffuseSampler,fragment.uv);
        color*=texel;
        if(particleProjection.w>.001)color.rgb*=particleRelief(fragment,texel);
    }
    float depth=particleSceneDepth.Load(int3(int2(fragment.position.xy),0));
    float eye=abs(particleProjection.y/(ProjectionZ(depth)+particleProjection.x));
    float fade=depth>=1.0?1.0:saturate((eye+fragment.eye.z)*particleProjection.z/max(particleProjection.w,.001));
    color.a*=fade;
    if(particleFade.x>.5)color.rgb*=fade;
    return color;
}
