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

float aeroContactVisibility(Texture2D<float> sceneDepth,row_major float4x4 projection,
    row_major float4x4 inverseProjection,float2 viewportSize,float3 eye,float3 normal,
    float3 light,float worldPerEye) {
 float distance=-eye.z*worldPerEye;
 float facing=dot(normal,light);
 if(facing<=.02||distance<=0.0||distance>=80.0||worldPerEye<=0.0)return 1.0;
 float pixelWorld=2.0*distance/max(viewportSize.y*abs(projection[1][1]),1.0);
 float thickness=clamp(pixelWorld*1.5,.025,.10);
 float3 start=eye+(normal*.012+light*.008)/worldPerEye;
 float visibility=1.0;
 [loop] for(int stepIndex=0;stepIndex<12;++stepIndex) {
  float fraction=(float(stepIndex)+1.0)/12.0;
  float travelled=.70*fraction*fraction;
  float3 position=start+light*(travelled/worldPerEye);
  float4 clip=mul(float4(position,1.0),projection);
  if(clip.w<=.00001)break;
  float2 uv=clip.xy/clip.w*float2(.5,-.5)+.5;
  if(any(uv<=.001)||any(uv>=.999))break;
  float depth=sceneDepth.Load(int3(int2(uv*viewportSize),0));
  if(depth>=1.0||depth<=0.0)continue;
  float4 reconstructed=mul(float4(uv*float2(2.0,-2.0)+float2(-1.0,1.0),ProjectionZ(depth),1.0),inverseProjection);
  if(abs(reconstructed.w)<.00001)continue;
  float separation=(reconstructed.z/reconstructed.w-position.z)*worldPerEye;
  float hit=smoothstep(.004,.012,separation)*(1.0-smoothstep(thickness,thickness*1.5,separation));
  float edge=min(min(uv.x,1.0-uv.x),min(uv.y,1.0-uv.y));
  visibility=min(visibility,1.0-hit*smoothstep(.001,.025,edge)*(1.0-smoothstep(.50,.70,travelled)));
 }
 return lerp(1.0,visibility,(1.0-smoothstep(45.0,80.0,distance))*smoothstep(.02,.14,facing));
}
