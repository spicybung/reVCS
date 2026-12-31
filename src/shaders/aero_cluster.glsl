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

uniform sampler2D uActorLocalShadowMap;
uniform mat4 uActorLocalShadowMatrix;
uniform vec4 uActorLocalShadowLight;

float aeroActorLocalVisibility(vec3 lamp,vec3 position,vec3 normal,vec3 light) {
    if(uActorLocalShadowLight.w<=0.0)return 1.0;
    vec3 difference=lamp-uActorLocalShadowLight.xyz;
    if(dot(difference,difference)>max(.000001,dot(lamp,lamp)*.0000000001))return 1.0;
    float ndl=max(dot(normal,light),0.0);
    if(ndl<=.001)return 1.0;
    vec4 clip=uActorLocalShadowMatrix*vec4(position,1.0);
    if(clip.w<=.00001)return 1.0;
    vec3 p=clip.xyz/clip.w*.5+.5;
    if(any(lessThanEqual(p,vec3(0.0)))||any(greaterThanEqual(p,vec3(1.0))))return 1.0;
    vec3 dx=dFdx(p),dy=dFdy(p);
    float determinant=dx.x*dy.y-dx.y*dy.x;
    vec2 gradient=vec2(0.0);
    if(abs(determinant)>.000000000001)
        gradient=clamp(vec2(dx.z*dy.y-dy.z*dx.y,dy.z*dx.x-dx.z*dy.x)/determinant,vec2(-8.0),vec2(8.0));
    float texel=uActorLocalShadowLight.w;
    float slope=sqrt(max(1.0-ndl*ndl,0.0))/max(ndl,.16);
    float bias=texel*(.10+.06*min(slope,4.0));
    vec2 pixel=p.xy/texel-.5;
    vec2 fraction=fract(pixel);
    vec2 origin=(floor(pixel)+.5)*texel;
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x) {
        vec2 offset=vec2(float(x),float(y));
        vec2 uv=clamp(origin+offset*texel,vec2(.5*texel),vec2(1.0-.5*texel));
        vec2 weight=mix(vec2(1.0)-fraction,fraction,offset);
        float receiver=p.z+dot(gradient,uv-p.xy)-bias;
        visibility+=weight.x*weight.y*step(receiver,texture2D(uActorLocalShadowMap,uv).r);
    }
    return visibility;
}

uniform sampler2D uClusterCells, uClusterIndices, uClusterLights;
uniform int uClusterEnabled;
uniform vec3 uClusterGrid, uClusterViewport, uClusterDataSize;

vec4 aeroClusterTexel(sampler2D source, float index, float rows) {
    return texture2D(source, vec2(mod(index, 1024.0) + .5, floor(index / 1024.0) + .5) /
        vec2(1024.0, rows));
}

vec3 aeroClusteredPointLight(vec3 position, vec3 normal, vec3 view, vec3 albedo,
    float roughness, float coverage, float materialClass, float characterClass) {
    if (uClusterEnabled == 0) return vec3(0.0);
    vec2 tile = floor((gl_FragCoord.xy - uClusterViewport.xy) / uClusterViewport.z);
    if (any(lessThan(tile, vec2(0.0))) || any(greaterThanEqual(tile, uClusterGrid.xy)))
        return vec3(0.0);
    float eyeDepth = max(-position.z / max(uClusterGrid.z, .0001), 0.0);
    float slice = clamp(floor(log2(max(eyeDepth, 8.0) / 8.0)) + step(8.0, eyeDepth), 0.0, 7.0);
    float cell = (slice * uClusterGrid.y + tile.y) * uClusterGrid.x + tile.x;
    vec2 range = aeroClusterTexel(uClusterCells, cell, uClusterDataSize.x).rg;
    vec3 result = vec3(0.0);
    for (int index = 0; index < 64; ++index) {
        if (float(index) >= range.y) break;
        float source = aeroClusterTexel(uClusterIndices, range.x + float(index), uClusterDataSize.y).r;
        float row = (source + .5) / uClusterDataSize.z;
        vec4 location = texture2D(uClusterLights, vec2(.125, row));
        vec4 radiance = texture2D(uClusterLights, vec2(.375, row));
        vec4 emission = texture2D(uClusterLights, vec2(.625, row));
        vec3 offset = location.xyz - position;
        float squaredDistance = dot(offset, offset);
        if (squaredDistance >= location.w * location.w) continue;
        float distanceToLight = sqrt(max(squaredDistance, .0000001));
        vec3 direction = offset / distanceToLight;
        float radial = 1.0 - smoothstep(0.0, location.w, distanceToLight);
        float visibility = radial * radial;
        if (radiance.w > .5)
            visibility *= smoothstep(emission.w, min(emission.w + .08, .99999), dot(-direction, emission.xyz));
        vec3 geometric = dot(aeroShadingGeometric, aeroShadingGeometric) > .5 ? aeroShadingGeometric : normal;
        vec3 response = aeroUltraMaterialResponse(albedo, normal, geometric, aeroShadingTangent, view,
            direction, roughness, coverage*aeroShadingSpecularGain, materialClass, characterClass, uUltraWeather.x);
        visibility*=aeroActorLocalVisibility(location.xyz,position,geometric,direction);
        result += radiance.rgb * visibility * response;
    }
    return result;
}
