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

#if !defined(REVCS_ULTRA_COMPACT) || !REVCS_ULTRA_COMPACT
#ifdef REVCS_DX11_SHADOWS
// Golden-angle taps for the 12-sample filter. The blocker search uses the inner eight.
static const float2 ShadowDisk[12]={
    float2(0.204124145,0.000000000),
    float2(-0.260699267,0.238821884),
    float2(0.039904202,-0.454687792),
    float2(0.328594540,0.428593391),
    float2(-0.603011395,-0.106664226),
    float2(0.571225035,-0.363366609),
    float2(-0.191063596,0.710747050),
    float2(-0.364378996,-0.701589586),
    float2(0.790556672,0.288710031),
    float2(-0.822442487,0.339492301),
    float2(0.396471627,-0.847236832),
    float2(0.292982443,0.934074206)
};
#endif
float aeroShadowPcss(float3 p,float3 dx,float3 dy,float4 tile,float ndl,bool actor) {
    float texel=actor?shadowParameters.z:shadowParameters.x;
    float result=1;
    if(texel>0&&ndl>0&&all(p>0)&&all(p<1)) {
    float2 uv=tile.xy+p.xy*tile.zw;
    dx.xy*=tile.zw;dy.xy*=tile.zw;
    float determinant=dx.x*dy.y-dx.y*dy.x;
    float2 gradient=0;
    if(abs(determinant)>1.e-12)
        gradient=clamp(float2(dx.z*dy.y-dy.z*dx.y,dy.z*dx.x-dx.z*dy.x)/determinant,-8,8);
    float slope=sqrt(max(1-ndl*ndl,0))/max(ndl,.16);
    float bias=texel/tile.z*(.10+.06*min(slope,4));
    float2 lower=tile.xy+.5*texel,upper=tile.xy+tile.zw-.5*texel;
    float depthToRadius=actor?.0093:.011625;
    float searchRadius=clamp(p.z*depthToRadius*tile.z,2*texel,18*texel);
    float blockerSum=0,blockerCount=0;
    [loop] for(int tap=0;tap<8;++tap) {
#ifdef REVCS_DX11_SHADOWS
        float2 offset=ShadowDisk[tap]*(1.224744871*searchRadius);
#else
        float angle=tap*2.39996323;
        float2 offset=float2(cos(angle),sin(angle))*sqrt((tap+.5)/8.0)*searchRadius;
#endif
        float2 sampleUv=clamp(uv+offset,lower,upper);
#ifdef REVCS_DX11_SHADOWS
        // Load reads a discrete texel. Evaluate the receiver plane at its centre.
        if(actor)sampleUv=(floor((tap==0?uv:sampleUv)/texel)+.5)*texel;
#endif
        float depth=SL_SHADOW_FETCH(sampleUv,actor);
        float planarDepth=depth-dot(gradient,sampleUv-uv);
        float blocked=planarDepth<p.z-bias?1:0;
        blockerSum+=planarDepth*blocked;blockerCount+=blocked;
    }
    if(blockerCount>.5) {
    float separation=max(p.z-blockerSum/blockerCount,0);
    float radius=clamp(separation*depthToRadius*tile.z,.75*texel,18*texel);
    float visibility=0;
    [loop] for(int filterTap=0;filterTap<12;++filterTap) {
#ifdef REVCS_DX11_SHADOWS
        float2 offset=ShadowDisk[filterTap]*radius;
#else
        float angle=filterTap*2.39996323;
        float2 offset=float2(cos(angle),sin(angle))*sqrt((filterTap+.5)/12.0)*radius;
#endif
        float2 sampleUv=clamp(uv+offset,lower,upper);
#ifdef REVCS_DX11_SHADOWS
        // Load reads a discrete texel. Evaluate the receiver plane at its centre.
        if(actor)sampleUv=(floor((filterTap==0?uv:sampleUv)/texel)+.5)*texel;
#endif
        float depth=SL_SHADOW_FETCH(sampleUv,actor);
        visibility+=p.z+dot(gradient,sampleUv-uv)-bias<=depth?1:0;
    }
    float edge=min(min(p.x,1-p.x),min(p.y,1-p.y));
    float coverage=smoothstep(2*texel/tile.z,8*texel/tile.z,edge);
    result=lerp(1,visibility/12,coverage*saturate(shadowParameters.y));
    }
    }
    return result;
}

float aeroShadowProjection(row_major float4x4 lightProjection,float3 eye,float3 eyeDx,float3 eyeDy,
    float4 tile,float ndl,bool actor) {
    float4 clip=mul(float4(eye,1),lightProjection);
    float3 p=clip.xyz/clip.w;
    float4 clipDx=mul(float4(eyeDx,0),lightProjection),clipDy=mul(float4(eyeDy,0),lightProjection);
#ifdef REVCS_PROJECTION_HLSLI
    float3 remap=ShadowScale/clip.w;
    float3 coordinate=p*ShadowScale+ShadowBias;
#else
    float3 remap=float3(.5,-.5,.5)/clip.w;
    float3 coordinate=p*float3(.5,-.5,.5)+.5;
#endif
    float3 dx=(clipDx.xyz-p*clipDx.w)*remap,dy=(clipDy.xyz-p*clipDy.w)*remap;
    return aeroShadowPcss(coordinate,dx,dy,tile,ndl,actor);
}

float aeroGeometryVisibility(float3 eye,float3 eyeDx,float3 eyeDy,float3 normal,float3 light) {
    float ndl=saturate(dot(normal,light));
    float visibility=1;
#ifdef REVCS_DX11_SHADOWS
    if(ndl<=0||shadowParameters.y<=0)return 1;
    if(shadowSplits.w>2.5&&-eye.z<shadowSplits.z) {
#else
    if(shadowSplits.w>2.5) {
#endif
        float distance=-eye.z;
        row_major float4x4 primary=cascadeMatrix[0];
        row_major float4x4 next=cascadeMatrix[1];
        float4 tile=float4(0,0,.5,.5),nextTile=float4(.5,0,.5,.5);
        float split=shadowSplits.x;
        if(distance>shadowSplits.x) {
            primary=cascadeMatrix[1];next=cascadeMatrix[2];
            tile=nextTile;nextTile=float4(0,.5,.5,.5);split=shadowSplits.y;
        }
        if(distance>shadowSplits.y) {
            primary=cascadeMatrix[2];tile=float4(0,.5,.5,.5);split=shadowSplits.z*2;
        }
        visibility=aeroShadowProjection(primary,eye,eyeDx,eyeDy,tile,ndl,false);
        float blend=smoothstep(split*.88,split,distance);
        if(blend>0)
            visibility=lerp(visibility,aeroShadowProjection(next,eye,eyeDx,eyeDy,nextTile,ndl,false),blend);
        visibility=lerp(visibility,1,smoothstep(shadowSplits.z*.90,shadowSplits.z,distance));
    }
#ifndef REVCS_DX11_SHADOWS
    if(shadowParameters.w>.5)
        visibility=min(visibility,aeroShadowProjection(actorShadowMatrix,eye,eyeDx,eyeDy,float4(0,0,1,1),ndl,true));
#endif
    return visibility;
}

#else
float aeroCompactPcss(float3 p,float4 tile,float ndl,bool actor) {
    float texel=actor?shadowParameters.z:shadowParameters.x;
    if(texel<=0||ndl<=0||any(p<=0)||any(p>=1))return 1;
    float2 uv=tile.xy+p.xy*tile.zw;
    float2 lower=tile.xy+.5*texel,upper=tile.xy+tile.zw-.5*texel;
    float bias=texel/tile.z*(.15+.22*(1-ndl));
    float depthToRadius=actor?.0093:.011625;
    float searchRadius=clamp(p.z*depthToRadius*tile.z,2*texel,12*texel);
    float blockerSum=0,blockerCount=0;
    [loop] for(int tap=0;tap<4;++tap) {
        float2 offset=float2(tap<2?-1:1,(tap==0||tap==2)?-1:1)*(.7071*searchRadius);
        float depth=SL_SHADOW_FETCH(clamp(uv+offset,lower,upper),actor);
        float blocked=depth<p.z-bias?1:0;
        blockerSum+=depth*blocked;blockerCount+=blocked;
    }
    if(blockerCount<.5)return 1;
    float radius=clamp((p.z-blockerSum/blockerCount)*depthToRadius*tile.z,.75*texel,12*texel);
    float visibility=0;
    [loop] for(int filterTap=0;filterTap<4;++filterTap) {
        float2 offset=float2(filterTap<2?-1:1,(filterTap==0||filterTap==2)?-1:1)*(.7071*radius);
        float depth=SL_SHADOW_FETCH(clamp(uv+offset,lower,upper),actor);
        visibility+=p.z-bias<=depth?1:0;
    }
    return lerp(1,visibility*.25,saturate(shadowParameters.y));
}
float aeroCompactVisibility(float3 nearShadow,float3 middleShadow,float3 farShadow,float3 actorShadow,
    float distance,float ndl) {
    float visibility=1;
    if(shadowSplits.w>2.5) {
        float3 p=nearShadow;
        float4 tile=float4(0,0,.5,.5);
        if(distance>shadowSplits.x){p=middleShadow;tile=float4(.5,0,.5,.5);}
        if(distance>shadowSplits.y){p=farShadow;tile=float4(0,.5,.5,.5);}
        visibility=aeroCompactPcss(p,tile,ndl,false);
        visibility=lerp(visibility,1,smoothstep(shadowSplits.z*.9,shadowSplits.z,distance));
    }
    if(shadowParameters.w>.5)visibility=min(visibility,aeroCompactPcss(actorShadow,float4(0,0,1,1),ndl,true));
    return visibility;
}

#endif
