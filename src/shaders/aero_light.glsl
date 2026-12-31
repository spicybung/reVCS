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

// Point lights: same falloff in the world pass and the full-screen pass.
uniform int uPointCount;
uniform vec3 uPointPosition[8],uPointColor[8];
uniform vec3 uPointRange[8],uPointDirection[8];
uniform vec3 uUpEye;
uniform float uAeroWet;
uniform int uLightingModel;
uniform int uAeroCharacterMaterial;

// @aero_material@

vec3 safeNormal(vec3 v){return v*inversesqrt(max(dot(v,v),1e-16));}

vec3 aeroNormalOr(vec3 value,vec3 fallback){
 float lengthSquared=dot(value,value);
 return lengthSquared>1e-8&&lengthSquared<1e20?value*inversesqrt(lengthSquared):fallback;
}

bool aeroUltraSurface(int materialKind){
 return uUltraHigh!=0&&uLightingModel==2&&materialKind>=0&&materialKind<=4;
}

float aeroSurfaceRoughness(float gloss,float reflectivity,float wet,int materialKind){
 float minimumRoughness=materialKind==2?.48:mix(mix(.62,.24,reflectivity),.18,wet);
 return clamp(max(1.0-gloss,minimumRoughness),.18,1.0);
}

float aeroFilteredRoughness(vec3 normal,float roughness){
 vec3 dx=dFdx(normal),dy=dFdy(normal);
 float variance=min(.5*(dot(dx,dx)+dot(dy,dy)),.25);
 return sqrt(clamp(roughness*roughness+variance,0.0,1.0));
}

// Character lighting uses a reflection-vector Phong highlight. Keeping this
// separate from the world response lets painted surfaces retain their own
// roughness and grazing behaviour.
vec3 aeroCharacterPhongLight(vec3 normal,vec3 view,vec3 light,vec3 albedo,
    float roughness,float coverage){
 vec3 geometric=dot(aeroShadingGeometric,aeroShadingGeometric)>.5?aeroShadingGeometric:normal;
 return aeroUltraMaterialResponse(albedo,normal,geometric,aeroShadingTangent,view,light,
     roughness,coverage,aeroShadingMaterialClass,uAeroCharacterMaterial==0?-1.0:float(uAeroCharacterMaterial),uUltraWeather.x);
}
vec3 aeroDielectricLight(vec3 normal,vec3 view,vec3 light,vec3 albedo,float roughness,float coverage){
 vec3 geometric=dot(aeroShadingGeometric,aeroShadingGeometric)>.5?aeroShadingGeometric:normal;
 return aeroUltraMaterialResponse(albedo,normal,geometric,aeroShadingTangent,view,light,
     roughness,coverage*aeroShadingSpecularGain,aeroShadingMaterialClass,0.0,uUltraWeather.x);
}

vec3 aeroCompositeLocalLight(vec3 scene,vec3 light){
 if(uUltraHigh!=0)return max(scene,vec3(0.0))+max(light,vec3(0.0));
 vec3 headroom=max(vec3(1.0)-clamp(scene,0.0,1.0),vec3(0.0));
 vec3 gain=max(light,vec3(0.0));
 return scene+headroom*gain/(vec3(1.0)+gain);
}

// Integer codes stay exact in the half-float position target.
float aeroDeferredMaterialKey(float encoded) {
 return uUltraHigh!=0?floor(max(encoded-1.0,0.0)/32.0):floor(encoded/8.0);
}
// Do not blur reflected colours across a depth, normal or material boundary.
float aeroReflectionTapWeight(vec4 hitPosition,vec3 hitNormal,
    vec4 neighbourPosition,vec3 neighbourNormal,float thickness){
 if(neighbourPosition.w<=.5)return 0.0;
 float normalLengthSquared=dot(neighbourNormal,neighbourNormal);
 if(normalLengthSquared<=1e-8||normalLengthSquared>=1e20)return 0.0;
 if(aeroDeferredMaterialKey(hitPosition.w)!=aeroDeferredMaterialKey(neighbourPosition.w))return 0.0;
 float alignment=dot(hitNormal,neighbourNormal*inversesqrt(normalLengthSquared));
 float normalWeight=smoothstep(.65,.95,alignment);
 float depthWeight=1.0-smoothstep(thickness,thickness*2.0,
     abs(neighbourPosition.z-hitPosition.z));
 return normalWeight*depthWeight;
}

float aeroConeWeight(vec3 surfaceToLight,vec3 emissionAxis,float cutoff){
 if(cutoff<0.0)return 1.0;
 return smoothstep(cutoff,min(cutoff+.08,.99999),dot(-surfaceToLight,emissionAxis));
}

// @aero_cluster@

vec3 aeroPointLight(vec3 position,vec3 normal,vec3 view,vec3 albedo,float gloss,float wet,
    int materialKind,float coverage){
 vec3 result=vec3(0.0);
 for(int i=0;i<8;i++)if(i<uPointCount){
  vec3 delta=uPointPosition[i]-position;
  float radius=max(uPointRange[i].x,.0001);
  float distanceSquared=dot(delta,delta);
  if(distanceSquared>=radius*radius)continue;
  float distance=sqrt(distanceSquared);
  vec3 light=delta/max(distance,.0001);
  float cone=aeroConeWeight(light,uPointDirection[i],uPointRange[i].z);
  if(cone<=0.0)continue;
  float fade=1.0-smoothstep(0.0,radius,distance);
  if(aeroUltraSurface(materialKind)){
   vec3 response=materialKind==2?
       aeroCharacterPhongLight(normal,view,light,albedo,1.0-gloss,coverage):
       aeroDielectricLight(normal,view,light,albedo,1.0-gloss,coverage);
   vec3 geometric=dot(aeroShadingGeometric,aeroShadingGeometric)>.5?aeroShadingGeometric:normal;
   float visibility=aeroActorLocalVisibility(uPointPosition[i],position,geometric,light);
   result+=uPointColor[i]*(cone*fade*fade*visibility)*response;
   continue;
  }
  float diffuse=max(dot(normal,light),0.0);
  float specAngle=uLightingModel==1 ? max(dot(reflect(-light,normal),view),0.0)
                                : max(dot(normal,safeNormal(light+view)),0.0);
  float specPower=uLightingModel==1?mix(8.0,48.0,gloss):mix(12.0,110.0,gloss);
  float highlight=uLightingModel==0?0.0:pow(specAngle,specPower)*diffuse*gloss;

  // Wet roads stretch the lamp towards the camera (authored reflection flag).
  float reflection=0.0;
  if(wet>0.0&&uPointRange[i].y>0.0){
   vec3 up=safeNormal(uUpEye);
   vec3 h=safeNormal(light+view);
   vec3 across=safeNormal(cross(up,view));
   float side=dot(h,across),along=max(1.0-dot(h,up),0.0);
   reflection=wet*exp(-side*side*75.0-along*12.0)*diffuse*.42;
  }
  result+=uPointColor[i]*(cone*fade*fade)*(albedo*diffuse+vec3(highlight+reflection));
 }
 if(uUltraHigh!=0)result+=aeroClusteredPointLight(position,normal,view,albedo,
     1.0-gloss,coverage,aeroShadingMaterialClass,materialKind==2?
         (uAeroCharacterMaterial==0?-1.0:float(uAeroCharacterMaterial)):0.0);
 return result;
}
