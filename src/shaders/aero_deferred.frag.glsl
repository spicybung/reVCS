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
uniform sampler2D sceneTex,normalTex,albedoTex,positionTex,sceneDepth,bloomTex;
uniform int uAoDirections,uSunRaySamples,uUltraHigh;
uniform int uBloomHighDefinition;
uniform vec3 uAoParameters,uSunColor,uVolumeSunDirection,uVolumeRange;
uniform mat4 uInverseProjection,uEyeToVolumeShadow;
uniform sampler2D uVolumeShadowMap;
uniform float uAoStrength,uBloomStrength,uAoProjectionScale;
uniform vec3 uDeferredLightEye,uDeferredDirectional;
uniform float uDeferredSunScale;
uniform mat4 uProjection;
uniform vec3 uReflectionParameters;
varying vec2 uv;
// @aero_light@
// @aero_shafts@
float sampleOcclusion(vec2 axis,float pixels,float radius,vec3 position,vec3 normal){
 float result=0.0;
 for(int ring=1;ring<=2;ring++){
  vec2 sampleUv=uv+axis*pixels*(float(ring)*0.5)/uAoParameters.xy;
  if(all(greaterThan(sampleUv,vec2(0)))&&all(lessThan(sampleUv,vec2(1)))){
   vec4 samplePosition=texture2D(positionTex,sampleUv);
   vec3 delta=samplePosition.xyz-position;
   float distanceSquared=dot(delta,delta);
   if(samplePosition.w>.5&&distanceSquared>radius*radius*.000225&&distanceSquared<radius*radius){
    float distance=sqrt(distanceSquared);
    float horizon=max(dot(normal,delta/distance)-.08,0.0);
    result+=horizon*(1.0-distance/radius);
   }
  }
 }
 return result;
}
// GTAO integrates cosine-weighted visibility analytically within each view slice.
// The finite depth field is sampled symmetrically; missing and out-of-range
// samples leave the horizon open. See Jimenez et al., ATVI-TR-16-01, Eq. 7-8.
vec2 gtaoHalfSlice(vec3 normal,vec3 view,vec2 axis,vec2 projectionScale,float horizonCos){
 vec3 screenAxis=vec3(axis.x/max(abs(projectionScale.x),.00001),
                      axis.y/max(abs(projectionScale.y),.00001),0.0);
 vec3 tangent=screenAxis-view*dot(screenAxis,view);
 float tangentLength=dot(tangent,tangent);
 if(tangentLength<=1.e-12)return vec2(0.0);
 tangent*=inversesqrt(tangentLength);
 float along=dot(normal,tangent),toward=max(dot(normal,view),0.0);
 float projectedLength=sqrt(along*along+toward*toward);
 if(projectedLength<=1.e-6)return vec2(0.0);
 float openHorizon=atan(along,toward)+1.57079632679;
 // Evaluate the same half-slice integral using the projected normal components.
 // cos(openHorizon)=-along/projectedLength. An unobstructed slice is fully open.
 float open=max(.5*(toward+openHorizon*along),0.0);
 float cosine=clamp(horizonCos,-1.0,1.0);
 if(cosine*projectedLength<=-along)return vec2(open,open);
 float sineSquared=max(1.0-cosine*cosine,0.0);
 float visible=.5*(toward*sineSquared+along*(acos(cosine)-cosine*sqrt(sineSquared)));
 return vec2(max(visible,0.0),open);
}
vec2 sampleUltraOcclusion(vec2 axis,float pixels,float radius,vec3 position,vec3 normal){
 vec3 view=safeNormal(-position);
 if(dot(normal,view)<0.0)normal=-normal;
 float horizonCos=-1.0;
 for(int ring=1;ring<=3;ring++){
  float fraction=float(ring)/3.0;
  vec2 sampleUv=uv+axis*pixels*fraction/uAoParameters.xy;
  if(all(greaterThan(sampleUv,vec2(0.0)))&&all(lessThan(sampleUv,vec2(1.0)))){
   vec4 samplePosition=texture2D(positionTex,sampleUv);
   vec3 delta=samplePosition.xyz-position;
   float distanceSquared=dot(delta,delta);
   if(samplePosition.w>.5&&distanceSquared>radius*radius*.000225&&distanceSquared<radius*radius){
    float distance=sqrt(distanceSquared);
    float attenuation=1.0-smoothstep(radius*.18,radius,distance);
    horizonCos=max(horizonCos,mix(-1.0,dot(view,delta/distance),attenuation));
   }
  }
 }
 return gtaoHalfSlice(normal,view,axis,vec2(uProjection[0][0],uProjection[1][1]),horizonCos);
}
// A single visible screen-space diffuse bounce. The G-buffer cannot describe
// hidden geometry, so reject uncertain samples and keep the contribution small.
vec3 sampleUltraIndirect(vec2 axis,float pixels,float radius,vec3 position,vec3 normal){
 vec3 result=vec3(0.0);
 for(int ring=1;ring<=2;ring++){
  float fraction=float(ring)*.5;
  vec2 sampleUv=uv+axis*pixels*fraction/uAoParameters.xy;
  if(all(greaterThan(sampleUv,vec2(.002)))&&all(lessThan(sampleUv,vec2(.998)))){
   vec4 samplePosition=texture2D(positionTex,sampleUv);
   vec3 delta=samplePosition.xyz-position;
   float distanceSquared=dot(delta,delta);
   if(samplePosition.w>.5&&distanceSquared>radius*radius*.0025&&distanceSquared<radius*radius){
    float distance=sqrt(distanceSquared);
    vec3 direction=delta/distance;
    vec3 sourceNormal=texture2D(normalTex,sampleUv).xyz;
    float normalLength=dot(sourceNormal,sourceNormal);
    if(normalLength>.0001){
     sourceNormal*=inversesqrt(normalLength);
     float receiver=max(dot(normal,direction)-.035,0.0);
     float emitter=max(dot(sourceNormal,-direction)-.035,0.0);
     float attenuation=1.0-smoothstep(radius*.1,radius,distance);
     float edge=smoothstep(.002,.035,min(min(sampleUv.x,sampleUv.y),min(1.0-sampleUv.x,1.0-sampleUv.y)));
     vec3 sourceColor=clamp(texture2D(sceneTex,sampleUv).rgb,0.0,1.0);
     // Opaque local lamps are applied during this resolve, after sceneTex was
     // captured. Evaluate a bounded diffuse contribution on the source
     // surface so its actual light can participate in this screen-space bounce.
     if(ring==2&&uPointCount>0&&receiver>0.0&&emitter>0.0){
      vec3 sourceAlbedo=clamp(texture2D(albedoTex,sampleUv).rgb,0.0,1.0);
      vec3 sourceLight=vec3(0.0);
      for(int lightIndex=0;lightIndex<4;lightIndex++){
       if(lightIndex>=uPointCount)break;
       vec3 toLight=uPointPosition[lightIndex]-samplePosition.xyz;
       float lightRadius=max(uPointRange[lightIndex].x,.0001);
       float lightDistanceSquared=dot(toLight,toLight);
       if(lightDistanceSquared<lightRadius*lightRadius&&lightDistanceSquared>1.e-8){
        float lightDistance=sqrt(lightDistanceSquared);
        float diffuse=max(dot(sourceNormal,toLight/lightDistance),0.0);
        float fade=1.0-smoothstep(0.0,lightRadius,lightDistance);
        float cone=aeroConeWeight(toLight/lightDistance,uPointDirection[lightIndex],uPointRange[lightIndex].z);
        sourceLight+=max(uPointColor[lightIndex],vec3(0.0))*(diffuse*fade*fade*cone);
       }
      }
      sourceColor=aeroCompositeLocalLight(sourceColor,sourceAlbedo*sourceLight);
     }
     result+=sourceColor*(receiver*emitter*attenuation*edge);
    }
   }
  }
 }
 return result;
}
vec4 traceUltraReflection(vec3 position,vec3 normal,float gloss){
 float maximumDistance=uReflectionParameters.x;
 if(maximumDistance<=0.0||gloss<.12)return vec4(0.0);
 vec3 direction=safeNormal(reflect(safeNormal(position),normal));
 vec3 origin=position+normal*uReflectionParameters.z;
 float previousDistance=0.0,previousGap=0.0;
 bool previousValid=false;
 for(int stepIndex=0;stepIndex<48;stepIndex++){
  float fraction=float(stepIndex+1)/48.0;
  float distance=maximumDistance*fraction*fraction+uReflectionParameters.z;
  vec3 point=origin+direction*distance;
  vec4 clip=uProjection*vec4(point,1.0);
  if(clip.w<=.00001)return vec4(0.0);
  vec3 projected=clip.xyz/clip.w;
  vec2 sampleUv=projected.xy*.5+.5;
  if(any(lessThanEqual(sampleUv,vec2(.001)))||any(greaterThanEqual(sampleUv,vec2(.999)))||
      abs(projected.z)>=1.0)return vec4(0.0);
  vec4 samplePosition=texture2D(positionTex,sampleUv);
  float gap=point.z-samplePosition.z;
  bool valid=samplePosition.w>.5&&samplePosition.z<-.0001;
  if(valid&&previousValid&&previousGap>0.0&&gap<=0.0){
   float nearDistance=previousDistance,farDistance=distance;
   vec2 hitUv=sampleUv;
   vec4 hitPosition=samplePosition;
   float hitGap=gap;
   for(int refinement=0;refinement<5;refinement++){
    float middleDistance=(nearDistance+farDistance)*.5;
    vec3 middlePoint=origin+direction*middleDistance;
    vec4 middleClip=uProjection*vec4(middlePoint,1.0);
    vec2 middleUv=middleClip.xy/middleClip.w*.5+.5;
    vec4 middlePosition=texture2D(positionTex,middleUv);
    float middleGap=middlePoint.z-middlePosition.z;
    if(middlePosition.w>.5&&middlePosition.z<-.0001&&middleGap<=0.0){
     farDistance=middleDistance;hitUv=middleUv;hitPosition=middlePosition;hitGap=middleGap;
    }else nearDistance=middleDistance;
   }
   float thickness=uReflectionParameters.y+abs(hitPosition.z)*.0015;
   float separation=length(hitPosition.xyz-position);
   vec3 hitNormal=safeNormal(texture2D(normalTex,hitUv).xyz);
   float facing=smoothstep(.02,.2,dot(hitNormal,-direction));
   if(-hitGap>thickness||separation<uReflectionParameters.z*3.0||facing<=0.0)
    return vec4(0.0);
   float edge=min(min(hitUv.x,hitUv.y),min(1.0-hitUv.x,1.0-hitUv.y));
   float confidence=smoothstep(.015,.10,edge)*facing*
       (1.0-smoothstep(maximumDistance*.65,maximumDistance,farDistance))*
       (1.0-smoothstep(thickness*.5,thickness,-hitGap));
   vec3 color=texture2D(sceneTex,hitUv).rgb;
   float blur=(1.0-gloss)*2.0;
   if(blur<=.001)return vec4(color,confidence);
   float weight=1.0;
   for(int tap=0;tap<4;tap++){
    vec2 axis=tap==0?vec2(1.0,0.0):tap==1?vec2(-1.0,0.0):
        tap==2?vec2(0.0,1.0):vec2(0.0,-1.0);
    vec2 at=hitUv+axis*blur/max(uAoParameters.xy,vec2(1.0));
    vec4 neighbour=texture2D(positionTex,at);
    if(neighbour.w>.5&&aeroDeferredMaterialKey(hitPosition.w)==aeroDeferredMaterialKey(neighbour.w)&&
        abs(neighbour.z-hitPosition.z)<thickness*2.0){
     float sameSurface=aeroReflectionTapWeight(hitPosition,hitNormal,neighbour,
         texture2D(normalTex,at).xyz,thickness);
     if(sameSurface>0.0){
      color+=texture2D(sceneTex,at).rgb*sameSurface;
      weight+=sameSurface;
     }
    }
   }
   return vec4(color/weight,confidence);
  }
  previousDistance=distance;previousGap=gap;previousValid=valid;
 }
 return vec4(0.0);
}
void main(){
 vec4 scene=texture2D(sceneTex,uv),position=texture2D(positionTex,uv);
 // Fog coverage multiplies every surface contribution. Sky and fully fogged
 // pixels still receive bloom and volumetric scattering below.
 vec4 albedo=position.w>.5?texture2D(albedoTex,uv):vec4(0.0);
 if(albedo.a>0.0){
  vec4 normal=texture2D(normalTex,uv);
  vec3 n=safeNormal(normal.xyz),view=safeNormal(-position.xyz);
  float surfaceFlags=uUltraHigh!=0?mod(max(position.w-1.0,0.0),32.0):position.w;
  float materialKey=aeroDeferredMaterialKey(position.w);
  int materialKind=uUltraHigh!=0?int(mod(materialKey,5.0)):-1;
  aeroShadingMaterialClass=uUltraHigh!=0?floor(materialKey/5.0):0.0;
  aeroShadingGeometric=n;
  float emissiveFlag=uUltraHigh!=0?mod(floor(surfaceFlags/4.0),2.0):step(.125,mod(fract(position.w),.5));
  bool deferredSun=uUltraHigh!=0?mod(floor(surfaceFlags/8.0),2.0)>.5:fract(position.w)>=.5;
  float worldSurface=uUltraHigh!=0?mod(surfaceFlags,2.0):step(1.5,surfaceFlags);
  float wet=clamp(uUltraHigh!=0?uUltraWeather.x:uAeroWet,0.0,1.0)*worldSurface*
      smoothstep(.48,.93,dot(n,safeNormal(uUpEye)));
  bool ground=uUltraHigh!=0?mod(floor(surfaceFlags/16.0),2.0)>.5:
      mod(floor(position.w*16.0+.01),2.0)>.5;
  float groundFilm=uUltraHigh!=0?min(clamp(uUltraWeather.y,0.0,1.0),wet):wet;
  aeroShadingSpecularGain=uUltraHigh!=0&&ground?aeroGroundSpecularGain(aeroShadingMaterialClass,groundFilm):1.0;
  vec3 addition=aeroPointLight(position.xyz,n,view,albedo.rgb,normal.w,ground?0.0:wet,materialKind,1.0);
  float occlusion=0.0;
  vec2 gtaoTotal=vec2(0.0);
  float radius=max(uAoParameters.z,0.00001);
  float pixels=clamp(radius/max(abs(position.z),radius)*uAoParameters.y*0.5,2.0,48.0);
  if(uAoDirections>=6)
   pixels=clamp(pixels*max(uAoProjectionScale,.1),2.0,48.0);
  if(uAoStrength>0.0&&uAoDirections>0){
   if(uUltraHigh!=0&&uAoDirections>=6){
    for(int direction=0;direction<8;direction++){
     float angle=float(direction)*.785398163397;
     gtaoTotal+=sampleUltraOcclusion(vec2(cos(angle),sin(angle)),pixels,radius,position.xyz,n);
    }
   }else{
    for(int direction=0;direction<6;direction++){
     if(direction>=uAoDirections)break;
     float angle=float(direction)*6.28318530718/float(uAoDirections);
     occlusion+=sampleOcclusion(vec2(cos(angle),sin(angle)),pixels,radius,position.xyz,n);
    }
   }
  }
  float sampleCount=max(float(uAoDirections)*2.0,1.0);
  float gtaoVisibility=gtaoTotal.y>1.e-6?clamp(gtaoTotal.x/gtaoTotal.y,0.0,1.0):1.0;
  float ao=uUltraHigh!=0&&uAoDirections>=6?
      clamp(mix(1.0,gtaoVisibility,clamp(uAoStrength,0.0,1.0)),.25,1.0):
      1.0-uAoStrength*clamp(3.0*occlusion/sampleCount,0.0,1.0);
  // Emissive surfaces retain their light instead of being darkened by AO.
  if(emissiveFlag>.5)ao=mix(ao,1.0,.75);
  scene.rgb*=mix(1.0,ao,albedo.a);
  if(uUltraHigh!=0&&uAoStrength>0.0&&emissiveFlag<.5){
   vec3 indirect=vec3(0.0);
   for(int direction=0;direction<4;direction++){
    float angle=(float(direction)+.5)*1.57079632679;
    indirect+=sampleUltraIndirect(vec2(cos(angle),sin(angle)),pixels,radius,position.xyz,n);
   }
   // Screen color already contains the emitter's direct lighting. The bounded
   // diffuse albedo term keeps this first bounce from washing out the scene.
   scene.rgb+=min(indirect*(.28/8.0)*max(albedo.rgb,vec3(0.0))*albedo.a,vec3(.10));
  }
  if(uLightingModel==0&&deferredSun){
   float directional=max(dot(n,safeNormal(uDeferredLightEye)),0.0);
   scene.rgb+=albedo.rgb*uDeferredDirectional*(uDeferredSunScale*directional*normal.w*albedo.a);
  }
  scene.rgb=aeroCompositeLocalLight(scene.rgb,addition*albedo.a);
  if(uUltraHigh!=0&&emissiveFlag<.5){
   float reflectionFlag=mod(floor(surfaceFlags/2.0),2.0);
   float authoredReflectivity=reflectionFlag>.5?.12+.32*normal.w:0.0;
   float reflectivity=max(authoredReflectivity,(ground?groundFilm:wet)*.42);
   if(reflectivity>.001){
    vec4 reflection=traceUltraReflection(position.xyz,n,normal.w);
    float fresnel=.04+.96*pow(1.0-clamp(dot(n,view),0.0,1.0),5.0);
    float amount=clamp(reflectivity*(.25+.75*fresnel)*reflection.a*albedo.a,0.0,.65);
    if(aeroUltraSurface(materialKind)){
     // Preserve the authored/wet reflection strength on the high-quality
     // dielectric path; Fresnel alone made dry and wet pavement identical.
     float strength=clamp(reflectivity/.44,0.0,1.0);
     amount=clamp(fresnel*(.25+.75*normal.w)*strength*reflection.a*albedo.a,0.0,.65);
    }
    if(ground)amount=min(amount,aeroGroundReflectionLimit(aeroShadingMaterialClass,groundFilm)*reflection.a*albedo.a);
    scene.rgb=mix(scene.rgb,reflection.rgb,amount);
   }
  }
 }
 if(uBloomStrength>.001){
  if(uBloomHighDefinition!=0){
   scene.rgb+=texture2D(bloomTex,uv).rgb*uBloomStrength;
  }else{
  vec2 pixel=1.0/max(uAoParameters.xy,vec2(1.0));
  vec3 glow=vec3(0.0);
  for(int sampleIndex=0;sampleIndex<4;sampleIndex++){
   vec2 direction=sampleIndex==0?vec2(1,0):sampleIndex==1?vec2(-1,0):
                  sampleIndex==2?vec2(0,1):vec2(0,-1);
   vec2 at=uv+direction*pixel*3.0;
   vec4 receiver=texture2D(positionTex,at);
   float emissive=step(.125,mod(fract(receiver.w),.5));
   glow+=texture2D(sceneTex,at).rgb*emissive;
  }
  scene.rgb+=glow*uBloomStrength*.25;
  }
 }
 // Integrate directional sunlight along the camera ray through the
 // current world shadow map. Samples outside the map add no unverified light.
 if(uSunRaySamples>0&&uVolumeRange.z>0.0){
  float depth=texture2D(sceneDepth,uv).r;
  vec4 endpoint=uInverseProjection*vec4(uv*2.0-1.0,depth*2.0-1.0,1.0);
  if(abs(endpoint.w)>.000001){
   vec3 eyePosition=endpoint.xyz/endpoint.w;
   float distance=min(length(eyePosition),uVolumeRange.x);
   if(distance>.001){
    vec3 ray=normalize(eyePosition);
    if(uUltraHigh!=0){
     scene.rgb+=uSunColor*aeroShaftLight(uVolumeShadowMap,vec3(1.0,0.0,0.0),ray,
         distance,uVolumeSunDirection,uVolumeRange.y);
     gl_FragColor=vec4(max(scene.rgb,vec3(0.0)),scene.a);
     return;
    }
    int sampleCount=uSunRaySamples>32?32:uSunRaySamples;
    float stepLength=distance/float(sampleCount);
    float worldStep=stepLength*uVolumeRange.y;
    float transmittance=1.0,scattered=0.0;
    float absorption=exp(-.025*worldStep);
    vec4 shadowRay=uEyeToVolumeShadow*vec4(ray,0.0);
    for(int stepIndex=0;stepIndex<32;stepIndex++){
     if(stepIndex>=sampleCount)break;
     float sampleDistance=(float(stepIndex)+.5)*stepLength;
     vec4 projected=uEyeToVolumeShadow[3]+shadowRay*sampleDistance;
     if(projected.w>0.0){
      vec3 coord=projected.xyz/projected.w*.5+.5;
      if(all(greaterThan(coord,vec3(0.0)))&&all(lessThan(coord,vec3(1.0)))){
       float blocker=texture2D(uVolumeShadowMap,coord.xy).r;
       float visible=step(coord.z-.0015,blocker);
       scattered+=transmittance*(1.0-absorption)*visible;
      }
     }
     transmittance*=absorption;
    }
    float g=.60;
    float cosine=clamp(dot(ray,normalize(uVolumeSunDirection)),-1.0,1.0);
    float phase=.07957747155*(1.0-g*g)/pow(max(1.0+g*g-2.0*g*cosine,.001),1.5);
    scene.rgb+=uSunColor*uVolumeRange.z*scattered*phase;
   }
  }
 }
 gl_FragColor=vec4(uUltraHigh!=0?max(scene.rgb,vec3(0.0)):clamp(scene.rgb,0.0,1.0),scene.a);
}
