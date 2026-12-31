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

// Shared with the OpenGL water fragment. GLSL supplies aliases for HLSL vector types.
// Value and analytical gradient of a smooth, world-space height field.
float3 waterNoise(float2 p) {
    float2 cell = floor(p);
    float2 f = p - cell;
    float4 corners = float4(cell, cell + float2(1.0,1.0));
    corners -= 71.0 * floor(corners / 71.0);
    corners += float4(2.0,7.0,2.0,7.0);
    corners *= corners;
    float4 h = (corners.xzxz * corners.yyww) * (1.0 / 951.135664);
    h = h - floor(h) - .5;
    float2 u = f*f*f*(f*(f*6.0-15.0)+10.0);
    float2 du = 30.0*f*f*(f-1.0)*(f-1.0);
    float2 delta = h.yz - h.xx;
    float crossTerm = h.x - h.y - h.z + h.w;
    float height = h.x + dot(delta,u) + crossTerm*u.x*u.y;
    return float3(height,du*(delta+crossTerm*u.yx));
}

float3 halloweenFloorLight(float2 position,float seconds,float footprint) {
    float2 drift=position*float2(.19,.29)+float2(.061,-.093)*seconds;
    float bend=waterNoise(drift).x;
    float folds=waterNoise(float2(drift.y*1.8+bend,drift.x*2.4-.16*seconds)).x;
    float phase=position.x*.78+position.y*1.27+4.8*bend+2.6*folds-.88*seconds;
    float ridge=1.0-smoothstep(.03,.38,abs(sin(phase)));
    float patches=smoothstep(-.31,.26,bend+.44*folds);
    float detail=1.0-smoothstep(.16,.85,footprint);
    float emission=.036+.125*patches+detail*ridge*(.17+.30*patches);
    return float3(.13,1.0,.055)*emission;
}

// Same wind axis as the displacement spectrum. x runs across the crest.
float2 waterWindFrame(float2 p) {
    return float2(dot(p,float2(.878,.479)),dot(p,float2(-.479,.878)));
}

float waterWindCrest(float2 q, float time) {
    float bend = waterNoise(q*float2(.18,.23)+float2(.20,-.08)*time).x;
    float group = waterNoise(q*float2(.105,.133)+float2(.12,.031)*time).x;
    return 1.42*q.x + 3.73*time + 2.23*bend + 3.9*group;
}

float waterSurfaceFoam(float2 p, float time, float wind, float shoreDepth, float3 reaction,
                       float2 reactionUv, float pixelFootprint, float phase, float jacobian, float detail) {
    // These two phases are the first two displacement terms in the vertex shader.
    float swell = sin(dot(p, float2(.095, .034)) + time * .72);
    float crossSwell = sin(dot(p, float2(-.041, .108)) + time * .91 + 1.7);
    float crest = .5 + .5 * (.64 * swell + .36 * crossSwell);
#if defined(REVCS_WATER_COMPACT) && REVCS_WATER_COMPACT
    float whitecap = smoothstep(.23, .91, wind) * smoothstep(.745, .97, crest) * .96;
#else
    // The 96 m spectrum stores horizontal area ratios. In sunny weather its
    // compressed tail starts near .94, and an absent spectrum supplies 1.
    float weather = smoothstep(.0,.83,wind);
    float compressed = 1.0-smoothstep(.885-.065*weather,.966,jacobian);
    float breaks = smoothstep(.72-.13*weather,.975,crest)*(.38+.56*weather);
    float whitecap = 1.0-(1.0-breaks)*(1.0-compressed*(.68+.26*weather));
#endif

    // shoreDepth is the vertical gap at the undistorted pixel. Do not move the
    // contact line along with the refracted lookup. Two metres means open water.
    float swash = .5 + .5 * sin(shoreDepth * 8.0 - time * 1.4 + 2.2 * swell);
    float shore = smoothstep(.0, .045, shoreDepth) *
        (1.0 - smoothstep(.10, .38 + .26 * crest, shoreDepth)) * (.14 + .86 * swash);
    float shoreBreakup=sin(dot(p,float2(.43,-.37))+crossSwell*2.6);
#if !defined(REVCS_WATER_COMPACT) || !REVCS_WATER_COMPACT
    shoreBreakup+=.55*sin(dot(p,float2(.21,.57))-time*.31);
#endif
#if defined(REVCS_WATER_COMPACT) && REVCS_WATER_COMPACT
    shore*=.25+.75*smoothstep(-.45,.65,shoreBreakup);
#else
    // Keep a fine contact line at the actual shoreline as the swash withdraws.
    float contact = smoothstep(-.01,.025,shoreDepth)*(1.0-smoothstep(.07,.19,shoreDepth));
    float surf = (1.0-smoothstep(.18,.58+.24*crest,shoreDepth))*smoothstep(.0,.06,shoreDepth);
    float surge = smoothstep(-.55,.63,shoreBreakup);
    shore = max(.82*contact,max(shore,surf*(.32+.68*swash))*(.56+.44*surge));
#endif

    // The archive's FoamIntensity stamp uses a fourfold intensity and a
    // fourth-root radial envelope. reVCS's field stores signed wave height.
    float disk = max(1.0 - 2.0 * length(reactionUv - float2(.5, .5)), 0.0);
    float activity = abs(reaction.x) + .55 * length(reaction.yz);
#if defined(REVCS_WATER_COMPACT) && REVCS_WATER_COMPACT
    float wake = saturate(4.0 * activity) * sqrt(sqrt(disk));
#else
    // The field is stored at 1/127 resolution. Reject the quiet field and let
    // the low, spreading part of each wake stay visible behind the stern.
    float wake = saturate((activity-.006)*7.5)*sqrt(sqrt(disk));
#endif
    float source = 1.0 - (1.0 - shore) * (1.0 - whitecap) * (1.0 - wake);
    if (source <= 0.0) return 0.0;

    float2 q = waterWindFrame(p);
#if defined(REVCS_WATER_COMPACT) && REVCS_WATER_COMPACT
    float band = sin(1.42*q.x + 3.73*time + .95*sin(q.y*.73-time*.41));
    float pattern = source*lerp(.32,.14+.68*smoothstep(.48,.97,band),
                         1.0-smoothstep(.26,1.28,pixelFootprint));
#else
    // Streaks collect along the moving crest. Wake and shore coverage are
    // driven by the interaction field and the depth contour independently.
    float2 drift = q + float2(.58,-.12)*time;
    float patches = waterNoise(drift*float2(.51,.39)).x;
    float2 foldUv = float2(1.73*drift.x+.87*patches, .68*drift.y-.16*drift.x);
    float folds = waterNoise(foldUv).x;
    float fine = 1.0-smoothstep(.085,.43,pixelFootprint);
    float lace = 0.0;
    if (fine>0.0) {
        lace = fine*waterNoise(float2(4.52*drift.x+folds,2.37*drift.y+patches)).x;
        // Waterclear variants share luminance, but not alpha.
        lace += fine*clamp((detail-.725)*2.1,-.22,.28);
    }
    float crestMask = smoothstep(.39,.94,sin(phase+.54*folds));
    float fringe = smoothstep(-.19,.27,patches+.78*folds+.64*lace);
    float remnant = smoothstep(.16,.49,folds+.25*patches+.53*lace);
    float breaking = (.13+.87*crestMask)*(.11+.89*fringe);
    breaking += (1.0-breaking)*remnant*(.39+.28*crestMask);
    float wash = smoothstep(-.27,.26,folds+.65*patches+.49*lace);
    float edge = shore*(.49+.51*wash);
    float trail = wake*(.61+.39*smoothstep(-.24,.23,patches+.45*lace));
    float local = 1.0-(1.0-shore)*(1.0-wake);
    float resolved = 1.0-smoothstep(.30,1.60,pixelFootprint);
    float caps = whitecap*lerp(.22,saturate(1.38*breaking),resolved);
    float spray = lerp(local*.64,1.0-(1.0-edge)*(1.0-trail),resolved);
    float pattern = 1.0-(1.0-caps)*(1.0-spray);
#endif
    // Small bubbles travel with the foam. Average out the open spaces
    // within the film as their projected size falls below one pixel.
#if defined(REVCS_WATER_COMPACT) && REVCS_WATER_COMPACT
    float pores = .93;
#else
    float pores = .87;
    if (pixelFootprint < .15) {
        float2 froth = drift + float2(folds,lace)*.095;
        float2 grain = float2(6.74*froth.x-3.72*froth.y,4.53*froth.x+7.41*froth.y);
        float cells = waterNoise(grain).x;
        float bubbles = waterNoise(float2(2.16*grain.y+grain.x,1.87*grain.x-grain.y)).x;
        float gaps = smoothstep(.09,.41,cells+.72*bubbles+.22*lace);
        pores = lerp(.98-.53*gaps,.87,smoothstep(.014,.115,pixelFootprint));
    }
#endif
    return saturate(pattern * pores);
}

// The SM3 path has a separate compression blend and a compact fallback.
#if defined(REVCS_WATER_COMPACT)
float waterFoamCoverage(float2 p, float time, float wind, float shoreDepth,
                        float3 reaction, float2 reactionUv, float pixelFootprint) {
    return waterSurfaceFoam(p,time,wind,shoreDepth,reaction,reactionUv,pixelFootprint,
                            waterWindCrest(waterWindFrame(p),time),1.0,.725);
}


float waterCompressionFoam(float jacobian, float wind) {
    return (1.0 - smoothstep(.46, .88, jacobian)) * smoothstep(.18, .72, wind) * .82;
}

#endif

// xy perturbs the optical normal, zw bends the detail layers in metres.
float4 waterNoiseMotion(float2 p, float time, float wind, float rain, float footprint) {
    float strength = .42 + .58 * saturate(wind + .35*rain);
    float broad = 1.0 - smoothstep(.32,1.25,footprint);
    float fine = 1.0 - smoothstep(.045,.29,footprint);
    float3 swell = waterNoise(p*.63 + float2(-.29,.17)*time);
    // The long swell carries the smaller cross waves. Rotate each octave so
    // the specular highlights do not repeat along the axes of the noise grid.
    float2 drift = broad*(.26*float2(swell.z,-swell.y)+.18*swell.x);
    float2 advected = p + drift*.45;
    // Stretch the noise along each crest. Its value bends the phase of
    // short waves travelling with the swell and never adds light directly.
    float2 along = float2(.942,.336);
    float2 side = float2(-along.y,along.x);
    float2 q = float2(dot(advected,along),dot(advected,side));
    float3 packet = waterNoise(q*float2(1.21,.34)+float2(.47,-.09)*time);
    float3 crossWave = waterNoise(q.yx*float2(2.86,.71)+float2(.63,.13)*time);
    float2 slope = .021*broad*swell.yz;
    float2 offset = drift + fine*(.082*along*packet.x + .046*side*crossWave.x);
    return float4(slope,offset)*strength;
}

// The symmetric matrix is stored as xx, xy, yy. Each train transfers
// its unresolved power to the matrix along its own direction of travel.
float3 waterOuterProduct(float2 v) {
    return v.xxy*v.xyy;
}

float2 waterTrain(float2 direction, float frequency, float phase, float amplitude,
                  float4 pixel, inout float3 covariance) {
    float2 span = frequency*float2(dot(direction,pixel.xy),dot(direction,pixel.zw));
    float resolved = exp(-dot(span,span)*(1.0/24.0));
    float variance = .5*amplitude*amplitude*(1.0-resolved*resolved);
    covariance += waterOuterProduct(direction)*variance;
    return direction*(amplitude*resolved*cos(phase));
}

float2 waterWindRipples(float2 p, float2 warped, float time, float wind, float rain,
                        float4 pixel, inout float3 covariance, out float phase) {
    float2 q = waterWindFrame(p);
    float2 shortWave = waterWindFrame(warped);
    float gust = waterNoise(q*float2(.088,.17)+float2(.18,.04)*time).x;
    float strength = (.32+.68*saturate(wind+.35*rain))*(1.0+.72*gust);
    phase = waterWindCrest(q,time);
    float2 along = float2(.878,.479);
    float2 oblique = float2(.465,.885);
    float2 secondary = float2(.944,-.33);
    float2 waves = waterTrain(along,1.42,phase,.020*strength,pixel,covariance);
    waves += waterTrain(oblique,2.53,2.53*dot(p,oblique)+4.98*time+1.92*gust,
                        .013*strength,pixel,covariance);
    waves += waterTrain(secondary,4.17,4.17*dot(warped,secondary)+6.40*time+.61*sin(phase),
                        .011*strength,pixel,covariance);
    float capillary = strength*(.92+.24*sin(phase));
    waves += waterTrain(along,7.15,7.15*shortWave.x+8.38*time+2.6*gust,.016*capillary,pixel,covariance);
    waves += waterTrain(oblique,12.3,12.3*dot(warped,oblique)+10.98*time-2.1*gust,
                        .011*capillary,pixel,covariance);
    return waves;
}

#if defined(REVCS_WATER_COMPACT)
float2 waterWindRipples(float2 p, float2 warped, float time, float wind, float rain,
                        float4 pixel, inout float3 covariance) {
    float phase;
    return waterWindRipples(p,warped,time,wind,rain,pixel,covariance,phase);
}
#endif

// Fine capillary waves shape the sunlight inside the specular lobe. The
// slower gravity waves continue to control the silhouette and refraction.
float2 waterSunRipples(float2 p,float time,float weather,float4 pixel,inout float3 covariance) {
    float2 q = waterWindFrame(p);
    float2 drift = q + float2(.47,-.13)*time;
    float bend = waterNoise(drift*float2(3.26,2.67)).x;
    float scallop = waterNoise(float2(3.45*drift.x+2.97*drift.y,4.27*drift.y-2.7*drift.x)
                              +float2(-.31,.52)*time).x;
    float2 first = float2(.248,.969);
    float2 second = float2(.966,-.258);
    float2 third = float2(.677,.736);
    float strength = (.41+.59*saturate(weather))*(.94+.38*bend);
    float2 slope = waterTrain(first,22.8,dot(p,first)*22.8+14.96*time+5.51*bend-1.5*scallop,
                              .031*strength,pixel,covariance);
    slope += waterTrain(second,35.3,dot(p,second)*35.3+18.61*time-5.34*scallop-2.5*bend,
                        .026*strength,pixel,covariance);
    slope += waterTrain(third,49.5,dot(p,third)*49.5+22.04*time+6.3*bend+4.1*scallop,
                        .024*strength,pixel,covariance);
    float2 sidelong = float2(-.503,.864);
    slope += waterTrain(sidelong,61.7,dot(p,sidelong)*61.7+24.60*time+5.0*scallop-2.8*bend,
                        .027*strength,pixel,covariance);
    return slope;
}

float waterGlintRoughness(float weather, float2 dx, float2 dy, float unresolved) {
    float base = lerp(.10,.29,saturate(weather));
    float variance = min((dot(dx,dx)+dot(dy,dy))*(1.0/12.0)+unresolved,.0012);
    float alpha = base*base;
    return sqrt(sqrt(alpha*alpha + variance));
}

float waterSunGlint(float2 slope, float3 view, float3 light, float weather, float3 covariance) {
    float3 normal = normalize(float3(-slope,1.0));
    float nv = saturate(dot(normal,view));
    float nl = saturate(dot(normal,light));
    float3 h = view+light;
    if (nv<=.0001 || nl<=.0001 || dot(h,h)<.000001) return 0.0;
    h = normalize(h);
    float nh = saturate(dot(normal,h));
    float roughness = lerp(.122,.268,saturate(weather));
    float alpha = roughness*roughness;
    // Project the finite solar disc into half-vector space at grazing angles.
    float vh = saturate(dot(view,h));
    float disk = .00233/max(vh,.085);
    float3 spread = covariance+float3(1.0,0.0,1.0)*(alpha*alpha+.25*disk*disk);
    float determinant = max(spread.x*spread.z - spread.y*spread.y,1.0e-12);
    float2 delta = normal.z*h.xy - normal.xy*h.z;
    float distanceSquared = dot(waterOuterProduct(delta), float3(spread.z,-2.0*spread.y,spread.x))/determinant;
    float shape = max(nh*nh+distanceSquared,.0001);
    float distribution = 1.0/(3.14159265*sqrt(determinant)*shape*shape);
    float k = (roughness+1.0)*(roughness+1.0)*.125;
    float mask = nl/((nl*(1.0-k)+k)*(nv*(1.0-k)+k));
    float edge = 1.0-vh;
    float fresnel = .02+.98*edge*edge*edge*edge*edge;
    float energy = .25*distribution*mask*fresnel;
    return energy/(1.0+energy*.84);
}

// Two nearest cell distances form irregular plates with hot seams between them.
float lavaPlateGap(float2 p) {
    float2 origin = floor(p);
    float2 f = p-origin;
    float first = 4.0, second = 4.0;
    for (int y=-1; y<=1; ++y) {
        for (int x=-1; x<=1; ++x) {
            float2 cell = float2(float(x),float(y));
            float2 id = origin + cell;
            float3 h = float3(id.x,id.y,id.x)*float3(.1031,.1030,.0973);
            h -= floor(h);
            h += dot(h,h.yzx+33.33);
            float2 random = (h.xx+h.yz)*h.zy;
            float2 delta = cell + .18 + .64*(random-floor(random)) - f;
            float d = dot(delta,delta);
            second = min(second,max(first,d));
            first = min(first,d);
        }
    }
    return sqrt(second)-sqrt(first);
}

float3 lavaSurface(float2 p, float time, float footprint) {
    // Distances are in metres. Crust follows the bulk drift while hotter
    // material moves underneath it. Only sample fine grain within its scale.
    float2 drift = p + float2(.065,-.041)*time;
    float3 current = waterNoise(drift*.37 + float2(.03,.048)*time);
    float2 advected = drift + .39*float2(current.z,-current.y);
    float3 folds = waterNoise(advected*1.63 - float2(.054,.018)*time);
    float2 surface = advected + .075*folds.yz;
    float breakup = 1.0-smoothstep(.024,.18,footprint);
    float grit = 0.0;
#if defined(REVCS_WATER_COMPACT) && REVCS_WATER_COMPACT
    float gap = abs(waterNoise(surface*.91).x)*1.32;
#else
    if (breakup > 0.0) {
        float3 grain = waterNoise(surface*5.8);
        surface += .013*breakup*grain.yz;
        grit = grain.x*breakup;
        if (footprint < .065)
            grit += .56*waterNoise(surface*17.1).x*(1.0-smoothstep(.012,.065,footprint));
    }
    float gap = lavaPlateGap(surface*.84);
#endif
    float heat = saturate(.52+current.x+.60*folds.x+.34*grit);
    float pockets = smoothstep(.62,.96,heat+.28*grit);
    float width = .012+.12*heat*heat+.23*pockets;
    gap = max(.0,gap+.075*grit+.12*folds.x);
    // Hairline fractures branch into the colder plates between open pools.
    float crack = (1.0-smoothstep(.015,.090,abs(folds.x+grit*.22)))*breakup;
    gap = min(gap,.33-.24*crack*heat);
    float aa = clamp(.8*footprint,.009,.12);
    float core = 1.0-smoothstep(width-aa,width+aa,gap);
    float rim = 1.0-smoothstep(width,width+.17,gap);
    float resolved = 1.0-smoothstep(.11,.70,footprint);
    core = lerp(.13,core,resolved);
    rim = lerp(.30,rim,resolved);
    float rough = saturate(.42+folds.x+grit);
    float3 rock = lerp(float3(.036,.021,.020),float3(.19,.055,.026),rough);
    float3 embers = float3(.68,.069,.006)*(rim*rim+.51*crack*heat)*(.42+.58*heat);
    float3 melt = lerp(float3(.98,.13,.008),float3(1.85,.78,.12),heat);
    return lerp(rock+embers,melt,core);
}

float waterUnderwaterFresnel(float cosine) {
    float incident = saturate(cosine);
    float transmittedSquared = 1.33333333 * 1.33333333 * (1.0 - incident * incident);
    if (transmittedSquared >= 1.0) return 1.0;
    float transmitted = sqrt(1.0 - transmittedSquared);
#if defined(REVCS_WATER_COMPACT) && REVCS_WATER_COMPACT
    float edge=1.0-transmitted;
    return .0204+.9796*edge*edge*edge*edge*edge;
#else
    float perpendicular = (1.33333333 * incident - transmitted) / max(1.33333333 * incident + transmitted, .0001);
    float parallel = (incident - 1.33333333 * transmitted) / max(incident + 1.33333333 * transmitted, .0001);
    return .5 * (perpendicular * perpendicular + parallel * parallel);
#endif
}

float waterCausticIntensity(float2 p, float time, float depth, float3 lightDirection, float footprint) {
    float resolved = 1.0 - smoothstep(.12, .75, footprint);
    float illumination = smoothstep(.03, .25, lightDirection.z);
    float2 q = p + lightDirection.xy * depth / max(.2, lightDirection.z) * .75;
    if (resolved > 0.0 && illumination > 0.0) {
        float3 wave = waterNoise(q*.73 + float2(-.29,.17)*time);
        q += resolved*.21*wave.yz;
        q += resolved*.07*waterNoise(q*1.91 + float2(.54,.31)*time).zy;
    }
    float2 a = float2(1.61, .87), b = float2(-1.28, 1.93), c = float2(3.47, -2.19);
    float first = -.009 * sin(dot(q, a) + time * 2.65);
    float second = -.007 * sin(dot(q, b) - time * 3.12);
    float third = -.0025 * sin(dot(q, c) + time * 4.31);
    float hxx = a.x*a.x*first + b.x*b.x*second + c.x*c.x*third;
    float hyy = a.y*a.y*first + b.y*b.y*second + c.y*c.y*third;
    float hxy = a.x*a.y*first + b.x*b.y*second + c.x*c.y*third;
    float travel = min(depth, 14.0) * .75;
    float determinant = (1.0 + travel*hxx) * (1.0 + travel*hyy) - travel*travel*hxy*hxy;
    float focusing = min(1.0 / max(abs(determinant), .38), 2.6);
    float attenuation = exp(-depth * .095) * smoothstep(.05, .7, depth);
    return 1.0 + (focusing - 1.0) * attenuation * illumination * resolved;
}

float waterMeniscus(float depth) {
    return smoothstep(.0, .008, depth) * (1.0 - smoothstep(.018, .14, depth));
}

float3 waterTransmission(float path) {
    return exp(-float3(.105, .047, .035) * clamp(path, 0.0, 60.0));
}

// First two orders in the archive phase LUT: HG(g) + HG(g/2)/2.
// 4*pi/1.5 converts their integral to a unit-mean lighting factor.
float waterPhase(float cosine) {
    float2 g = float2(.55, .275);
    float2 denominator = 1.0 + g*g - 2.0*g*clamp(cosine, -1.0, 1.0);
    float2 lobes = (1.0 - g*g) / (denominator * sqrt(denominator));
    return dot(lobes, float2(.66666667, .33333333));
}

float3 waterScatter(float3 transmission, float3 view, float3 sun, float3 sunRadiance,
                    float3 moon, float3 moonRadiance) {
    float sunPhase = waterPhase(dot(-sun, view)) * saturate(sun.z * 3.0);
    float moonPhase = waterPhase(dot(-moon, view)) * saturate(moon.z * 3.0);
    float3 illumination = sunRadiance * sunPhase + moonRadiance * (.32 * moonPhase);
    return (1.0 - transmission) * float3(.068, .22, .25) * illumination;
}


float3 waterVolumeRadiance(float3 camera,float3 endpoint,float covered,float surface,
                          float time,float3 sunDirection,float3 solar,
                          float3 moonDirection,float3 lunar) {
    float total=length(endpoint-camera);
    if(total<.001||covered<.001)return float3(0.0,0.0,0.0);
    float3 ray=(endpoint-camera)/total;
    float first=camera.z>surface?max(0.0,total-covered):0.0;
    float segment=min(covered,65.0)/8.0;
    float3 extinction=float3(.105,.047,.035);
    float3 transmittance=float3(1.0,1.0,1.0),radiance=float3(0.0,0.0,0.0);
    float3 loss=1.0-exp(-extinction*segment);
    float solarPhase=waterPhase(dot(ray,sunDirection));
    float lunarPhase=waterPhase(dot(ray,moonDirection));
    for(int index=0;index<8;++index) {
        float3 samplePosition=camera+ray*(first+(float(index)+.5)*segment);
        float depth=max(surface-samplePosition.z,0.0);
        float3 sunlight=exp(-extinction*depth/max(sunDirection.z,.14));
        float3 moonlight=exp(-extinction*depth/max(moonDirection.z,.14));
        float beam=waterCausticIntensity(samplePosition.xy,time,depth,sunDirection,.0);
        float3 illumination=solar*sunlight*(solarPhase*beam*saturate(sunDirection.z*4.0))+
            lunar*moonlight*(.24*lunarPhase*saturate(moonDirection.z*4.0));
        radiance+=transmittance*loss*float3(.12,.32,.35)*illumination;
        transmittance*=1.0-loss;
    }
    return radiance;
}

float3 waterFoamRadiance(float3 skyHorizon, float3 skyZenith, float3 incidentSun, float3 incidentMoon) {
    float3 lit = .54 * skyHorizon + .36 * skyZenith + .55 * incidentSun + .26 * incidentMoon;
    float diffuse = dot(lit,float3(.2126,.7152,.0722));
    return min(float3(1.16,1.16,1.16),lit*.68+(.08+.36*diffuse)*float3(.89,.96,1.0));
}

float3 waterFilmTint(float2 p, float time, float nDotV, float foam, float roughWeather, float pixelFootprint) {
#if defined(REVCS_WATER_COMPACT) && REVCS_WATER_COMPACT
    float fringe=saturate(foam*7.0)*saturate(1.0-foam*1.8);
    float strength=fringe*(1.0-nDotV)*(1.0-.65*roughWeather)*saturate(1.0-pixelFootprint);
    float optical=.85+.35*sin(dot(p,float2(.83,-.59))+time*.28);
    return 1.0+.09*strength*cos(float3(10.56,11.28,13.88)*optical);
#else
    // Interference is visible on lit bubble films at the edges of white froth.
    float fringe = smoothstep(.015, .22, foam) * (1.0 - smoothstep(.40, .82, foam));
    float strength = fringe * (1.0 - smoothstep(.12, .90, nDotV)) *
        (1.0 - .65 * roughWeather) * (1.0 - smoothstep(.22, .90, pixelFootprint));
    if (strength <= .001) return float3(1.0, 1.0, 1.0);

    float filmVariation = .5 + .5 * sin(dot(p, float2(.83, -.59)) + time * .28 +
                                .90 * sin(dot(p, float2(-.39, 1.04)) - time * .34));
    // Snell's law through a water film (n = 1.33). The archive uses a damped
    // four-band cosine approximation; the first-order band has a pi offset.
    float cosFilm = sqrt(1.0 - .565 * (1.0 - nDotV*nDotV));
    float optical = (.68 + 1.26 * filmVariation) * cosFilm;
    float4 frequency = float4(10.562035, 14.073708, 11.280203, 13.875787);
    float4 decay = float4(.246491, .257904, .529946, .376594);
    float4 band = -cos(frequency * optical) * exp2(-decay * optical * optical);
    float3 spectral = float3(dot(band.xy, float2(.423291, .076934)), .500111 * band.z, .500561 * band.w);
    return 1.0 + (.44 * strength) * spectral;
#endif
}
