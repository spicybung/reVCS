// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/Archive.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

enum class eUltraMaterialClass : uint8_t {
    Generic, VehiclePaint, Skin, Leaf, Hair, BrushedMetal, Terrain, Rock, Cloth, Ear, Eye, BuildingGlass
};

// # VCS PSP leaves part of the bitmap name in the padding of the smallest # mip level. It is a material hint only. Keep the archive's resource ID.
inline std::string_view WorldRasterHint(const CArchiveBrowser& browser,
        const CDirectTextureResource& texture) {
    if(!texture.pspRaster||texture.width<=0||texture.height<=0||texture.bpp!=4||(texture.rasterFlags&7u)!=4u||
       ((texture.rasterFlags>>16)&15u)!=2u||texture.storageBytes<92u)return {};
    const unsigned last=(texture.rasterFlags>>4)&7u;
    if(!last||(texture.width>>last)>8||(texture.height>>last)<2)return {};
    const auto& bytes=texture.storedInImg?browser.imgBytes():browser.lvzBytes();
    if(texture.dataOffset>bytes.size()||texture.storageBytes>bytes.size()-texture.dataOffset)return {};
    const size_t start=size_t(texture.dataOffset)+texture.storageBytes-92u;
    const char* text=reinterpret_cast<const char*>(bytes.data()+start);
    size_t length=0;
    for(;length<12&&text[length];++length) {
        const char c=text[length];
        if((c<'a'||c>'z')&&(c<'A'||c>'Z')&&(c<'0'||c>'9')&&
            c!='_'&&c!='-'&&c!='.'&&c!=' ')return {};
    }
    return length>=3?std::string_view(text,length):std::string_view{};
}

inline bool BuildingWindowTexture(std::string_view texture) {
    if(texture.empty()||(texture.substr(0,7)=="texture"&&texture.size()>7&&
       texture[7]>='0'&&texture[7]<='9'))return false;
    std::string name(texture);
    for(char& c:name)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
    const auto has=[&](std::string_view key){return name.find(key)!=std::string::npos;};
    if(name.empty()||name=="win4"||name=="wine1")return false;
    for(auto token:{"windshield","windscreen","broken","shatter","crack","glassfx","glasses",
                    "windowframe","window_frame","stained","windowbar","carwin","vehwin","windmill",
                    "rokenwin","burntwin","urntwin","winshade","windblank","whtwind","windfarm",
                    "winwall","windowledge","windowbox","wingmirror","glassbott","wineglass",
                    "pizzawin01","izzawin01","glassshard","windowgrate"})
        if(has(token))return false;
    if(has("window")||has("glass")||has("shopwin")||has("offwin")||has("bldgwin")||
        has("hotelwin")||has("skyscraperwin")||has("winlit")||has("winlgt")||
        has("station_wind")||has("windw0")||has("winblu")||has("winalph")||
        has("tmentwin")||has("win_lod")||has("ortwind0")||name=="lasswin"||name=="lummet_windo")return true;
    for(size_t pos=0;(pos=name.find("win",pos))!=std::string::npos;pos+=3) {
        const size_t end=pos+3;
        if(end<name.size()&&name[end]>='0'&&name[end]<='9')return true;
        if((end==name.size()||name[end]=='_'||name[end]=='.')&&
           (!pos||name[pos-1]=='_'||has("tower")||has("office")||has("build")||
            has("stirwin")||has("ecowin")||has("ewin")||has("urgerwin")))return true;
    }
    return false;
}

inline eUltraMaterialClass UltraMaterialClass(std::string_view texture,
    int characterMaterial,bool vehiclePaint,bool foliage,bool naturalGround=false) {
    using Material=eUltraMaterialClass;
    if(characterMaterial==1)return Material::Skin;
    if(characterMaterial==2)return Material::Ear;
    if(characterMaterial==3)return Material::Hair;
    if(characterMaterial==4)return Material::Eye;
    if(characterMaterial==5)return Material::Cloth;
    if(vehiclePaint)return Material::VehiclePaint;
    std::string name;
    name.reserve(texture.size());
    for(unsigned char value:texture)name.push_back(value>='A'&&value<='Z'?char(value-'A'+'a'):char(value));
    const auto has=[&](std::string_view token){return name.find(token)!=std::string::npos;};
    if(has("brushed")||has("brshmetal")||has("brshsteel"))return Material::BrushedMetal;
    const bool wood=has("bark")||has("trunk")||has("wood")||has("palm_b")||has("palmbase");
    if(foliage&&!wood&&(has("leaf")||has("leav")||has("frond")||has("fern")||has("foliage")||has("palm")))
        return Material::Leaf;
    if(has("rock")||has("cliff")||has("stonewall"))return Material::Rock;
    if(naturalGround&&!foliage&&!has("blade")&&!has("tuft")&&!has("clump")&&!has("card")&&
        !has("road")&&!has("asphalt")&&!has("pavement")&&
        (has("lawn")||has("turf")||has("terrain")||has("ground")||has("grass")||has("sand")||has("soil")||has("dirt")||has("mud")||has("gravel")))
        return Material::Terrain;
    return Material::Generic;
}

struct CUltraWeatherState {
    float wetness=0,waterFilm=0,snow=0;
    bool initialized=false;
    double previousTime=0;
    const void* sceneIdentity=nullptr;
    bool clockInitialized=false;

    void reset() {wetness=0;waterFilm=0;snow=0;initialized=false;clockInitialized=false;}
    void advance(double time,const void* scene,float rain,float sun,float wind,bool snowWeather) {
        if(!std::isfinite(time))return;
        if(!clockInitialized||sceneIdentity!=scene||time<previousTime||time-previousTime>60) {
            reset();sceneIdentity=scene;previousTime=time;clockInitialized=true;
        }
        const float elapsed=float(std::max(0.0,time-previousTime));
        previousTime=time;
        update(elapsed,rain,sun,wind,snowWeather);
    }
    void update(float seconds,float rain,float sun,float wind,bool snowWeather) {
        const auto finiteUnit=[](float value){return std::isfinite(value)?std::clamp(value,0.f,1.f):0.f;};
        rain=finiteUnit(rain);sun=finiteUnit(sun);wind=finiteUnit(wind);
        if(!initialized) {wetness=rain;waterFilm=rain*.35f;snow=snowWeather?1.f:0.f;initialized=true;}
        if(!std::isfinite(seconds)||seconds<=0)return;
        seconds=std::min(seconds,1.f);
        const float drying=.003f+.014f*sun+.006f*wind;
        const float wetRate=rain*.14f;
        wetness=std::clamp(wetness+(wetRate*(1-wetness)-drying*(1-rain)*wetness)*seconds,0.f,1.f);
        const float filmTarget=rain*wetness;
        const float filmRate=filmTarget>waterFilm?.055f:drying*.65f;
        waterFilm+= (filmTarget-waterFilm)*(1-std::exp(-filmRate*seconds));
        const float snowTarget=snowWeather?1.f:0.f;
        const float snowRate=snowWeather?.025f:.012f+.025f*sun+.04f*rain;
        snow+=(snowTarget-snow)*(1-std::exp(-snowRate*seconds));
    }
    std::array<float,4> shaderParameters(float seconds) const {
        return {wetness,waterFilm,snow,std::isfinite(seconds)?seconds:0.f};
    }
};

inline CUltraWeatherState UltraWeather;

inline std::array<float,3> UltraProbeParallax(const std::array<float,3>& position,
    const std::array<float,3>& direction,const std::array<float,3>& probe,
    const std::array<float,3>& minimum,const std::array<float,3>& maximum) {
    float exit=1.e20f;
    for(size_t axis=0;axis<3;++axis) {
        if(!std::isfinite(position[axis])||!std::isfinite(direction[axis])||
            !std::isfinite(minimum[axis])||!std::isfinite(maximum[axis])||
            minimum[axis]>=maximum[axis]||position[axis]<minimum[axis]||position[axis]>maximum[axis])return direction;
        if(std::fabs(direction[axis])<1.e-6f)continue;
        const float plane=direction[axis]>0?maximum[axis]:minimum[axis];
        exit=std::min(exit,(plane-position[axis])/direction[axis]);
    }
    if(!(exit>0&&exit<1.e19f))return direction;
    std::array<float,3> corrected{};
    float length=0;
    for(size_t axis=0;axis<3;++axis){corrected[axis]=position[axis]+direction[axis]*exit-probe[axis];length+=corrected[axis]*corrected[axis];}
    if(!(length>1.e-10f&&std::isfinite(length)))return direction;
    const float inverse=1/std::sqrt(length);
    for(float& component:corrected)component*=inverse;
    return corrected;
}
