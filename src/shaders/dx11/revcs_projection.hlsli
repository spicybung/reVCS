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

#ifndef REVCS_PROJECTION_HLSLI
#define REVCS_PROJECTION_HLSLI

// Pixel area shrinks quadratically with resolution. Test the angle between
// the derivatives instead of clamping the normal length to a fixed area.
float3 VcsSurfaceNormal(float3 axisX,float3 axisY,float3 fallback) {
    float3 area=cross(axisX,axisY);
    float squared=dot(area,area);
    float scale=dot(axisX,axisX)*dot(axisY,axisY);
    return squared>max(1.e-30,scale*1.e-12)?area*rsqrt(max(squared,1.e-30)):fallback;
}

float2 ultraProbeUv(float3 d) {
    float3 a=abs(d);float face;float2 uv;
    if(a.x>=a.y&&a.x>=a.z){face=d.x>=0?0:1;uv=float2(d.x>=0?-d.z:d.z,-d.y)/max(a.x,1.e-5);}
    else if(a.y>=a.z){face=d.y>=0?2:3;uv=float2(d.x,d.y>=0?d.z:-d.z)/max(a.y,1.e-5);}
    else{face=d.z>=0?4:5;uv=float2(d.z>=0?d.x:-d.x,-d.y)/max(a.z,1.e-5);}
    float2 atlas=(float2(fmod(face,3),floor(face/3))+clamp(uv*.5+.5,.015625,.984375))/float2(3,2);
    return float2(atlas.x,1-atlas.y);
}

// The host selects the projection convention. Depth buffers always contain [0, 1].
#if defined(REVCS_ZERO_TO_ONE_CLIP) && REVCS_ZERO_TO_ONE_CLIP
float ClipZ(float z, float w) { return z; }
float ProjectionZ(float depth) { return depth; }
static const float3 ShadowScale = float3(.5, -.5, 1);
static const float3 ShadowBias = float3(.5, .5, 0);
#else
float ClipZ(float z, float w) { return .5 * (z + w); }
float ProjectionZ(float depth) { return depth * 2.0 - 1.0; }
static const float3 ShadowScale = float3(.5, -.5, .5);
static const float3 ShadowBias = float3(.5, .5, .5);
#endif

#endif
