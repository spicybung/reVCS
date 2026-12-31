// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace HdBc7 {

inline constexpr std::uint16_t secondSubset[64]{
    0xcccc,0x8888,0xeeee,0xecc8,0xc880,0xfeec,0xfec8,0xec80,
    0xc800,0xffec,0xfe80,0xe800,0xffe8,0xff00,0xfff0,0xf000,
    0xf710,0x008e,0x7100,0x08ce,0x008c,0x7310,0x3100,0x8cce,
    0x088c,0x3110,0x6666,0x366c,0x17e8,0x0ff0,0x718e,0x399c,
    0xaaaa,0xf0f0,0x5a5a,0x33cc,0x3c3c,0x55aa,0x9696,0xa55a,
    0x73ce,0x13c8,0x324c,0x3bdc,0x6996,0xc33c,0x9966,0x0660,
    0x0272,0x04e4,0x4e40,0x2720,0xc936,0x936c,0x39c6,0x639c,
    0x9336,0x9cc6,0x817e,0xe718,0xccf0,0x0fcc,0x7744,0xee22
};
inline constexpr std::uint8_t secondAnchor[64]{
    15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,
    15,2,8,2,2,8,8,15,2,8,2,2,8,8,2,2,
    15,15,6,8,2,8,15,15,2,8,2,2,2,15,15,6,
    6,2,6,8,15,15,2,2,15,15,15,15,15,2,2,15
};
inline constexpr unsigned weights2[]{0,21,43,64};
inline constexpr unsigned weights3[]{0,9,18,27,37,46,55,64};
inline constexpr unsigned weights4[]{0,4,9,13,17,21,26,30,34,38,43,47,51,55,60,64};

struct BlockBits {
    const std::uint8_t* bytes;
    unsigned position;

    unsigned read(unsigned count) {
        if(!count||count>8||position>128-count)return 0;
        const unsigned index=position/8,shift=position%8;
        unsigned value=unsigned(bytes[index])>>shift;
        if(shift+count>8)value|=unsigned(bytes[index+1])<<(8-shift);
        position+=count;
        return value&((1u<<count)-1u);
    }
};

using Pixel=std::array<std::uint8_t,4>;
static_assert(sizeof(Pixel)==4);

inline bool decodeBlock(const std::uint8_t* block,std::array<Pixel,16>& pixels) {
    const unsigned prefix=block[0];
    if(!prefix||(prefix&15u))return false;
    const unsigned mode=(prefix&16u)?4:(prefix&32u)?5:(prefix&64u)?6:7;
    BlockBits bits{block,mode+1};
    const unsigned partition=mode==7?bits.read(6):0;
    const unsigned rotation=mode<=5?bits.read(2):0;
    const bool secondaryColor=mode==4&&bits.read(1);
    const unsigned count=mode==7?4:2;
    const unsigned rgbBits=(mode==4||mode==7)?5:7;
    const unsigned alphaBits=mode==4?6:mode==5?8:rgbBits;
    Pixel endpoints[4]{};
    for(unsigned channel=0;channel<4;++channel)
        for(unsigned i=0;i<count;++i)
            endpoints[i][channel]=std::uint8_t(bits.read(channel==3?alphaBits:rgbBits));
    for(unsigned i=0;i<count;++i) {
        const unsigned extra=mode>=6?bits.read(1):0;
        for(unsigned channel=0;channel<4;++channel) {
            unsigned precision=channel==3?alphaBits:rgbBits;
            unsigned value=endpoints[i][channel];
            if(mode>=6) {
                value=(value<<1)|extra;
                ++precision;
            }
            // # Replicate the most significant bits into the remaining low bits.
            value<<=8-precision;
            endpoints[i][channel]=std::uint8_t(value|(value>>precision));
        }
    }
    const unsigned primaryWidth=mode==6?4:2;
    const auto* primaryWeights=mode==6?weights4:weights2;
    const unsigned anchor=mode==7?secondAnchor[partition]:16;
    const unsigned mask=mode==7?secondSubset[partition]:0;
    unsigned primary[16];
    for(unsigned i=0;i<16;++i)
        primary[i]=primaryWeights[bits.read(primaryWidth-unsigned(i==0||i==anchor))];
    for(unsigned i=0;i<16;++i) {
        unsigned color=primary[i],alpha=color;
        if(mode<=5) {
            alpha=mode==4?weights3[bits.read(3-unsigned(i==0))]:weights2[bits.read(2-unsigned(i==0))];
            if(secondaryColor)std::swap(color,alpha);
        }
        const unsigned first=2*((mask>>i)&1u);
        auto& pixel=pixels[i];
        for(unsigned channel=0;channel<4;++channel) {
            const unsigned weight=channel==3?alpha:color;
            pixel[channel]=std::uint8_t(((64-weight)*endpoints[first][channel]+
                weight*endpoints[first+1][channel]+32)>>6);
        }
        if(rotation)std::swap(pixel[rotation-1],pixel[3]);
    }
    return bits.position==128;
}

} // namespace HdBc7

inline bool DecodeHdBc7(const std::uint8_t* blocks,std::size_t size,
    unsigned width,unsigned height,std::vector<std::uint8_t>& rgba) {
    if(!blocks||width<4||height<4||width>4096||height>4096||width*height>4194304)return false;
    const unsigned columns=(width+3)/4,rows=(height+3)/4;
    if(size!=std::size_t(columns)*rows*16)return false;
    std::vector<std::uint8_t> decoded(std::size_t(width)*height*4);
    std::array<HdBc7::Pixel,16> pixels;
    for(unsigned y=0;y<height;y+=4) {
        for(unsigned x=0;x<width;x+=4,blocks+=16) {
            if(!HdBc7::decodeBlock(blocks,pixels))return false;
            const unsigned span=width-x<4?width-x:4;
            for(unsigned row=0;row<4&&y+row<height;++row) {
                auto* destination=decoded.data()+4*((y+row)*width+x);
                std::memcpy(destination,pixels.data()+4*row,span*4);
            }
        }
    }
    rgba.swap(decoded);
    return true;
}
