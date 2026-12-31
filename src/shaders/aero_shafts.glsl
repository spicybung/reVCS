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

uniform mat4 uShaftCascades[3];
uniform vec3 uShaftSplits;
uniform float uShaftTexel;

float aeroShaftVisibility(sampler2D atlas,vec3 decode,vec4 clip,vec2 tile) {
 vec3 p=clip.xyz/max(clip.w,.000001)*.5+.5;
 if(clip.w<=0.0||any(lessThanEqual(p,vec3(0.0)))||any(greaterThanEqual(p,vec3(1.0))))return 0.0;
 vec2 coord=tile+.5*clamp(p.xy,uShaftTexel,1.0-uShaftTexel);
 float blocker=dot(texture2D(atlas,coord).rgb,decode);
 return smoothstep(-.55*uShaftTexel,.35*uShaftTexel,blocker-p.z);
}

float aeroShaftLight(sampler2D atlas,vec3 decode,vec3 ray,float distanceToSurface,
                     vec3 direction,float worldPerEye) {
 float cosine=clamp(dot(ray,direction)/max(length(direction),.00001),-1.0,1.0);
 float reach=min(min(distanceToSurface,uShaftSplits.z/max(-ray.z,.001))*worldPerEye,112.0);
 if(reach<.4||cosine<=.1||ray.z>=0.0)return 0.0;
 float loss=1.0-exp(-reach*.019);
 float jitter=fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))));
 vec4 slope0=uShaftCascades[0]*vec4(ray,0.0);
 vec4 slope1=uShaftCascades[1]*vec4(ray,0.0);
 vec4 slope2=uShaftCascades[2]*vec4(ray,0.0);
 float sum=0.0;
 for(int i=0;i<24;++i) {
  float t=-log(1.0-loss*(float(i)+.2+.6*jitter)/24.0)/(.019*worldPerEye);
  float z=-ray.z*t;
  float visibility;
  if(z<=uShaftSplits.x) {
   visibility=aeroShaftVisibility(atlas,decode,uShaftCascades[0][3]+slope0*t,vec2(0.0));
   if(z>.88*uShaftSplits.x)
    visibility=mix(visibility,aeroShaftVisibility(atlas,decode,uShaftCascades[1][3]+slope1*t,vec2(.5,0.0)),
        smoothstep(.88*uShaftSplits.x,uShaftSplits.x,z));
  } else if(z<=uShaftSplits.y) {
   visibility=aeroShaftVisibility(atlas,decode,uShaftCascades[1][3]+slope1*t,vec2(.5,0.0));
   if(z>.88*uShaftSplits.y)
    visibility=mix(visibility,aeroShaftVisibility(atlas,decode,uShaftCascades[2][3]+slope2*t,vec2(0.0,.5)),
        smoothstep(.88*uShaftSplits.y,uShaftSplits.y,z));
  } else visibility=aeroShaftVisibility(atlas,decode,uShaftCascades[2][3]+slope2*t,vec2(0.0,.5));
  sum+=visibility;
 }
 float phase=.17/(1.0+9.0*(1.0-cosine))+.11/(1.0+78.0*(1.0-cosine));
 return loss*sum/24.0*phase*smoothstep(.1,.66,cosine);
}
