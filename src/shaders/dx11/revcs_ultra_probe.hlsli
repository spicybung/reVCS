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

float4 aeroUltraDiffuseVolume(float3 position,float3 normal) {
 if(uUltraGiParameters.w<.5)return (0.0).xxxx;
 position+=normal*.16;
 float3 coordinate=(position-uUltraGiOrigin.xyz)/float3(uUltraGiOrigin.w,uUltraGiOrigin.w,uUltraGiParameters.x);
 float3 outside=max(-coordinate,coordinate-float3(2.0,2.0,1.0));
 float fade=1.0-smoothstep(0.0,.75,max(outside.x,max(outside.y,outside.z)));
 if(fade<=0.0)return (0.0).xxxx;
 coordinate=clamp(coordinate,(0.0).xxx,float3(2.0,2.0,1.0));
 float3 base=min(floor(coordinate),float3(1.0,1.0,0.0)),fraction=coordinate-base;
 float3 sum=(0.0).xxx;float total=0.0;
 for(int corner=0;corner<8;++corner) {
  float3 offset=float3(fmod(float(corner),2.0),fmod(floor(float(corner)/2.0),2.0),floor(float(corner)/4.0));
  float3 cell=base+offset;
  float index=cell.x+cell.y*3.0+cell.z*9.0;
  float4 probe=aeroUltraGiTexel(index,0.0);
  if(probe.w<.5)continue;
  float3 direction=position-probe.xyz;float distance=length(direction);
  direction/=max(distance,1.e-5);
  float3 absolute=abs(direction);
  float axis=absolute.x>=absolute.y&&absolute.x>=absolute.z?0.0:absolute.y>=absolute.z?1.0:2.0;
  float signedAxis=axis==0.0?direction.x:axis==1.0?direction.y:direction.z;
  float4 moments=aeroUltraGiTexel(index,5.0+axis);
  float2 selected=signedAxis>=0.0?moments.xy:moments.zw;
  float variance=max(selected.y-selected.x*selected.x,.04);
  float delta=max(distance-selected.x-.20,0.0);
  float visibility=variance/(variance+delta*delta);
  visibility=visibility*visibility*visibility;
  float3 trilinear=lerp((1.0).xxx-fraction,fraction,offset);
  float facing=pow(clamp(dot(normal,-direction)*.5+.5,0.0,1.0),2.0)+.04;
  float weight=trilinear.x*trilinear.y*trilinear.z*facing*visibility;
  if(weight<=1.e-5)continue;
  float3 irradiance=aeroUltraGiTexel(index,1.0).rgb+aeroUltraGiTexel(index,2.0).rgb*normal.x+
      aeroUltraGiTexel(index,3.0).rgb*normal.y+aeroUltraGiTexel(index,4.0).rgb*normal.z;
  sum+=max(irradiance,(0.0).xxx)*weight;total+=weight;
 }
 if(total<=1.e-5)return (0.0).xxxx;
 return float4(sum/total,fade);
}
