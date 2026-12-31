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

cbuffer TessellationState : register(b7) {
    row_major float4x4 tessellationProjection;
    float4 tessellationViewport; // pixels, maximum factor, character or vehicle
    float4 tessellationParameters; // world scale, material class, relief texture, ground
    float4 tessellationUp;
};
struct TessellationFactors {
    float edges[3] : SV_TessFactor;
    float interior : SV_InsideTessFactor;
};
float tessellationEdge(Fragment first,Fragment second) {
    float maximum=clamp(tessellationViewport.z,1,tessellationViewport.w>0?3:6);
    float4 p=first.position,q=second.position;
    if(p.w<=.001&&q.w<=.001)return 1;
    if((p.x<-p.w&&q.x<-q.w)||(p.x>p.w&&q.x>q.w)||
       (p.y<-p.w&&q.y<-q.w)||(p.y>p.w&&q.y>q.w)||
       (p.z<0&&q.z<0)||(p.z>p.w&&q.z>q.w))return 1;
    // The two triangles can list this edge backwards. Both need to pick the same number of splits.
    float3 halfEdge=(second.eye-first.eye)*.5;
    float3 midpoint=(first.eye+second.eye)*.5;
    float t=clamp(-dot(midpoint,halfEdge)/max(dot(halfEdge,halfEdge),1e-12),-1,1);
    float distance=length(midpoint+t*halfEdge)*max(tessellationParameters.x,.00001);
    float fade=1-smoothstep(tessellationViewport.w>0?18:40,
        tessellationViewport.w>0?30:70,distance);
    if(tessellationViewport.w==0) {
        maximum=lerp(5.,3.,smoothstep(12.,36.,distance));
        fade=1.-smoothstep(30.,58.,distance);
    }
    if(min(p.w,q.w)<=.001)return lerp(1,maximum,fade);
    float2 a=clamp(p.xy/p.w,-2,2),b=clamp(q.xy/q.w,-2,2);
    float pixels=length((b-a)*max(tessellationViewport.xy,1)*.5);
    float target=tessellationViewport.w>0?16.:lerp(16.,36.,smoothstep(6.,38.,distance));
    float factor=clamp(pixels/target,1,maximum);
    return lerp(1,factor,fade);
}
TessellationFactors tessellationFactors(InputPatch<Fragment,3> patch) {
    TessellationFactors result;
    result.edges[0]=tessellationEdge(patch[1],patch[2]);
    result.edges[1]=tessellationEdge(patch[2],patch[0]);
    result.edges[2]=tessellationEdge(patch[0],patch[1]);
    if(tessellationViewport.w==0) {
        float mean=(result.edges[0]+result.edges[1]+result.edges[2])/3.;
        result.interior=clamp(mean,1.,5.);
        return result;
    }
    result.interior=max(result.edges[0],max(result.edges[1],result.edges[2]));
    return result;
}
[domain("tri")]
[partitioning("fractional_odd")]
[outputtopology("triangle_ccw")]
[outputcontrolpoints(3)]
[patchconstantfunc("tessellationFactors")]
Fragment HSUltra(InputPatch<Fragment,3> patch,uint index:SV_OutputControlPointID) {
    return patch[index];
}
[domain("tri")]
Fragment DSUltra(TessellationFactors factors,float3 weights:SV_DomainLocation,const OutputPatch<Fragment,3> patch) {
    Fragment output;
    output.eye=patch[0].eye*weights.x+patch[1].eye*weights.y+patch[2].eye*weights.z;
    // # Leave the shadow receiver on the same triangle that wrote the depth map.
    output.casterEye=output.eye;
    output.normal=patch[0].normal*weights.x+patch[1].normal*weights.y+patch[2].normal*weights.z;
    output.uv=patch[0].uv*weights.x+patch[1].uv*weights.y+patch[2].uv*weights.z;
    output.secondaryUv=patch[0].secondaryUv*weights.x+patch[1].secondaryUv*weights.y+patch[2].secondaryUv*weights.z;
    output.color=patch[0].color*weights.x+patch[1].color*weights.y+patch[2].color*weights.z;
    float3 p0=patch[0].eye,p1=patch[1].eye,p2=patch[2].eye;
    float3 face=unitOr(cross(p1-p0,p2-p0),float3(0,0,1));
    float3 n0=unitOr(patch[0].normal,face),n1=unitOr(patch[1].normal,face),n2=unitOr(patch[2].normal,face);
    float3 alignment=float3(dot(n0,face),dot(n1,face),dot(n2,face));
    float3 edgeLengths=float3(length(p2-p1),length(p0-p2),length(p1-p0));
    float worldPerEye=max(tessellationParameters.x,.00001);
    if(tessellationViewport.w>0&&all(abs(alignment)>.35)&&alignment.x*alignment.y>0&&alignment.y*alignment.z>0) {
        float agreement=min(dot(n0,n1),min(dot(n1,n2),dot(n2,n0)));
        bool vehicle=tessellationViewport.w>1.5;
        float stable=vehicle?smoothstep(.75,.95,agreement):smoothstep(-.25,.35,agreement);
        float3 correction=n0*dot(p0-output.eye,n0)*weights.x+
            n1*dot(p1-output.eye,n1)*weights.y+n2*dot(p2-output.eye,n2)*weights.z;
        float shortest=min(edgeLengths.x,min(edgeLengths.y,edgeLengths.z));
        float limit=vehicle?min(shortest*.04,.008/worldPerEye):min(shortest*.08,.012/worldPerEye);
        correction*=min(1,limit/max(length(correction),.00000001));
        output.eye+=correction*(27*weights.x*weights.y*weights.z)*stable;
    }
    if(tessellationParameters.y==6&&tessellationParameters.z>.5&&tessellationParameters.w>.5&&
        min(weights.x,min(weights.y,weights.z))>0&&length(output.eye)*worldPerEye<58) {
        float3 up=unitOr(tessellationUp.xyz,float3(0,0,1));
        float ground=smoothstep(.70,.90,abs(dot(face,up)));
        float area=length(cross(p1-p0,p2-p0));
        float3 edgeDistance=weights*area/max(edgeLengths,.000001)*worldPerEye;
        // Leave the edge in place. The other side can have a different height map.
        float border=smoothstep(0,.10,min(edgeDistance.x,min(edgeDistance.y,edgeDistance.z)));
        float distanceFade=1-smoothstep(30,58,length(output.eye)*worldPerEye);
        uint width,height;detailMap.GetDimensions(width,height);
        float2 dimensions=max(float2(width,height),1);
        float perimeter=length((patch[1].uv-patch[0].uv)*dimensions)
            +length((patch[2].uv-patch[1].uv)*dimensions)
            +length((patch[0].uv-patch[2].uv)*dimensions);
        float segments=max(3.,factors.edges[0]+factors.edges[1]+factors.edges[2]);
        float lod=clamp(log2(max(1.,perimeter/(4.*segments))),0.,4.);
        float2 stepSize=max(6.,1.5*exp2(lod))/dimensions;
        float center=detailMap.SampleLevel(detailSampler,output.uv,lod).a;
        float average=(detailMap.SampleLevel(detailSampler,output.uv+float2(stepSize.x,0),lod).a+
            detailMap.SampleLevel(detailSampler,output.uv-float2(stepSize.x,0),lod).a+
            detailMap.SampleLevel(detailSampler,output.uv+float2(0,stepSize.y),lod).a+
            detailMap.SampleLevel(detailSampler,output.uv-float2(0,stepSize.y),lod).a)*.25;
        float opaque=materialParameters.x>.5?smoothstep(.98,1,diffuseMap.SampleLevel(diffuseSampler,output.uv,0).a):1;
        output.eye+=up*(clamp(center-average,-.25,.25)*.08/worldPerEye*
            border*distanceFade*opaque*ground);
    }
    output.position=mul(float4(output.eye,1),tessellationProjection);
    output.position.z=ClipZ(output.position.z,output.position.w);
    return output;
}
