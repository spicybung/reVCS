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

cbuffer MaterialState : register(b0) {
    row_major float4x4 worldViewProjection;
    row_major float4x4 worldView;
    float4 ambient;
    float4 lightDirection;
    float4 lightColor;
    float4 fogColor;
    float4 fogParameters;       // start, end, enabled, alpha reference (-1 disables)
    float4 materialParameters;  // diffuse enabled, second-stage mode, coefficient, lighting
    float4 surfaceParameters;   // perceptual roughness, emission, use second UV, GL_REPLACE
    float4 dualScale;           // UV scale, native atlas face size, GL alpha comparison
    float4 envRight;           // xyz environment basis, w opaque world cutout
    float4 envUp;
    float4 envBack;
    float4 constantVertexColor; // negative alpha selects the packed vertex color
    float4 aeroSurface;   // profile (0 disabled; 1 Low; 2 Medium; 3 High; 5 Ultra High), kind, ground, wetness
    float4 aeroUpEye;     // camera-space world up, world material
    float4 detailSettings; // dedicated palm sun direction, zero disables, negative selects scene lights
    float4 parallax;       // relief depth, world scale, hull water height, hull sunlight
    row_major float4x4 ultraEyeToWorld;
    float4 ultraMaterial; // enabled, material class, character class, scene probe
    float4 ultraWeather; // accumulated wetness, water film, snow, elapsed seconds
    float4 ultraProbeOrigin;
    float4 ultraProbeMin;
    float4 ultraProbeMax;
    float4 ultraProbeIrradiance[4];
};

cbuffer AeroLights : register(b1) {
    uint localLightCount;
    float3 localLightPadding;
    float4 localPositionRange[8];
    float4 localColorCutoff[8];
    float4 localDirectionWet[8];
};

cbuffer AeroClusterState : register(b6) {
    float4 clusterGrid;
    float4 clusterViewport;
    float4 clusterDimensions;
};
struct ClusterLight {
    float4 position;
    float4 radiance;
    float4 direction;
};
StructuredBuffer<uint2> clusterCells : register(t12);
StructuredBuffer<uint> clusterIndices : register(t13);
StructuredBuffer<ClusterLight> clusterLights : register(t14);

cbuffer MoonState : register(b2) {
    row_major float4x4 eyeToMoon;
    float4 moonDirection; // eye-space direction to moon, active
    float4 moonRadiance;
    float4 moonAmbient;
    float4 moonFilter;    // inverse shadow size, contrast
    row_major float4x4 cascadeMatrix[3];
    float4 shadowSplits;
    float4 shadowParameters;
    row_major float4x4 actorShadowMatrix;
    float4 actorShadowLocalLight;
};
Texture2D<float> moonMap : register(t2);
Texture2D<float> actorShadowMap : register(t6);
float aeroShadowDepth(float2 uv,bool actor) {
    return actor?actorShadowMap.Load(int3(int2(uv/shadowParameters.z),0)):
        moonMap.Load(int3(int2(uv/shadowParameters.x),0));
}
#define SL_SHADOW_FETCH(uv,actor) aeroShadowDepth(uv,actor)
#define REVCS_DX11_SHADOWS 1
#include "revcs_shadow_filter.hlsli"
#undef REVCS_DX11_SHADOWS
#undef SL_SHADOW_FETCH
Texture2D<float4> diffuseMap : register(t0);
Texture2D<float4> secondaryMap : register(t1);
SamplerState diffuseSampler : register(s0);
SamplerState secondarySampler : register(s1);
Texture2D<float4> detailMap : register(t3);
SamplerState detailSampler : register(s3);
Texture2D<float4> ultraProbeMap : register(t4);
SamplerState ultraProbeSampler : register(s4);
#include "revcs_ultra_material.hlsli"
// Optional Ultra (High) mesh contact shadows. Node and triangle indices
// are measured in records; the buffers are packed as two/three float4s each.
cbuffer AeroRayShadowState : register(b7) {
    uint rayShadowNodeCount;
    float rayShadowMaxDistance;
    float2 rayShadowPad;
};
StructuredBuffer<uint4> rayShadowNodes : register(t17);
StructuredBuffer<float4> rayShadowTriangles : register(t18);
// Current-frame posed triangles use the receiver's same eye coordinates.
cbuffer AeroActorRayShadowState : register(b8) {
    uint actorRayShadowNodeCount;
    float actorRayShadowMaxDistance;
    float2 actorRayShadowPad;
};
StructuredBuffer<uint4> actorRayShadowNodes : register(t19);
StructuredBuffer<float4> actorRayShadowTriangles : register(t20);

bool aeroRayShadowBox(float3 origin,float3 direction,float3 boundsMin,float3 boundsMax,float limit) {
    float nearT=0,farT=limit;
    [unroll] for(int axis=0;axis<3;++axis) {
        const float d=direction[axis];
        if(abs(d)<1e-7) {
            if(origin[axis]<boundsMin[axis]||origin[axis]>boundsMax[axis])return false;
        } else {
            const float2 t=(float2(boundsMin[axis],boundsMax[axis])-origin[axis])/d;
            nearT=max(nearT,min(t.x,t.y));
            farT=min(farT,max(t.x,t.y));
            if(nearT>farT)return false;
        }
    }
    return true;
}

bool aeroRayShadowTriangleHit(float3 origin,float3 direction,float3 a,float3 e1,float3 e2,
    float minimum,float limit) {
    const float3 p=cross(direction,e2);
    const float determinant=dot(e1,p);
    if(abs(determinant)<1e-8)return false;
    // Fold the determinant sign into all numerators (both triangle faces).
    // Range checks in determinant units avoid a reciprocal altogether.
    const float signDet=determinant<0?-1.0:1.0;
    const float scale=abs(determinant);
    const float3 s=origin-a;
    const float u=dot(s,p)*signDet;
    if(u<0||u>scale)return false;
    const float3 q=cross(s,e1);
    const float v=dot(direction,q)*signDet;
    if(v<0||u+v>scale)return false;
    const float hit=dot(e2,q)*signDet;
    return hit>minimum*scale&&hit<limit*scale;
}
bool aeroRayShadowTriangle(float3 origin,float3 direction,uint record,float limit) {
    const uint base=record*3u;
    return aeroRayShadowTriangleHit(origin,direction,rayShadowTriangles[base].xyz,
        rayShadowTriangles[base+1u].xyz,rayShadowTriangles[base+2u].xyz,.015,limit);
}

static float3 materialGeometric=float3(0,0,1);
static float3 materialTangent=float3(0,0,0);
static float materialCoverage=1;
float3 ultraWorldPosition(float3 eye) {return mul(float4(eye,1),ultraEyeToWorld).xyz;}
float3 ultraWorldDirection(float3 direction) {
    return aeroMaterialUnit(mul(direction,(float3x3)ultraEyeToWorld),float3(0,0,1));
}
float aeroMeshContactVisibility(float raster,float3 eye,float3 normal,float3 light) {
    // Keep one initialized return value across the guard and dynamic traversal.
    float visibility=raster;
    const bool trace=!(rayShadowNodeCount==0u||rayShadowMaxDistance<=0||raster<=.05||
        dot(normal,light)<=.035);
    [branch] if(trace) {
        const float cameraRange=length(eye);
        if(!(cameraRange>=24.0)) {
            const float limit=min(rayShadowMaxDistance,6.0);
            const float3 direction=ultraWorldDirection(light);
            const float3 worldNormal=ultraWorldDirection(normal);
            const float3 origin=ultraWorldPosition(eye)+worldNormal*.035;
            bool hit=false;
            uint node=0u;
            // A bounded walk makes an unexpectedly dense mesh fall back to the
            // raster shadow rather than stalling the shading pass.
            [loop] for(uint visited=0u;visited<256u&&node<rayShadowNodeCount;++visited) {
                const uint4 lo=rayShadowNodes[node*2u],hi=rayShadowNodes[node*2u+1u];
                const uint escape=lo.w,leaf=hi.w;
                if(escape<=node||escape>rayShadowNodeCount)break;
                if(!aeroRayShadowBox(origin,direction,asfloat(lo.xyz),asfloat(hi.xyz),limit)) {
                    node=escape;continue;
                }
                if(leaf==0u) {
                    ++node;continue;
                }
                const uint first=leaf&0x00FFFFFFu,count=min(leaf>>24u,8u);
                [loop] for(uint i=0u;i<count;++i) {
                    if(aeroRayShadowTriangle(origin,direction,first+i,limit)) {
                        visibility=lerp(min(raster,.18),raster,smoothstep(18.0,24.0,cameraRange));
                        hit=true;
                        break;
                    }
                }
                if(hit)break;
                node=escape;
            }
        }
    }
    return visibility;
}

float aeroActorEyeUnitsPerMeter() {
    return rcp(max(length(ultraEyeToWorld[0].xyz),1e-5));
}
float aeroActorContactVisibility(float raster,float3 eye,float3 normal,float3 light,
    float lightDistance,float eyeUnitsPerMeter) {
    // Unbound streams have a zero count. Keep the fallback initialized and
    // enter the actor traversal only once all distance checks have passed.
    float visibility=raster;
    const bool trace=!(actorRayShadowNodeCount==0u||actorRayShadowMaxDistance<=0||raster<=.06||
        dot(normal,light)<=.035);
    [branch] if(trace) {
        // # Cast from the posed triangle. A 25 mm offset skipped fingers and weapon details.
        const float3 bias=normal*(.003*eyeUnitsPerMeter);
        const float3 origin=eye+bias;
        float3 direction=light;
        float limit=actorRayShadowMaxDistance;
        bool validDistance=true;
        if(lightDistance>0) {
            const float3 toLight=light*lightDistance-bias;
            const float distance=length(toLight);
            validDistance=!(distance<=.02*eyeUnitsPerMeter);
            if(validDistance) {
                direction=toLight/distance;
                limit=min(limit,distance-.01*eyeUnitsPerMeter);
            }
        }
        if(validDistance&&!(limit<=.003*eyeUnitsPerMeter)) {
            bool hit=false;
            [loop] for(uint visited=0u,node=0u;visited<128u&&node<actorRayShadowNodeCount;++visited) {
                const uint4 lo=actorRayShadowNodes[node*2u],hi=actorRayShadowNodes[node*2u+1u];
                const uint escape=lo.w,leaf=hi.w;
                if(escape<=node||escape>actorRayShadowNodeCount)break;
                if(!aeroRayShadowBox(origin,direction,asfloat(lo.xyz),asfloat(hi.xyz),limit)) {
                    node=escape;continue;
                }
                if(leaf==0u) {++node;continue;}
                const uint first=leaf&0x00FFFFFFu,count=min(leaf>>24u,8u);
                [loop] for(uint i=0u;i<count;++i) {
                    const uint base=(first+i)*3u;
                    if(aeroRayShadowTriangleHit(origin,direction,actorRayShadowTriangles[base].xyz,
                        actorRayShadowTriangles[base+1u].xyz,actorRayShadowTriangles[base+2u].xyz,
                        .003*eyeUnitsPerMeter,limit)) {
                        visibility=min(raster,.18);
                        hit=true;
                        break;
                    }
                }
                if(hit)break;
                node=escape;
            }
        }
    }
    return visibility;
}
// Keep one closest local emitter across both light lists without rescanning
// either list. Non-selected light contributions keep their raster visibility.
struct AeroActorLocalRay {
    float3 direction,color;
    float distance,visibility;
};
void aeroKeepClosestActorLight(bool active,float3 normal,float3 direction,float distance,
    float visibility,float3 contribution,inout AeroActorLocalRay closest,inout float3 lit) {
    if(active&&visibility>.06&&dot(normal,direction)>.035&&any(contribution>0)&&
        (closest.distance<=0||distance<closest.distance)) {
        lit+=closest.color*closest.visibility;
        closest.direction=direction;closest.color=contribution;
        closest.distance=distance;closest.visibility=visibility;
    } else lit+=contribution*visibility;
}

// Reflect three intersecting wave fronts onto the side of the hull. The
// Jacobian of their slopes concentrates light where reflected rays meet.
float3 aeroHullCaustics(float3 position,float3 normal,float3 light,float3 albedo,float3 water) {
 float rise=position.z-water.x;
 float band=smoothstep(-.24,.04,rise)*(1.0-smoothstep(.24,1.55,rise));
 float side=1.0-smoothstep(.04,.56,normal.z);
 float facing=max(dot(normal,float3(light.xy,-light.z)),0.0);
 float2 p=position.xy+rise*(light.xy/max(.35,light.z)+normal.xy*.5);
 float2 q=p*1.65+rise*float2(.8,-1.45);
 float footprint=max(length(ddx(q)),length(ddy(q)));
 float resolved=1.0-smoothstep(.12,.65,footprint);
 float2 a=float2(1.61,.87),b=float2(-1.28,1.93),c=float2(3.47,-2.19);
 float3 waves=sin(float3(dot(q,a),dot(q,b),dot(q,c))+water.y*float3(2.65,-3.12,4.31));
 float3 slope=waves*float3(-.009,-.007,-.0025)*(9.0+4.0*clamp(rise,0.0,1.0));
 float xx=1.0+dot(slope,float3(a.x*a.x,b.x*b.x,c.x*c.x));
 float yy=1.0+dot(slope,float3(a.y*a.y,b.y*b.y,c.y*c.y));
 float xy=dot(slope,float3(a.x*a.y,b.x*b.y,c.x*c.y));
 float focus=max(1.0/max(abs(xx*yy-xy*xy),.16+.55*footprint)-1.0,0.0);
 float intensity=water.z*band*side*(.38+.62*facing)*resolved*focus;
 return float3(.29,.77,1.0)*(.025+.145*albedo)*intensity;
}
float ultraProbeWeight(float3 position) {
    if(ultraMaterial.w<.5)return 0;
    float3 extent=max(ultraProbeMax.xyz-ultraProbeMin.xyz,.01);
    float3 edge=min(position-ultraProbeMin.xyz,ultraProbeMax.xyz-position)/extent;
    return smoothstep(-.02,.08,min(edge.x,min(edge.y,edge.z)))*
        (1-smoothstep(70,104,length(position-ultraProbeOrigin.xyz)));
}
cbuffer UltraDiffuseVolume : register(b3) {
 float4 uUltraGiOrigin,uUltraGiParameters;
};
Texture2D<float4> ultraGiMap : register(t7);
float4 aeroUltraGiTexel(float probe,float column) {
 return ultraGiMap.Load(int3(int(column),int(probe),0));
}
#include "revcs_ultra_probe.hlsli"

cbuffer UltraCloudShadow : register(b5) {
    float4 ultraCloudOrigin,ultraCloudProjection;
};
Texture2D<float4> ultraCloudMap : register(t8);
SamplerState ultraCloudSampler : register(s8);
float ultraCloudVisibility(float3 eye) {
    if(ultraCloudOrigin.w<.5)return 1;
    float3 position=ultraWorldPosition(eye);
    if(position.z>=ultraCloudProjection.z)return 1;
    float2 coordinate=(position.xy-position.z*ultraCloudProjection.xy-ultraCloudOrigin.xy)*ultraCloudOrigin.z;
    float2 edge=min(coordinate,1-coordinate);
    float fade=smoothstep(.015625,.0625,min(edge.x,edge.y));
    if(fade<=0)return 1;
    float4 cloud=ultraCloudMap.SampleLevel(ultraCloudSampler,coordinate,0);
    return lerp(1,cloud.r,fade*cloud.a);
}
float3 ultraProbeDiffuse(float3 eye,float3 normal) {
    float3 position=ultraWorldPosition(eye),n=ultraWorldDirection(normal);
    float4 volume=aeroUltraDiffuseVolume(position,n);
    float3 fallback=max(ultraProbeIrradiance[0].rgb+ultraProbeIrradiance[1].rgb*n.x+
        ultraProbeIrradiance[2].rgb*n.y+ultraProbeIrradiance[3].rgb*n.z,0)*ultraProbeWeight(position);
    return lerp(fallback,volume.rgb,volume.a);
}
float4 ultraProbeReflection(float3 eye,float3 reflected,float roughness) {
    float3 position=ultraWorldPosition(eye);
    float weight=ultraProbeWeight(position);
    if(weight<=0)return 0;
    float3 direction=aeroUltraProbeDirection(position,ultraWorldDirection(reflected),
        ultraProbeOrigin.xyz,ultraProbeMin.xyz,ultraProbeMax.xyz);
    float3 tangent=aeroMaterialTangent(direction,float3(0,0,0)),bitangent=cross(direction,tangent);
    float radius=roughness*roughness*.38;
    float3 color=ultraProbeMap.SampleLevel(ultraProbeSampler,ultraProbeUv(direction),0).rgb*.4;
    color+=ultraProbeMap.SampleLevel(ultraProbeSampler,ultraProbeUv(aeroMaterialUnit(direction+tangent*radius,direction)),0).rgb*.15;
    color+=ultraProbeMap.SampleLevel(ultraProbeSampler,ultraProbeUv(aeroMaterialUnit(direction-tangent*radius,direction)),0).rgb*.15;
    color+=ultraProbeMap.SampleLevel(ultraProbeSampler,ultraProbeUv(aeroMaterialUnit(direction+bitangent*radius,direction)),0).rgb*.15;
    color+=ultraProbeMap.SampleLevel(ultraProbeSampler,ultraProbeUv(aeroMaterialUnit(direction-bitangent*radius,direction)),0).rgb*.15;
    return float4(color,weight);
}
float2 ultraHash(float2 coordinate) {
    float3 p=frac(float3(coordinate.x,coordinate.y,coordinate.x)*float3(.1031,.1030,.0973));
    p+=dot(p,p.yzx+33.33);return frac((p.xx+p.yz)*p.zy);
}
float3 ultraStochastic(float2 uv,float2 dx,float2 dy) {
    float2 skew=float2(uv.x-uv.y*.577350269,uv.y*1.154700538);
    float2 cell=floor(skew),fraction=frac(skew);
    bool lower=fraction.x+fraction.y<1;
    float2 first=cell+(lower?float2(0,0):float2(1,1));
    float3 w=lower?float3(1-fraction.x-fraction.y,fraction.x,fraction.y):
        float3(fraction.x+fraction.y-1,1-fraction.y,1-fraction.x);
    w=w*w*(3-2*w);w/=max(w.x+w.y+w.z,1.e-5);
    return diffuseMap.SampleGrad(diffuseSampler,uv+ultraHash(first),dx,dy).rgb*w.x+
        diffuseMap.SampleGrad(diffuseSampler,uv+ultraHash(cell+float2(1,0)),dx,dy).rgb*w.y+
        diffuseMap.SampleGrad(diffuseSampler,uv+ultraHash(cell+float2(0,1)),dx,dy).rgb*w.z;
}
float3 ultraTerrainDetail(float3 albedo,float3 eye,float3 normal,float3 dpdx,float3 dpdy) {
    if(ultraMaterial.y!=6&&ultraMaterial.y!=7)return albedo;
    float3 position=ultraWorldPosition(eye),n=ultraWorldDirection(normal);
    float fade=1-smoothstep(30,85,length(mul(eye,(float3x3)ultraEyeToWorld)));
    if(fade<=0)return albedo;
    float scale=ultraMaterial.y==6?.62:.34;
    float3 weights=pow(abs(n),6);weights/=max(weights.x+weights.y+weights.z,1.e-5);
    float3 detail=0;
    if(weights.x>.015)detail+=ultraStochastic(position.yz*scale,dpdx.yz*scale,dpdy.yz*scale)*weights.x;
    if(weights.y>.015)detail+=ultraStochastic(position.xz*scale,dpdx.xz*scale,dpdy.xz*scale)*weights.y;
    if(weights.z>.015)detail+=ultraStochastic(position.xy*scale,dpdx.xy*scale,dpdy.xy*scale)*weights.z;
    float luminance=max(dot(detail,float3(.2126,.7152,.0722)),.06);
    float3 modulation=clamp(detail/luminance,.65,1.35)*clamp(.8+luminance*.65,.8,1.18);
    return albedo*lerp(float3(1,1,1),modulation,.32*fade);
}

struct Vertex {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
    float2 secondaryUv : TEXCOORD1;
};
struct Fragment {
    float4 position : SV_Position;
    float3 eye : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float2 secondaryUv : TEXCOORD3;
    float3 casterEye : TEXCOORD4;
    float4 color : COLOR0;
};
Fragment VSMain(Vertex v) {
    Fragment f;
    f.position = mul(float4(v.position,1),worldViewProjection);
    f.position.z = ClipZ(f.position.z,f.position.w);
    f.eye = mul(float4(v.position,1),worldView).xyz;
    f.casterEye=f.eye;
    float3 x=worldView[0].xyz,y=worldView[1].xyz,z=worldView[2].xyz;
    float3x3 cofactors=float3x3(cross(y,z),cross(z,x),cross(x,y));
    float determinant=dot(x,cofactors[0]);
    f.normal=abs(determinant)>1e-10 ? mul(v.normal,cofactors)/determinant : mul(v.normal,(float3x3)worldView);
    f.uv=v.uv;
    f.secondaryUv=v.secondaryUv;
    f.color=constantVertexColor.a<0 ? v.color.bgra : constantVertexColor;
    return f;
}

float3 unitOr(float3 p,float3 fallback) {
    float square=dot(p,p);
    return square>1e-12 ? p*rsqrt(square) : fallback;
}
float2 atlasUv(float3 incident) {
    float3 d=envRight.xyz*incident.x + envUp.xyz*incident.y + envBack.xyz*incident.z;
    float3 a=abs(d);
    uint face;
    float2 uv;
    if(a.x>=a.y && a.x>=a.z) {
        face=d.x>=0 ? 0 : 1; uv=float2(d.x>=0 ? -d.z : d.z,-d.y)/max(a.x,.00001);
    } else if(a.y>=a.z) {
        face=d.y>=0 ? 2 : 3; uv=float2(d.x,d.y>=0 ? d.z : -d.z)/max(a.y,.00001);
    } else {
        face=d.z>=0 ? 4 : 5; uv=float2(d.z>=0 ? d.x : -d.x,-d.y)/max(a.z,.00001);
    }
    float inset=.5/max(dualScale.z,1);
    float2 atlas=(float2(face%3,face/3)+clamp(uv*.5+.5,inset,1-inset))/float2(3,2);
    return float2(atlas.x,1-atlas.y);
}
bool alphaVisible(float a) {
    if(fogParameters.w<0)return true;
    int value=(int)floor(saturate(a)*255+.5);
    int reference=(int)floor(saturate(fogParameters.w)*255+.5);
    int comparison=(int)dualScale.w;
    if(comparison==512)return false;
    if(comparison==513)return value<reference;
    if(comparison==514)return value==reference;
    if(comparison==515)return value<=reference;
    if(comparison==517)return value!=reference;
    if(comparison==518)return value>=reference;
    if(comparison==519)return true;
    return value>reference;
}
float surfaceAlpha(float combined,float textureAlpha) {
    // # Leaf and post masks decide coverage. Surviving pixels write solid colour and depth.
    bool masked=envRight.w>.5;
    float alpha=masked?textureAlpha:combined;
    if((masked&&alpha<=0)||!alphaVisible(alpha))discard;
    return masked?1.0:combined;
}
float4 PSInspection(Fragment f) : SV_Target {
    float4 texel=1;
    if(materialParameters.x>.5)texel=diffuseMap.Sample(diffuseSampler,f.uv);
    float4 base=surfaceParameters.w>.5 && materialParameters.x>.5 ? texel : texel*f.color;
    base.a=surfaceAlpha(base.a,texel.a);
    if(fogParameters.z>.5) {
        float distanceFog=saturate((length(f.eye)-fogParameters.x)/max(fogParameters.y-fogParameters.x,1.0));
        base.rgb=lerp(base.rgb,fogColor.rgb,distanceFog);
    }
    return base;
}
void PSMoonCaster(Fragment f) {
    float textureAlpha=1;
    if(materialParameters.x>.5)textureAlpha=diffuseMap.Sample(diffuseSampler,f.uv).a;
    surfaceAlpha(f.color.a*textureAlpha,textureAlpha);
}

float moonLegacyVisibility(float3 eye,float3 eyeDx,float3 eyeDy,float3 n,float3 l) {
    if(moonFilter.y<=0 || dot(n,l)<=0)return 1;
    float4 clipPosition=mul(float4(eye,1),eyeToMoon);
    float3 p=clipPosition.xyz/clipPosition.w;
    float2 uv=p.xy*float2(.5,-.5)+.5;
    float receiverDepth=ClipZ(p.z,1.0);
    if(any(uv<=0)||any(uv>=1)||receiverDepth<=0||receiverDepth>=1)return 1;
    float4 clipDx=mul(float4(eyeDx,0),eyeToMoon),clipDy=mul(float4(eyeDy,0),eyeToMoon);
    float3 uvScale=ShadowScale/clipPosition.w;
    float3 dx=(clipDx.xyz-p*clipDx.w)*uvScale,dy=(clipDy.xyz-p*clipDy.w)*uvScale;
    float det=dx.x*dy.y-dx.y*dy.x;
    float2 gradient=abs(det)>1.e-12?clamp(float2(dx.z*dy.y-dy.z*dx.y,dy.z*dx.x-dx.z*dy.x)/det,-3,3):0;
    float ndl=saturate(dot(n,l));
    float slope=sqrt(max(1-ndl*ndl,0))/max(ndl,.12);
    float texel=moonFilter.x;
    float bias=texel*(.18+.09*min(slope,4));
    int size=(int)round(1/texel);
    float2 pixel=uv*size-.5;
    int2 first=int2(floor(pixel));
    float visibility=0,total=0;
    [unroll] for(int y=-1;y<=2;++y) {
        [unroll] for(int x=-1;x<=2;++x){
            int2 tap=first+int2(x,y);
            float sampleDepth=moonMap.Load(int3(clamp(tap,int2(0,0),int2(size-1,size-1)),0));
            float2 weight=max(2-abs(float2(x,y)-frac(pixel)),0);
            float receiver=receiverDepth+dot(gradient,(float2(tap)+.5)*texel-uv)-bias;
            visibility+=weight.x*weight.y*(receiver<=sampleDepth?1:0);
            total+=weight.x*weight.y;
        }
    }
    float border=smoothstep(2*texel,max(8*texel,.035),min(min(uv.x,1-uv.x),min(uv.y,1-uv.y)));
    return lerp(1,visibility/max(total,.001),border*saturate(moonFilter.y));
}

float actorLampVisibility(float3 lamp,float visibility) {
    if(actorShadowLocalLight.w<.5)return 1;
    float3 difference=lamp-actorShadowLocalLight.xyz;
    return dot(difference,difference)<=max(.000001,dot(lamp,lamp)*.0000000001)?visibility:1;
}

float actorLocalVisibility(float3 eye,float3 eyeDx,float3 eyeDy,float3 normal) {
    float3 light=unitOr(actorShadowLocalLight.xyz-eye,normal);
    float ndl=saturate(dot(normal,light));
    if(ndl<=.001||shadowParameters.z<=0)return 1;
    float4 clip=mul(float4(eye,1),actorShadowMatrix);
    if(clip.w<=.00001)return 1;
    float3 projected=clip.xyz/clip.w;
    float3 p=projected*ShadowScale+ShadowBias;
    if(any(p<=0)||any(p>=1))return 1;
    float4 clipDx=mul(float4(eyeDx,0),actorShadowMatrix);
    float4 clipDy=mul(float4(eyeDy,0),actorShadowMatrix);
    float3 remap=ShadowScale/clip.w;
    float3 dx=(clipDx.xyz-projected*clipDx.w)*remap;
    float3 dy=(clipDy.xyz-projected*clipDy.w)*remap;
    float determinant=dx.x*dy.y-dx.y*dy.x;
    float2 gradient=0;
    if(abs(determinant)>1.e-12)
        gradient=clamp(float2(dx.z*dy.y-dy.z*dx.y,dy.z*dx.x-dx.z*dy.x)/determinant,-8,8);
    float texel=shadowParameters.z;
    float slope=sqrt(max(1-ndl*ndl,0))/max(ndl,.16);
    float bias=texel*(.10+.06*min(slope,4));
    float2 pixel=p.xy/texel-.5;
    float2 fraction=frac(pixel);
    int2 origin=int2(floor(pixel));
    int extent=(int)round(1/texel);
    float visibility=0;
    [unroll] for(int y=0;y<2;++y) {
        [unroll] for(int x=0;x<2;++x) {
            int2 samplePixel=clamp(origin+int2(x,y),int2(0,0),int2(extent-1,extent-1));
            float2 uv=(float2(samplePixel)+.5)*texel;
            float2 weight=lerp(1-fraction,fraction,float2(x,y));
            float receiver=p.z+dot(gradient,uv-p.xy)-bias;
            float depth=actorShadowMap.Load(int3(samplePixel,0));
            visibility+=weight.x*weight.y*(receiver<=depth?1:0);
        }
    }
    return visibility;
}

float moonVisibility(float3 eye,float3 eyeDx,float3 eyeDy,float3 n,float3 l) {
    float result=1;
    if(shadowSplits.w>2.5||shadowParameters.w>.5)
        result=aeroGeometryVisibility(eye,eyeDx,eyeDy,n,l);
    else result=moonLegacyVisibility(eye,eyeDx,eyeDy,n,l);
    return result;
}

float3 lightLegacyResponse(float3 base,float3 n,float3 eye,float3 l,float roughness,float specularGain) {
    float3 v=unitOr(-eye,float3(0,0,1));
    float nl=saturate(dot(n,l)),nv=max(dot(n,v),.0001);
    float3 h=unitOr(l+v,n);
    float nh=saturate(dot(n,h)),vh=saturate(dot(v,h));
    float r2=clamp(roughness*roughness,.04,1),a2=r2*r2;
    float d=nh*nh*(a2-1)+1;
    float distribution=a2/(3.14159265*d*d);
    float visibility=.5/max(nl*sqrt(nv*nv*(1-a2)+a2)+nv*sqrt(nl*nl*(1-a2)+a2),.001);
    float fresnel=.04+.96*pow(1-vh,5);
    return nl*((1-fresnel)*base+distribution*visibility*fresnel*specularGain);
}

float3 lightResponse(float3 base,float3 n,float3 eye,float3 l,float roughness,float specularGain) {
    float3 result=float3(0,0,0);
    if(ultraMaterial.x>.5) {
        float3 view=unitOr(-eye,float3(0,0,1));
        float character=aeroSurface.y==2?(ultraMaterial.z==0?-1:ultraMaterial.z):0;
        result=aeroUltraMaterialResponse(base,n,materialGeometric,materialTangent,view,l,
            roughness,materialCoverage*specularGain,ultraMaterial.y,character,ultraWeather.x);
    } else if(aeroSurface.x>.5) {
        const float diffuse=saturate(dot(n,l));
        result=base*diffuse;
        if(aeroSurface.x>1.5) {
            const float3 view=unitOr(-eye,float3(0,0,1));
            const bool phong=aeroSurface.x<2.5;
            const float gloss=saturate(1-roughness);
            const float angle=phong?saturate(dot(reflect(-l,n),view)):
                saturate(dot(n,unitOr(l+view,n)));
            const float power=phong?lerp(8,50,gloss):lerp(12,110,gloss);
            const float highlight=pow(abs(angle),power)*gloss*diffuse*specularGain;
            result+=highlight;
        }
    } else result=lightLegacyResponse(base,n,eye,l,roughness,specularGain);
    return result;
}

struct SurfaceFrame {
    float3 tangent;
    float3 bitangent;
    bool valid;
};
SurfaceFrame surfaceFrame(float3 normal,float3 dpdx,float3 dpdy,float2 dx,float2 dy) {
    SurfaceFrame basis=(SurfaceFrame)0;
    float determinant=dx.x*dy.y-dx.y*dy.x;
    if(abs(determinant)<1.e-12)return basis;
    float3 tangent=(dpdx*dy.y-dpdy*dx.y)/determinant;
    tangent-=normal*dot(normal,tangent);
    if(dot(tangent,tangent)<1.e-12)return basis;
    tangent=normalize(tangent);
    float3 bitangent=cross(normal,tangent);
    float3 increasingV=(dpdy*dx.x-dpdx*dy.x)/determinant;
    if(dot(bitangent,increasingV)<0)bitangent=-bitangent;
    basis.tangent=tangent;basis.bitangent=bitangent;basis.valid=true;
    return basis;
}

float2 parallaxUv(Fragment f,float3 n,SurfaceFrame basis,float2 dx,float2 dy) {
    float eyeDistance=length(f.eye);
    float distance=eyeDistance*parallax.y;
    if(eyeDistance<=1.e-5 || distance>=50)return f.uv;
    float3 view=-f.eye/eyeDistance;
    float facing=dot(n,view);
    if(facing<=.12 || facing>=.995)return f.uv;
    float depth=parallax.x*(1-smoothstep(18,50,distance))*smoothstep(.12,.32,facing);
    float2 offset=float2(dot(view,basis.tangent),dot(view,basis.bitangent))*depth/max(facing,.32);
    float squared=dot(offset,offset);
    if(squared<.20*max(dot(dx,dx),dot(dy,dy)))return f.uv;
    int count=(int)round(lerp(8,3,saturate(facing)));
    float layer=1.0/count;
    float h=1-detailMap.SampleGrad(detailSampler,f.uv,dx,dy).a;
    if(h<=.002)return f.uv;
    float previous=h;
    [loop] for(int i=1;i<=count;++i) {
        float t=i*layer;
        float separation=1-detailMap.SampleGrad(detailSampler,f.uv-offset*t,dx,dy).a-t;
        if(separation<=0) {
            float fraction=previous/max(previous-separation,1.e-5);
            return f.uv-offset*(t-layer+layer*saturate(fraction));
        }
        previous=separation;
    }
    return f.uv-offset;
}

float3 surfaceDetail(float2 uv,float2 dx,float2 dy,float3 normal,SurfaceFrame basis) {
    uint width,height;
    detailMap.GetDimensions(width,height);
    float2 texel=1.0/max(float2(width,height),1.0);
    float4 detail=detailMap.SampleGrad(detailSampler,uv,dx,dy);
    float3 mapped=detail.rgb*2-1;
    float hLeft=detailMap.SampleGrad(detailSampler,uv-float2(texel.x,0),dx,dy).a;
    float hRight=detailMap.SampleGrad(detailSampler,uv+float2(texel.x,0),dx,dy).a;
    float hUp=detailMap.SampleGrad(detailSampler,uv-float2(0,texel.y),dx,dy).a;
    float hDown=detailMap.SampleGrad(detailSampler,uv+float2(0,texel.y),dx,dy).a;
    float leftAlpha=diffuseMap.SampleGrad(diffuseSampler,uv-float2(texel.x,0),dx,dy).a;
    float rightAlpha=diffuseMap.SampleGrad(diffuseSampler,uv+float2(texel.x,0),dx,dy).a;
    float upAlpha=diffuseMap.SampleGrad(diffuseSampler,uv-float2(0,texel.y),dx,dy).a;
    float downAlpha=diffuseMap.SampleGrad(diffuseSampler,uv+float2(0,texel.y),dx,dy).a;
    float2 slope=float2((hLeft-detail.a)*leftAlpha-(hRight-detail.a)*rightAlpha,
                         (hUp-detail.a)*upAlpha-(hDown-detail.a)*downAlpha);
    mapped.xy+=clamp(.65*slope,-.30,.30);
    return unitOr(basis.tangent*mapped.x+basis.bitangent*mapped.y+normal*max(mapped.z,.05),normal);
}

float2 hairParallax(Fragment f,float3 n,SurfaceFrame basis,float2 dx,float2 dy) {
    float3 view=unitOr(-f.eye,float3(0,0,1));
    float facing=saturate(dot(n,view));
    float distance=length(mul(f.eye,(float3x3)ultraEyeToWorld));
    float depth=.0032*(1-smoothstep(2,9,distance))*smoothstep(.18,.42,facing);
    float2 ray=float2(dot(view,basis.tangent),dot(view,basis.bitangent))*depth/max(.42,facing);
    if(dot(ray,ray)<max(1.e-10,.18*max(dot(dx,dx),dot(dy,dy))))return f.uv;
    float previous=1;
    [loop] for(int i=0;i<=6;++i) {
        float layer=i/6.0;
        float2 uv=f.uv-ray*layer;
        float4 strand=diffuseMap.SampleGrad(diffuseSampler,uv,dx,dy);
        if(strand.a<.995)return f.uv;
        float height=detailSettings.w!=0?detailMap.SampleGrad(detailSampler,uv,dx,dy).a:
            smoothstep(.015,.46,dot(strand.rgb,float3(.2126,.7152,.0722)));
        float gap=1-height-layer;
        if(gap<=0) {
            float hit=max(0,layer-(1-saturate(previous/max(previous-gap,1.e-5)))/6.0);
            return f.uv-ray*hit;
        }
        previous=gap;
    }
    return f.uv;
}

float3 windowEnvironment(float3 eye,float3 view,float3 normal,float roughness,out float weight) {
    float3 position=ultraWorldPosition(eye);
    float3 direction=ultraWorldDirection(reflect(-view,normal));
    float3 sky=lerp(max(ambient.rgb,0)*.72,max(fogColor.rgb,0),smoothstep(-.42,.23,direction.z));
    weight=0;
    if(ultraMaterial.w<.5)return sky;
    // # Facades usually sit on the probe boundary. Fade the box correction
    // # there, keeping the city reflection on panes above the probe volume.
    float3 projected=aeroUltraProbeDirection(position,direction,
        ultraProbeOrigin.xyz,ultraProbeMin.xyz,ultraProbeMax.xyz);
    float3 ray=unitOr(lerp(direction,projected,ultraProbeWeight(position)),direction);
    float3 tangent=aeroMaterialTangent(ray,float3(0,0,0));
    float3 across=cross(ray,tangent);
    float radius=.16*roughness*roughness;
    float3 color=ultraProbeMap.SampleLevel(ultraProbeSampler,ultraProbeUv(ray),0).rgb*.4;
    color+=ultraProbeMap.SampleLevel(ultraProbeSampler,ultraProbeUv(ray+radius*tangent),0).rgb*.15;
    color+=ultraProbeMap.SampleLevel(ultraProbeSampler,ultraProbeUv(ray-radius*tangent),0).rgb*.15;
    color+=ultraProbeMap.SampleLevel(ultraProbeSampler,ultraProbeUv(ray+radius*across),0).rgb*.15;
    color+=ultraProbeMap.SampleLevel(ultraProbeSampler,ultraProbeUv(ray-radius*across),0).rgb*.15;
    weight=1-smoothstep(90,205,length(position-ultraProbeOrigin.xyz));
    return lerp(sky,color,weight);
}

float4 PSMain(Fragment f) : SV_Target {
    float3 eyeDx=ddx(f.eye),eyeDy=ddy(f.eye);
    float3 casterDx=ddx(f.casterEye),casterDy=ddy(f.casterEye);
    float3 estimated=VcsSurfaceNormal(eyeDy,eyeDx,float3(0,0,1));
    const bool buildingGlass=ultraMaterial.x>.5&&ultraMaterial.y==11&&materialParameters.x>.5;
    float3 n=detailSettings.w>0 ? estimated : unitOr(f.normal,estimated);
    if(buildingGlass)n=dot(estimated,f.eye)>0?-estimated:estimated;
    float2 dx=ddx(f.uv),dy=ddy(f.uv),materialUv=f.uv;
    SurfaceFrame basis=surfaceFrame(n,eyeDx,eyeDy,dx,dy);
    materialGeometric=n;
    materialTangent=basis.valid?basis.tangent:float3(0,0,0);
    float3 worldDx=mul(eyeDx,(float3x3)ultraEyeToWorld),worldDy=mul(eyeDy,(float3x3)ultraEyeToWorld);
    float4 diffuse=1;
    if(materialParameters.x>.5)diffuse=diffuseMap.SampleGrad(diffuseSampler,f.uv,dx,dy);
    float4 base=surfaceParameters.w>.5 && materialParameters.x>.5 ? diffuse : diffuse*f.color;
    base.a=surfaceAlpha(base.a,diffuse.a);
    float pane=buildingGlass?.45:0.0;
    const bool cornealSurface=ultraMaterial.x>.5&&aeroSurface.y==2&&ultraMaterial.z==4;
    if(cornealSurface&&materialParameters.x>.5) {
        // Recover authored iris texture from the same atlas, leaving the tear film smooth.
        float3 low=diffuseMap.SampleGrad(diffuseSampler,f.uv,dx*2.1,dy*2.1).rgb;
        float iris=1-smoothstep(.26,.68,dot(diffuse.rgb,float3(.2126,.7152,.0722)));
        float3 detail=clamp(diffuse.rgb-low,-.065,.065);
        base.rgb=saturate(base.rgb+detail*(.10+.38*iris)*(surfaceParameters.w>.5?float3(1,1,1):f.color.rgb));
    }
    const bool hairSurface=ultraMaterial.x>.5&&aeroSurface.y==2&&ultraMaterial.z==3;
    if(hairSurface&&basis.valid&&materialParameters.x>.5&&diffuse.a>.995&&f.color.a>.995) {
        materialUv=hairParallax(f,n,basis,dx,dy);
        if(any(materialUv!=f.uv)) {
            float4 strand=diffuseMap.SampleGrad(diffuseSampler,materialUv,dx,dy);
            if(strand.a>.995)base.rgb=surfaceParameters.w>.5?strand.rgb:strand.rgb*f.color.rgb;
            else materialUv=f.uv;
        }
    }
    float characterRelief=0;
    if(!cornealSurface&&detailSettings.w!=0) {
        if(basis.valid) {
            if(!hairSurface && parallax.x>0 && ((buildingGlass&&diffuse.a>.15)||(diffuse.a>.995&&f.color.a>.995))) {
                float2 candidate=parallaxUv(f,n,basis,dx,dy);
                if(any(candidate!=f.uv)) {
                    float4 displaced=diffuseMap.SampleGrad(diffuseSampler,candidate,dx,dy);
                    float middleAlpha=diffuseMap.SampleGrad(diffuseSampler,.5*(candidate+f.uv),dx,dy).a;
                    if(buildingGlass?min(displaced.a,middleAlpha)>.15&&abs(displaced.a-diffuse.a)<.1:
                       (displaced.a>.995&&middleAlpha>.995)) {
                        materialUv=candidate;
                        base.rgb=surfaceParameters.w>.5 ? displaced.rgb : displaced.rgb*f.color.rgb;
                    }
                }
            }
            if(buildingGlass) {
                float4 detail=detailMap.SampleGrad(detailSampler,materialUv,dx,dy);
                float2 slope=detail.xy*2-1;
                pane=smoothstep(.09,.87,detail.b);
                float3 bevel=basis.tangent*slope.x+basis.bitangent*slope.y;
                n=unitOr(n+bevel*lerp(.68,.085,pane),n);
            } else if(ultraMaterial.x>.5&&aeroSurface.y==2) {
                // One filtered sample carries tangent-space relief and a height mask.
                float4 detail=detailMap.SampleGrad(detailSampler,materialUv,dx,dy);
                float2 slope=detail.xy*2-1;
                float gain=hairSurface?.58:ultraMaterial.z==5?.48:ultraMaterial.z==0?.30:.21;
                float coverage=smoothstep(.78,.99,diffuse.a);
                float3 perturb=basis.tangent*slope.x+basis.bitangent*slope.y;
                n=unitOr(n+perturb*gain*coverage,n);
                characterRelief=coverage*saturate(.7*length(slope)+.3*abs(detail.a*2-1));
            } else n=surfaceDetail(materialUv,dx,dy,n,basis);
        }
    }
    if(ultraMaterial.x>.5&&materialParameters.x>.5)
        base.rgb=ultraTerrainDetail(base.rgb,f.eye,materialGeometric,worldDx,worldDy);
    materialCoverage=buildingGlass?saturate(base.a*2):base.a>=.985?1:0;
    int mode=(int)materialParameters.y;
    float strength=max(materialParameters.z,0);
    float3 reflection=0;
    if(mode>0 && strength>0) {
        float2 uv=surfaceParameters.z>.5 ? f.secondaryUv : f.uv;
        if(mode==2 || mode==4) {
            float3 v=reflect(unitOr(f.eye,float3(0,0,-1)),n);
            float denom=2*length(v+float3(0,0,1));
            uv=mode==4 ? atlasUv(v) : saturate(.5+v.xy/max(denom,.00001));
        }
        float4 texel=secondaryMap.Sample(secondarySampler,mode==4 ? uv : uv*dualScale.xy);
        if(mode==1)base.rgb*=lerp(float3(1,1,1),texel.rgb,saturate(strength));
        if(mode==2 || mode==4)reflection=texel.rgb*texel.a*strength;
        if(mode==3)base.rgb=lerp(base.rgb,texel.rgb,saturate(strength*texel.a));
    }
    float ground=0;
    bool groundTexture=aeroSurface.z>.5||(ultraMaterial.x>.5&&ultraMaterial.y==6);
    if(aeroSurface.x>2.5 && aeroUpEye.w>.5 && aeroSurface.y<.5 && ultraMaterial.y!=5 && !buildingGlass &&
        (groundTexture||(mode!=2&&mode!=4))) {
        float3 up=unitOr(aeroUpEye.xyz,float3(0,0,1));
        float3 geometric=dot(estimated,materialGeometric)<0?-estimated:estimated;
        float slope=dot(geometric,up);
        ground=groundTexture?smoothstep(.20,.45,slope):smoothstep(.62,.85,slope);
    }
    float wet=saturate(ultraMaterial.x>.5?ultraWeather.x:aeroSurface.w);
    float groundFilm=ultraMaterial.x>.5?min(saturate(ultraWeather.y),wet):wet;
    float groundRoughness=ultraMaterial.x>.5?aeroGroundRoughness(ultraMaterial.y,groundFilm):lerp(.90,.68,wet);
    float groundSpecular=ultraMaterial.x>.5?aeroGroundSpecularGain(ultraMaterial.y,groundFilm):lerp(.09,.24,wet);
    float roughness=lerp(surfaceParameters.x,max(surfaceParameters.x,groundRoughness),ground);
    float specularGain=lerp(1,groundSpecular,ground);
    roughness=lerp(roughness,max(roughness,.72),characterRelief*.38);
    specularGain*=1-.18*characterRelief;
    if(buildingGlass) {
        roughness=lerp(.67,lerp(.165,.115,wet),pane);
        specularGain=lerp(.095,1.0,pane);
    }
    float3 albedo=base.rgb*(1-.08*wet*ground);
    float3 normalDx=ddx(n),normalDy=ddy(n);
    if(ultraMaterial.x>.5) {
        roughness=sqrt(saturate(roughness*roughness+min(.5*(dot(normalDx,normalDx)+dot(normalDy,normalDy)),.25)));
        albedo=aeroUltraLayeredAlbedo(albedo,ultraWorldDirection(materialGeometric),.5,ultraMaterial.y,ultraWeather);
    }
    const float3 rayGeometric=dot(estimated,materialGeometric)<0?-estimated:estimated;
    const bool shaded=materialParameters.w>.5;
    const bool actorRayEnabled=shaded&&ultraMaterial.x>.5&&materialCoverage>.5&&
        actorRayShadowNodeCount>0u&&actorRayShadowMaxDistance>0;
    const float eyeUnitsPerMeter=actorRayEnabled?aeroActorEyeUnitsPerMeter():1;
    AeroActorLocalRay closestActorLight=(AeroActorLocalRay)0;
    const bool moon=aeroSurface.x>.5&&moonDirection.w>.5&&moonDirection.w<1.5;
    // # The depth pass and actor rays use the original posed triangles. Keep
    // # their receivers there even when the domain shader rounds the silhouette.
    float3 casterNormal=VcsSurfaceNormal(casterDy,casterDx,materialGeometric);
    if(dot(casterNormal,materialGeometric)<0)casterNormal=-casterNormal;
    float actorVisibility=1;
    float lampVisibility=1;
    [branch] if(shaded&&aeroSurface.x>4.5) {
        if(shadowParameters.w>.5) {
            const float3 key=unitOr(moon?moonDirection.xyz:lightDirection.xyz,float3(0,0,1));
            actorVisibility=aeroShadowProjection(actorShadowMatrix,f.casterEye,casterDx,casterDy,
                float4(0,0,1,1),saturate(dot(materialGeometric,key)),true);
        } else if(actorShadowLocalLight.w>.5) {
            lampVisibility=actorLocalVisibility(f.casterEye,casterDx,casterDy,materialGeometric);
        }
    }
    // # Only the matching lamp loses direct light. The contact term also
    // # attenuates the indirect fill and probe reflections indoors.
    const float indirectVisibility=lerp(.68,1,min(actorVisibility,lampVisibility));
    float3 lit=albedo;
    if(shaded&&moon) {
        const float3 L=unitOr(moonDirection.xyz,float3(0,0,1));
        float visibility=min(actorVisibility,moonVisibility(f.eye,eyeDx,eyeDy,n,L));
        if(ultraMaterial.x>.5&&any(moonRadiance.rgb>0)) {
            if(actorRayEnabled)visibility=aeroActorContactVisibility(visibility,f.casterEye,casterNormal,L,0,eyeUnitsPerMeter);
            if(visibility>.18)visibility=aeroMeshContactVisibility(visibility,f.eye,rayGeometric,L);
        }
        lit=albedo*moonAmbient.rgb*indirectVisibility+moonRadiance.rgb*visibility*
            lightResponse(albedo,n,f.eye,L,roughness,specularGain);
    } else if(shaded) {
        const float3 L=unitOr(lightDirection.xyz,float3(0,0,1));
        float visibility=actorVisibility;
        if(aeroSurface.x>.5&&moonDirection.w>.5)
            visibility=min(visibility,moonVisibility(f.eye,eyeDx,eyeDy,n,L));
        if(ultraMaterial.x>.5) {
            if(any(lightColor.rgb>0)) {
                if(actorRayEnabled)visibility=aeroActorContactVisibility(visibility,f.casterEye,casterNormal,L,0,eyeUnitsPerMeter);
                if(visibility>.18)visibility=aeroMeshContactVisibility(visibility,f.eye,rayGeometric,L);
            }
            if(moonDirection.w<.5||moonDirection.w>=1.5)visibility*=ultraCloudVisibility(f.eye);
        }
        lit=albedo*max(ambient.rgb,0)*indirectVisibility+max(lightColor.rgb,0)*visibility*
            lightResponse(albedo,n,f.eye,L,roughness,specularGain);
    }
    // A wide edge highlight keeps paint and clothing legible in backlight on Medium.
    if(shaded&&aeroSurface.x==2&&(aeroSurface.y==1||aeroSurface.y==2)&&base.a>.94) {
        float3 incident=unitOr(moon?moonDirection.xyz:lightDirection.xyz,float3(0,0,1));
        float3 radiance=max(moon?moonRadiance.rgb:lightColor.rgb,0);
        float3 view=unitOr(-f.eye,float3(0,0,1));
        float edge=1-saturate(dot(n,view));
        float wrap=smoothstep(-.30,.62,dot(n,incident))*(.42+.58*saturate(-dot(view,incident)));
        float coat=aeroSurface.y==1?.235:.145;
        lit+=radiance*lerp(albedo,float3(1,1,1),.45)*(edge*edge*edge*wrap*coat);
    }
    if(aeroSurface.x>.5) {
        [loop] for(uint i=0;i<min(localLightCount,8u);++i) {
            float3 delta=localPositionRange[i].xyz-f.eye;
            float d2=dot(delta,delta),radius=localPositionRange[i].w;
            if(radius<=0||d2>=radius*radius||d2<1e-9)continue;
            float3 L=delta*rsqrt(d2);
            float radial=saturate(1-d2/(radius*radius));
            float cone=1;
            float cutoff=localColorCutoff[i].w;
            if(cutoff>-.999)cone=smoothstep(cutoff,min(cutoff+.14,1),dot(-L,localDirectionWet[i].xyz));
            float visibility=actorLampVisibility(localPositionRange[i].xyz,lampVisibility);
            const float3 response=lightResponse(albedo,n,f.eye,L,roughness,specularGain);
            [branch] if(actorRayEnabled) {
                const float3 contribution=localColorCutoff[i].rgb*(cone*radial*radial)*response;
                aeroKeepClosestActorLight(true,casterNormal,L,sqrt(d2),visibility,
                    contribution,closestActorLight,lit);
            } else lit+=localColorCutoff[i].rgb*(cone*radial*radial*visibility)*response;
        }
    }
    if(ultraMaterial.x>.5 && clusterGrid.w>.5) {
        float2 relative=f.position.xy-clusterViewport.xy;
        relative.y=clusterViewport.w-relative.y;
        relative*=clusterDimensions.xy/max(clusterViewport.zw,float2(1,1));
        int2 tile=int2(floor(relative/clusterDimensions.z));
        if(all(tile>=0)&&all(tile<int2(clusterGrid.xy))) {
            float depth=max(-f.eye.z/max(clusterGrid.z,.0001),0);
            uint slice=uint(clamp(floor(log2(max(depth,8)/8))+step(8,depth),0,7));
            uint cell=(slice*uint(clusterGrid.y)+uint(tile.y))*uint(clusterGrid.x)+uint(tile.x);
            uint2 range=clusterCells[cell];
            [loop] for(uint index=0;index<min(range.y,64u);++index) {
                ClusterLight light=clusterLights[clusterIndices[range.x+index]];
                float3 offset=light.position.xyz-f.eye;
                float squaredDistance=dot(offset,offset);
                if(squaredDistance>=light.position.w*light.position.w)continue;
                float distanceToLight=sqrt(max(squaredDistance,.0000001));
                float3 direction=offset/distanceToLight;
                float radial=1-smoothstep(0,light.position.w,distanceToLight);
                float visibility=radial*radial;
                if(light.radiance.w>.5)
                    visibility*=smoothstep(light.direction.w,min(light.direction.w+.08,.99999),
                        dot(-direction,light.direction.xyz));
                const float raster=actorLampVisibility(light.position.xyz,lampVisibility);
                const float3 response=lightResponse(albedo,n,f.eye,direction,roughness,specularGain);
                [branch] if(actorRayEnabled) {
                    const float3 contribution=light.radiance.rgb*visibility*response;
                    aeroKeepClosestActorLight(true,casterNormal,direction,distanceToLight,raster,
                        contribution,closestActorLight,lit);
                } else lit+=light.radiance.rgb*(visibility*raster)*response;
            }
        }
    }
    if(closestActorLight.distance>0) {
        const float3 toLamp=closestActorLight.direction*closestActorLight.distance+(f.eye-f.casterEye);
        const float visibility=aeroActorContactVisibility(closestActorLight.visibility,f.casterEye,casterNormal,
            unitOr(toLamp,closestActorLight.direction),length(toLamp),eyeUnitsPerMeter);
        lit+=closestActorLight.color*visibility;
    }
    if(detailSettings.w>0) {
        float3 palmLight=unitOr(detailSettings.xyz,float3(0,0,1));
        lit*=lerp(1,.7+.5*saturate(dot(n,palmLight)),detailSettings.w);
    }
    if(cornealSurface) {
        float3 eyeView=unitOr(-f.eye,float3(0,0,1));
        float3 windowHalf=unitOr(eyeView+float3(-.21,.27,.10),eyeView);
        float alignment=saturate(dot(n,windowHalf));
        float rim=1-saturate(dot(n,eyeView));
        float exposure=saturate(dot(max(lit,0),float3(.45,1.4,.15)));
        lit+=float3(.87,.95,1)*exposure*(.56*pow(alignment,172)+.105*pow(alignment,24)+.062*rim*rim);
    }
    if(ultraMaterial.x>.5&&materialParameters.w>.5) {
        lit+=albedo*ultraProbeDiffuse(f.eye,n)*(.28*indirectVisibility);
        float3 view=unitOr(-f.eye,float3(0,0,1));
        float horizon=aeroMaterialSpecularOcclusion(n,materialGeometric,view,indirectVisibility,roughness);
        if(cornealSurface) {
            float4 glint=ultraProbeReflection(f.eye,reflect(-view,n),.065);
            float fresnel=aeroMaterialFresnel(saturate(dot(n,view)),.025);
            reflection+=min(glint.rgb,2.0)*glint.a*min(.21,fresnel*1.8);
        }
        if(mode==4&&strength>0) {
            float4 probe=ultraProbeReflection(f.eye,reflect(-view,n),roughness);
            reflection=lerp(reflection,probe.rgb*strength,probe.a);
        }
        reflection*=horizon*lerp(1,aeroGroundReflectionLimit(ultraMaterial.y,groundFilm),ground);
    }
    [branch] if(buildingGlass&&pane>.01) {
        float3 view=unitOr(-f.eye,float3(0,0,1));
        float probe;
        float3 environment=windowEnvironment(f.eye,view,n,roughness,probe);
        if((mode==2||mode==4)&&strength>0)
            environment=lerp(reflection,environment,probe);
        float facing=saturate(dot(n,view));
        float fresnel=aeroMaterialFresnel(facing,lerp(.21,.29,wet));
        float reflectance=min(.86,fresnel+.09*probe)*(1-.55*roughness);
        float visibility=aeroMaterialSpecularOcclusion(n,materialGeometric,view,indirectVisibility,roughness);
        lit=lerp(lit,environment,reflectance*pane*visibility);
    }
    if(buildingGlass)reflection=0;
    lit+=reflection+albedo*max(surfaceParameters.y,0);
    if(ultraMaterial.x>.5&&parallax.w>0)
        lit+=aeroHullCaustics(ultraWorldPosition(f.eye),ultraWorldDirection(materialGeometric),
            ultraWorldDirection(lightDirection.xyz),albedo,float3(parallax.z,ultraWeather.w,parallax.w));
    if(fogParameters.z>.5) {
        float fog=saturate((length(f.eye)-fogParameters.x)/max(fogParameters.y-fogParameters.x,.0001));
        lit=lerp(lit,fogColor.rgb,fog*fog*(3-2*fog));
    }
    return float4(lit,base.a);
}
