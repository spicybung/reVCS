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

float volumeHash(float3 cell) {
    float3 p = frac(cell * float3(.1031, .1030, .0973));
    p += dot(p, p.yzx + 33.33);
    return frac((p.x + p.y) * p.z);
}
float volumeNoise(float3 p) {
    float3 i = floor(p), f = frac(p);
    f = f*f*(3.0-2.0*f);
    float2 z0 = lerp(float2(volumeHash(i),volumeHash(i+float3(0,1,0))),
                  float2(volumeHash(i+float3(1,0,0)),volumeHash(i+float3(1,1,0))), f.x);
    i.z += 1.0;
    float2 z1 = lerp(float2(volumeHash(i),volumeHash(i+float3(0,1,0))),
                  float2(volumeHash(i+float3(1,0,0)),volumeHash(i+float3(1,1,0))), f.x);
    return lerp(lerp(z0.x,z0.y,f.y),lerp(z1.x,z1.y,f.y),f.z);
}
float volumeDensity(float3 world) {
    float3 p = world * .22;
    float fog = .57*volumeNoise(p) + .29*volumeNoise(p.yzx*2.07 + 17.2)
                + .14*volumeNoise(p.zxy*4.19 + 41.7);
    return .18 + 1.65*smoothstep(.23,.78,fog);
}
float volumePhase(float cosine) {
    float g=.45;
    float denominator=max(1.0+g*g-2.0*g*cosine,.08);
    return .25+.75*(1.0-g*g)/(denominator*sqrt(denominator));
}
float volumeLightTransmission(float3 world,float3 light,float density) {
    float3 midpoint=(world+light)*.5;
    float middle=.18+1.65*smoothstep(.23,.78,volumeNoise(midpoint*.22));
    float opticalDepth=length(light-world)*(.5*density+.5*middle);
    return exp(-.027*opticalDepth);
}
// Intersect a finite sphere, then the positive nappe of the cone if present.
bool volumeInterval(float3 ray,float stop,float3 lamp,float radius,float3 axis,float cut,
                    out float first,out float last) {
    float along = dot(lamp,ray);
    float3 perpendicular = lamp-ray*along;
    float chord = radius*radius-dot(perpendicular,perpendicular);
    if (chord<=0.0) {
        first=0.0;
        last=0.0;
        return false;
    }
    float halfChord=sqrt(chord);
    first=max(0.0,along-halfChord);
    last=min(stop,along+halfChord);
    if (last<=first || cut<0.0) return last>first;
    float3 start=ray*first-lamp;
    float span=last-first, begin=0.0, end=span;
    float axial=dot(start,axis), slope=dot(ray,axis);
    if (abs(slope)<.000001) { if(axial<0.0) return false; }
    else if (slope>0.0) begin=max(begin,-axial/slope);
    else end=min(end,-axial/slope);
    float cs=cut*cut, a=slope*slope-cs;
    float b=axial*slope-cs*dot(start,ray), c=axial*axial-cs*dot(start,start);
    if(abs(a)<.000001) {
        if(abs(b)<.000001) { if(c<0.0) return false; }
        else if(b>0.0) begin=max(begin,-.5*c/b);
        else end=min(end,-.5*c/b);
    } else {
        float det=b*b-a*c;
        if(det<0.0) { if(a<0.0) return false; }
        else {
            float root=sqrt(det);
            float r0=(-b-root)/a, r1=(-b+root)/a;
            if(a<0.0) { begin=max(begin,min(r0,r1)); end=min(end,max(r0,r1)); }
            else if(slope>0.0) begin=max(begin,max(r0,r1));
            else end=min(end,min(r0,r1));
        }
    }
    last=first+end;
    first+=begin;
    return last>first;
}

// Integrate a finite luminous column only where it lies between the eye
// and opaque depth. Both caps follow the visible, impact-clipped trace.
float volumeTrace(float3 ray, float stop, float3 tail, float3 axis, float span,
                  float radius, float worldPerEye, float3 worldOrigin, float3 worldRay) {
    float along = dot(ray,axis);
    float base = dot(tail,axis);
    float first = 0.0, last = stop;
    if (abs(along) < .000001) {
        if (base > 0.0 || base < -span) return 0.0;
    } else {
        float a = base/along, b = (base+span)/along;
        first = max(first,min(a,b));
        last = min(last,max(a,b));
    }
    if (last <= first) return 0.0;
    float3 offset = tail-axis*base;
    float3 lateral = ray-axis*along;
    float rate = dot(lateral,lateral);
    if (rate > .00000001) {
        float center = dot(offset,lateral)/rate;
        float3 nearest = offset-lateral*center;
        float chord = radius*radius-dot(nearest,nearest);
        if (chord <= 0.0) return 0.0;
        float halfChord = sqrt(chord/rate);
        first = max(first,center-halfChord);
        last = min(last,center+halfChord);
    } else if (dot(offset,offset) >= radius*radius) return 0.0;
    if (last <= first) return 0.0;
    float stepLength = (last-first)*.25;
    float opticalDepth = 0.0;
    for (int i=0; i<4; ++i) {
        float distanceAlongRay = first+(float(i)+.5)*stepLength;
        float3 radial = (lateral*distanceAlongRay-offset)/radius;
        float u = (distanceAlongRay*along-base)/span;
        float ends = smoothstep(0.0,.12,min(u,1.0-u));
        float density = .42+.85*volumeNoise((worldOrigin+worldRay*distanceAlongRay)*1.7);
        float profile = max(0.0,1.0-dot(radial,radial));
        opticalDepth += density*profile*profile*ends;
    }
    float scattered = 1.0-exp(-2.2*stepLength*worldPerEye*opticalDepth);
    return scattered*exp(-.016*first*worldPerEye);
}
