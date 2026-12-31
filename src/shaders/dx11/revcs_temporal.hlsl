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

#include "revcs_atmosphere.hlsli"
#include "revcs_contact_shadow.hlsli"

cbuffer TemporalState : register(b0) {
    row_major float4x4 uProjection,uInverseProjection,uInverseViewProjection,uPreviousViewProjection;
    row_major float4x4 uView,uPreviousView,uPreviousProjection;
    float4 uSceneRect,uWeather;
    float4 camera,sunDirection,moonDirection,sunColor,moonColor,horizon,zenith;
    float4 dimensions,frameParameters,modeParameters,optics,jitterParameters;
};
#define uCamera camera.xyz
#define uSunDirection sunDirection.xyz
#define uMoonDirection moonDirection.xyz
#define uSunColor sunColor.xyz
#define uMoonColor moonColor.xyz
#define uHorizon horizon.xyz
#define uZenith zenith.xyz
#define uInputSize dimensions.xy
#define uOutputSize dimensions.zw
#define uWorldPerEye frameParameters.x
#define uElapsed frameParameters.y
#define uFocusDistance frameParameters.z
#define uReflectionMaxMip frameParameters.w
#define uPass modeParameters.x
#define uHistoryValid modeParameters.y
#define uOutdoors modeParameters.z
#define uUnderwater modeParameters.w
#define uCutscene optics.x
#define uFog optics.yz
#define uJitterDelta jitterParameters.xy
#define uCurrentJitter jitterParameters.zw
#define uJitterOffset jitterParameters.zw
Texture2D<float4> uScene : register(t0);
Texture2D<float> uDepth : register(t1);
Texture2D<float4> uHistory : register(t2);
Texture2D<float4> uMotion : register(t3);
Texture2D<float4> uMetadata : register(t4);
Texture2D<float2> uHierarchy : register(t5);
Texture2D<float4> uAtmosphere : register(t6);
Texture2D<float4> uExposure : register(t7);
SamplerState linearClamp : register(s0);
SamplerState pointClamp : register(s1);
struct FullscreenFragment {float4 position:SV_Position;float2 uv:TEXCOORD0;};

float3 temporalEye(float2 coordinate,float depth) {
    float4 position=mul(float4(coordinate*float2(2,-2)+float2(-1,1),ProjectionZ(depth),1.0),uInverseProjection);
    return position.xyz/max(abs(position.w),.00000001)*sign(position.w);
}
float temporalDepth(float2 coordinate) {
    float depth=uDepth.SampleLevel(pointClamp,coordinate,0).r;
    return depth>=.999999?60000.0:min(-temporalEye(coordinate,depth).z*uWorldPerEye,60000.0);
}
float3 temporalColor(float2 coordinate) {
    return max(uScene.SampleLevel(linearClamp,uSceneRect.xy+coordinate*uSceneRect.zw,0).rgb,(0.0).xxx);
}
float3 temporalNormal(float2 coordinate,float3 eye) {
    float2 pixel=1.0/uInputSize;
    float3 right=temporalEye(coordinate+float2(pixel.x,0.0),uDepth.SampleLevel(pointClamp,coordinate+float2(pixel.x,0.0),0).r)-eye;
    float3 left=eye-temporalEye(coordinate-float2(pixel.x,0.0),uDepth.SampleLevel(pointClamp,coordinate-float2(pixel.x,0.0),0).r);
    float3 up=temporalEye(coordinate+float2(0.0,pixel.y),uDepth.SampleLevel(pointClamp,coordinate+float2(0.0,pixel.y),0).r)-eye;
    float3 down=eye-temporalEye(coordinate-float2(0.0,pixel.y),uDepth.SampleLevel(pointClamp,coordinate-float2(0.0,pixel.y),0).r);
    float3 normal=VcsSurfaceNormal(abs(right.z)<abs(left.z)?right:left,
        abs(up.z)<abs(down.z)?up:down,float3(0,0,1));
    return dot(normal,-eye)<0.0?-normal:normal;
}
bool temporalMotionVisible(float2 coordinate,float recordedDepth,float sceneDepth) {
    if(recordedDepth<0.0||recordedDepth>=.999999||sceneDepth>=.999999)return false;
    float surfaceDepth=-temporalEye(coordinate,sceneDepth).z*uWorldPerEye;
    float actorDepth=-temporalEye(coordinate,recordedDepth).z*uWorldPerEye;
    float pixelFootprint=2.0*surfaceDepth/max(abs(uProjection[1][1])*uInputSize.y,.0001);
    float tolerance=.02+min(.03,pixelFootprint*.25);
    return abs(actorDepth-surfaceDepth)<=tolerance;
}
float4 temporalVelocity(float2 coordinate) {
    float depth=uDepth.SampleLevel(pointClamp,coordinate,0).r;
    float4 recorded=uMotion.SampleLevel(pointClamp,coordinate,0);
    if(temporalMotionVisible(coordinate,recorded.w,depth))return recorded;
    float4 world=mul(float4(coordinate*float2(2,-2)+float2(-1,1),ProjectionZ(depth),1.0),uInverseViewProjection);
    world*=sign(world.w)/max(abs(world.w),.00000001);
    float4 previous=mul(world,uPreviousViewProjection);
    float previousDepth=-(mul(world,uPreviousView)).z*uWorldPerEye;
    if(depth>=.999999) {
        float4 direction=float4(world.xyz-uCamera,0.0);
        previous=mul(mul(direction,uPreviousView),uPreviousProjection);previousDepth=60000.0;
    }
    if(previous.w<=.000001)return float4(0.0,0.0,-1.0,depth);
    return float4(previous.xy/previous.w*float2(.5,-.5)+.5-coordinate,previousDepth,depth);
}
float3 temporalYCoCg(float3 color) {
    return float3(dot(color,float3(.25,.5,.25)),color.r*.5-color.b*.5,-color.r*.25+color.g*.5-color.b*.25);
}
float3 temporalRgb(float3 color) {
    return float3(color.x+color.y-color.z,color.x+color.z,color.x-color.y-color.z);
}
float4 temporalCatmull(float2 coordinate) {
    float2 position=coordinate*uInputSize-.5;
    float2 base=floor(position),fraction=position-base;
    float2 f2=fraction*fraction,f3=f2*fraction;
    float2 w0=-.5*fraction+f2-.5*f3;
    float2 w1=1.0-2.5*f2+1.5*f3;
    float2 w2=.5*fraction+2.0*f2-1.5*f3;
    float2 w3=-.5*f2+.5*f3;
    float2 w12=w1+w2;
    float2 middle=(base+.5+w2/max(w12,(.00001).xx))/uInputSize;
    float2 low=(base-.5)/uInputSize,high=(base+2.5)/uInputSize;
    float4 result=uScene.SampleLevel(linearClamp,float2(low.x,low.y),0)*w0.x*w0.y;
    result+=uScene.SampleLevel(linearClamp,float2(middle.x,low.y),0)*w12.x*w0.y;
    result+=uScene.SampleLevel(linearClamp,float2(high.x,low.y),0)*w3.x*w0.y;
    result+=uScene.SampleLevel(linearClamp,float2(low.x,middle.y),0)*w0.x*w12.y;
    result+=uScene.SampleLevel(linearClamp,middle,0)*w12.x*w12.y;
    result+=uScene.SampleLevel(linearClamp,float2(high.x,middle.y),0)*w3.x*w12.y;
    result+=uScene.SampleLevel(linearClamp,float2(low.x,high.y),0)*w0.x*w3.y;
    result+=uScene.SampleLevel(linearClamp,float2(middle.x,high.y),0)*w12.x*w3.y;
    result+=uScene.SampleLevel(linearClamp,float2(high.x,high.y),0)*w3.x*w3.y;
    return result;
}
float3 temporalAtmosphere(float2 coordinate,float depth) {
    float2 halfSize=max(floor(uInputSize*.5),(1.0).xx);
    float2 position=coordinate*halfSize-.5,base=floor(position),blend=frac(position);
    float3 result=(0.0).xxx;float total=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x) {
        float2 at=(base+float2(float(x),float(y))+.5)/halfSize;
        float4 sampleValue=uAtmosphere.SampleLevel(linearClamp,at,0);
        float weight=(x==0?1.0-blend.x:blend.x)*(y==0?1.0-blend.y:blend.y);
        weight*=exp(-abs(sampleValue.a-depth)/max(.15,depth*.015));
        result+=sampleValue.rgb*weight;total+=weight;
    }
    return total>.0001?result/total:(0.0).xxx;
}
// Two radii per sector capture contact and wider occluders without counting one wall twice.
float4 temporalScreenSpaceAo(float2 coordinate,float3 eye,float3 normal,float depth) {
    float range=1.0-smoothstep(28.0,80.0,depth);
    if(range<=0.0)return float4(normal,1.0);
    float metres=max(uWorldPerEye,.00001);
    float radius=.82;
    float pixels=clamp(.5*radius*abs(uProjection[1][1])*uInputSize.y/max(depth,.01),2.0,48.0);
    float3 bent=normal;
    float occlusion=0.0;
    float2 halfTexel=.5/uInputSize;
    float2 sector=float2(.96592583,.25881905);
    for(int i=0;i<6;++i) {
        float horizonHit=0.0;
        float3 blocked=float3(0.0,0.0,0.0);
        for(int ring=0;ring<2;++ring) {
            float tapPixels=ring==0?max(1.0,pixels*.185):max(1.75,pixels*.625);
            float2 at=coordinate+sector*tapPixels/uInputSize;
            if(any(at<halfTexel)||any(at>1.0-halfTexel))continue;
            at=(floor(at*uInputSize)+.5)/uInputSize;
            float z=uDepth.SampleLevel(pointClamp,at,0).r;
            if(z>=.999999)continue;
            float3 delta=(temporalEye(at,z)-eye)*metres;
            float d2=dot(delta,delta);
            if(d2<.000025||d2>=radius*radius)continue;
            float invDistance=rsqrt(max(d2,.000025));
            float3 ray=delta*invDistance;
            float facing=max(dot(normal,ray)-.085-.007*invDistance,0.0);
            float hit=facing*(1.0-smoothstep(.025,radius*radius,d2));
            if(hit>horizonHit) {
                blocked=ray*hit;
                horizonHit=hit;
            }
        }
        occlusion+=horizonHit;
        bent-=blocked*(.18*range);
        sector=float2(.5*sector.x-.8660254*sector.y,.8660254*sector.x+.5*sector.y);
    }
    bent*=rsqrt(max(dot(bent,bent),.000001));
    return float4(bent,1.0-min(.34,occlusion*.13)*range);
}

float2 temporalReflectionRange(float2 cell,int mip) {
    return uHierarchy.Load(int3(int2(cell),mip)).rg;
}

// A projected line is linear in UV, but the travelled distance is not.
float temporalRayDistance(float t,float startW,float endW,float lengthWorld) {
    return .08+(lengthWorld-.08)*t*startW/max(endW*(1.0-t)+startW*t,.000001);
}
float temporalRayLimit(float depth,float rate) {
    // End a camera-facing ray before the perspective divide changes sign.
    return rate<0.0?min(40.0,(depth-.05)/max(-rate,.000001)):40.0;
}

// Return the exact texel centre, world distance and confidence. Do not read
// radiance while searching or interpolate it across a foreground silhouette.
float4 temporalTraceReflection(float2 startUv,float2 endUv,float startW,float endW,
    float originDepth,float depthRate) {
    float2 delta=endUv-startUv;
    float2 extent=abs(delta)*uInputSize;
    float lengthPixels=max(extent.x,extent.y);
    float lengthWorld=temporalRayLimit(originDepth,depthRate);
    if(lengthPixels<1.0||lengthWorld<=.08)return float4(0,0,0,0);
    float2 forward=step(float2(0,0),delta);
    float2 inverseDelta=(forward*2.0-1.0)/max(abs(delta),float2(1.e-9,1.e-9));
    float epsilon=.002/lengthPixels;
    int top=int(uReflectionMaxMip);
    int mip=min(3,top);
    float t=0.0;
    float entryDepth=originDepth+.08*depthRate;
    for(int iteration=0;iteration<64;++iteration) {
        float2 at=startUv+delta*t;
        float edge=min(min(at.x,1.0-at.x),min(at.y,1.0-at.y));
        if(edge<=.001)break;
        float2 size=max(floor(uInputSize*exp2(-float(mip))),float2(1,1));
        float2 cell=floor(at*size);
        float2 boundary=(cell+forward)/size;
        float2 crossing=(boundary-startUv)*inverseDelta;
        float exitX=abs(delta.x)<1.e-9?1.0:crossing.x;
        float exitY=abs(delta.y)<1.e-9?1.0:crossing.y;
        float exitT=clamp(min(exitX,exitY),t,1.0);
        float exitDepth=originDepth+depthRate*temporalRayDistance(exitT,startW,endW,lengthWorld);
        float2 bounds=temporalReflectionRange(cell,mip);
        float thickness=clamp(.018+1.6*bounds.y/uInputSize.y,.025,.18);
        float nearest=min(entryDepth,exitDepth);
        float farthest=max(entryDepth,exitDepth);
        if(bounds.x<59999.0&&farthest>=bounds.x&&nearest<=bounds.y+thickness) {
            if(mip>0) {
                --mip;
                continue;
            }
            float distance=temporalRayDistance(t,startW,endW,lengthWorld);
            if(abs(depthRate)>.00001)
                distance=clamp((bounds.x-originDepth)/depthRate,distance,
                    temporalRayDistance(exitT,startW,endW,lengthWorld));
            float confidence=smoothstep(.001,.045,edge)*(1.0-smoothstep(18.0,40.0,distance));
            confidence*=1.0-smoothstep(.25*thickness,thickness,nearest-bounds.x);
            // The first depth cell can contain the reflector itself.
            if(distance>.10&&confidence>.001)
                return float4((cell+.5)/size,distance,confidence);
        }
        t=exitT+epsilon;
        if(t>=1.0)break;
        entryDepth=exitDepth;
        mip=min(mip+1,top);
    }
    return float4(0,0,0,0);
}
float4 temporalReflection(float3 eye,float3 normal,float roughness,float2 pixel) {
    float3 direction=reflect(normalize(eye),normal);
    if(dot(direction,normal)<=.001||uWorldPerEye<=0.0)return (0.0).xxxx;
    float units=1.0/max(uWorldPerEye,.00001);
    float pixelWorld=2.0*(-eye.z)*uWorldPerEye/max(abs(uProjection[1][1])*uInputSize.y,1.0);
    float bias=clamp(pixelWorld*1.25,.012,.065);
    float3 origin=eye+normal*(bias*units);
    float depth=-origin.z*uWorldPerEye;
    float limit=temporalRayLimit(depth,-direction.z);
    if(limit<=.08)return (0.0).xxxx;
    float4 first=mul(float4(origin+direction*(.08*units),1.0),uProjection);
    float4 last=mul(float4(origin+direction*(limit*units),1.0),uProjection);
    if(min(first.w,last.w)<=.0001)return (0.0).xxxx;
    float4 hit=temporalTraceReflection(first.xy/first.w*float2(.5,-.5)+.5,
        last.xy/last.w*float2(.5,-.5)+.5,first.w,last.w,depth,-direction.z);
    float2 travel=abs(hit.xy*uInputSize-pixel);
    if(hit.w<=0.0||max(travel.x,travel.y)<1.5)return (0.0).xxxx;

    // Only a front face on the reflective side of the source can contribute.
    float3 hitEye=temporalEye(hit.xy,uDepth.SampleLevel(pointClamp,hit.xy,0).r);
    float aboveSurface=dot(hitEye-eye,normal)*uWorldPerEye;
    if(aboveSurface<=bias*.25)return (0.0).xxxx;
    float3 hitNormal=temporalNormal(hit.xy,hitEye);
    float facing=dot(hitNormal,-direction);
    if(facing<=0.0)return (0.0).xxxx;
    float confidence=hit.w*smoothstep(0.0,.15,facing)*smoothstep(.08,.28,hit.z);

    // Integrate a small roughness cone only after a hit. Reject taps on a
    // different depth layer, keeping wires and narrow posts isolated.
    float hitDepth=-hitEye.z*uWorldPerEye;
    float footprint=2.0*hitDepth/max(abs(uProjection[1][1])*uInputSize.y,1.0);
    float cone=.018*roughness*roughness*hit.z/max(footprint,.00001);
    float radius=clamp(floor(cone+.5),1.0,3.0);
    float tolerance=clamp(footprint*radius*3.0,.025,.22);
    float3 result=temporalColor(hit.xy);
    float total=1.0;
    [unroll] for(int i=0;i<4;++i) {
        float2 axis=i<2?float2(1,0):float2(0,1);
        float2 sampleUv=hit.xy+axis*((i%2==0?radius:-radius)/uInputSize);
        sampleUv=clamp(sampleUv,.5/uInputSize,1.0-.5/uInputSize);
        float sampleDepth=temporalReflectionRange(floor(sampleUv*uInputSize),0).x;
        float weight=.45*saturate(cone)*(1.0-smoothstep(.25*tolerance,tolerance,abs(sampleDepth-hitDepth)));
        result+=temporalColor(sampleUv)*weight;
        total+=weight;
    }
    return float4(result/total,confidence);
}
// Test the IEEE-754 exponent as bits so FXC's floating-point assumptions
// cannot fold away the NaN/Inf guards. The sign and fraction are irrelevant.
bool temporalIsFinite(float value) {
    return (asuint(value)&0x7F800000u)!=0x7F800000u;
}
bool2 temporalIsFinite(float2 value) {
    return (asuint(value)&0x7F800000u)!=0x7F800000u;
}
bool3 temporalIsFinite(float3 value) {
    return (asuint(value)&0x7F800000u)!=0x7F800000u;
}

// A point-sampled depth belongs to the center of its source texel. Reconstruct
// motion at that position, even when the final NR viewport was upscaled.
float2 neuralSourceTexel(float2 uv) {
    const float2 size=max(uInputSize,(1.0).xx);
    const float2 pixel=clamp(floor((uv+uCurrentJitter)*size),(0.0).xx,size-1.0);
    return (pixel+.5)/size;
}

// An odd-sized source overlaps three texels per destination along that axis.
// The DX11 view exposes only the source mip. OpenGL uses the full mip chain.
float2 temporalDepthRange(float2 texel) {
    return uHierarchy.Load(int3(int2(texel),0)).rg;
}
float2 temporalMergeRange(float2 a,float2 b) {
    // Sky is an empty cell, not a far wall spanning every intervening depth.
    if(a.x>=59999.0)return b;
    if(b.x>=59999.0)return a;
    return float2(min(a.x,b.x),max(a.y,b.y));
}
float2 temporalReduceDepth(float2 cell) {
    float2 first=cell*2.0;
    float2 last=min(first+1.0,uInputSize-1.0);
    float2 odd=uInputSize-2.0*max(floor(uInputSize*.5),(1.0).xx);
    float2 bounds=temporalMergeRange(temporalDepthRange(first),temporalDepthRange(last));
    bounds=temporalMergeRange(bounds,temporalDepthRange(float2(first.x,last.y)));
    bounds=temporalMergeRange(bounds,temporalDepthRange(float2(last.x,first.y)));
    if(odd.x>0.0) {
        bounds=temporalMergeRange(bounds,temporalDepthRange(float2(first.x+2.0,first.y)));
        bounds=temporalMergeRange(bounds,temporalDepthRange(float2(first.x+2.0,last.y)));
    }
    if(odd.y>0.0) {
        bounds=temporalMergeRange(bounds,temporalDepthRange(float2(first.x,first.y+2.0)));
        bounds=temporalMergeRange(bounds,temporalDepthRange(float2(last.x,first.y+2.0)));
        if(odd.x>0.0)bounds=temporalMergeRange(bounds,temporalDepthRange(first+2.0));
    }
    return bounds;
}

// Test the four original history depths before interpolation. A foreground
// arm and a distant wall can average to the depth of an unrelated surface.
float4 temporalHistory(float2 coordinate,float expectedDepth) {
    float2 position=coordinate*uOutputSize-.5;
    float2 base=floor(position),fraction=frac(position);
    float tolerance=max(.055,expectedDepth*.015);
    float3 color=(0.0).xxx;
    float support=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x) {
        float2 texel=clamp(base+float2(float(x),float(y)),(0.0).xx,uOutputSize-1.0);
        float4 sampleValue=uHistory.Load(int3(int2(texel),0));
        float difference=abs(sampleValue.a-expectedDepth);
        if(!(difference<tolerance))continue;
        if(!all(temporalIsFinite(sampleValue.rgb)))continue;
        float weight=(x==0?1.0-fraction.x:fraction.x)*(y==0?1.0-fraction.y:fraction.y);
        weight*=1.0-smoothstep(.5*tolerance,tolerance,difference);
        color+=sampleValue.rgb*weight;
        support+=weight;
    }
    return float4(color/max(support,.00001),support);
}


// Reduce exposed highlights together with the local log luminance.
// A shared weight for RGB keeps saturated lights from losing their hue.
float4 temporalBloomPrefilter(float2 coordinate) {
    float2 radius=.5/uOutputSize;
    float exposureValue=uExposure.SampleLevel(linearClamp,float2(.5,.5),0).r;
    float3 highlights=float3(0.0,0.0,0.0);
    float total=0.0,localLog=0.0;
    for(int j=0;j<2;++j)for(int i=0;i<2;++i) {
        float2 at=coordinate+(float2(float(i),float(j))*2.0-1.0)*radius;
        float3 raw=clamp(uScene.SampleLevel(linearClamp,at,0).rgb,0.0,64.0);
        float luminance=dot(raw,float3(.2126,.7152,.0722));
        localLog+=log(max(luminance,.001));
        float3 exposed=raw*exposureValue;
        float peak=max(exposed.x,max(exposed.y,exposed.z));
        float brightness=.65*peak+.35*luminance*exposureValue;
        float knee=clamp(brightness-.62,0.0,.64);
        float excess=max(brightness-.94,knee*knee/1.28);
        float weight=1.0/(1.0+.32*min(brightness,5.94));
        highlights+=exposed*(min(excess,5.0)/max(brightness,.001))*weight;
        total+=weight;
    }
    return float4(highlights/max(total,.0001),localLog*.25);
}

// After temporal resolve the history sampler is free for the preceding bloom level.
float4 temporalBloomReduce(float2 coordinate,float2 radius) {
    float4 sum=float4(0.0,0.0,0.0,0.0);
    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i) {
        float2 at=coordinate+float2(float(i),float(j))*radius;
        float weight=(i==0?.5:.25)*(j==0?.5:.25);
        sum+=uHistory.SampleLevel(linearClamp,at,0)*weight;
    }
    return sum;
}

float4 PSTemporal(FullscreenFragment input, out float motionY : SV_Target1, out float neuralZ : SV_Target2) : SV_Target0 {
    motionY=0;
    neuralZ=1;
    float2 uv=input.uv;
    if(uPass==7)return float4(temporalColor(uv),1);
    if(uPass==14) {
        const float3 model=uHistory.SampleLevel(pointClamp,uv,0).rgb;
        const float3 scene=uScene.SampleLevel(pointClamp,uv,0).rgb;
        if(!all(temporalIsFinite(model)))return float4(scene,1);
        // # Work from the last model output. Keep this adjustment out of temporal history.
        const float strength=saturate(modeParameters.y);
        const float detail=saturate(modeParameters.z);
        const float repeats=clamp(modeParameters.w-1.0,0.0,3.0);
        const float3 weights=float3(.2126,.7152,.0722);
        const float y=dot(model,weights);
        const float change=y-dot(scene,weights);
        float lift=change*(.20+.14*repeats)/(1.0+10.0*abs(change));
        if(detail>0.0 && strength>0.0) {
            const float2 stepUV=1.0/max(uOutputSize,float2(1,1));
            const float2 dx=float2(stepUV.x,0),dy=float2(0,stepUV.y);
            float4 neighbors=float4(dot(uHistory.SampleLevel(pointClamp,uv+dx,0).rgb,weights),
                                    dot(uHistory.SampleLevel(pointClamp,uv-dx,0).rgb,weights),
                                    dot(uHistory.SampleLevel(pointClamp,uv+dy,0).rgb,weights),
                                    dot(uHistory.SampleLevel(pointClamp,uv-dy,0).rgb,weights));
            // # Weight nearby tones more heavily to avoid outlining silhouettes.
            const float4 delta=y-neighbors;
            const float4 w=rcp(1.0+144.0*delta*delta);
            const float local=dot(w,delta)/(1.0+dot(w,float4(1,1,1,1)));
            if(temporalIsFinite(local))lift+=detail*local*(.55+.12*repeats);
        }
        const float gain=clamp(strength*lift/max(y,.08),-.24,.28);
        return float4(model*(1.0+gain),1);
    }
    if(uPass==8) {
        float4 velocity=temporalVelocity(uv);
        float2 motion=(velocity.xy-uJitterDelta)*uInputSize;
        if(uHistoryValid==0||velocity.z<=0.0||!all(temporalIsFinite(motion)))motion=(0.0).xx;
        return float4(motion,0.0,1.0);
    }
    if(uPass==9) {
        float3 resolved=uScene.SampleLevel(pointClamp,uv,0).rgb;
        float2 halfPixel=.5/uInputSize;
        float2 depthUv=clamp(uv+uJitterOffset,halfPixel,1.0-halfPixel);
        return float4(max(resolved,(0.0).xxx),temporalDepth(depthUv));
    }
    if(uPass==10) {
        const float2 coordinate=neuralSourceTexel(uv);
        const float depth=uDepth.SampleLevel(pointClamp,coordinate,0).r;
        neuralZ=temporalIsFinite(depth)?saturate(depth):1.0;
        if(uHistoryValid==0)return float4(0,0,0,1);
        const float4 velocity=temporalVelocity(coordinate);
        const float2 motion=(velocity.xy-uJitterDelta)*uOutputSize;
        if(velocity.z<=0.0||!all(temporalIsFinite(motion)))return float4(0,0,0,1);
        motionY=motion.y;
        return float4(motion.x,0,0,1);
    }
    if(uPass==16)return temporalBloomPrefilter(uv);
    if(uPass==17)return temporalBloomReduce(uv,1.0/ceil(uOutputSize*.5));
    if(uPass==18)return temporalBloomReduce(uv,1.5/ceil(uOutputSize*.25));
    if(uPass==0) {
        float depth=temporalDepth(uv);return float4(depth,depth,0.0,1.0);
    }
    if(uPass==1)return float4(temporalReduceDepth(floor(input.position.xy)),0.0,1.0);
    if(uPass==3) {
        float depth=temporalDepth(uv);
        float3 color=temporalColor(uv),result=color;
        float deviceDepth=uDepth.SampleLevel(pointClamp,uv,0).r;
        if(uOutdoors!=0&&uUnderwater==0) {
            float4 world=mul(float4(uv*float2(2,-2)+float2(-1,1),ProjectionZ(deviceDepth),1.0),uInverseViewProjection);
            world*=sign(world.w)/max(abs(world.w),.00000001);
            result=aeroAtmosphereComposite(color,uCamera,world.xyz,deviceDepth>=.999999,
                uSunDirection,uSunColor,uMoonDirection,uMoonColor,uHorizon,uZenith,uWeather,uFog);
        }
        return float4(result-color,depth);
    }
    if(uPass==2) {
        float depth=temporalDepth(uv);
        float3 color=temporalColor(uv);
        float deviceDepth=uDepth.SampleLevel(pointClamp,uv,0).r;
        float4 motion=uMotion.SampleLevel(pointClamp,uv,0),metadata=uMetadata.SampleLevel(pointClamp,uv,0);
        bool actor=temporalMotionVisible(uv,motion.w,deviceDepth);
        if(depth<59999.0) {
            float3 eye=temporalEye(uv,deviceDepth);
            float3 normal;
            [branch] if(actor&&dot(metadata.xyz,metadata.xyz)>.1)normal=normalize(metadata.xyz);
            else normal=temporalNormal(uv,eye);
            float3 worldLight=uSunDirection.z>0.0?uSunDirection:uMoonDirection;
            float3 light=normalize((mul(float4(worldLight,0.0),uView)).xyz);
            float contact=aeroContactVisibility(uDepth,uProjection,uInverseProjection,uInputSize,
                eye,normal,light,uWorldPerEye);
            color*=1.0-(1.0-contact)*.32*max(dot(normal,light),0.0);
            float4 bent=temporalScreenSpaceAo(uv,eye,normal,depth);
            float highlight=smoothstep(.78,1.8,max(color.r,max(color.g,color.b)));
            float screenVisibility=1.0-(1.0-bent.a)*(1.0-.85*highlight);
            if(uReflectionMaxMip>=0.0&&actor&&(abs(metadata.w-1.0)<.1||abs(metadata.w-5.0)<.1)) {
                float roughness=metadata.w<2.0?.27:.36;
                float4 reflection=temporalReflection(eye,normal,roughness,input.position.xy);
                float fresnel=.04+.96*pow(1.0-clamp(dot(normal,normalize(-eye)),0.0,1.0),5.0);
                float horizon=clamp(1.0+dot(reflect(normalize(eye),normal),bent.xyz),0.0,1.0);
                color=lerp(color,reflection.rgb,reflection.a*fresnel*horizon*(1.0-roughness)*.68);
            }
            if(actor&&(abs(metadata.w-2.0)<.1||abs(metadata.w-9.0)<.1)) {
                float3 diffuse=(0.0).xxx,total=(0.0).xxx;
                float radius=clamp(.0025*abs(uProjection[1][1])*uInputSize.y/max(depth,.01),.5,3.5);
                for(int sampleIndex=0;sampleIndex<8;++sampleIndex) {
                    float angle=float(sampleIndex)*.78539816339;
                    float2 at=uv+float2(cos(angle),sin(angle))*radius/uInputSize;
                    float neighbourDepth=temporalDepth(at);
                    float4 neighbourMaterial=uMetadata.SampleLevel(pointClamp,at,0);
                    float4 neighbourMotion=uMotion.SampleLevel(pointClamp,at,0);
                    float visible=temporalMotionVisible(at,neighbourMotion.w,uDepth.SampleLevel(pointClamp,at,0).r)?1.0:0.0;
                    float same=abs(neighbourMaterial.w-metadata.w)<.1?1.0:0.0;
                    float weight=visible*same*exp(-abs(neighbourDepth-depth)/.025);
                    float3 profile=float3(.23,.10,.045)*weight;
                    diffuse+=temporalColor(at)*profile;total+=profile;
                }
                color=(color+diffuse)/(1.0+total);
            }
            color*=screenVisibility;
        }
        color+=temporalAtmosphere(uv,depth);
        return float4(max(color,(0.0).xxx),depth);
    }
    if(uPass==4) {
        float2 currentUv=uv+uCurrentJitter;
        float depth=temporalDepth(currentUv);
        float3 current=max(temporalCatmull(currentUv).rgb,(0.0).xxx);
        float4 velocity=temporalVelocity(neuralSourceTexel(uv));
        float2 previousUv=uv+velocity.xy-uJitterDelta;
        if(uHistoryValid==0||velocity.z<=0.0||!temporalIsFinite(velocity.z)||
                !all(temporalIsFinite(previousUv))||any(previousUv<=(0.0).xx)||
                any(previousUv>=(1.0).xx))return float4(current,depth);
        float4 history=temporalHistory(previousUv,velocity.z);
        if(history.a<=.00001)return float4(current,depth);
        float3 minimum=(1.e20).xxx,maximum=(-1.e20).xxx,mean=(0.0).xxx,second=(0.0).xxx;
        for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x) {
            float3 sampleValue=temporalYCoCg(uScene.SampleLevel(linearClamp,currentUv+float2(float(x),float(y))/uInputSize,0).rgb);
            minimum=min(minimum,sampleValue);maximum=max(maximum,sampleValue);mean+=sampleValue;second+=sampleValue*sampleValue;
        }
        mean/=9.0;second/=9.0;
        float3 deviation=sqrt(max(second-mean*mean,(0.0).xxx));
        float3 lower=max(minimum,mean-deviation*1.25),upper=min(maximum,mean+deviation*1.25);
        float3 clipped=clamp(temporalYCoCg(history.rgb),lower,upper);
        float currentLuma=max(dot(current,float3(.2126,.7152,.0722)),.001);
        float historyLuma=max(dot(history.rgb,float3(.2126,.7152,.0722)),.001);
        float reactive=clamp(abs(currentLuma-historyLuma)/max(currentLuma,historyLuma),0.0,1.0);
        float pixels=length((velocity.xy-uJitterDelta)*uOutputSize);
        float stationaryWeight=uOutdoors!=0?.80:.72;
        float movingWeight=uOutdoors!=0?.35:.28;
        float weight=lerp(stationaryWeight,movingWeight,clamp(pixels*.20,0.0,1.0))*(1.0-reactive*.85)*history.a;
        return float4(lerp(current,max(temporalRgb(clipped),(0.0).xxx),weight),depth);
    }
    if(uPass==5) {
        float logarithm=0.0;
        for(int y=0;y<8;++y)for(int x=0;x<8;++x) {
            float3 color=uScene.SampleLevel(linearClamp,(float2(float(x),float(y))+.5)/8.0,0).rgb;
            logarithm+=log(max(dot(color,float3(.2126,.7152,.0722)),.0005));
        }
        float luminance=exp(logarithm/64.0);
        float target=clamp(.18/max(luminance,.025),.45,3.5);
        float previous=uExposure.SampleLevel(linearClamp,(.5).xx,0).r;
        float speed=target<previous?3.0:1.2;
        float exposure=uHistoryValid!=0?lerp(previous,target,1.0-exp(-uElapsed*speed)):target;
        return float4(exposure,luminance,0.0,1.0);
    }
    float4 center=uScene.SampleLevel(linearClamp,uv,0);
    float3 color=center.rgb;
    if(uCutscene!=0&&uFocusDistance>.1&&center.a<59999.0) {
        float focalLength=.050,aperture=uOutdoors!=0?5.6:8.0,sensor=.036;
        float sharpRange=max(.75,uFocusDistance*.18);
        float backgroundDistance=max(center.a-uFocusDistance-sharpRange,0.0);
        float coc=focalLength*focalLength/(aperture*max(uFocusDistance-focalLength,.001))*
            backgroundDistance/max(center.a,.05);
        float radius=clamp(coc*uOutputSize.x/sensor,0.0,uOutdoors!=0?3.0:1.5);
        float3 accumulated=color;float weightSum=1.0;
        if(radius>.7)for(int sampleIndex=0;sampleIndex<8;++sampleIndex) {
            float angle=(float(sampleIndex)+.5)*.78539816339;
            float4 sampleValue=uScene.SampleLevel(linearClamp,uv+float2(cos(angle),sin(angle))*radius/uOutputSize,0);
            float weight=sampleValue.a<center.a-max(.15,center.a*.03)?.1:1.0;
            accumulated+=sampleValue.rgb*weight;weightSum+=weight;
        }
        color=lerp(color,accumulated/weightSum,smoothstep(.7,2.0,radius));
    }
    float2 exposureSample=uExposure.SampleLevel(linearClamp,(.5).xx,0).rg;
    float4 fine=temporalBloomReduce(uv,1.15/ceil(uOutputSize*.5));
    float4 mediumGlow=uMetadata.SampleLevel(linearClamp,uv,0);
    float4 wide=uAtmosphere.SampleLevel(linearClamp,uv,0);
    float3 bloom=.42*fine.rgb+.34*mediumGlow.rgb+.24*wide.rgb;
    float localLuma=exp(.30*mediumGlow.a+.70*wide.a);
    float localExposure=clamp(pow(max(exposureSample.y,.001)/max(localLuma,.001),.12),.82,1.22);
    float bloomStrength=uOutdoors!=0?.21:.093;
    if(uUnderwater!=0)bloomStrength*=.55;
    color=(color*exposureSample.x+bloom*bloomStrength)*localExposure;
    color=clamp((color*(2.51*color+.03))/(color*(2.43*color+.59)+.14),0.0,1.0);
    return float4(color,1.0);
}

float PSUltraDepthCopy(FullscreenFragment input) : SV_Depth {
    uint width,height;uDepth.GetDimensions(width,height);
    float2 coordinate=uSceneRect.xy+input.uv*uSceneRect.zw;
    const int2 lastTexel=int2(width,height)-1;
    const int2 texel=clamp(int2(coordinate*float2(width,height)),int2(0,0),lastTexel);
    const float depth=uDepth.Load(int3(texel,0));
    return temporalIsFinite(depth)?saturate(depth):1.0;
}

