#version 120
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

uniform vec3 uEnvironmentViewRight;
uniform vec3 uEnvironmentViewUp;
uniform vec3 uEnvironmentViewBack;
uniform float uEnvironmentFaceSize;
vec2 vehicleEnvironmentAtlasUv(vec3 eyeDirection) {
    vec3 d = uEnvironmentViewRight * eyeDirection.x +
        uEnvironmentViewUp * eyeDirection.y + uEnvironmentViewBack * eyeDirection.z;
    vec3 a = abs(d);
    vec2 faceUv;
    float face;
    if (a.x >= a.y && a.x >= a.z) {
        face = d.x >= 0.0 ? 0.0 : 1.0;
        faceUv = vec2(d.x >= 0.0 ? -d.z : d.z, -d.y) / max(a.x, 0.00001);
    } else if (a.y >= a.z) {
        face = d.y >= 0.0 ? 2.0 : 3.0;
        faceUv = vec2(d.x, d.y >= 0.0 ? d.z : -d.z) / max(a.y, 0.00001);
    } else {
        face = d.z >= 0.0 ? 4.0 : 5.0;
        faceUv = vec2(d.z >= 0.0 ? d.x : -d.x, -d.y) / max(a.z, 0.00001);
    }
    float inset = 0.5 / max(uEnvironmentFaceSize, 1.0);
    faceUv = clamp(faceUv * 0.5 + vec2(0.5), vec2(inset), vec2(1.0 - inset));
    return (vec2(mod(face, 3.0), floor(face / 3.0)) + faceUv) / vec2(3.0, 2.0);
}
uniform vec3 uDualTextureScale;
uniform float uRimStrength;
uniform int uReflectionFlags;
uniform int uLightingMode;
bool flag(int weight) {
    return mod(floor(float(uReflectionFlags) / float(weight)), 2.0) > 0.5;
}
uniform sampler2D tex0;
uniform sampler2D tex1;
uniform vec3 uAmbientColor;
uniform vec3 uDirectionalColor;
uniform vec3 uLightEye;
uniform vec3 uFogColor;
uniform float uDualTextureStrength;
uniform float uNativeMaterialEffect;
uniform float uReflection;
uniform int uUseTexture;
uniform int uDualTextureMode;
uniform int uDualTextureUvSet;
uniform int uNeoVehicle;
uniform int uPrelightMode;
uniform int uSkyGfxGame;
uniform int uRenderMode;
varying vec4 vMaterialColor;
varying vec2 vBaseUv;
varying vec2 vDetailUv;
varying vec2 vEnvironmentUv;
varying vec3 vNormalEye;
varying vec3 vViewEye;
varying float vFogFactor;
varying float vReflectionFresnel;
float lightContribution(vec3 normal, vec3 sun) {
    float lengthOfSun = length(sun);
    if (lengthOfSun <= 0.00001) return 0.0;
    return max(dot(normal, sun / lengthOfSun), 0.0);
}
void main() {
    vec4 base = uUseTexture != 0 ? texture2D(tex0, vBaseUv) : vec4(1.0);
    if (base.a * vMaterialColor.a < 0.045) discard;
    vec3 normalEye = normalize(vNormalEye);
    vec3 eyeDirection = normalize(vViewEye);
    float diffuse = lightContribution(normalEye, uLightEye);
    vec3 ambient = max(uAmbientColor, vec3(0.0));
    vec3 direct = max(uDirectionalColor, vec3(0.0));
    vec3 colour;
    if (uNeoVehicle != 0) {
        colour = base.rgb * vMaterialColor.rgb * clamp(ambient + direct * diffuse, 0.0, 1.35);
    } else {
        colour = base.rgb * vMaterialColor.rgb * clamp(ambient * 2.0 + direct * diffuse * 0.28, 0.0, 1.4);
    }
    if (uPrelightMode == 1) colour = base.rgb * vMaterialColor.rgb;
    if (uPrelightMode == 2) colour = base.rgb * clamp(ambient + direct * diffuse, 0.0, 1.35);
    if (uLightingMode == 1) colour = base.rgb * vMaterialColor.rgb;
    if (uLightingMode == 2) colour = base.rgb * vMaterialColor.rgb * clamp(ambient + direct * diffuse, 0.0, 1.35);
    if (uRimStrength > 0.0) {
        float edge = 1.0 - clamp(abs(dot(normalEye, eyeDirection)), 0.0, 1.0);
        colour += edge * edge * edge * uRimStrength * (ambient * 0.2 + direct * 0.4);
    }
    if (uNeoVehicle != 0 && flag(8)) {
        float edge = 1.0 - clamp(abs(dot(normalEye, eyeDirection)), 0.0, 1.0);
        colour = mix(colour, vec3(0.32, 0.54, 0.61) * ambient, 0.55);
        base.a *= 0.38 + edge * edge * 0.5;
    }
    if (uDualTextureMode == 1) {
        vec2 uv = uDualTextureUvSet != 0 ? vDetailUv : vBaseUv;
        vec3 secondary = texture2D(tex1, uv * uDualTextureScale.xy).rgb;
        float strength = clamp(uDualTextureStrength, 0.0, 1.0);
        if (uSkyGfxGame == 0) {
            colour *= max(vec3(0.0), vec3(1.0) + strength * (2.0 * secondary - vec3(1.0)));
        } else {
            colour *= mix(vec3(1.0), secondary, strength);
        }
    } else if (uDualTextureMode == 2 || uDualTextureMode == 4) {
        vec2 uv = uDualTextureMode == 4 ? vehicleEnvironmentAtlasUv(reflect(-eyeDirection, normalEye)) :
            vEnvironmentUv * uDualTextureScale.xy;
        if (flag(2)) {
            uv.x = uDualTextureMode == 4 ? vehicleEnvironmentAtlasUv(reflect(-eyeDirection, normalEye) * vec3(-1.0, 1.0, 1.0)).x : 1.0 - uv.x;
        }
        vec4 environment = texture2D(tex1, uv);
        if (flag(1)) environment.rgb *= clamp(ambient + direct * diffuse, 0.0, 1.35);
        if (flag(4)) environment.rgb *= vMaterialColor.rgb;
        float reflection = clamp(uDualTextureStrength, 0.0, 1.0);
        colour = flag(16) ? environment.rgb : colour + environment.rgb * environment.a * reflection;
    } else if (uDualTextureMode == 3) {
        vec2 uv = (uDualTextureUvSet != 0 ? vDetailUv : vBaseUv) * uDualTextureScale.xy;
        vec4 secondary = texture2D(tex1, uv);
        colour = mix(colour, secondary.rgb, secondary.a * clamp(uDualTextureStrength, 0.0, 1.0));
    }
    vec3 finalColor = mix(uFogColor, clamp(colour, 0.0, 1.0), vFogFactor);
    gl_FragColor = vec4(finalColor, base.a * vMaterialColor.a);
}
