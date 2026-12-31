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

// Projected orthographic coordinates include the native depth remap.
// texel is the reciprocal map side. decode selects native or RGB24 depth.
float aeroMoonShadowVisibility(sampler2D shadowMap,vec3 projected,float texel,
    float ndl,vec3 decode,float strength) {
 if(texel<=0.0||strength<=0.0||ndl<=0.0||
     any(lessThanEqual(projected,vec3(0.0)))||any(greaterThanEqual(projected,vec3(1.0))))return 1.0;
 vec3 dx=dFdx(projected),dy=dFdy(projected);
 float determinant=dx.x*dy.y-dx.y*dy.x;
 vec2 gradient=vec2(0.0);
 if(abs(determinant)>1.e-12)
  gradient=clamp(vec2(dx.z*dy.y-dy.z*dx.y,dy.z*dx.x-dx.z*dy.x)/determinant,
      vec2(-3.0),vec2(3.0));
 float tangentSlope=sqrt(max(1.0-ndl*ndl,0.0))/max(ndl,.12);
 float bias=texel*(.18+.09*min(tangentSlope,4.0));
 vec2 pixel=projected.xy/texel-.5;
 vec2 center=(floor(pixel)+.5)*texel;
 vec2 fraction=fract(pixel);
 float visible=0.0,total=0.0;
 for(int y=-1;y<=2;++y)for(int x=-1;x<=2;++x){
  vec2 tap=vec2(float(x),float(y));
  vec2 weight=max(vec2(0.0),vec2(2.0)-abs(tap-fraction));
  float w=weight.x*weight.y;
  vec2 coordinate=center+tap*texel;
  float depth=dot(texture2D(shadowMap,coordinate).rgb,decode);
  float receiver=projected.z+dot(gradient,coordinate-projected.xy)-bias;
  visible+=w*step(receiver,depth);
  total+=w;
 }
 float distanceToEdge=min(min(projected.x,projected.y),min(1.0-projected.x,1.0-projected.y));
 float edge=smoothstep(2.0*texel,max(8.0*texel,.035),distanceToEdge);
 return 1.0-(1.0-visible/max(total,.001))*clamp(strength,0.0,1.0)*edge;
}



float aeroShadowPcss(sampler2D shadowMap,vec3 p,vec3 dx,vec3 dy,float texel,
    vec4 tile,float depthToRadius,float ndl,vec3 decode,float strength) {
 if(ndl<=0.0||texel<=0.0||strength<=0.0||
     any(lessThanEqual(p,vec3(0.0)))||any(greaterThanEqual(p,vec3(1.0))))return 1.0;
 vec2 uv=tile.xy+p.xy*tile.zw;
 dx.xy*=tile.zw;dy.xy*=tile.zw;
 float determinant=dx.x*dy.y-dx.y*dy.x;
 vec2 gradient=vec2(0.0);
 if(abs(determinant)>1.e-12)
  gradient=clamp(vec2(dx.z*dy.y-dy.z*dx.y,dy.z*dx.x-dx.z*dy.x)/determinant,vec2(-8.0),vec2(8.0));
 float slope=sqrt(max(1.0-ndl*ndl,0.0))/max(ndl,.16);
 float bias=texel/tile.z*(.10+.06*min(slope,4.0));
 vec2 lower=tile.xy+vec2(.5*texel),upper=tile.xy+tile.zw-vec2(.5*texel);
 float searchRadius=clamp(p.z*depthToRadius*tile.z,2.0*texel,18.0*texel);
 float blockerSum=0.0,blockerWeight=0.0;
 for(int tap=0;tap<12;++tap) {
  float angle=float(tap)*2.39996323;
  vec2 offset=vec2(cos(angle),sin(angle))*sqrt((float(tap)+.5)/12.0)*searchRadius;
  vec2 sampleUv=clamp(uv+offset,lower,upper);
  if(tile.z>.99)sampleUv=(floor((tap==0?uv:sampleUv)/texel)+.5)*texel;
  float depth=dot(texture2D(shadowMap,sampleUv).rgb,decode);
  float planarDepth=depth-dot(gradient,sampleUv-uv);
  float blocked=1.0-step(p.z-bias,planarDepth);
  blockerSum+=planarDepth*blocked;blockerWeight+=blocked;
 }
 if(blockerWeight<.5)return 1.0;
 float separation=max(p.z-blockerSum/blockerWeight,0.0);
 float radius=clamp(separation*depthToRadius*tile.z,.75*texel,18.0*texel);
 float visibility=0.0;
 for(int tap=0;tap<16;++tap) {
  float angle=float(tap)*2.39996323;
  vec2 offset=vec2(cos(angle),sin(angle))*sqrt((float(tap)+.5)/16.0)*radius;
  vec2 sampleUv=clamp(uv+offset,lower,upper);
  if(tile.z>.99)sampleUv=(floor((tap==0?uv:sampleUv)/texel)+.5)*texel;
  float depth=dot(texture2D(shadowMap,sampleUv).rgb,decode);
  visibility+=step(p.z+dot(gradient,sampleUv-uv)-bias,depth);
 }
 float edge=min(min(p.x,1.0-p.x),min(p.y,1.0-p.y));
 float coverage=smoothstep(2.0*texel/tile.z,8.0*texel/tile.z,edge);
 return mix(1.0,visibility/16.0,coverage*clamp(strength,0.0,1.0));
}

float aeroCascadeTap(sampler2D shadowMap,mat4 matrix,vec3 eye,vec3 eyeDx,vec3 eyeDy,
    float texel,vec2 tile,float ndl,vec3 decode,float strength) {
 vec4 clip=matrix*vec4(eye,1.0);
 vec3 p=clip.xyz/clip.w;
 vec4 clipDx=matrix*vec4(eyeDx,0.0),clipDy=matrix*vec4(eyeDy,0.0);
 vec3 dx=(clipDx.xyz-p*clipDx.w)*(.5/clip.w);
 vec3 dy=(clipDy.xyz-p*clipDy.w)*(.5/clip.w);
 return aeroShadowPcss(shadowMap,p*.5+.5,dx,dy,texel,vec4(tile,.5,.5),.011625,ndl,decode,strength);
}

float aeroCascadedShadow(sampler2D shadowMap,vec3 eye,float texel,float ndl,vec3 decode,float strength) {
 vec3 eyeDx=dFdx(eye),eyeDy=dFdy(eye);
 float distance=-eye.z;
 float first=1.0,second=1.0;
 if(distance<=uShadowCascadeSplits.x) {
  first=aeroCascadeTap(shadowMap,uShadowCascadeMatrix[0],eye,eyeDx,eyeDy,texel,vec2(0.0),ndl,decode,strength);
  if(distance>uShadowCascadeSplits.x*.88) {
   second=aeroCascadeTap(shadowMap,uShadowCascadeMatrix[1],eye,eyeDx,eyeDy,texel,vec2(.5,0.0),ndl,decode,strength);
   first=mix(first,second,smoothstep(uShadowCascadeSplits.x*.88,uShadowCascadeSplits.x,distance));
  }
 } else if(distance<=uShadowCascadeSplits.y) {
  first=aeroCascadeTap(shadowMap,uShadowCascadeMatrix[1],eye,eyeDx,eyeDy,texel,vec2(.5,0.0),ndl,decode,strength);
  if(distance>uShadowCascadeSplits.y*.88) {
   second=aeroCascadeTap(shadowMap,uShadowCascadeMatrix[2],eye,eyeDx,eyeDy,texel,vec2(0.0,.5),ndl,decode,strength);
   first=mix(first,second,smoothstep(uShadowCascadeSplits.y*.88,uShadowCascadeSplits.y,distance));
  }
 } else {
  first=aeroCascadeTap(shadowMap,uShadowCascadeMatrix[2],eye,eyeDx,eyeDy,texel,vec2(0.0,.5),ndl,decode,strength);
 }
 return mix(first,1.0,smoothstep(uShadowCascadeSplits.z*.90,uShadowCascadeSplits.z,distance));
}
