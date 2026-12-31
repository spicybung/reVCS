// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/textures/Texture.h"
#include "AlexiaSkin.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

enum class eHalloweenSkin : uint8_t { Original, Green, DarkGreen, Runner, Alexia, BloodRed, Count };

inline eHalloweenSkin GreenSkin(uint64_t identity) {
    return ((identity^(identity>>32))&1u)?eHalloweenSkin::DarkGreen:eHalloweenSkin::Green;
}

template<class Ped>
eHalloweenSkin HalloweenSkin(const Ped& ped) {
    if(!ped.zombie.active||ped.zombie.tyrant)return eHalloweenSkin::Original;
    if(ped.zombie.secondLife)return eHalloweenSkin::BloodRed;
    if(ped.infectedByContact)return GreenSkin(ped.speechIdentity);
    if(ped.zombie.alexia)return eHalloweenSkin::Alexia;
    if(!ped.zombie.halloween)return eHalloweenSkin::Original;
    if(ped.zombie.runner)return eHalloweenSkin::Runner;
    return GreenSkin(ped.speechIdentity);
}

template<class Ped>
uint8_t PedAppearanceAlpha(const Ped& ped) {
    const auto& turn=ped.infectedTurn;
    if(!turn.changing()||!turn.tyrant)return ped.renderAlpha;
    // # The model changes at the midpoint while both poses are prone.
    const float progress=std::clamp(turn.changeProgress(),0.f,1.f);
    const float visibility=ped.zombie.tyrant?2*progress-1:1-2*progress;
    return uint8_t(ped.renderAlpha*std::max(0.f,visibility)+.5f);
}

template<class Ped,class Draw>
void DrawPedSkin(const Ped& ped,Draw draw) {
    const uint8_t alpha=PedAppearanceAlpha(ped);
    if(!alpha)return;
    const auto& turn=ped.infectedTurn;
    if(!turn.changing()||turn.tyrant) {
        draw(HalloweenSkin(ped),alpha);
        return;
    }
    // # Blend the same posed surface with its masked skin texture. Account for the second pass's opacity so a pedestrian fading from view stays faded.
    const auto green=GreenSkin(ped.speechIdentity);
    const auto incoming=uint8_t(alpha*std::clamp(turn.changeProgress(),0.f,1.f)+.5f);
    if(incoming<alpha) {
        const unsigned remaining=255u-incoming;
        const auto outgoing=uint8_t((255u*(alpha-incoming)+remaining/2u)/remaining);
        draw(turn.secondLife?green:eHalloweenSkin::Original,outgoing);
    }
    if(incoming)draw(turn.secondLife?eHalloweenSkin::BloodRed:green,incoming);
}

enum class ePedSkinRegion { None, Exposed, Face, LowerLeftPortrait, StreetWoman, Shopper, CityWoman };

inline ePedSkinRegion PedSkinRegion(std::string name) {
    std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});
    if(name=="female02"||name=="b_wom3")return ePedSkinRegion::LowerLeftPortrait;
    if(name=="st_womflesh")return ePedSkinRegion::StreetWoman;
    if(name=="shopper3_flesh")return ePedSkinRegion::Shopper;
    if(name=="ct_womflesh")return ePedSkinRegion::CityWoman;
    for(const char* portrait:{"male02","fatfemale01","fatfemale02","b_wom1h","mod_womh",
            "fan_man2h","fan_womh","shopper1h","stud_womh","camp_womh","mod_manh_new",
            "fanman1h","shopper3_h"})
        if(name==portrait)return ePedSkinRegion::Face;
    // # Confirmed bare limb rasters. Similar names elsewhere include sleeves, trousers, boots or straps, so those keep their original artwork.
    static const std::set<std::string> exposedLimbs={
        "bfobe_limbs","bfost_limbs","bfybe_limbs","bmobe_limbs","bmybe_limbs","hfobe_limbs",
        "hfost_limbs","hmobe_limbs","hmybe_limbs","wfobe_limbs","wfogo_limbs","wfybe_limbs",
        "wfylg_limbs","wmobe_limbs","wmybe_limbs","wmyjg_limbs","wmylg_limbs","wmysk_limbs",
        "bfyst_arm","bmodk_arm","bmotr_arm","bmybb_arm","bmycr_arm","hmyst_arm",
        "cokhed_arms","flmcrw_arms","hmost_arms","hmyap_arms","wmost_arms","wmycw_arms","wmyst_arms",
        "hfori_leg","hfybu_leg","wfori_leg","wfost_leg","wfybu_leg","bfori_legs","bfyri_legs","wfysh_legs"
    };
    if(exposedLimbs.count(name))return ePedSkinRegion::Exposed;
    const auto endsWith=[&](const std::string& suffix) {
        return name.size()>=suffix.size()&&name.compare(name.size()-suffix.size(),suffix.size(),suffix)==0;
    };
    for(const char* suffix:{"head","head2","head4bit","head_new","face","face_new"})
        if(endsWith(suffix))return ePedSkinRegion::Face;
    for(const char* suffix:{"hand","hands","hand_base_32","flesh","cleavage"})
        if(endsWith(suffix))return ePedSkinRegion::Exposed;
    return ePedSkinRegion::None;
}

inline bool PedSkinTexel(ePedSkinRegion region,float u,float v,const uint8_t* rgba) {
    if(region==ePedSkinRegion::None||!rgba[3])return false;
    if(region==ePedSkinRegion::StreetWoman&&((u<.5f&&v<.22f)||(u>=.5f&&v>=.60f)))return false;
    if(region==ePedSkinRegion::Shopper&&u>=.5f&&v>=.5f)return false;
    if(region==ePedSkinRegion::CityWoman&&((u<.5f&&v<.20f)||(u>=.5f&&v<.5f)))return false;
    if(region==ePedSkinRegion::LowerLeftPortrait) {
        if(u>=.5f||v<.5f)return false;
        u*=2;v=(v-.5f)*2;
        region=ePedSkinRegion::Face;
    }
    // # Half-face portraits face right. Exclude the crown/hat, hair at the rear, and lower-left collar before considering colour.
    if(region==ePedSkinRegion::Face&&(v<.34f||u<.25f||(u<.53f&&v>.84f)))return false;
    const int r=rgba[0],g=rgba[1],b=rgba[2];
    return r>=26&&r>g+3&&g>=b&&r-b>=9&&100*g>=30*r&&100*b>=10*r;
}

using PedSkinTextures=std::array<std::vector<RgbaImage>,size_t(eHalloweenSkin::Count)-1>;

inline void UpdatePedSkinMips(const RgbaImage& original,RgbaImage& tinted) {
    for(auto& mip:tinted.mipLevels) {
        if(mip.width<=0||mip.height<=0||mip.width>original.width||mip.height>original.height||
            mip.rgba.size()!=size_t(mip.width)*size_t(mip.height)*4)continue;
        for(int y=0;y<mip.height;++y)for(int x=0;x<mip.width;++x) {
            const int left=x*original.width/mip.width,right=(x+1)*original.width/mip.width;
            const int top=y*original.height/mip.height,bottom=(y+1)*original.height/mip.height;
            const int pixels=(right-left)*(bottom-top);
            std::array<int64_t,3> delta{};
            for(int sy=top;sy<bottom;++sy)for(int sx=left;sx<right;++sx) {
                const size_t pixel=(size_t(sy)*original.width+sx)*4;
                for(size_t channel=0;channel<3;++channel)
                    delta[channel]+=int(tinted.rgba[pixel+channel])-int(original.rgba[pixel+channel]);
            }
            const size_t pixel=(size_t(y)*mip.width+x)*4;
            for(size_t channel=0;channel<3;++channel)
                mip.rgba[pixel+channel]=uint8_t(std::clamp<int64_t>(mip.rgba[pixel+channel]+delta[channel]/pixels,0,255));
        }
    }
}

inline void BloodRedTexel(uint8_t* pixel,unsigned light,unsigned x,unsigned y,uint32_t seed) {
    const auto noise=[seed](uint32_t u,uint32_t v) {
        uint32_t value=seed^(u*0x9e3779b9u)^(v*0x85ebca6bu);
        value=(value^(value>>16))*0x7feb352du;
        value=(value^(value>>15))*0x846ca68bu;
        return (value^(value>>16))&255u;
    };
    const auto patches=[&](unsigned pitch) {
        const unsigned u=x/pitch,v=y/pitch,dx=x%pitch,dy=y%pitch;
        const unsigned top=noise(u,v)*(pitch-dx)+noise(u+1,v)*dx;
        const unsigned bottom=noise(u,v+1)*(pitch-dx)+noise(u+1,v+1)*dx;
        return (top*(pitch-dy)+bottom*dy)/(pitch*pitch);
    };
    // # Break up dark dried patches with a narrow cracked edge and lighter flakes.
    const unsigned grain=noise(x,y);
    const unsigned coverage=(5*patches(8)+3*patches(3)+grain)/9;
    std::array<unsigned,3> pigment{151,19,23};
    if(coverage>154) pigment={76,15,10};
    else if(coverage>143) pigment={46,7,8};
    else if(coverage>133&&grain>116) pigment={164,47,25};
    const unsigned shade=52+light*3/2+grain/8;
    for(size_t channel=0;channel<3;++channel)
        pixel[channel]=uint8_t(std::min(255u,(pigment[channel]*shade+127)/255));
}

template<class Classify,class IsSkin>
inline void PreparePedSkinVariants(const std::vector<std::string>& names,
        const std::vector<RgbaImage>& images,PedSkinTextures& output,
        bool alexiaBikini,Classify classify,IsSkin isSkin,bool includeBloodRed=false) {
    for(auto& variant:output)variant.clear();
    constexpr std::array<std::array<unsigned,3>,3> tint{{
        {{86,165,82}},{{56,106,56}},{{128,53,39}}
    }};
    for(size_t slot=0;slot<std::min(names.size(),images.size());++slot) {
        if(alexiaBikini) {
            const auto region=VcsAlexiaSkin::raster(names[slot]);
            RgbaImage replacement;
            if(VcsAlexiaSkin::recolor(region,images[slot],replacement)) {
                UpdatePedSkinMips(images[slot],replacement);
                auto& variant=output[size_t(eHalloweenSkin::Alexia)-1];
                if(variant.size()<=slot)variant.resize(slot+1);
                variant[slot]=std::move(replacement);
            }
        }
        const auto region=classify(names[slot]);
        const auto& image=images[slot];
        if(region==decltype(region)::None||image.width<=0||image.height<=0||
            image.rgba.size()!=size_t(image.width)*size_t(image.height)*4)continue;
        RgbaImage bloodRed;
        uint32_t seed=2166136261u;
        if(includeBloodRed)for(unsigned char c:names[slot])seed=(seed^c)*16777619u;
        for(int y=0;y<image.height;++y)for(int x=0;x<image.width;++x) {
            const size_t index=(size_t(y)*image.width+x)*4;
            const auto* original=&image.rgba[index];
            if(!original[3]||!isSkin(region,(x+.5f)/image.width,(y+.5f)/image.height,original))continue;
            const unsigned light=(unsigned(original[0])*3u+unsigned(original[1])*5u+unsigned(original[2]))/9u;
            if(includeBloodRed) {
                if(bloodRed.rgba.empty())bloodRed=image;
                BloodRedTexel(&bloodRed.rgba[index],light,x,y,seed);
            }
            for(size_t variant=0;variant<tint.size();++variant) {
                auto& replacements=output[variant];
                if(replacements.size()<=slot)replacements.resize(slot+1);
                if(replacements[slot].rgba.empty())replacements[slot]=image;
                for(size_t channel=0;channel<3;++channel)
                    replacements[slot].rgba[index+channel]=uint8_t(std::min(255u,
                        (tint[variant][channel]*(48u+light*7u/4u)+127u)/255u));
            }
        }
        if(!bloodRed.rgba.empty()) {
            UpdatePedSkinMips(image,bloodRed);
            auto& variant=output[size_t(eHalloweenSkin::BloodRed)-1];
            if(variant.size()<=slot)variant.resize(slot+1);
            variant[slot]=std::move(bloodRed);
        }
        for(size_t index=0;index<tint.size();++index) {
            auto& variant=output[index];
            if(slot<variant.size()&&!variant[slot].rgba.empty())UpdatePedSkinMips(image,variant[slot]);
        }
    }
}

inline void PreparePedSkinTextures(const std::vector<std::string>& names,
        const std::vector<RgbaImage>& images,PedSkinTextures& output,
        const std::set<std::string>& clothingTextures={},bool alexiaBikini=false) {
    const auto classify=[&](const std::string& name) {
        return clothingTextures.count(name)?ePedSkinRegion::None:PedSkinRegion(name);
    };
    PreparePedSkinVariants(names,images,output,alexiaBikini,classify,PedSkinTexel);
}

inline const RgbaImage& PedSkinImage(const RgbaImage& original,size_t slot,
        eHalloweenSkin skin,const PedSkinTextures& textures) {
    if(skin==eHalloweenSkin::Original||skin>=eHalloweenSkin::Count)return original;
    const auto& replacements=textures[size_t(skin)-1];
    return slot<replacements.size()&&!replacements[slot].rgba.empty()?replacements[slot]:original;
}

inline bool InfectedSkinPalette(eHalloweenSkin skin,
        const PedSkinTextures& textures,size_t slot) {
    if(skin!=eHalloweenSkin::Green&&skin!=eHalloweenSkin::DarkGreen&&
        skin!=eHalloweenSkin::Runner&&skin!=eHalloweenSkin::BloodRed)return false;
    const auto& variants=textures[size_t(skin)-1];
    return slot<variants.size()&&!variants[slot].rgba.empty();
}
