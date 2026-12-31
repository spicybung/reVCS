// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ShaderText.h"

#include <string>

inline const std::string AeroVolumeMediumStorage=VcsShaderText({
R"GLSL(
#define float2 vec2
#define float3 vec3
#define frac fract
#define lerp mix
)GLSL",
#include "revcs_volume_medium_literal.inc"
R"GLSL(
#undef lerp
#undef frac
#undef float3
#undef float2
)GLSL",
});
inline const char* const AeroVolumeMedium=AeroVolumeMediumStorage.c_str();

inline const std::string AeroLocalVolumeIntegrate = std::string("#version 120\n") +
    AeroVolumeMedium + R"GLSL(
uniform sampler2D sceneDepth;
uniform mat4 inverseProjection,eyeToWorld;
uniform int lightCount,highScattering;
uniform vec3 lightPosition[8],lightColor[8],lightRange[8],lightDirection[8];
uniform float worldPerEye;
varying vec2 uv;
void main() {
    float depth=texture2D(sceneDepth,uv).r;
    vec4 endpoint=inverseProjection*vec4(uv*2.0-1.0,depth*2.0-1.0,1.0);
    vec3 end=endpoint.xyz/max(endpoint.w,.0000001);
    float stop=length(end);
    if(stop<=.0001){gl_FragColor=vec4(0.0);return;}
    vec3 ray=end/stop;
    vec3 worldOrigin=eyeToWorld[3].xyz, worldRay=mat3(eyeToWorld)*ray;
    vec3 total=vec3(0.0);
    for(int light=0;light<8;++light) {
        if(light>=lightCount)break;
        vec3 lamp=lightPosition[light], axis=lightDirection[light];
        float radius=lightRange[light].x, cut=lightRange[light].y, first,last;
        if(cut < -1.0) {
            float glow=volumeTrace(ray,stop,lamp,axis,-1.0-cut,radius,worldPerEye,worldOrigin,worldRay);
            total+=max(lightColor[light],vec3(0.0))*glow;
            continue;
        }
        if(!volumeInterval(ray,stop,lamp,radius,axis,cut,first,last)) continue;
        float strength=clamp(lightRange[light].z,0.0,1.0);
        if(strength<=.0001)continue;
        bool interior=strength<.99;
        int steps=interior?(strength<=.10?3:4):8;
        float segment=(last-first)/float(steps);
        float opticalStep=.071*segment*worldPerEye*strength;
        float transmission=exp(-.015*first*worldPerEye);
        float scattered=0.0;
        for(int sampleIndex=0;sampleIndex<8;++sampleIndex) {
            if(sampleIndex>=steps)break;
            float t=first+(float(sampleIndex)+.5)*segment;
            vec3 delta=ray*t-lamp;
            float d=length(delta);
            float falloff=pow(max(1.0-d/radius,0.0),2.0);
            if(cut>=0.0) {
                float alignment=dot(delta/max(d,.00001),axis);
                falloff*=smoothstep(cut,cut+(1.0-cut)*.4,alignment);
            }
            vec3 world=worldOrigin+t*worldRay;
            float density=interior?.35+.65*volumeNoise(world*.22):volumeDensity(world);
            float loss=1.0-exp(-opticalStep*density);
            float lighting=1.0;
            if(highScattering!=0) {
                vec3 worldLight=(eyeToWorld*vec4(lamp,1.0)).xyz;
                float phase=volumePhase(dot(-ray,delta/max(d,.00001)));
                lighting=interior?min(phase,1.2)*exp(-.027*d*worldPerEye*density):
                    phase*volumeLightTransmission(world,worldLight,density);
            }
            scattered+=transmission*loss*falloff*lighting;
            transmission*=1.0-loss;
        }
        total+=max(lightColor[light],vec3(0.0))*scattered;
    }
    gl_FragColor=vec4(total,0.0);
}
)GLSL";

inline const std::string VehicleVolumeFragment = std::string("#version 120\n") +
    AeroVolumeMedium + R"GLSL(
uniform sampler2D sceneDepth,lampShadow;
uniform mat4 inverseProjection,eyeToWorld,eyeToShadow;
uniform vec3 lightPosition,lightDirection,lightColor;
uniform float range,cosOuter,intensity,worldPerEye;
uniform int highScattering;
varying vec2 uv;
void main(){
    float depth=texture2D(sceneDepth,uv).r;
    vec4 endpoint=inverseProjection*vec4(uv*2.0-1.0,depth*2.0-1.0,1.0);
    vec3 end=endpoint.xyz/max(endpoint.w,.0000001);
    float stop=length(end), first,last;
    if(stop<=.0001){gl_FragColor=vec4(0.0);return;}
    vec3 ray=end/stop, axis=normalize(lightDirection);
    if(!volumeInterval(ray,stop,lightPosition,range,axis,cosOuter,first,last)){
        gl_FragColor=vec4(0.0);return;
    }
    vec3 worldOrigin=eyeToWorld[3].xyz, worldRay=mat3(eyeToWorld)*ray;
    float segment=(last-first)/12.0, opticalStep=.071*segment*worldPerEye;
    float transmission=exp(-.015*first*worldPerEye), scattered=0.0;
    for(int i=0;i<12;i++){
        float t=first+(float(i)+.5)*segment;
        vec3 point=ray*t,delta=point-lightPosition;
        float d=length(delta), alignment=dot(delta/max(d,.00001),axis);
        float beam=smoothstep(cosOuter,cosOuter+(1.0-cosOuter)*.4,alignment);
        vec3 world=worldOrigin+t*worldRay;
        float density=volumeDensity(world);
        float loss=1.0-exp(-opticalStep*density);
        float lighting=1.0;
        if(highScattering!=0) {
            vec3 worldLight=(eyeToWorld*vec4(lightPosition,1.0)).xyz;
            lighting=volumePhase(dot(-ray,delta/max(d,.00001)))*volumeLightTransmission(world,worldLight,density);
        }
        vec4 projected=eyeToShadow*vec4(point,1.0);
        if(projected.w>0.0){
            vec3 coord=projected.xyz/projected.w*.5+.5;
            if(all(greaterThanEqual(coord,vec3(0.0)))&&all(lessThanEqual(coord,vec3(1.0)))){
                vec3 encoded=texture2D(lampShadow,coord.xy).rgb;
                float blocker=dot(encoded,vec3(1.0,1.0/255.0,1.0/65025.0));
                float visibility=step(coord.z-.002,blocker);
                float falloff=pow(max(1.0-d/range,0.0),2.0);
                scattered+=transmission*loss*beam*falloff*visibility*lighting;
            }
        }
        transmission*=1.0-loss;
    }
    gl_FragColor=vec4(lightColor*(intensity*scattered),0.0);
}
)GLSL";

inline constexpr const char* AeroVolumeComposite=R"GLSL(#version 120
uniform sampler2D volumeTexture,sceneDepth;
uniform vec3 volumeSize;
uniform mat4 inverseProjection;
varying vec2 uv;
float eyeDistance(float depth) {
    float z=depth*2.0-1.0;
    return abs((inverseProjection[2][2]*z+inverseProjection[3][2])/
        max(abs(inverseProjection[2][3]*z+inverseProjection[3][3]),.0000001));
}
void main() {
    vec2 grid=uv*volumeSize.xy-.5,base=floor(grid),blend=fract(grid);
    float reference=eyeDistance(texture2D(sceneDepth,uv).r);
    vec3 color=vec3(0.0);
    float sum=0.0;
    for(int i=0;i<4;++i) {
        vec2 offset=vec2(mod(float(i),2.0),floor(float(i)*.5));
        vec2 coord=(clamp(base+offset,vec2(0.0),volumeSize.xy-1.0)+.5)/volumeSize.xy;
        float neighbor=eyeDistance(texture2D(sceneDepth,coord).r);
        vec2 bilinear=mix(vec2(1.0)-blend,blend,offset);
        float weight=bilinear.x*bilinear.y*
            (1.0-smoothstep(.018,.09,abs(neighbor-reference)/max(reference,.001)));
        color+=texture2D(volumeTexture,coord).rgb*weight;
        sum+=weight;
    }
    gl_FragColor=vec4(color/max(sum,.00001),0.0);
}
)GLSL";
