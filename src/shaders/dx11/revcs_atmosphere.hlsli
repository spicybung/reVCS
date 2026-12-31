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

#ifndef REVCS_ATMOSPHERE_INCLUDED
#define REVCS_ATMOSPHERE_INCLUDED

float aeroAtmosphereHash(float3 position) {
    position = frac(position * .1031);
    position += dot(position, position.yzx + 33.33);
    return frac((position.x + position.y) * position.z);
}

float aeroAtmosphereNoise(float3 position) {
    float3 cell = floor(position);
    float3 blend = frac(position);
    blend = blend * blend * (3.0 - 2.0 * blend);
    float lower = lerp(lerp(aeroAtmosphereHash(cell), aeroAtmosphereHash(cell + float3(1,0,0)), blend.x),
                       lerp(aeroAtmosphereHash(cell + float3(0,1,0)), aeroAtmosphereHash(cell + float3(1,1,0)), blend.x), blend.y);
    float upper = lerp(lerp(aeroAtmosphereHash(cell + float3(0,0,1)), aeroAtmosphereHash(cell + float3(1,0,1)), blend.x),
                       lerp(aeroAtmosphereHash(cell + float3(0,1,1)), aeroAtmosphereHash(cell + float3(1,1,1)), blend.x), blend.y);
    return lerp(lower, upper, blend.z);
}

float aeroAtmospherePhase(float cosine, float asymmetry) {
    float denominator = max(1.0 + asymmetry * asymmetry - 2.0 * asymmetry * cosine, .04);
    return (1.0 - asymmetry * asymmetry) / (denominator * sqrt(denominator));
}

// Weather is elapsed seconds, wind strength, rain intensity and cloud coverage.
// All callers use this world-space field, including the sun shadow receiver.
float aeroCloudDensityFiltered(float3 position, float4 weather, float footprint) {
    float height = (position.z - 210.0) / 470.0;
    float envelope = smoothstep(.0, .18, height) * (1.0 - smoothstep(.65, 1.0, height));
    if (envelope <= .0 || weather.w <= .005) return .0;
    float3 coordinates = position * float3(.0042, .0042, .0070);
    coordinates.xy += float2(.0018, .00073) * weather.x * (.3 + .7 * saturate(weather.y));
    float broad = aeroAtmosphereNoise(coordinates);
    float detail = aeroAtmosphereNoise(coordinates * 2.07 + float3(4.7, 9.2, 2.8));
    broad=lerp(broad,.5,smoothstep(.24,.95,footprint*.0042));
    detail=lerp(detail,.5,smoothstep(.24,.95,footprint*.008694));
    float threshold = lerp(.73, .26, saturate(weather.w));
    float shape = .77 * broad + .23 * detail;
    return envelope * smoothstep(threshold, threshold + .23, shape) * (.72 + .56 * saturate(weather.z));
}

float aeroCloudDensity(float3 position, float4 weather) {
    return aeroCloudDensityFiltered(position,weather,.0);
}

float aeroCloudLight(float3 position, float3 lightDirection, float4 weather, float footprint) {
    float opticalDepth = .0;
    for (int sampleIndex = 0; sampleIndex < 3; ++sampleIndex) {
        float distance = (float(sampleIndex) + .5) * 85.0;
        opticalDepth += aeroCloudDensityFiltered(position + lightDirection * distance, weather,
            max(footprint,42.5)) * 85.0;
    }
    return exp(-.026 * opticalDepth);
}

float aeroCloudShadow(float3 position, float3 sunDirection, float4 weather) {
    if (sunDirection.z <= .035 || weather.w <= .005 || position.z >= 680.0) return 1.0;
    float entry = max(.0, (210.0 - position.z) / sunDirection.z);
    float exitDistance = max(.0, (680.0 - position.z) / sunDirection.z);
    float stepLength = min((exitDistance - entry) / 4.0, 900.0);
    float opticalDepth = .0;
    for (int sampleIndex = 0; sampleIndex < 4; ++sampleIndex) {
        float distance = entry + (float(sampleIndex) + .5) * stepLength;
        opticalDepth += aeroCloudDensity(position + sunDirection * distance, weather) * stepLength;
    }
    // Sky illumination remains in shade; this factor applies to direct sun only.
    return .14 + .86 * exp(-.018 * opticalDepth);
}

float aeroHeightIntegral(float cameraHeight, float heightDifference, float scaleHeight) {
    float exponent = clamp(heightDifference / scaleHeight, -12.0, 12.0);
    float integral = abs(exponent) < .001 ? 1.0 - .5 * exponent : (1.0 - exp(-exponent)) / exponent;
    return exp(clamp(-(cameraHeight + 12.0) / scaleHeight, -2.0, 8.0)) * integral;
}

float3 aeroAtmosphereComposite(float3 scene, float3 camera, float3 endpoint, bool skyPixel,
                              float3 sunDirection, float3 sunRadiance,
                              float3 moonDirection, float3 moonRadiance,
                              float3 horizon, float3 zenith, float4 weather, float2 fogRange) {
    float3 displacement = endpoint - camera;
    float rayLength = length(displacement);
    if (rayLength <= .001) return scene;
    float3 direction = displacement / rayLength;
    float rain = saturate(weather.z);
    float cloudCoverage = saturate(weather.w);
    float3 rayleigh = float3(5.802, 13.558, 33.100) * .000001;
    float mie = (.000018 + .000028 * rain);
    float cosine = dot(direction, sunDirection);
    float rayleighPhase = .75 * (1.0 + cosine * cosine);
    float miePhase = aeroAtmospherePhase(cosine, .72);
    float sunlight = smoothstep(-.10, .08, sunDirection.z);
    float airmass = 1.0 / max(.06, sunDirection.z + .08);
    float3 sunTransmission = exp(-(rayleigh * 8000.0 + mie * 1200.0) * airmass);
    float3 incident = sunRadiance * sunTransmission * sunlight;

    if (skyPixel) {
        float rayleighLength = 8000.0 / sqrt(max(.0064, direction.z * direction.z + .0064));
        float mieLength = 1200.0 / sqrt(max(.0100, direction.z * direction.z + .0100));
        float3 opticalDepth = rayleigh * rayleighLength + mie * mieLength;
        float3 transmission = exp(-opticalDepth);
        float3 source = rayleigh * rayleighLength * rayleighPhase + mie * mieLength * miePhase;
        float3 singleScatter = (1.0 - transmission) * source / max(opticalDepth, float3(.001,.001,.001));
        // The second scattering order redistributes extinguished direct light.
        float3 multipleScatter = (1.0 - transmission) * (1.0 - sunTransmission) * .42;
        float3 physicalSky = incident * singleScatter + sunRadiance * sunlight * multipleScatter;
        physicalSky += moonRadiance * (.035 + .08 * aeroAtmospherePhase(dot(direction, moonDirection), .36));
        float3 originalGradient = lerp(horizon, zenith, smoothstep(.0, 1.0, direction.z));
        float3 detail = max(scene - originalGradient, float3(.0,.0,.0));
        // Retain the selected skybox, stars and visible celestial discs.
        scene = lerp(scene, physicalSky * .58 + originalGradient * .42 + detail, .54 * (1.0 - .45 * rain));
        rayLength = 24000.0;
    } else {
        float effectiveDistance = min(rayLength, max(fogRange.y * 2.0, 1000.0));
        float rayleighDensity = aeroHeightIntegral(camera.z, displacement.z, 8000.0);
        float mistDensity = aeroHeightIntegral(camera.z, displacement.z, 85.0);
        float coastMist = (.00016 + .00072 * rain) * mistDensity;
        float3 extinction = rayleigh * rayleighDensity + float3(coastMist + mie, coastMist + mie, coastMist + mie);
        float3 transmission = exp(-extinction * effectiveDistance);
        float3 scatter = horizon * (.72 + .28 * rain) +
            incident * (.13 * rayleighPhase + .035 * miePhase);
        scatter += moonRadiance * .06 * aeroAtmospherePhase(dot(direction, moonDirection), .3);
        scene = scene * transmission + scatter * (1.0 - transmission);
    }

    if (cloudCoverage <= .005 || abs(direction.z) <= .0005) return max(scene, float3(.0,.0,.0));
    float first = (210.0 - camera.z) / direction.z;
    float last = (680.0 - camera.z) / direction.z;
    float entry = max(.0, min(first, last));
    float exitDistance = min(rayLength, max(first, last));
    if (exitDistance <= entry) return max(scene, float3(.0,.0,.0));
    float stepLength = min((exitDistance - entry) / 12.0, 1400.0);
    float transmission = 1.0;
    float3 radiance = float3(.0,.0,.0);
    float phase = .65 + .35 * min(aeroAtmospherePhase(cosine, .63), 6.0);
    for (int sampleIndex = 0; sampleIndex < 12; ++sampleIndex) {
        float distance = entry + (float(sampleIndex) + .5) * stepLength;
        float3 position = camera + direction * distance;
        float footprint=max(stepLength*.55,distance*.0015);
        float density = aeroCloudDensityFiltered(position, weather, footprint);
        if (density > .002) {
            float light = aeroCloudLight(position, sunDirection, weather, footprint);
            float absorbed = 1.0 - exp(-density * stepLength * .026);
            float3 ambient = lerp(horizon, zenith, .58) * (.38 + .30 * light);
            float3 direct = sunRadiance * sunlight * phase * (.08 + .92 * light);
            float3 multipleScatter = sunRadiance * sunlight * (1.0 - light) * .19;
            float3 cloudLight = ambient + direct * .72 + multipleScatter + moonRadiance * .12;
            float aerialTransmission = exp(-distance * (.00020 + .00032 * rain));
            cloudLight = lerp(scene, cloudLight, aerialTransmission);
            radiance += transmission * absorbed * cloudLight;
            transmission *= 1.0 - absorbed;
            if (transmission < .012) break;
        }
    }
    return max(scene * transmission + radiance, float3(.0,.0,.0));
}

#endif
