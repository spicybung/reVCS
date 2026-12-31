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

float aeroContactVisibility(sampler2D sceneDepth,mat4 projection,mat4 inverseProjection,
    vec2 viewportSize,vec3 eye,vec3 normal,vec3 light,float worldPerEye) {
 float distance=-eye.z*worldPerEye;
 float facing=dot(normal,light);
 if(facing<=.02||distance<=0.0||distance>=80.0||worldPerEye<=0.0)return 1.0;
 float pixelWorld=2.0*distance/max(viewportSize.y*abs(projection[1][1]),1.0);
 float thickness=clamp(pixelWorld*1.5,.025,.10);
 vec3 start=eye+(normal*.012+light*.008)/worldPerEye;
 float visibility=1.0;
 for(int stepIndex=0;stepIndex<12;++stepIndex) {
  float fraction=(float(stepIndex)+1.0)/12.0;
  float travelled=.70*fraction*fraction;
  vec3 point=start+light*(travelled/worldPerEye);
  vec4 clip=projection*vec4(point,1.0);
  if(clip.w<=.00001)break;
  vec2 uv=clip.xy/clip.w*.5+.5;
  if(any(lessThanEqual(uv,vec2(.001)))||any(greaterThanEqual(uv,vec2(.999))))break;
  float depth=texture2D(sceneDepth,uv).r;
  if(depth>=1.0||depth<=0.0)continue;
  vec4 reconstructed=inverseProjection*vec4(uv*2.0-1.0,depth*2.0-1.0,1.0);
  if(abs(reconstructed.w)<.00001)continue;
  float separation=(reconstructed.z/reconstructed.w-point.z)*worldPerEye;
  float hit=smoothstep(.004,.012,separation)*(1.0-smoothstep(thickness,thickness*1.5,separation));
  float edge=min(min(uv.x,1.0-uv.x),min(uv.y,1.0-uv.y));
  visibility=min(visibility,1.0-hit*smoothstep(.001,.025,edge)*(1.0-smoothstep(.50,.70,travelled)));
 }
 return mix(1.0,visibility,(1.0-smoothstep(45.0,80.0,distance))*smoothstep(.02,.14,facing));
}
