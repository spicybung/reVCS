// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string>
#include "ShaderSources.h"

namespace VcsPalmDetail {
inline constexpr const char* vertex = R"GLSL(#version 120
varying vec2 st;
varying vec4 rgba;
varying vec3 positionEye;
varying float visibility;
uniform vec3 palmFog;
void main() {
    vec4 eye=gl_ModelViewMatrix*gl_Vertex;
    st=gl_MultiTexCoord0.xy;
    rgba=gl_Color;
    positionEye=eye.xyz;
    visibility=clamp((palmFog.y+eye.z)/max(palmFog.y-palmFog.x,.001),0.0,1.0);
    gl_Position=gl_ProjectionMatrix*eye;
}
)GLSL";

inline constexpr const char* glesVertex = R"GLSL(#version 300 es
layout(location=0) in vec3 pos;
layout(location=1) in vec2 uv;
layout(location=2) in vec4 color;
uniform mat4 projection,modelView;
uniform vec4 light;
uniform vec3 palmFog;
out highp vec2 st;
out highp vec4 rgba;
out highp vec3 positionEye;
out highp float visibility;
void main() {
    vec4 eye=modelView*vec4(pos,1.0);
    st=uv;
    rgba=vec4(mix(light.rgb,color.rgb,light.a),1.0);
    positionEye=eye.xyz;
    visibility=clamp((palmFog.y+eye.z)/max(palmFog.y-palmFog.x,.001),0.0,1.0);
    gl_Position=projection*eye;
}
)GLSL";

inline constexpr const char* fragmentBody=R"GLSL(
uniform vec3 detailSettings,sunEye,fogColor,pomSettings;
vec2 aeroSurfacePom(vec2 base,vec2 gx,vec2 gy,vec3 tangentView,float worldDistance,float depth);
void main() {
    vec2 dx=dFdx(st),dy=dFdy(st);
    vec3 px=dFdx(positionEye),py=dFdy(positionEye);
    vec4 color=rgba*samplePalm(albedo,st);
    if(color.a<.32)discard;
    if(detailSettings.z>0.0||pomSettings.x>0.0) {
        float det=dx.x*dy.y-dx.y*dy.x;
        vec3 normal=cross(px,py);
        if(abs(det)>max(1.e-14,length(dx)*length(dy)*.0001)&&dot(normal,normal)>1.e-16) {
            normal=normalize(normal);
            vec3 tangent=(px*dy.y-py*dx.y)/det;
            vec3 sourceBitangent=(py*dx.x-px*dy.x)/det;
            tangent-=normal*dot(normal,tangent);
            if(dot(tangent,tangent)>1.e-12) {
                tangent=normalize(tangent);
                vec3 bitangent=cross(normal,tangent);
                if(dot(bitangent,sourceBitangent)<0.0)bitangent=-bitangent;
                vec2 uv=st;
                if(pomSettings.x>0.0&&color.a>=.985) {
                    vec3 view=normalize(-positionEye);
                    vec3 tangentView=vec3(dot(view,tangent),dot(view,bitangent),dot(view,normal));
                    uv=aeroSurfacePom(st,dx,dy,tangentView,length(positionEye)*pomSettings.y,pomSettings.x);
                    color.rgb=rgba.rgb*samplePalm(albedo,uv).rgb;
                }
                vec2 du=vec2(detailSettings.x,0.0),dv=vec2(0.0,detailSettings.y);
                vec3 map=samplePalm(palmDetail,uv).xyz*2.0-1.0;
                vec2 slope=vec2(samplePalm(palmDetail,uv+du).a-samplePalm(palmDetail,uv-du).a,
                    samplePalm(palmDetail,uv+dv).a-samplePalm(palmDetail,uv-dv).a);
                vec2 xy=map.xy-.60*slope;
                vec3 mapped=normalize(tangent*xy.x+bitangent*xy.y+normal*max(map.z,.05));
                float direct=max(dot(mapped,sunEye),0.0)-max(dot(normal,sunEye),0.0);
                color.rgb*=max(vec3(0.0),vec3(1.0+detailSettings.z*direct));
            }
        }
    }
    palmPixel=vec4(mix(fogColor,color.rgb,visibility),color.a);
}
)GLSL";
inline const std::string fragment=std::string(R"GLSL(#version 120
#define samplePalm texture2D
#define palmPixel gl_FragColor
varying vec2 st;
varying vec4 rgba;
varying vec3 positionEye;
varying float visibility;
)GLSL")+"\nuniform sampler2D albedo,palmDetail;\n#define tex0 albedo\n#define uNormalMap palmDetail\n"+fragmentBody+VcsShaderSources::aero_surface_pom;
inline const std::string glesFragment=std::string(R"GLSL(#version 300 es
precision highp float;
#define samplePalm texture
#define texture2D texture
in highp vec2 st;
in highp vec4 rgba;
in highp vec3 positionEye;
in highp float visibility;
out vec4 palmPixel;
)GLSL")+"\nuniform sampler2D albedo,palmDetail;\n#define tex0 albedo\n#define uNormalMap palmDetail\n"+fragmentBody+VcsShaderSources::aero_surface_pom;
}
