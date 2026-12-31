// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

struct CSkyboxRaster {
    unsigned width=0,height=0;
    std::vector<uint8_t> rgba;
};

// # Decode the upper hemisphere of the two original, top-down Radiance panoramas. Rows remain in source order: the dome samples its zenith at v=0.
inline bool DecodeSkyboxRaster(const std::vector<uint8_t>& data,float exposure,CSkyboxRaster& result) {
    if(data.size()<64 || std::memcmp(data.data(),"#?RADIANCE",10)!=0)return false;
    const std::string header(data.begin(),data.begin()+std::min<size_t>(data.size(),4096));
    const auto format=header.find("FORMAT=32-bit_rle_rgbe\n");
    const auto axis=header.find("\n-Y ");
    if(format==std::string::npos || axis==std::string::npos || format>=axis)return false;
    const auto end=header.find('\n',axis+1);
    if(end==std::string::npos)return false;
    unsigned width=0,height=0;
    std::string vertical,horizontal;
    std::istringstream dimensions(header.substr(axis+1,end-axis-1));
    if(!(dimensions>>vertical>>height>>horizontal>>width) || vertical!="-Y" || horizontal!="+X" ||
       width<8 || width>8192 || height*uint64_t(2)!=width || (height&1u))return false;
    if(!(exposure>0 && std::isfinite(exposure)))return false;

    std::array<std::array<uint8_t,256>,256> mapped{};
    for(int exponent=1;exponent<256;++exponent)for(int c=0;c<256;++c) {
        const double radiance=std::ldexp(double(c)*exposure,exponent-136);
        const double compressed=radiance/(1.0+radiance);
        const double display=compressed<=.0031308 ? 12.92*compressed : 1.055*std::pow(compressed,1.0/2.4)-.055;
        mapped[exponent][c]=uint8_t(std::lround(std::clamp(display,0.0,1.0)*255.0));
    }
    CSkyboxRaster sky{width,height/2,{}};
    sky.rgba.resize(size_t(sky.width)*sky.height*4u);
    std::vector<uint8_t> scan(width*4u);
    size_t cursor=end+1;
    for(unsigned y=0;y<sky.height;++y) {
        if(cursor+4>data.size() || data[cursor]!=2 || data[cursor+1]!=2 ||
           (unsigned(data[cursor+2])*256u+data[cursor+3])!=width)return false;
        cursor+=4;
        for(unsigned channel=0;channel<4;++channel) {
            auto* row=scan.data()+channel*width;
            for(unsigned x=0;x<width;) {
                if(cursor>=data.size())return false;
                unsigned token=data[cursor++];
                const bool repeat=token>128;
                const unsigned span=repeat ? token-128 : token;
                if(span==0 || span>width-x || data.size()-cursor<(repeat?1u:span))return false;
                if(repeat)std::fill_n(row+x,span,data[cursor++]);
                else {std::memcpy(row+x,data.data()+cursor,span);cursor+=span;}
                x+=span;
            }
        }
        for(unsigned x=0;x<width;++x) {
            const auto& values=mapped[scan[3*width+x]];
            uint8_t* pixel=sky.rgba.data()+(size_t(y)*width+x)*4;
            for(unsigned c=0;c<3;++c)pixel[c]=values[scan[c*width+x]];
            pixel[3]=255;
        }
    }
    result=std::move(sky);
    return true;
}

inline void ReduceSkyboxRaster(CSkyboxRaster& image) {
    const unsigned w=std::max(1u,image.width/2u),h=std::max(1u,image.height/2u);
    std::vector<uint8_t> pixels(size_t(w)*h*4u,255);
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x) {
        const size_t a=(size_t(2*y)*image.width+2*x)*4u;
        const size_t dx=image.width>1?4u:0u,dy=image.height>1?size_t(image.width)*4u:0u;
        for(unsigned c=0;c<3;++c)pixels[(size_t(y)*w+x)*4u+c]=uint8_t((unsigned(image.rgba[a+c])+
            image.rgba[a+dx+c]+image.rgba[a+dy+c]+image.rgba[a+dx+dy+c]+2u)/4u);
    }
    image={w,h,std::move(pixels)};
}
