#version 120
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

#extension GL_ARB_shader_texture_lod : enable
#ifdef GL_ES
precision highp sampler2D;
#endif
uniform sampler2D uScene,uDepth,uHistory,uMotion,uMetadata,uHierarchy,uAtmosphere,uExposure;
uniform mat4 uProjection,uInverseProjection,uInverseViewProjection,uPreviousViewProjection;
uniform mat4 uView,uPreviousView,uPreviousProjection;
uniform vec4 uSceneRect,uWeather;
uniform vec3 uCamera,uSunDirection,uMoonDirection,uSunColor,uMoonColor,uHorizon,uZenith;
uniform vec2 uInputSize,uOutputSize,uFog,uJitterDelta,uCurrentJitter;
uniform float uWorldPerEye,uElapsed,uFocusDistance,uSourceLevel;
uniform int uPass,uHistoryValid,uOutdoors,uUnderwater,uCutscene;
varying vec2 uv;
#define float2 vec2
#define float3 vec3
#define float4 vec4
#define frac fract
#define lerp mix
#define saturate(value) clamp(value,0.0,1.0)
// @aero_atmosphere@
#undef float2
#undef float3
#undef float4
#undef frac
#undef lerp
#undef saturate
// @aero_contact@

vec3 temporalEye(vec2 coordinate,float depth) {
    vec4 point=uInverseProjection*vec4(coordinate*2.0-1.0,depth*2.0-1.0,1.0);
    return point.xyz/max(abs(point.w),.00000001)*sign(point.w);
}
float temporalDepth(vec2 coordinate) {
    float depth=texture2D(uDepth,coordinate).r;
    return depth>=.999999?60000.0:min(-temporalEye(coordinate,depth).z*uWorldPerEye,60000.0);
}
vec3 temporalColor(vec2 coordinate) {
    return max(texture2D(uScene,uSceneRect.xy+coordinate*uSceneRect.zw).rgb,vec3(0.0));
}
vec3 temporalNormal(vec2 coordinate,vec3 eye) {
    vec2 pixel=1.0/uInputSize;
    vec3 right=temporalEye(coordinate+vec2(pixel.x,0.0),texture2D(uDepth,coordinate+vec2(pixel.x,0.0)).r)-eye;
    vec3 left=eye-temporalEye(coordinate-vec2(pixel.x,0.0),texture2D(uDepth,coordinate-vec2(pixel.x,0.0)).r);
    vec3 up=temporalEye(coordinate+vec2(0.0,pixel.y),texture2D(uDepth,coordinate+vec2(0.0,pixel.y)).r)-eye;
    vec3 down=eye-temporalEye(coordinate-vec2(0.0,pixel.y),texture2D(uDepth,coordinate-vec2(0.0,pixel.y)).r);
    vec3 normal=cross(abs(right.z)<abs(left.z)?right:left,abs(up.z)<abs(down.z)?up:down);
    float squared=dot(normal,normal);
    normal=squared>1.e-30?normal*inversesqrt(max(squared,1.e-30)):vec3(0.0,0.0,1.0);
    return dot(normal,-eye)<0.0?-normal:normal;
}
bool temporalMotionVisible(vec2 coordinate,float recordedDepth,float sceneDepth) {
    if(recordedDepth<0.0||recordedDepth>=.999999||sceneDepth>=.999999)return false;
    float surfaceDepth=-temporalEye(coordinate,sceneDepth).z*uWorldPerEye;
    float actorDepth=-temporalEye(coordinate,recordedDepth).z*uWorldPerEye;
    float pixelFootprint=2.0*surfaceDepth/max(abs(uProjection[1][1])*uInputSize.y,.0001);
    float tolerance=.02+min(.03,pixelFootprint*.25);
    return abs(actorDepth-surfaceDepth)<=tolerance;
}
vec4 temporalVelocity(vec2 coordinate) {
    float depth=texture2D(uDepth,coordinate).r;
    vec4 recorded=texture2D(uMotion,coordinate);
    if(temporalMotionVisible(coordinate,recorded.w,depth))return recorded;
    vec4 world=uInverseViewProjection*vec4(coordinate*2.0-1.0,depth*2.0-1.0,1.0);
    world*=sign(world.w)/max(abs(world.w),.00000001);
    vec4 previous=uPreviousViewProjection*world;
    float previousDepth=-(uPreviousView*world).z*uWorldPerEye;
    if(depth>=.999999) {
        vec4 direction=vec4(world.xyz-uCamera,0.0);
        previous=uPreviousProjection*(uPreviousView*direction);previousDepth=60000.0;
    }
    if(previous.w<=.000001)return vec4(0.0,0.0,-1.0,depth);
    return vec4(previous.xy/previous.w*.5+.5-coordinate,previousDepth,depth);
}
vec3 temporalYCoCg(vec3 color) {
    return vec3(dot(color,vec3(.25,.5,.25)),color.r*.5-color.b*.5,-color.r*.25+color.g*.5-color.b*.25);
}
vec3 temporalRgb(vec3 color) {
    return vec3(color.x+color.y-color.z,color.x+color.z,color.x-color.y-color.z);
}
vec4 temporalCatmull(vec2 coordinate) {
    vec2 position=coordinate*uInputSize-.5;
    vec2 base=floor(position),fraction=position-base;
    vec2 f2=fraction*fraction,f3=f2*fraction;
    vec2 w0=-.5*fraction+f2-.5*f3;
    vec2 w1=1.0-2.5*f2+1.5*f3;
    vec2 w2=.5*fraction+2.0*f2-1.5*f3;
    vec2 w3=-.5*f2+.5*f3;
    vec2 w12=w1+w2;
    vec2 middle=(base+.5+w2/max(w12,vec2(.00001)))/uInputSize;
    vec2 low=(base-.5)/uInputSize,high=(base+2.5)/uInputSize;
    vec4 result=texture2D(uScene,vec2(low.x,low.y))*w0.x*w0.y;
    result+=texture2D(uScene,vec2(middle.x,low.y))*w12.x*w0.y;
    result+=texture2D(uScene,vec2(high.x,low.y))*w3.x*w0.y;
    result+=texture2D(uScene,vec2(low.x,middle.y))*w0.x*w12.y;
    result+=texture2D(uScene,middle)*w12.x*w12.y;
    result+=texture2D(uScene,vec2(high.x,middle.y))*w3.x*w12.y;
    result+=texture2D(uScene,vec2(low.x,high.y))*w0.x*w3.y;
    result+=texture2D(uScene,vec2(middle.x,high.y))*w12.x*w3.y;
    result+=texture2D(uScene,vec2(high.x,high.y))*w3.x*w3.y;
    return result;
}
vec3 temporalAtmosphere(vec2 coordinate,float depth) {
    vec2 halfSize=max(floor(uInputSize*.5),vec2(1.0));
    vec2 position=coordinate*halfSize-.5,base=floor(position),blend=fract(position);
    vec3 result=vec3(0.0);float total=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x) {
        vec2 at=(base+vec2(float(x),float(y))+.5)/halfSize;
        vec4 sampleValue=texture2D(uAtmosphere,at);
        float weight=(x==0?1.0-blend.x:blend.x)*(y==0?1.0-blend.y:blend.y);
        weight*=exp(-abs(sampleValue.a-depth)/max(.15,depth*.015));
        result+=sampleValue.rgb*weight;total+=weight;
    }
    return total>.0001?result/total:vec3(0.0);
}
// Two radii per sector capture contact and wider occluders without counting one wall twice.
vec4 temporalScreenSpaceAo(vec2 coordinate,vec3 eye,vec3 normal,float depth) {
    float range=1.0-smoothstep(28.0,80.0,depth);
    if(range<=0.0)return vec4(normal,1.0);
    float metres=max(uWorldPerEye,.00001);
    float radius=.82;
    float pixels=clamp(.5*radius*abs(uProjection[1][1])*uInputSize.y/max(depth,.01),2.0,48.0);
    vec3 bent=normal;
    float occlusion=0.0;
    vec2 halfTexel=.5/uInputSize;
    vec2 sector=vec2(.96592583,-.25881905);
    for(int i=0;i<6;++i) {
        float horizonHit=0.0;
        vec3 blocked=vec3(0.0,0.0,0.0);
        for(int ring=0;ring<2;++ring) {
            float tapPixels=ring==0?max(1.0,pixels*.185):max(1.75,pixels*.625);
            vec2 at=coordinate+sector*tapPixels/uInputSize;
            if(any(lessThan(at,halfTexel))||any(greaterThan(at,1.0-halfTexel)))continue;
            at=(floor(at*uInputSize)+.5)/uInputSize;
            float z=texture2D(uDepth,at).r;
            if(z>=.999999)continue;
            vec3 delta=(temporalEye(at,z)-eye)*metres;
            float d2=dot(delta,delta);
            if(d2<.000025||d2>=radius*radius)continue;
            float invDistance=inversesqrt(max(d2,.000025));
            vec3 ray=delta*invDistance;
            float facing=max(dot(normal,ray)-.085-.007*invDistance,0.0);
            float hit=facing*(1.0-smoothstep(.025,radius*radius,d2));
            if(hit>horizonHit) {
                blocked=ray*hit;
                horizonHit=hit;
            }
        }
        occlusion+=horizonHit;
        bent-=blocked*(.18*range);
        sector=vec2(.5*sector.x-.8660254*sector.y,.8660254*sector.x+.5*sector.y);
    }
    bent*=inversesqrt(max(dot(bent,bent),.000001));
    return vec4(bent,1.0-min(.34,occlusion*.13)*range);
}

vec4 temporalReflection(vec3 eye,vec3 normal,float roughness) {
    vec3 view=normalize(eye),direction=reflect(view,normal);
    if(direction.z>=-.01)return vec4(0.0);
    float seed=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715))));
    vec3 tangent=normalize(cross(normal,abs(normal.z)<.95?vec3(0,0,1):vec3(0,1,0)));
    vec3 bitangent=cross(normal,tangent);
    float angle=seed*6.28318530718;
    direction=normalize(direction+(tangent*cos(angle)+bitangent*sin(angle))*roughness*roughness*.35);
    float distance=.08/max(uWorldPerEye,.00001),previousDistance=distance;
    float stride=.12/max(uWorldPerEye,.00001),level=3.0;
    for(int stepIndex=0;stepIndex<48;++stepIndex) {
        vec3 point=eye+normal*(.025/uWorldPerEye)+direction*distance;
        vec4 projected=uProjection*vec4(point,1.0);
        if(projected.w<=.0001)break;
        vec2 at=projected.xy/projected.w*.5+.5;
        if(any(lessThanEqual(at,vec2(.002)))||any(greaterThanEqual(at,vec2(.998))))break;
        vec2 range=texture2DLod(uHierarchy,at,level).rg;
        float rayDepth=-point.z*uWorldPerEye;
        if(rayDepth>=range.x-.04&&rayDepth<=range.y+1.2) {
            if(level>0.0) {level-=1.0;distance=previousDistance;stride=max(stride*.5,.045/uWorldPerEye);}
            else if(rayDepth>=range.x&&rayDepth-range.x<.12+range.x*.003) {
                float edge=min(min(at.x,1.0-at.x),min(at.y,1.0-at.y));
                return vec4(temporalColor(at),smoothstep(.002,.06,edge)*(1.0-smoothstep(12.0,40.0,distance*uWorldPerEye)));
            }
        } else {previousDistance=distance;level=min(level+.5,5.0);stride=min(stride*1.25,1.5/uWorldPerEye);}
        distance+=stride;
        if(distance*uWorldPerEye>40.0)break;
    }
    return vec4(0.0);
}
// An odd-sized source overlaps three texels per destination along that axis.
// The DX11 view exposes only the source mip. OpenGL uses the full mip chain.
vec2 temporalDepthRange(vec2 texel) {
    return texture2DLod(uHierarchy,(texel+.5)/uInputSize,uSourceLevel).rg;
}
vec2 temporalMergeRange(vec2 a,vec2 b) {
    return vec2(min(a.x,b.x),max(a.y,b.y));
}
vec2 temporalReduceDepth(vec2 cell) {
    vec2 first=cell*2.0;
    vec2 last=min(first+1.0,uInputSize-1.0);
    vec2 odd=uInputSize-2.0*max(floor(uInputSize*.5),vec2(1.0));
    vec2 bounds=temporalMergeRange(temporalDepthRange(first),temporalDepthRange(last));
    bounds=temporalMergeRange(bounds,temporalDepthRange(vec2(first.x,last.y)));
    bounds=temporalMergeRange(bounds,temporalDepthRange(vec2(last.x,first.y)));
    if(odd.x>0.0) {
        bounds=temporalMergeRange(bounds,temporalDepthRange(vec2(first.x+2.0,first.y)));
        bounds=temporalMergeRange(bounds,temporalDepthRange(vec2(first.x+2.0,last.y)));
    }
    if(odd.y>0.0) {
        bounds=temporalMergeRange(bounds,temporalDepthRange(vec2(first.x,first.y+2.0)));
        bounds=temporalMergeRange(bounds,temporalDepthRange(vec2(last.x,first.y+2.0)));
        if(odd.x>0.0)bounds=temporalMergeRange(bounds,temporalDepthRange(first+2.0));
    }
    return bounds;
}

// Test the four original history depths before interpolation. A foreground
// arm and a distant wall can average to the depth of an unrelated surface.
vec4 temporalHistory(vec2 coordinate,float expectedDepth) {
    vec2 position=coordinate*uOutputSize-.5;
    vec2 base=floor(position),fraction=fract(position);
    float tolerance=max(.055,expectedDepth*.015);
    vec3 color=vec3(0.0);
    float support=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x) {
        vec2 texel=clamp(base+vec2(float(x),float(y)),vec2(0.0),uOutputSize-1.0);
        vec4 sampleValue=texture2DLod(uHistory,(texel+.5)/uOutputSize,0.0);
        float difference=abs(sampleValue.a-expectedDepth);
        if(!(difference<tolerance))continue;
        if(!all(lessThanEqual(abs(sampleValue.rgb),vec3(65504.0))))continue;
        float weight=(x==0?1.0-fraction.x:fraction.x)*(y==0?1.0-fraction.y:fraction.y);
        weight*=1.0-smoothstep(.5*tolerance,tolerance,difference);
        color+=sampleValue.rgb*weight;
        support+=weight;
    }
    return vec4(color/max(support,.00001),support);
}


// Reduce exposed highlights together with the local log luminance.
// A shared weight for RGB keeps saturated lights from losing their hue.
vec4 temporalBloomPrefilter(vec2 coordinate) {
    vec2 radius=.5/uOutputSize;
    float exposureValue=texture2D(uExposure,vec2(.5,.5)).r;
    vec3 highlights=vec3(0.0,0.0,0.0);
    float total=0.0,localLog=0.0;
    for(int j=0;j<2;++j)for(int i=0;i<2;++i) {
        vec2 at=coordinate+(vec2(float(i),float(j))*2.0-1.0)*radius;
        vec3 raw=clamp(texture2D(uScene,at).rgb,0.0,64.0);
        float luminance=dot(raw,vec3(.2126,.7152,.0722));
        localLog+=log(max(luminance,.001));
        vec3 exposed=raw*exposureValue;
        float peak=max(exposed.x,max(exposed.y,exposed.z));
        float brightness=.65*peak+.35*luminance*exposureValue;
        float knee=clamp(brightness-.62,0.0,.64);
        float excess=max(brightness-.94,knee*knee/1.28);
        float weight=1.0/(1.0+.32*min(brightness,5.94));
        highlights+=exposed*(min(excess,5.0)/max(brightness,.001))*weight;
        total+=weight;
    }
    return vec4(highlights/max(total,.0001),localLog*.25);
}

// After temporal resolve the history sampler is free for the preceding bloom level.
vec4 temporalBloomReduce(vec2 coordinate,vec2 radius) {
    vec4 sum=vec4(0.0,0.0,0.0,0.0);
    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i) {
        vec2 at=coordinate+vec2(float(i),float(j))*radius;
        float weight=(i==0?.5:.25)*(j==0?.5:.25);
        sum+=texture2D(uHistory,at)*weight;
    }
    return sum;
}

void main() {
    if(uPass==16){gl_FragColor=temporalBloomPrefilter(uv);return;}
    if(uPass==17){gl_FragColor=temporalBloomReduce(uv,1.0/ceil(uOutputSize*.5));return;}
    if(uPass==18){gl_FragColor=temporalBloomReduce(uv,1.5/ceil(uOutputSize*.25));return;}
    if(uPass==0) {
        float depth=temporalDepth(uv);gl_FragColor=vec4(depth,depth,0.0,1.0);return;
    }
    if(uPass==1) {
        gl_FragColor=vec4(temporalReduceDepth(floor(gl_FragCoord.xy)),0.0,1.0);return;
    }
    if(uPass==3) {
        float depth=temporalDepth(uv);
        vec3 color=temporalColor(uv),result=color;
        float deviceDepth=texture2D(uDepth,uv).r;
        if(uOutdoors!=0&&uUnderwater==0) {
            vec4 world=uInverseViewProjection*vec4(uv*2.0-1.0,deviceDepth*2.0-1.0,1.0);
            world*=sign(world.w)/max(abs(world.w),.00000001);
            result=aeroAtmosphereComposite(color,uCamera,world.xyz,deviceDepth>=.999999,
                uSunDirection,uSunColor,uMoonDirection,uMoonColor,uHorizon,uZenith,uWeather,uFog);
        }
        gl_FragColor=vec4(result-color,depth);return;
    }
    if(uPass==2) {
        float depth=temporalDepth(uv);
        vec3 color=temporalColor(uv);
        float deviceDepth=texture2D(uDepth,uv).r;
        vec4 motion=texture2D(uMotion,uv),metadata=texture2D(uMetadata,uv);
        bool actor=temporalMotionVisible(uv,motion.w,deviceDepth);
        if(depth<59999.0) {
            vec3 eye=temporalEye(uv,deviceDepth),normal;
            if(actor&&dot(metadata.xyz,metadata.xyz)>.1)normal=normalize(metadata.xyz);
            else normal=temporalNormal(uv,eye);
            vec3 worldLight=uSunDirection.z>0.0?uSunDirection:uMoonDirection;
            vec3 light=normalize((uView*vec4(worldLight,0.0)).xyz);
            float contact=aeroContactVisibility(uDepth,uProjection,uInverseProjection,uInputSize,
                eye,normal,light,uWorldPerEye);
            color*=1.0-(1.0-contact)*.32*max(dot(normal,light),0.0);
            vec4 bent=temporalScreenSpaceAo(uv,eye,normal,depth);
            float highlight=smoothstep(.78,1.8,max(color.r,max(color.g,color.b)));
            float screenVisibility=1.0-(1.0-bent.a)*(1.0-.85*highlight);
            if(actor&&(abs(metadata.w-1.0)<.1||abs(metadata.w-5.0)<.1)) {
                float roughness=metadata.w<2.0?.27:.36;
                vec4 reflection=temporalReflection(eye,normal,roughness);
                float fresnel=.04+.96*pow(1.0-clamp(dot(normal,normalize(-eye)),0.0,1.0),5.0);
                float horizon=clamp(1.0+dot(reflect(normalize(eye),normal),bent.xyz),0.0,1.0);
                color=mix(color,reflection.rgb,reflection.a*fresnel*horizon*.30);
            }
            if(actor&&(abs(metadata.w-2.0)<.1||abs(metadata.w-9.0)<.1)) {
                vec3 diffuse=vec3(0.0),total=vec3(0.0);
                float radius=clamp(.0025*abs(uProjection[1][1])*uInputSize.y/max(depth,.01),.5,3.5);
                for(int sampleIndex=0;sampleIndex<8;++sampleIndex) {
                    float angle=float(sampleIndex)*.78539816339;
                    vec2 at=uv+vec2(cos(angle),sin(angle))*radius/uInputSize;
                    float neighbourDepth=temporalDepth(at);
                    vec4 neighbourMaterial=texture2D(uMetadata,at);
                    vec4 neighbourMotion=texture2D(uMotion,at);
                    float visible=temporalMotionVisible(at,neighbourMotion.w,texture2D(uDepth,at).r)?1.0:0.0;
                    float same=abs(neighbourMaterial.w-metadata.w)<.1?1.0:0.0;
                    float weight=visible*same*exp(-abs(neighbourDepth-depth)/.025);
                    vec3 profile=vec3(.23,.10,.045)*weight;
                    diffuse+=temporalColor(at)*profile;total+=profile;
                }
                color=(color+diffuse)/(1.0+total);
            }
            color*=screenVisibility;
        }
        color+=temporalAtmosphere(uv,depth);
        gl_FragColor=vec4(max(color,vec3(0.0)),depth);return;
    }
    if(uPass==4) {
        vec2 currentUv=uv+uCurrentJitter;
        float depth=temporalDepth(currentUv);
        vec3 current=max(temporalCatmull(currentUv).rgb,vec3(0.0));
        vec2 motionTexel=clamp(floor(currentUv*uInputSize),vec2(0.0),uInputSize-1.0);
        vec4 velocity=temporalVelocity((motionTexel+.5)/uInputSize);
        vec2 previousUv=uv+velocity.xy-uJitterDelta;
        if(uHistoryValid==0||velocity.z<=0.0||any(lessThanEqual(previousUv,vec2(0.0)))||
                any(greaterThanEqual(previousUv,vec2(1.0)))) {
            gl_FragColor=vec4(current,depth);return;
        }
        vec4 history=temporalHistory(previousUv,velocity.z);
        if(history.a<=.00001) {
            gl_FragColor=vec4(current,depth);return;
        }
        vec3 minimum=vec3(1.e20),maximum=vec3(-1.e20),mean=vec3(0.0),second=vec3(0.0);
        for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x) {
            vec3 sampleValue=temporalYCoCg(texture2D(uScene,currentUv+vec2(float(x),float(y))/uInputSize).rgb);
            minimum=min(minimum,sampleValue);maximum=max(maximum,sampleValue);mean+=sampleValue;second+=sampleValue*sampleValue;
        }
        mean/=9.0;second/=9.0;
        vec3 deviation=sqrt(max(second-mean*mean,vec3(0.0)));
        vec3 lower=max(minimum,mean-deviation*1.25),upper=min(maximum,mean+deviation*1.25);
        vec3 clipped=clamp(temporalYCoCg(history.rgb),lower,upper);
        float currentLuma=max(dot(current,vec3(.2126,.7152,.0722)),.001);
        float historyLuma=max(dot(history.rgb,vec3(.2126,.7152,.0722)),.001);
        float reactive=clamp(abs(currentLuma-historyLuma)/max(currentLuma,historyLuma),0.0,1.0);
        float pixels=length((velocity.xy-uJitterDelta)*uOutputSize);
        float stationaryWeight=uOutdoors!=0?.80:.72;
        float movingWeight=uOutdoors!=0?.35:.28;
        float weight=mix(stationaryWeight,movingWeight,clamp(pixels*.20,0.0,1.0))*(1.0-reactive*.85)*history.a;
        gl_FragColor=vec4(mix(current,max(temporalRgb(clipped),vec3(0.0)),weight),depth);return;
    }
    if(uPass==5) {
        float logarithm=0.0;
        for(int y=0;y<8;++y)for(int x=0;x<8;++x) {
            vec3 color=texture2D(uScene,(vec2(float(x),float(y))+.5)/8.0).rgb;
            logarithm+=log(max(dot(color,vec3(.2126,.7152,.0722)),.0005));
        }
        float luminance=exp(logarithm/64.0);
        float target=clamp(.18/max(luminance,.025),.45,3.5);
        float previous=texture2D(uExposure,vec2(.5)).r;
        float speed=target<previous?3.0:1.2;
        float exposure=uHistoryValid!=0?mix(previous,target,1.0-exp(-uElapsed*speed)):target;
        gl_FragColor=vec4(exposure,luminance,0.0,1.0);return;
    }
    vec4 center=texture2D(uScene,uv);
    vec3 color=center.rgb;
    if(uCutscene!=0&&uFocusDistance>.1&&center.a<59999.0) {
        float focalLength=.050,aperture=uOutdoors!=0?5.6:8.0,sensor=.036;
        float sharpRange=max(.75,uFocusDistance*.18);
        float backgroundDistance=max(center.a-uFocusDistance-sharpRange,0.0);
        float coc=focalLength*focalLength/(aperture*max(uFocusDistance-focalLength,.001))*
            backgroundDistance/max(center.a,.05);
        float radius=clamp(coc*uOutputSize.x/sensor,0.0,uOutdoors!=0?3.0:1.5);
        vec3 accumulated=color;float weightSum=1.0;
        if(radius>.7)for(int sampleIndex=0;sampleIndex<8;++sampleIndex) {
            float angle=(float(sampleIndex)+.5)*.78539816339;
            vec4 sampleValue=texture2D(uScene,uv+vec2(cos(angle),sin(angle))*radius/uOutputSize);
            float weight=sampleValue.a<center.a-max(.15,center.a*.03)?.1:1.0;
            accumulated+=sampleValue.rgb*weight;weightSum+=weight;
        }
        color=mix(color,accumulated/weightSum,smoothstep(.7,2.0,radius));
    }
    vec2 exposureSample=texture2D(uExposure,vec2(.5)).rg;
    vec4 fine=temporalBloomReduce(uv,1.15/ceil(uOutputSize*.5));
    vec4 mediumGlow=texture2D(uMetadata,uv);
    vec4 wide=texture2D(uAtmosphere,uv);
    vec3 bloom=.42*fine.rgb+.34*mediumGlow.rgb+.24*wide.rgb;
    float localLuma=exp(.30*mediumGlow.a+.70*wide.a);
    float localExposure=clamp(pow(max(exposureSample.y,.001)/max(localLuma,.001),.12),.82,1.22);
    float bloomStrength=uOutdoors!=0?.21:.093;
    if(uUnderwater!=0)bloomStrength*=.55;
    color=(color*exposureSample.x+bloom*bloomStrength)*localExposure;
    color=clamp((color*(2.51*color+.03))/(color*(2.43*color+.59)+.14),0.0,1.0);
    gl_FragColor=vec4(color,1.0);
}
