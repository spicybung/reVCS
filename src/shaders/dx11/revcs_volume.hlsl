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

#include "revcs_volume_medium.hlsli"

cbuffer VolumeState : register(b0) {
    row_major float4x4 inverseProjection;
    row_major float4x4 eyeToWorld;
    float4 volumeParameters; // world-units per eye-unit, light count, low-resolution width and height
    float4 positionsAndRadii[8];
    float4 colorsAndCutoffs[8];
    float4 directions[8];
    float4 sceneUVScaleBias;
    row_major float4x4 shaftShadow[3];
    float4 shaftSplits;
    float4 shaftDirection;
    float4 shaftColor; // RGB radiance, inverse shadow atlas size
};

Texture2D<float> sceneDepth : register(t0);
Texture2D<float4> volumeTexture : register(t1);
Texture2D<float> shadowAtlas : register(t2);
SamplerState pointClamp : register(s0);

struct FullscreenFragment {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

FullscreenFragment VSFullscreen(uint index : SV_VertexID) {
    FullscreenFragment output;
    output.uv=float2((index<<1)&2,index&2);
    output.position=float4(output.uv*float2(2,-2)+float2(-1,1),0,1);
    return output;
}
float4 depthPosition(float2 uv) {
    float d=sceneDepth.SampleLevel(pointClamp,uv*sceneUVScaleBias.xy+sceneUVScaleBias.zw,0);
    return mul(float4(2*uv.x-1,1-2*uv.y,ProjectionZ(d),1),inverseProjection);
}
float shaftVisibility(float3 eye,uint cascade) {
    float4 projected=mul(float4(eye,1),shaftShadow[cascade]);
    float3 p=projected.xyz/max(projected.w,.000001)*ShadowScale+ShadowBias;
    if(projected.w<=0||any(p<=0)||any(p>=1))return 0;
    float2 tile=float2(cascade==1u?.5:0,cascade==2u?.5:0);
    float texel=shaftColor.w;
    float2 uv=tile+.5*clamp(p.xy,texel,1-texel);
    float blocker=shadowAtlas.SampleLevel(pointClamp,uv,0);
    return smoothstep(-.55*texel,.35*texel,blocker-p.z);
}
float3 celestialScattering(float3 ray,float stop,float2 pixel) {
    float directionLength=dot(shaftDirection.xyz,shaftDirection.xyz);
    if(directionLength<1.e-10||ray.z>=0)return 0;
    float cosine=clamp(dot(ray,shaftDirection.xyz)*rsqrt(directionLength),-1,1);
    float reach=min(min(stop,shaftSplits.z/max(-ray.z,.001))*volumeParameters.x,112.0);
    if(reach<.4||cosine<=.1)return 0;
    // Stratify by optical depth. Each tap carries equal energy, with more samples
    // close to the camera where thin occluders and their shadows are most visible.
    const float extinction=.019;
    float loss=1-exp(-reach*extinction);
    float jitter=frac(52.9829189*frac(dot(pixel,float2(.06711056,.00583715))));
    float scattered=0;
    [loop] for(uint s=0;s<24u;++s) {
        float travel=-log(1-loss*(s+.2+.6*jitter)/24.0)/extinction;
        float3 eye=ray*(travel/volumeParameters.x);
        float depth=-eye.z;
        uint cascade=depth>shaftSplits.y?2u:(depth>shaftSplits.x?1u:0u);
        float light=shaftVisibility(eye,cascade);
        float split=shaftSplits[cascade];
        if(cascade<2u&&depth>.88*split)
            light=lerp(light,shaftVisibility(eye,cascade+1u),smoothstep(.88*split,split,depth));
        scattered+=light;
    }
    // A broad forward lobe and a smaller core, bounded to avoid whitening the sky.
    float phase=.17/(1+9*(1-cosine))+.11/(1+78*(1-cosine));
    return shaftColor.rgb*(loss*scattered/24.0)*phase*smoothstep(.1,.66,cosine);
}
float4 PSVolume(FullscreenFragment input) : SV_Target {
    float4 h=depthPosition(input.uv);
    float3 end=h.xyz/max(h.w,1e-7);
    float stop=length(end);
    if(stop<=.0001)return 0;
    float3 ray=end/stop;
    float3 worldOrigin=eyeToWorld[3].xyz;
    float3 worldRay=mul(ray,(float3x3)eyeToWorld);
    float3 total=0;
    [branch] if(shaftColor.w>0)total=celestialScattering(ray,stop,input.position.xy);
    uint count=min((uint)max(volumeParameters.y,0),8u);
    [loop] for(uint light=0;light<count;++light) {
        float3 lamp=positionsAndRadii[light].xyz,axis=directions[light].xyz;
        float radius=positionsAndRadii[light].w,cut=colorsAndCutoffs[light].w,first,last;
        if(cut < -1.0) {
            float glow=volumeTrace(ray,stop,lamp,axis,-1.0-cut,radius,volumeParameters.x,worldOrigin,worldRay);
            total+=max(colorsAndCutoffs[light].rgb,0)*glow;
            continue;
        }
        if(!volumeInterval(ray,stop,lamp,radius,axis,cut,first,last))continue;
        float strength=saturate(directions[light].w);
        if(strength<=.0001)continue;
        bool interior=strength<.99;
        uint steps=interior?(strength<=.10?3u:4u):8u;
        float segment=(last-first)/float(steps);
        float opticalStep=.071*segment*volumeParameters.x*strength;
        float transmission=exp(-.015*first*volumeParameters.x),scattered=0;
        [loop] for(uint s=0;s<steps;++s) {
            float t=first+(s+.5)*segment;
            float3 delta=ray*t-lamp;
            float d=length(delta),rangeFalloff=saturate(1-d/radius);
            float attenuation=rangeFalloff*rangeFalloff;
            if(cut>=0)attenuation*=smoothstep(cut,cut+(1-cut)*.4,dot(delta/max(d,.00001),axis));
            float3 world=worldOrigin+t*worldRay;
            float density=interior?.35+.65*volumeNoise(world*.22):volumeDensity(world);
            float loss=1-exp(-opticalStep*density);
            float3 worldLight=mul(float4(lamp,1.0),eyeToWorld).xyz;
            float phase=volumePhase(dot(-ray,delta/max(d,.00001)));
            float lighting=interior?min(phase,1.2)*exp(-.027*d*volumeParameters.x*density):
                phase*volumeLightTransmission(world,worldLight,density);
            scattered+=transmission*loss*attenuation*lighting;
            transmission*=1-loss;
        }
        total+=max(colorsAndCutoffs[light].rgb,0)*scattered;
    }
    return float4(total,0);
}
float eyeDistance(float2 uv) {
    float4 p=depthPosition(uv);
    return abs(p.z/max(abs(p.w),1e-7));
}
float4 PSComposite(FullscreenFragment input) : SV_Target {
    float2 size=volumeParameters.zw,grid=input.uv*size-.5;
    float2 base=floor(grid),blend=frac(grid);
    float reference=eyeDistance(input.uv),sum=0;
    float3 color=0;
    [unroll] for(uint i=0;i<4;++i) {
        float2 offset=float2(i%2,i/2);
        float2 coord=(clamp(base+offset,0,size-1)+.5)/size;
        float neighbor=eyeDistance(coord);
        float2 weights=lerp(1-blend,blend,offset);
        float weight=weights.x*weights.y*(1-smoothstep(.018,.09,abs(neighbor-reference)/max(reference,.001)));
        color+=volumeTexture.SampleLevel(pointClamp,coord,0).rgb*weight;
        sum+=weight;
    }
    return float4(color/max(sum,.00001),0);
}
