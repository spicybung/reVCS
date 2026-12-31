// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <string_view>

inline int CanopyReference(float distanceSquared) {
    // # Preserve thinner fronds as filtering averages them with the transparent background.
    float t=std::clamp((distanceSquared-144.f)/(6400.f-144.f),0.f,1.f);
    return 32-int(24.f*t*(2.f-t)+.5f);
}

inline bool MaskNameContains(std::string_view name,std::string_view token) {
        return std::search(name.begin(),name.end(),token.begin(),token.end(),[](char a,char b) {
            return (a>='A'&&a<='Z'?a+32:a)==b;
        })!=name.end();
}

inline bool CanopyTexture(std::string_view name) {
    const auto contains=[&](std::string_view token){return MaskNameContains(name,token);};
    if(contains("shadow")||contains("shad_")||contains("decal")||contains("reflection"))return false;
    return contains("leaves")||contains("leaf")||contains("foliage")||contains("treelv")||
        contains("treeleav")||contains("treetop")||contains("bush")||contains("frond")||contains("palwee")||contains("palmleaf")||contains("palmleav")||
        contains("palmtop")||contains("palm_top")||contains("tree_top")||
        (contains("palm")&&(contains("lod")||contains("veg_")||contains("leaf")));
}

inline bool StreetFixture(std::string_view name) {
    const auto contains=[&](std::string_view token){return MaskNameContains(name,token);};
    if(contains("glow")||contains("flare")||contains("corona")||contains("beam")||
       contains("shadow")||contains("shad_")||contains("halo")||contains("pool"))return false;
    return contains("lampost")||contains("lamppost")||contains("lamp_post")||
        contains("streetlamp")||contains("street_lamp")||contains("streetlight")||
        contains("street_light")||contains("streetlght")||contains("lightpost")||
        contains("trafficlight")||contains("traffic_light")||contains("bollardlight");
}
