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

float aeroSurfaceHeight(vec2 uv,vec2 gx,vec2 gy) {
#if __VERSION__ >= 300
 return textureGrad(uNormalMap,uv,gx,gy).a;
#else
 return texture2D(uNormalMap,uv).a;
#endif
}
vec2 aeroSurfacePom(vec2 base,vec2 gx,vec2 gy,vec3 tangentView,float worldDistance,float depth) {
 float fade=(1.0-smoothstep(18.0,50.0,worldDistance))*smoothstep(.12,.35,tangentView.z);
 fade*=1.0-smoothstep(.025,.075,max(length(gx),length(gy)));
 if(depth<=0.0||fade<.012||texture2D(tex0,base).a<.985)return base;
 int steps=int(floor(mix(3.0,8.0,1.0-clamp(tangentView.z,0.0,1.0))+.5));
 float layer=1.0/float(steps);
 vec2 travel=clamp(tangentView.xy/max(tangentView.z,.25),vec2(-2.0),vec2(2.0))*depth*fade;
 vec2 stepUv=travel*layer,at=base;
 float ray=0.0,lastGap=1.0-aeroSurfaceHeight(at,gx,gy),gap=lastGap;
 for(int i=0;i<8;++i) {
  if(i>=steps||gap<=0.0)break;
  lastGap=gap;at-=stepUv;ray+=layer;
  gap=1.0-aeroSurfaceHeight(at,gx,gy)-ray;
 }
 if(ray==0.0)return base;
 vec2 result=at+stepUv*clamp(-gap/max(lastGap-gap,.0001),0.0,1.0);
 // Both coverage samples come from the original diffuse raster. Keep the silhouette and thin leaf gaps fixed.
 if(texture2D(tex0,mix(base,result,.5)).a<.985||texture2D(tex0,result).a<.985)return base;
 return result;
}
