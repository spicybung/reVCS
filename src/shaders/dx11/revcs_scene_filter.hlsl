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

Texture2D<float4> scene : register(t0);
Texture2D<float4> second : register(t1);
SamplerState linearClamp : register(s0);
cbuffer FilterState : register(b0) {
    float4 sourceTexel; // texel dimensions, mode, history opacity
    float4 sourceTransform;
    float4 sourceBounds;
    float4 parameters;
    float4 colorGain;
    float4 lavaFog;
    row_major float4x4 waterInverseViewProjection;
    float4 waterCamera; // world position, High optics enabled
    float4 waterExtinction; // RGB extinction, volume count
    float4 waterSunDirection,waterSunRadiance,waterMoonDirection,waterMoonRadiance;
    float4 waterRectangle[16];
    float4 waterHeights[16];
};

float4 sampleScene(float2 uv) {
    return scene.SampleLevel(linearClamp, clamp(uv, sourceBounds.xy, sourceBounds.zw),0);
}
float4 fxaa(float2 coordinate) {
    float2 uv = coordinate * sourceTransform.xy + sourceTransform.zw;
    float3 weights = float3(.299, .587, .114);
    float4 center = sampleScene(uv);
    float3 northwest = sampleScene(uv + float2(-1, -1) * sourceTexel.xy).rgb;
    float3 northeast = sampleScene(uv + float2( 1, -1) * sourceTexel.xy).rgb;
    float3 southwest = sampleScene(uv + float2(-1,  1) * sourceTexel.xy).rgb;
    float3 southeast = sampleScene(uv + float2( 1,  1) * sourceTexel.xy).rgb;
    float middle = dot(center.rgb, weights);
    float nw = dot(northwest, weights), ne = dot(northeast, weights);
    float sw = dot(southwest, weights), se = dot(southeast, weights);
    float low = min(middle, min(min(nw, ne), min(sw, se)));
    float high = max(middle, max(max(nw, ne), max(sw, se)));
    if (high - low < max(1.0 / 32.0, high / 8.0)) return center;
    float2 direction = float2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    float reduce = max((nw + ne + sw + se) / 32.0, 1.0 / 128.0);
    direction /= min(abs(direction.x), abs(direction.y)) + reduce;
    direction = clamp(direction, -8.0, 8.0) * sourceTexel.xy;
    float3 a = .5 * (sampleScene(uv - direction / 6.0).rgb + sampleScene(uv + direction / 6.0).rgb);
    float3 b = .5 * a + .25 * (sampleScene(uv - direction * .5).rgb + sampleScene(uv + direction * .5).rgb);
    float value = dot(b, weights);
    return float4(value < low || value > high ? a : b, center.a);
}


#include "revcs_water_optics.hlsli"
float3 underwaterWorld(float2 uv,float depth) {
    float4 position=mul(float4(uv*float2(2.0,-2.0)+float2(-1.0,1.0),ProjectionZ(depth),1.0),waterInverseViewProjection);
    return position.xyz/position.w;
}
float underwaterPath(float3 endpoint) {
    float3 direction=endpoint-waterCamera.xyz;
    float3 reciprocal=1.0/(sign(direction)*max(abs(direction),.000001)+float3(direction.x==0,direction.y==0,direction.z==0)*.000001);
    float covered=0;
    for(int index=0;index<16;++index) {
        if(index>=int(waterExtinction.w))break;
        float4 rectangle=waterRectangle[index];
        float3 lower=float3(rectangle.x,rectangle.z,waterHeights[index].y);
        float3 upper=float3(rectangle.y,rectangle.w,waterHeights[index].x);
        float3 first=(lower-waterCamera.xyz)*reciprocal,last=(upper-waterCamera.xyz)*reciprocal;
        float3 nearPoint=min(first,last),farPoint=max(first,last);
        float enter=max(.0,max(nearPoint.x,max(nearPoint.y,nearPoint.z)));
        float leave=min(1.0,min(farPoint.x,min(farPoint.y,farPoint.z)));
        covered+=max(.0,leave-enter);
    }
    return min(covered,1.0)*length(direction);
}
float4 underwaterHigh(float2 uv) {
    float2 sceneUv=uv*sourceTransform.xy+sourceTransform.zw;
    float depth=second.SampleLevel(linearClamp,sceneUv,0).r;
    float3 endpoint=underwaterWorld(uv,depth);
    float3 floorNormal=cross(ddx(endpoint),ddy(endpoint));
    float footprint=max(length(ddx(endpoint.xy)),length(ddy(endpoint.xy)));
    float path=underwaterPath(endpoint);
    float wet=1.0-exp(-path*.16);
    float ripple=sin(uv.y*17.92+parameters.x*1.5)*(4.0/640.0)*parameters.y*wet;
    float2 shifted=clamp(uv+float2(ripple,0),float2(parameters.z*.5,0),float2(1.0-parameters.z*.5,1));
    float shiftedDepth=second.SampleLevel(linearClamp,shifted*sourceTransform.xy+sourceTransform.zw,0).r;
    float shiftedPath=underwaterPath(underwaterWorld(shifted,shiftedDepth));
    if(abs(shiftedPath-path)>max(1.0,path*.2))shifted=uv;
    float4 source=sampleScene(shifted*sourceTransform.xy+sourceTransform.zw);
    float3 transmission=exp(-waterExtinction.xyz*path);
    float3 color=source.rgb*lerp(float3(1,1,1),colorGain.rgb,wet)*lerp(1.0,parameters.w,parameters.y);
    float3 result=color*transmission+lavaFog.rgb*(1.0-transmission);
    float surface=waterCamera.z,endpointDepth=0,submergedDepth=0;
    for(int index=0;index<16;++index) {
        if(index>=int(waterExtinction.w))break;
        float4 rectangle=waterRectangle[index];
        if(waterCamera.x>=rectangle.x&&waterCamera.x<=rectangle.y&&waterCamera.y>=rectangle.z&&waterCamera.y<=rectangle.w)
            surface=waterHeights[index].x;
        if(endpoint.x>=rectangle.x&&endpoint.x<=rectangle.y&&endpoint.y>=rectangle.z&&endpoint.y<=rectangle.w)
        {
            float level=waterHeights[index].x-endpoint.z;
            endpointDepth=max(endpointDepth,level);
            if(endpoint.z>=waterHeights[index].y)submergedDepth=max(submergedDepth,level);
        }
    }
    if(depth<1.0&&endpointDepth>0) {
        float caustics=waterCausticIntensity(endpoint.xy,parameters.x,endpointDepth,waterSunDirection.xyz,footprint);
        result+=color*transmission*(caustics-1.0)*min(length(waterSunRadiance.xyz),1.0);
        if(waterSunDirection.w>.5&&submergedDepth>.25) {
            float up=abs(floorNormal.z)/max(length(floorNormal),.000001);
            float mask=smoothstep(.65,.93,up)*smoothstep(.25,1.4,submergedDepth);
            result+=halloweenFloorLight(endpoint.xy,parameters.x,footprint)*mask*transmission;
        }
    }
    result+=waterVolumeRadiance(waterCamera.xyz,endpoint,path,surface,parameters.x,
        waterSunDirection.xyz,waterSunRadiance.xyz,waterMoonDirection.xyz,waterMoonRadiance.xyz);
    return float4(result,source.a);
}

float4 underwaterLegacy(float2 uv) {
 float rasterY=uv.y*448.0,strip=floor(rasterY/24.0)*24.0;
 float wave=lerp(sin(strip*.04+parameters.x*1.5),sin((strip+24.0)*.04+parameters.x*1.5),frac(rasterY/24.0));
 float2 displacement=float2(wave*(4.0/640.0),0.0);
 float moltenFlow=0.0;
 if(lavaFog.a>0.0) {
  float2 flow=uv*float2(7.0,5.0);
  float first=sin(flow.x+1.2*sin(flow.y*.8-parameters.x*.24)+parameters.x*.18);
  float second=cos(flow.y+sin(flow.x*.65+parameters.x*.16)-parameters.x*.21);
  moltenFlow=.5+.5*first*second;
  displacement=float2(first*.0035,second*.0025);
 }
 uv.x=clamp(uv.x+displacement.x*parameters.y,parameters.z*.5,1.0-parameters.z*.5);
 uv.y=saturate(uv.y+displacement.y*parameters.y);
 float4 color=sampleScene(uv*sourceTransform.xy+sourceTransform.zw);
 color.rgb*=lerp(float3(1,1,1),colorGain.rgb,parameters.y);
 color.rgb*=parameters.w;
 color.rgb=lerp(color.rgb,lavaFog.rgb,lavaFog.a*parameters.y);
 if(lavaFog.a>0.0)color.rgb+=float3(.10,.017,.0015)*moltenFlow*parameters.y;
 return color;
}

float4 underwater(float2 uv) {
 float4 result=0;
 if(waterCamera.w>.5)result=underwaterHigh(uv);
 else result=underwaterLegacy(uv);
 return result;
}

float hazeDistanceFade(float depth) {
    float metres=colorGain.x/max(colorGain.y-depth,1e-7);
    return smoothstep(55.0,145.0,metres);
}

float4 heatHaze(float2 uv) {
    float2 position=clamp(uv*sourceTransform.xy+sourceTransform.zw,sourceBounds.xy,sourceBounds.zw);
    int3 pixel=int3(position/sourceTexel.xy,0);
    float4 center=scene.Load(pixel);
    // The shared wave uses a bottom-up horizon. D3D screen coordinates run down.
    float h=1.0-uv.y-parameters.w-colorGain.z*(uv.x-.5);
    float envelope=1.0-smoothstep(.035,.235,abs(h));
    if(envelope<=0.0)return center;
    float depth=second.Load(pixel).r;
    float fade=hazeDistanceFade(depth);
    float strength=parameters.x*envelope*fade;
    if(strength<=0.0)return center;

    float w=(uv.x-.5)*colorGain.w;
    float t=parameters.y;
    float a=sin(16.0*w+95.0*h-3.1*t+1.1*sin(8.0*w+21.0*h-parameters.z*t));
    float b=sin(33.0*w-147.0*h+4.7*t+1.4*sin(43.0*h+1.6*t));
    float c=cos(9.0*w+218.0*h-6.2*t+.75*a);
    float2 offset=strength*float2((.00048*a+.00032*b)/colorGain.w,-(.00142*a+.00087*b+.00055*c));
    offset*=sourceTransform.xy;

    // Match the bilinear color footprint so even one foreground tap blocks the warp.
    float2 shifted=clamp(position+offset,sourceBounds.xy,sourceBounds.zw);
    float4 taps=second.GatherRed(linearClamp,shifted);
    float nearest=min(min(taps.x,taps.y),min(taps.z,taps.w));
    if(min(depth,nearest)>=1.0)return center;
    float low=min(depth,nearest);
    float high=max(depth,max(max(taps.x,taps.y),max(taps.z,taps.w)));
    float edge=smoothstep(.08,.34,(high-low)/max(colorGain.y-low,1e-7));
    if(edge>0.0) {
        shifted=clamp(position+offset*(1.0+.2*edge),sourceBounds.xy,sourceBounds.zw);
        taps=second.GatherRed(linearClamp,shifted);
        nearest=min(min(taps.x,taps.y),min(taps.z,taps.w));
        if(min(depth,nearest)>=1.0)return center;
    }
    // # A wave can step over a thin foreground edge even when both endpoints are distant.
    float2 travel=abs(shifted-position)/sourceTexel.xy;
    if(max(travel.x,travel.y)>1.0) {
        float4 halfway=second.GatherRed(linearClamp,(position+shifted)*.5);
        nearest=min(nearest,min(min(halfway.x,halfway.y),min(halfway.z,halfway.w)));
    }
    // Only attenuate again if the displaced footprint is closer than the center.
    float guard=min(1.0,hazeDistanceFade(nearest)/fade);
    return float4(lerp(center.rgb,sampleScene(shifted).rgb,guard),center.a);
}

float3 bytesAt(float2 position) {
    return floor(scene.SampleLevel(linearClamp,position,0).rgb*255.0+0.0001);
}

float4 ps2Filter(float2 uv) {
    float2 captureUv=clamp(uv*sourceTransform.xy+sourceTransform.zw,sourceBounds.xy,sourceBounds.zw);
    float4 originalSample=second.SampleLevel(linearClamp,captureUv,0);
    float3 original=floor(originalSample.rgb*255.0+0.0001);
    float3 color;
    float operation=parameters.x;
    if(operation==0.0) {
        color=max(bytesAt(captureUv)-floor(255.0*parameters.y/128.0),0.0);
    } else if(operation==1.0 || operation==2.0) {
        float2 stepSize=float2(1.0/256.0,1.0/256.0);
        float2 a=operation==1.0?float2(-1.0,0.0):float2(-1.0,-1.0);
        float2 b=operation==1.0?float2(1.0,0.0):float2(1.0,-1.0);
        float2 c=operation==1.0?float2(0.0,-1.0):float2(-1.0,1.0);
        float2 d=operation==1.0?float2(0.0,1.0):float2(1.0,1.0);
        color=floor(bytesAt(uv+a*stepSize)*(19.0/128.0))
             +floor(bytesAt(uv+b*stepSize)*(19.0/128.0))
             +floor(bytesAt(uv+c*stepSize)*(19.0/128.0))
             +floor(bytesAt(uv+d*stepSize)*(19.0/128.0));
    } else if(operation==3.0) {
        color=original+floor(bytesAt(uv)*(parameters.y/128.0));
    } else if(operation==4.0) {
        color=original;
        float2 shifted=float2((uv.x-parameters.y)/(1.0-parameters.y),uv.y);
        if(uv.x>=parameters.y)
            color+=floor((floor(bytesAt(shifted)*(127.0/128.0))-color)*(parameters.w/128.0));
        shifted.y=(uv.y-parameters.z)/(1.0-parameters.z);
        if(uv.x>=parameters.y && uv.y>=parameters.z)
            color+=floor((floor(bytesAt(shifted)*(127.0/128.0))-color)*(parameters.w/128.0));
        shifted.x=uv.x;
        if(uv.y>=parameters.z)
            color+=floor((floor(bytesAt(shifted)*(127.0/128.0))-color)*(parameters.w/128.0));
        color+=floor(bytesAt(uv)*colorGain.xyz/128.0);
    } else {
        color=floor(bytesAt(captureUv)*(127.0/128.0));
    }
    return float4(clamp(color,0.0,255.0)/255.0,originalSample.a);
}

// Mode 6 uses the filter matrix for the inverse projection alone. Keep all
// depth taps on pixel centres inside this camera's viewport.
float3 contactPosition(float2 pixel) {
    float2 uv=(pixel*sourceTexel.xy-sourceTransform.zw)/sourceTransform.xy;
    float depth=second.Load(int3(pixel,0)).r;
    float4 p=mul(float4(2*uv.x-1,1-2*uv.y,ProjectionZ(depth),1),waterInverseViewProjection);
    return p.xyz/max(p.w,1.e-7);
}

float4 contactOcclusion(float2 pixel) {
    float4 color=scene.Load(int3(pixel,0));
    if(second.Load(int3(pixel,0)).r>=.999999)return color;
    float2 lo=floor(sourceBounds.xy/sourceTexel.xy)+.5;
    float2 hi=floor(sourceBounds.zw/sourceTexel.xy)+.5;
    float3 eye=contactPosition(pixel);
    float radius=parameters.z;
    float projected=radius*parameters.w/max(abs(eye.z),radius);
    if(projected<1.5)return color;
    float3 dx0=eye-contactPosition(max(lo,pixel-float2(1,0)));
    float3 dx1=contactPosition(min(hi,pixel+float2(1,0)))-eye;
    float3 dy0=eye-contactPosition(max(lo,pixel-float2(0,1)));
    float3 dy1=contactPosition(min(hi,pixel+float2(0,1)))-eye;
    float3 dx=abs(dx0.z)<abs(dx1.z)?dx0:dx1;
    float3 dy=abs(dy0.z)<abs(dy1.z)?dy0:dy1;
    float3 normal=VcsSurfaceNormal(dy,dx,float3(0,0,1));
    float occlusion=0;
    uint directions=parameters.y>5?6u:4u;
    [loop] for(uint i=0;i<directions;++i) {
        float angle=i*6.2831853/directions;
        float2 axis=float2(cos(angle),sin(angle))*min(projected,48);
        [unroll] for(uint ring=1;ring<=2;++ring) {
            float2 tap=pixel+round(axis*(ring==1?.25:.75));
            if(any(tap<lo)||any(tap>hi))continue;
            float3 delta=contactPosition(tap)-eye;
            float squared=dot(delta,delta);
            if(squared<radius*radius*.000225||squared>=radius*radius)continue;
            float distanceToTap=sqrt(squared);
            float horizon=max(0,dot(delta,normal)/distanceToTap-.08);
            occlusion+=horizon*(1-distanceToTap/radius);
        }
    }
    float strength=parameters.x*smoothstep(1.5,4,projected);
    color.rgb*=1-strength*saturate(1.5*occlusion/directions);
    return color;
}

float4 PSSceneFilter(float4 pixelPosition : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
    // # The PS2 glow copies use smaller targets. The triangle covers each one from edge to edge.
    if(sourceTexel.z<.5)return fxaa(uv);
    if(sourceTexel.z<1.5){
        float2 pos=clamp(uv*sourceTransform.xy+sourceTransform.zw,sourceBounds.xy,sourceBounds.zw);
        float4 current=sampleScene(pos);
        return float4(lerp(current.rgb,second.SampleLevel(linearClamp,pos,0).rgb,sourceTexel.w),current.a);
    }
    if(sourceTexel.z<2.5)return underwater(uv);
    if(sourceTexel.z<3.5)return ps2Filter(uv);
    [branch] if(sourceTexel.z>5.5)return contactOcclusion(pixelPosition.xy);
    if(sourceTexel.z>4.5) {
        float2 ray=uv-float2(.5,.47);
        float peripheral=smoothstep(.29,1.12,length(ray*2));
        float amount=peripheral*sourceTexel.w;
        float2 pos=uv*sourceTransform.xy+sourceTransform.zw;
        float4 center=sampleScene(pos);
        if(amount<.002)return center;
        float2 trail=ray*sourceTransform.xy*(.008*amount);
        float3 sum=center.rgb*6;
        [unroll] for(int tap=1;tap<=5;++tap)
            sum+=sampleScene(pos-trail*tap).rgb*(6-tap);
        return float4(sum*((1-.095*amount)/21),center.a);
    }
    return heatHaze(uv);
}
