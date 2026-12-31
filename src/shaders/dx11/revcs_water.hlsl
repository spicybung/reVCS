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

cbuffer WaterState : register(b0) {
    row_major float4x4 modelView : packoffset(c0);
    row_major float4x4 modelViewProjection : packoffset(c4);
    float4 frame : packoffset(c14);
    float4 skyHorizonFogStart : packoffset(c15);
    float4 skyZenithFogEnd : packoffset(c16);
    float4 skyLowerReaction : packoffset(c17);
    float4 sunDirection : packoffset(c18);
    float4 sunColorTexture : packoffset(c19);
    float4 fogColor : packoffset(c20);
    float4 cameraPositionSize : packoffset(c21);
    float4 reactionRegion : packoffset(c22);
    float4 reactionTexel : packoffset(c23);
    float4 moonDirectionVisibility : packoffset(c24);
    float4 moonColor : packoffset(c25);
    row_major float4x4 waterInverseViewProjection : packoffset(c26);
    float4 sceneViewport : packoffset(c30);
    float4 sceneTexelAvailable : packoffset(c31);
    row_major float4x4 waterReflectionMatrix : packoffset(c32);
    float4 waterReflectionParameters : packoffset(c36);
};
Texture2D<float4> waterTexture : register(t0);
SamplerState waterTextureSampler : register(s0);
Texture2D<float4> reactionTexture : register(t1);
SamplerState reactionTextureSampler : register(s1);
Texture2D<float4> spectrumTexture : register(t2);
SamplerState spectrumTextureSampler : register(s2);
Texture2D<float4> reflectionTexture : register(t3);
SamplerState reflectionTextureSampler : register(s3);

Texture2D<float4> poolEnvironment : register(t6);
SamplerState poolEnvironmentSampler : register(s6);
Texture2D<float4> sceneColour : register(t4);
Texture2D<float> sceneDepth : register(t5);
SamplerState sceneColourSampler : register(s4);
#include "revcs_water_optics.hlsli"

bool waterFloor(float2 pixel,float3 world,out float3 floorWorld) {
    floorWorld=world;
    if(any(pixel<sceneViewport.xy+.5)||any(pixel>sceneViewport.xy+sceneViewport.zw-.5))return false;
    float depth=sceneDepth.Load(int3(int2(pixel),0));
    if(depth>=1.0||depth<0.0)return false;
    float2 ndc=(pixel-sceneViewport.xy)/sceneViewport.zw*float2(2.0,-2.0)+float2(-1.0,1.0);
    float4 projected=mul(float4(ndc,ProjectionZ(depth),1.0),waterInverseViewProjection);
    if(abs(projected.w)<.000001)return false;
    floorWorld=projected.xyz/projected.w;
    float eyeDelta=mul(float4(floorWorld-world,0.0),modelView).z;
    float eyeScale=length(mul(float4(0.0,0.0,1.0,0.0),modelView).xyz);
    return eyeDelta<=.002*max(eyeScale,.0001);
}

struct WaterInput {
    float3 position : POSITION;
};
struct WaterOutput {
    float4 position : SV_Position;
    float3 world : TEXCOORD0;
    float3 eye : TEXCOORD1;
};
float waveHeight(float2 p) {
    float wind=saturate(frame.y),t=frame.x;
    return (.035+.080*wind)*sin(dot(p,float2(.095,.034))+t*.72)
         + (.026+.048*wind)*sin(dot(p,float2(-.041,.108))+t*.91+1.7)
         + (.070+.070*wind)*sin(dot(p,float2(.018,.011))+t*.31+.9)
         + (.055+.050*wind)*sin(dot(p,float2(-.013,.021))+t*.24+2.6);
}
float2 waveSlope(float2 p) {
    float wind=saturate(frame.y),t=frame.x;
    float2 s=(.035+.080*wind)*float2(.095,.034)*cos(dot(p,float2(.095,.034))+t*.72);
    s+=(.026+.048*wind)*float2(-.041,.108)*cos(dot(p,float2(-.041,.108))+t*.91+1.7);
    s+=(.070+.070*wind)*float2(.018,.011)*cos(dot(p,float2(.018,.011))+t*.31+.9);
    s+=(.055+.050*wind)*float2(-.013,.021)*cos(dot(p,float2(-.013,.021))+t*.24+2.6);
    return s;
}
WaterOutput VSWater(WaterInput input) {
    WaterOutput output;
    float4 world=float4(input.position,1.0);
    if(waterReflectionParameters.z<.5)
        world.z+=waveHeight(world.xy)*lerp(1.0,.28,saturate(reactionTexel.w));
    output.world=world.xyz;
    output.eye=mul(world,modelView).xyz;
    output.position=mul(world,modelViewProjection);
    output.position.z=ClipZ(output.position.z,output.position.w);
    return output;
}
float3 waterDirection(float3 value,float3 fallback) {
    float squared=dot(value,value);
    return squared>.00000001?value*rsqrt(squared):fallback;
}
float waterGlint(float3 normal,float3 view,float3 light,float roughness) {
    float nDotV=saturate(dot(normal,view));
    float nDotL=saturate(dot(normal,light));
    if(nDotV<=.0001||nDotL<=.0001)return 0.0;
    float3 halfway=waterDirection(view+light,normal);
    float nDotH=saturate(dot(normal,halfway));
    float vDotH=saturate(dot(view,halfway));
    float a=roughness*roughness;
    float a2=a*a;
    float denominator=nDotH*nDotH*(a2-1.0)+1.0;
    float distribution=a2/(3.14159265*max(denominator*denominator,.000001));
    float k=(roughness+1.0)*(roughness+1.0)*.125;
    float masking=nDotV/(nDotV*(1.0-k)+k)*nDotL/(nDotL*(1.0-k)+k);
    float grazing=1.0-vDotH;
    float fresnel=.02+.98*grazing*grazing*grazing*grazing*grazing;
    return distribution*masking*fresnel/(4.0*nDotV);
}
float3 reactionValues(float2 p) {
    if(skyLowerReaction.w<.5)return float3(0,0,0);
    float2 uv=(p-reactionRegion.xy)*reactionRegion.z+reactionTexel.xy*.5;
    if(uv.x<=.015||uv.y<=.015||uv.x>=.985||uv.y>=.985)return float3(0,0,0);
    float center=(reactionTexture.SampleLevel(reactionTextureSampler,uv,0).r*255.0-128.0)/127.0;
    float dx=reactionTexture.SampleLevel(reactionTextureSampler,uv+float2(reactionTexel.x,0),0).r
           -reactionTexture.SampleLevel(reactionTextureSampler,uv-float2(reactionTexel.x,0),0).r;
    float dy=reactionTexture.SampleLevel(reactionTextureSampler,uv+float2(0,reactionTexel.y),0).r
           -reactionTexture.SampleLevel(reactionTextureSampler,uv-float2(0,reactionTexel.y),0).r;
    return float3(center,dx*(255.0/127.0),dy*(255.0/127.0));
}
float4 PSWater(WaterOutput input) : SV_Target {
    float2 p=input.world.xy;
    float wind=saturate(frame.y),rain=saturate(frame.z),t=frame.x;
    float4 pixelAxes=float4(ddx(p),ddy(p));
    float pixelFootprint=max(length(pixelAxes.xy),length(pixelAxes.zw));
    float2 slope=waveSlope(p);
    slope+=float2(.034*cos(dot(p,float2(.37,.18))+t*1.7),
                  .028*cos(dot(p,float2(-.17,.44))-t*1.31))*(.28+.72*wind);
    slope+=float2(.015*cos(dot(p,float2(.93,-.71))+t*2.2),
                  .019*cos(dot(p,float2(-.68,-.95))+t*1.8))*(.25+.75*wind);
    if(reactionRegion.w>.5&&reactionTexel.z>=.5) {
        float distanceToCamera=length(cameraPositionSize.xyz-input.world);
        float fineDetail=1.0-smoothstep(18.0,65.0,distanceToCamera);
        slope+=fineDetail*(.30+.70*wind)*(
            float2(1.61,.87)*.009*cos(dot(p,float2(1.61,.87))+t*2.65)
           +float2(-1.28,1.93)*.007*cos(dot(p,float2(-1.28,1.93))-t*3.12)
           +float2(3.47,-2.19)*.0025*cos(dot(p,float2(3.47,-2.19))+t*4.31));
    }
    slope+=rain*.012*float2(cos(dot(p,float2(1.73,-1.29))+t*5.2),
                             cos(dot(p,float2(-2.01,-1.54))-t*4.6));
    float3 reaction=reactionValues(p);
    slope+=reaction.yz*.65;
    float4 spectrum=float4(0.0,0.0,1.0,0.0);
    if(fogColor.w>.5) {
        spectrum=spectrumTexture.SampleLevel(spectrumTextureSampler,p/96.0+.5/32.0,0);
        spectrum.xy=(spectrum.xy*255.0-128.0)/127.0;
        spectrum.z*=2.0;
        slope+=spectrum.xy;
    }
    float2 detailPoint=p;
    float3 covariance=float3(0,0,0);
    float2 sunRipple=float2(0,0);
    float crestPhase=0.0;
    if(reactionRegion.w>.5&&reactionTexel.z<.5) {
        float4 flow=waterNoiseMotion(p,t,wind,rain,pixelFootprint);
        detailPoint+=flow.zw;
        slope+=flow.xy+waterWindRipples(p,detailPoint,t,wind,rain,pixelAxes,covariance,crestPhase);
    }
    if(waterReflectionParameters.z>.5)slope*=.66;
    float waterRoughness=waterGlintRoughness(max(wind,rain),ddx(slope),ddy(slope),covariance.x+covariance.z);
    if(reactionRegion.w>.5&&reactionTexel.z<.5&&frame.w>0.0) {
        covariance+=(waterOuterProduct(ddx(slope))+waterOuterProduct(ddy(slope)))*(1.0/12.0);
        sunRipple=waterSunRipples(p+(detailPoint-p)*.39,t,max(wind,rain),pixelAxes,covariance);
    }
    float3 n=normalize(float3(-slope,1.0));
    float3 v=waterDirection(cameraPositionSize.xyz-input.world,float3(0,0,1));
    if(v.z<0)n=-n;
    float fresnel=.02+.98*pow(1-saturate(dot(n,v)),5);
    float3 reflection=reflect(-v,n);
    float3 sky=lerp(skyHorizonFogStart.rgb,skyZenithFogEnd.rgb,smoothstep(0.0,1.0,reflection.z));
    float3 lower=lerp(skyHorizonFogStart.rgb,skyLowerReaction.rgb,smoothstep(0.0,.65,-reflection.z));
    float3 environment=lerp(lower,sky,smoothstep(-.12,.14,reflection.z));
    // # A raised pool cannot use a reflection projected from sea level.
    const bool pool=waterReflectionParameters.z>.5;
    if(pool&&waterReflectionParameters.w>.5&&v.z>=0.0)
        environment=poolEnvironment.SampleLevel(poolEnvironmentSampler,ultraProbeUv(reflection),0).rgb;
    if(reactionRegion.w>.5&&waterReflectionParameters.x>.5&&v.z>=0.0&&
        abs(input.world.z-waterReflectionParameters.y)<(pool?.10:2.0)) {
        float4 projected=mul(float4(input.world,1.0),waterReflectionMatrix);
        float2 reflectedUv=projected.xy/max(projected.w,.0001)*float2(.5,-.5)+.5;
        reflectedUv+=mul(n,(float3x3)modelView).xy*float2(.012,-.012);
        float2 edge=min(reflectedUv,1.0-reflectedUv);
        float valid=step(.001,projected.w)*smoothstep(.0,.035,min(edge.x,edge.y));
        environment=lerp(environment,reflectionTexture.SampleLevel(reflectionTextureSampler,saturate(reflectedUv),0).rgb,valid);
    }
    float3 detail=float3(.5,.5,.5);
    if(sunColorTexture.w>.5) {
        detail=waterTexture.Sample(waterTextureSampler,detailPoint*.028+t*float2(.0042,.0029)).rgb*.48;
        detail+=waterTexture.Sample(waterTextureSampler,float2(dot(detailPoint,float2(.0211,.0174)),dot(detailPoint,float2(-.0174,.0211)))
                      +t*float2(-.0025,.0036)).rgb*.32;
        detail+=waterTexture.Sample(waterTextureSampler,float2(dot(detailPoint,float2(.0487,-.0196)),dot(detailPoint,float2(.0196,.0487)))
                      +t*float2(.0017,-.0021)).rgb*.20;
    }
    float3 ambient=max(.055*skyZenithFogEnd.rgb+.085*skyHorizonFogStart.rgb,float3(.01,.01,.01));
    float3 body=ambient*float3(.50,1.02,.88)*(.7+dot(detail,float3(.16,.28,.10)));
    body=lerp(body,skyLowerReaction.rgb*.23,saturate(rain*.36));
    if(skyLowerReaction.w>.5||reactionRegion.w>.5) {
        float daylight=smoothstep(.08,.65,frame.w)*(1.0-.65*rain);
        body=lerp(body,float3(.025,.34,.31)*(.8+dot(detail,float3(.10,.15,.05))),daylight*.72);
    }
    float reflectionWeight=saturate(.12+fresnel*.85);
    if(reactionRegion.w>.5&&reactionTexel.z<.5&&v.z>=0.0)
    {
        // Preserve the water column at grazing angles, including bright sunset skies.
        float skyEnergy=max(environment.r,max(environment.g,environment.b));
        float limit=lerp(.56,.32,smoothstep(.18,.95,skyEnergy));
        reflectionWeight=fresnel/(1.0+fresnel*(1.0/limit-1.0));
        float ambientLight=dot(ambient,float3(.2126,.7152,.0722));
        body=max(body,ambientLight*float3(.12,.92,1.08)*(.75+.5*detail.g));
    }
    float3 color=lerp(body,environment,reflectionWeight);
    float3 light=waterDirection(sunDirection.xyz,float3(0,0,1));
    float3 halfDirection=waterDirection(light+v,n);
    float ndh=saturate(dot(n,halfDirection));
    float sharp=pow(ndh,lerp(240.0,65.0,max(wind,rain)));
    float broad=pow(ndh,lerp(46.0,18.0,max(wind,rain)));
    float3 moonLight=waterDirection(moonDirectionVisibility.xyz,float3(0,0,1));
    float3 moonHalf=waterDirection(moonLight+v,n);
    float moonNdh=saturate(dot(n,moonHalf));
    float foam=0.0;
    bool sceneComposite=false;
    if(reactionRegion.w>.5&&reactionTexel.z<.5&&v.z>=0.0) {
        float path=sceneTexelAvailable.z>.5?60.0:12.0;
        float shoreDepth=2.0;
        float2 samplePixel=input.position.xy;
        float3 floorWorld;
        if(sceneTexelAvailable.z>.5&&waterFloor(samplePixel,input.world,floorWorld)) {
            sceneComposite=true;
            shoreDepth=input.world.z-floorWorld.z;
            path=min(distance(floorWorld,input.world),60.0);
            float2 viewportUv=(samplePixel-sceneViewport.xy)/sceneViewport.zw;
            float2 edge=min(viewportUv,1.0-viewportUv);
            float distortion=((1.0-exp(-path*.22))*.018+waterMeniscus(shoreDepth)*.003)*
                smoothstep(0.0,.045,min(edge.x,edge.y));
            float3 eyeNormal=normalize(mul(n,(float3x3)modelView));
            float2 shifted=samplePixel+eyeNormal.xy*float2(1.0,-1.0)*distortion*sceneViewport.zw;
            float3 shiftedFloor;
            if(waterFloor(shifted,input.world,shiftedFloor)&&dot(shiftedFloor-input.world,n)<-.01) {
                samplePixel=shifted;
                if(sceneTexelAvailable.w>.5)floorWorld=shiftedFloor;
                path=min(distance(shiftedFloor,input.world),60.0);
            }
        }
        float3 transmission=waterTransmission(path);
        float3 solar=sunColorTexture.rgb*frame.w;
        float3 lunar=moonColor.rgb*moonDirectionVisibility.w;
        float2 reactionUv=(p-reactionRegion.xy)*reactionRegion.z+reactionTexel.xy*.5;
        foam=waterSurfaceFoam(p,t,max(wind,.72*rain),shoreDepth,reaction,reactionUv,
            pixelFootprint,crestPhase,spectrum.z,sunColorTexture.w>.5?detail.g:.725);
        if(sceneComposite) {
            float3 behind=sceneColour.SampleLevel(sceneColourSampler,samplePixel*sceneTexelAvailable.xy,0).rgb;
            float caustics=waterCausticIntensity(floorWorld.xy,t,max(shoreDepth,0.0),light,pixelFootprint);
            behind*=1.0+(caustics-1.0)*frame.w;
            if(sceneTexelAvailable.w>.5&&floorWorld.z<input.world.z-.25) {
                float3 right,below;
                if(waterFloor(samplePixel+float2(1,0),input.world,right)&&
                   waterFloor(samplePixel+float2(0,1),input.world,below)) {
                    float3 dx=right-floorWorld,dy=below-floorWorld;
                    float3 normal=cross(dx,dy);
                    float up=abs(normal.z)/max(length(normal),.000001);
                    float footprint=max(length(dx),length(dy));
                    float mask=smoothstep(.65,.93,up)*smoothstep(.25,1.4,input.world.z-floorWorld.z);
                    behind+=halloweenFloorLight(floorWorld.xy,t,footprint)*mask;
                }
            }
            color+=(1.0-reflectionWeight)*transmission*(behind-body);
        }
        color+=(1.0-reflectionWeight)*waterScatter(transmission,v,light,solar,moonLight,lunar);
        color+=sunColorTexture.rgb*waterSunGlint(slope+sunRipple,v,light,max(wind,rain),covariance)*frame.w;
        color+=moonColor.rgb*waterGlint(n,v,moonLight,waterRoughness)*moonDirectionVisibility.w*.75;
        if(pool)foam*=lerp(.3,.85,1-smoothstep(.0,.3,abs(shoreDepth)));
        float3 foamLight=waterFoamRadiance(skyHorizonFogStart.rgb,skyZenithFogEnd.rgb,
            solar*saturate(light.z),lunar*saturate(moonLight.z));
        float3 filmTint=waterFilmTint(p,t,saturate(dot(n,v)),foam,max(wind,rain),pixelFootprint);
        color=lerp(color,foamLight*filmTint,foam);
    } else if(reactionRegion.w>.5&&reactionTexel.z<.5&&v.z<0.0) {
        fresnel=waterUnderwaterFresnel(saturate(dot(n,v)));
        float3 transmitted=refract(-v,n,1.33333333);
        float3 window=lerp(skyHorizonFogStart.rgb,skyZenithFogEnd.rgb,smoothstep(.0,1.0,transmitted.z));
        window+=sunColorTexture.rgb*frame.w*pow(saturate(dot(transmitted,light)),512.0);
        color=lerp(window,body*1.8+skyLowerReaction.rgb*.08,fresnel);
    } else {
        color+=sunColorTexture.rgb*(sharp*1.22+broad*.14)*saturate(light.z)*frame.w;
        color+=moonColor.rgb*(pow(moonNdh,lerp(200.0,55.0,max(wind,rain)))*.75+
                             pow(moonNdh,lerp(40.0,16.0,max(wind,rain)))*.10)*
                             saturate(moonLight.z)*moonDirectionVisibility.w;
    }
    color+=abs(reaction.x)*.075*lerp(float3(.22,.42,.45),skyHorizonFogStart.rgb,.45);
    if(reactionTexel.z>.5) {
        float veins=.5+.5*sin(p.x*.31+sin(p.y*.18-t*.23)*2.0+t*.42)*cos(p.y*.27-t*.31);
        float hot=smoothstep(.48,.86,veins);
        color=lerp(float3(.20,.012,.003),float3(.95,.22,.012),hot);
        if(reactionRegion.w>.5) {
            color=lavaSurface(p,t,pixelFootprint);
        } else if(reactionTexel.w>.5) {
            float2 flow=p*.11+float2(t*.018,-t*.013);
            float crust=sin(flow.x+1.4*sin(flow.y*.7))*cos(flow.y+sin(flow.x*.6));
            float fissure=1.0-smoothstep(.045,.16,abs(crust));
            float turbulence=.5+.5*sin(flow.x*4.1+t*.22)*sin(flow.y*3.7-t*.19);
            color=lerp(lerp(float3(.095,.006,.002),float3(.29,.025,.003),turbulence),
                lerp(float3(.85,.065,.002),float3(1.35,.43,.025),turbulence),fissure);
        }
    }
    float fog=smoothstep(skyHorizonFogStart.w,max(skyHorizonFogStart.w+.001,skyZenithFogEnd.w),length(input.eye));
    color=lerp(color,fogColor.rgb,fog);
    float alpha=saturate(.84+fresnel*.13);
    if(skyLowerReaction.w>.5) {
        alpha=lerp(.38,.88,fresnel);
        if(v.z<0.0)alpha=max(alpha,.78);
        alpha=lerp(alpha,1.0,fog);
    }
    alpha=lerp(alpha,1.0,foam);
    if(reactionRegion.w>.5&&reactionTexel.z<.5&&v.z<0.0)alpha=1.0;
    if((sceneTexelAvailable.z>.5&&reactionRegion.w>.5&&v.z>=0.0)||reactionTexel.z>.5)alpha=1.0;
    return float4(reactionRegion.w>.5?max(color,0):saturate(color),alpha);
}
