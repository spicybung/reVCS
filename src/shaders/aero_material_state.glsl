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

uniform int uUltraMaterialClass,uUltraProbeAvailable;
uniform vec4 uUltraWeather;
uniform vec3 uUltraHullLight; // water height, wave time, sunlight
uniform mat4 uUltraEyeToWorld;
uniform sampler2D uUltraProbeTexture;
uniform vec3 uUltraProbeOrigin,uUltraProbeMin,uUltraProbeMax;
uniform vec3 uUltraProbeIrradiance[4];
vec3 aeroShadingGeometric=vec3(0.0),aeroShadingTangent=vec3(0.0);
float aeroShadingMaterialClass=0.0;
float aeroShadingSpecularGain=1.0;
vec3 aeroUltraWorldPosition(vec3 eye) {return (uUltraEyeToWorld*vec4(eye,1.0)).xyz;}
vec3 aeroUltraWorldDirection(vec3 eye) {
 return aeroMaterialUnit(mat3(uUltraEyeToWorld)*eye,vec3(0.0,0.0,1.0));
}
vec2 aeroUltraAtlasUv(vec3 direction) {
 vec3 a=abs(direction);
 vec2 uv;float face;
 if(a.x>=a.y&&a.x>=a.z){face=direction.x>=0.0?0.0:1.0;uv=vec2(direction.x>=0.0?-direction.z:direction.z,-direction.y)/max(a.x,1.e-5);}
 else if(a.y>=a.z){face=direction.y>=0.0?2.0:3.0;uv=vec2(direction.x,direction.y>=0.0?direction.z:-direction.z)/max(a.y,1.e-5);}
 else{face=direction.z>=0.0?4.0:5.0;uv=vec2(direction.z>=0.0?direction.x:-direction.x,-direction.y)/max(a.z,1.e-5);}
 uv=clamp(uv*.5+.5,vec2(.015625),vec2(.984375));
 return (vec2(mod(face,3.0),floor(face/3.0))+uv)/vec2(3.0,2.0);
}
float aeroUltraProbeWeight(vec3 position) {
 if(uUltraProbeAvailable==0)return 0.0;
 vec3 extent=max(uUltraProbeMax-uUltraProbeMin,vec3(.01));
 vec3 edge=min(position-uUltraProbeMin,uUltraProbeMax-position)/extent;
 float boxFade=smoothstep(-.02,.08,min(edge.x,min(edge.y,edge.z)));
 return boxFade*(1.0-smoothstep(70.0,104.0,length(position-uUltraProbeOrigin)));
}
uniform sampler2D uUltraGiTexture;
uniform vec4 uUltraGiOrigin,uUltraGiParameters;
vec4 aeroUltraGiTexel(float probe,float column) {
 return texture2D(uUltraGiTexture,vec2((column+.5)*uUltraGiParameters.y,(probe+.5)*uUltraGiParameters.z));
}
vec4 aeroUltraDiffuseVolume(vec3 position,vec3 normal) {
 if(uUltraGiParameters.w<.5)return vec4(0.0);
 position+=normal*.16;
 vec3 coordinate=(position-uUltraGiOrigin.xyz)/vec3(uUltraGiOrigin.w,uUltraGiOrigin.w,uUltraGiParameters.x);
 vec3 outside=max(-coordinate,coordinate-vec3(2.0,2.0,1.0));
 float fade=1.0-smoothstep(0.0,.75,max(outside.x,max(outside.y,outside.z)));
 if(fade<=0.0)return vec4(0.0);
 coordinate=clamp(coordinate,vec3(0.0),vec3(2.0,2.0,1.0));
 vec3 base=min(floor(coordinate),vec3(1.0,1.0,0.0)),fraction=coordinate-base;
 vec3 sum=vec3(0.0);float total=0.0;
 for(int corner=0;corner<8;++corner) {
  vec3 offset=vec3(mod(float(corner),2.0),mod(floor(float(corner)/2.0),2.0),floor(float(corner)/4.0));
  vec3 cell=base+offset;
  float index=cell.x+cell.y*3.0+cell.z*9.0;
  vec4 probe=aeroUltraGiTexel(index,0.0);
  if(probe.w<.5)continue;
  vec3 direction=position-probe.xyz;float distance=length(direction);
  direction/=max(distance,1.e-5);
  vec3 absolute=abs(direction);
  float axis=absolute.x>=absolute.y&&absolute.x>=absolute.z?0.0:absolute.y>=absolute.z?1.0:2.0;
  float signedAxis=axis==0.0?direction.x:axis==1.0?direction.y:direction.z;
  vec4 moments=aeroUltraGiTexel(index,5.0+axis);
  vec2 selected=signedAxis>=0.0?moments.xy:moments.zw;
  float variance=max(selected.y-selected.x*selected.x,.04);
  float delta=max(distance-selected.x-.20,0.0);
  float visibility=variance/(variance+delta*delta);
  visibility=visibility*visibility*visibility;
  vec3 trilinear=mix(vec3(1.0)-fraction,fraction,offset);
  float facing=pow(clamp(dot(normal,-direction)*.5+.5,0.0,1.0),2.0)+.04;
  float weight=trilinear.x*trilinear.y*trilinear.z*facing*visibility;
  if(weight<=1.e-5)continue;
  vec3 irradiance=aeroUltraGiTexel(index,1.0).rgb+aeroUltraGiTexel(index,2.0).rgb*normal.x+
      aeroUltraGiTexel(index,3.0).rgb*normal.y+aeroUltraGiTexel(index,4.0).rgb*normal.z;
  sum+=max(irradiance,vec3(0.0))*weight;total+=weight;
 }
 if(total<=1.e-5)return vec4(0.0);
 return vec4(sum/total,fade);
}
vec3 aeroUltraProbeDiffuse(vec3 eye,vec3 normal) {
 vec3 position=aeroUltraWorldPosition(eye),n=aeroUltraWorldDirection(normal);
 vec4 volume=aeroUltraDiffuseVolume(position,n);
 float weight=aeroUltraProbeWeight(position);
 vec3 fallback=max(uUltraProbeIrradiance[0]+uUltraProbeIrradiance[1]*n.x+
     uUltraProbeIrradiance[2]*n.y+uUltraProbeIrradiance[3]*n.z,vec3(0.0))*weight;
 return mix(fallback,volume.rgb,volume.a);
}
vec4 aeroUltraProbeReflection(vec3 eye,vec3 reflected,float roughness) {
 vec3 position=aeroUltraWorldPosition(eye);
 float weight=aeroUltraProbeWeight(position);
 if(weight<=0.0)return vec4(0.0);
 vec3 direction=aeroUltraWorldDirection(reflected);
 direction=aeroUltraProbeDirection(position,direction,uUltraProbeOrigin,uUltraProbeMin,uUltraProbeMax);
 vec3 tangent=aeroMaterialTangent(direction,vec3(0.0));
 vec3 bitangent=cross(direction,tangent);
 float radius=roughness*roughness*.38;
 vec3 color=texture2D(uUltraProbeTexture,aeroUltraAtlasUv(direction)).rgb*.4;
 color+=texture2D(uUltraProbeTexture,aeroUltraAtlasUv(aeroMaterialUnit(direction+tangent*radius,direction))).rgb*.15;
 color+=texture2D(uUltraProbeTexture,aeroUltraAtlasUv(aeroMaterialUnit(direction-tangent*radius,direction))).rgb*.15;
 color+=texture2D(uUltraProbeTexture,aeroUltraAtlasUv(aeroMaterialUnit(direction+bitangent*radius,direction))).rgb*.15;
 color+=texture2D(uUltraProbeTexture,aeroUltraAtlasUv(aeroMaterialUnit(direction-bitangent*radius,direction))).rgb*.15;
 return vec4(color,weight);
}
vec2 aeroUltraHash(vec2 coordinate) {
 vec3 p=fract(vec3(coordinate.x,coordinate.y,coordinate.x)*vec3(.1031,.1030,.0973));
 p+=dot(p,p.yzx+33.33);
 return fract((p.xx+p.yz)*p.zy);
}
vec4 aeroUltraDetailSample(sampler2D source,vec2 uv,vec2 dx,vec2 dy) {
#if defined(GL_ARB_shader_texture_lod) || defined(GL_ES)
 return texture2DGradARB(source,uv,dx,dy);
#else
 return texture2D(source,uv);
#endif
}
vec4 aeroUltraStochastic(sampler2D source,vec2 uv,vec2 dx,vec2 dy) {
 vec2 skew=vec2(uv.x-uv.y*.577350269,uv.y*1.154700538);
 vec2 cell=floor(skew),fraction=fract(skew);
 bool lower=fraction.x+fraction.y<1.0;
 vec2 first=cell+(lower?vec2(0.0):vec2(1.0));
 vec2 second=cell+vec2(1.0,0.0),third=cell+vec2(0.0,1.0);
 vec3 weights=lower?vec3(1.0-fraction.x-fraction.y,fraction.x,fraction.y):
     vec3(fraction.x+fraction.y-1.0,1.0-fraction.y,1.0-fraction.x);
 weights=weights*weights*(3.0-2.0*weights);
 weights/=max(weights.x+weights.y+weights.z,1.e-5);
 return aeroUltraDetailSample(source,uv+aeroUltraHash(first),dx,dy)*weights.x+
     aeroUltraDetailSample(source,uv+aeroUltraHash(second),dx,dy)*weights.y+
     aeroUltraDetailSample(source,uv+aeroUltraHash(third),dx,dy)*weights.z;
}
vec3 aeroUltraTerrainDetail(sampler2D source,vec3 albedo,vec3 eye,vec3 geometric,float materialClass) {
 if(materialClass!=6.0&&materialClass!=7.0)return albedo;
 vec3 position=aeroUltraWorldPosition(eye),normal=aeroUltraWorldDirection(geometric);
 float fade=1.0-smoothstep(30.0,85.0,length(eye)*length(uUltraEyeToWorld[0].xyz));
 if(fade<=0.0)return albedo;
 float scale=materialClass==6.0?.62:.34;
 vec3 positionDx=dFdx(position)*scale,positionDy=dFdy(position)*scale;
 vec3 weights=pow(abs(normal),vec3(6.0));
 weights/=max(weights.x+weights.y+weights.z,1.e-5);
 vec3 detail=vec3(0.0);
 if(weights.x>.015)detail+=aeroUltraStochastic(source,position.yz*scale,positionDx.yz,positionDy.yz).rgb*weights.x;
 if(weights.y>.015)detail+=aeroUltraStochastic(source,position.xz*scale,positionDx.xz,positionDy.xz).rgb*weights.y;
 if(weights.z>.015)detail+=aeroUltraStochastic(source,position.xy*scale,positionDx.xy,positionDy.xy).rgb*weights.z;
 float luminance=max(dot(detail,vec3(.2126,.7152,.0722)),.06);
 vec3 modulation=clamp(detail/luminance,vec3(.65),vec3(1.35));
 modulation*=clamp(.8+luminance*.65,.8,1.18);
 return albedo*mix(vec3(1.0),modulation,.32*fade);
}

uniform sampler2D uUltraCloudShadowTexture;
uniform vec4 uUltraCloudOrigin,uUltraCloudProjection;
float aeroUltraCloudVisibility(vec3 eye) {
 if(uUltraCloudOrigin.w<.5)return 1.0;
 vec3 position=aeroUltraWorldPosition(eye);
 if(position.z>=uUltraCloudProjection.z)return 1.0;
 vec2 projected=position.xy-position.z*uUltraCloudProjection.xy;
 vec2 coordinate=(projected-uUltraCloudOrigin.xy)*uUltraCloudOrigin.z;
 vec2 edge=min(coordinate,vec2(1.0)-coordinate);
 float fade=smoothstep(.015625,.0625,min(edge.x,edge.y));
 if(fade<=0.0)return 1.0;
 vec4 cloud=texture2D(uUltraCloudShadowTexture,coordinate);
 return mix(1.0,cloud.r,fade*cloud.a);
}

// Reflect three intersecting wave fronts onto the side of the hull. The
// Jacobian of their slopes concentrates light where reflected rays meet.
vec3 aeroHullCaustics(vec3 position,vec3 normal,vec3 light,vec3 albedo,vec3 water) {
 float rise=position.z-water.x;
 float band=smoothstep(-.24,.04,rise)*(1.0-smoothstep(.24,1.55,rise));
 float side=1.0-smoothstep(.04,.56,normal.z);
 float facing=max(dot(normal,vec3(light.xy,-light.z)),0.0);
 vec2 p=position.xy+rise*(light.xy/max(.35,light.z)+normal.xy*.5);
 vec2 q=p*1.65+rise*vec2(.8,-1.45);
 float footprint=max(length(dFdx(q)),length(dFdy(q)));
 float resolved=1.0-smoothstep(.12,.65,footprint);
 vec2 a=vec2(1.61,.87),b=vec2(-1.28,1.93),c=vec2(3.47,-2.19);
 vec3 waves=sin(vec3(dot(q,a),dot(q,b),dot(q,c))+water.y*vec3(2.65,-3.12,4.31));
 vec3 slope=waves*vec3(-.009,-.007,-.0025)*(9.0+4.0*clamp(rise,0.0,1.0));
 float xx=1.0+dot(slope,vec3(a.x*a.x,b.x*b.x,c.x*c.x));
 float yy=1.0+dot(slope,vec3(a.y*a.y,b.y*b.y,c.y*c.y));
 float xy=dot(slope,vec3(a.x*a.y,b.x*b.y,c.x*c.y));
 float focus=max(1.0/max(abs(xx*yy-xy*xy),.16+.55*footprint)-1.0,0.0);
 float intensity=water.z*band*side*(.38+.62*facing)*resolved*focus;
 return vec3(.29,.77,1.0)*(.025+.145*albedo)*intensity;
}
