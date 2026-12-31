// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

// # Native glyph records contain left and right horizontal bearings.
struct CRetailFontGlyph {
    int16_t bearing=0,advance=0,trailing=0;
    uint16_t height=0,code=0,u=0,v=0;
    uint16_t atlasWidth=0,atlasHeight=0;
    uint16_t inkLeft=0,inkWidth=0;
    int rasterWidth() const { return int(bearing)+int(advance)+int(trailing); }
};
struct CRetailFont {
    uint16_t width=0,height=0;
    float horizontalScale=1.0f;
    bool uppercaseGlyphs=false;
    bool vcsPalette=false;
    std::map<uint16_t,CRetailFontGlyph> glyphs,specialGlyphs;
};

inline const CRetailFontGlyph* RetailTextGlyph(
    const CRetailFont& font,uint16_t code,bool special=false) {
    const auto& glyphs=special?font.specialGlyphs:font.glyphs;
    if(font.uppercaseGlyphs&&!special&&((code>='a'&&code<='z')||
        (code>=0xE0&&code<=0xFE&&code!=0xF7)))code=uint16_t(code-32);
    const auto found=glyphs.find(code);
    return found==glyphs.end()?nullptr:&found->second;
}

inline std::map<std::string,CRetailFont> DecodeRetailFonts(const std::vector<uint8_t>& data,bool vcs) {
    std::map<std::string,CRetailFont> fonts;
    const auto word=[&](size_t offset)->uint32_t {
        if(offset>data.size()||data.size()-offset<4)return 0;
        return uint32_t(data[offset])|(uint32_t(data[offset+1])<<8)|(uint32_t(data[offset+2])<<16)|(uint32_t(data[offset+3])<<24);
    };
    const auto half=[&](size_t offset)->uint16_t {
        if(offset>data.size()||data.size()-offset<2)return 0;
        return uint16_t(data[offset])|(uint16_t(data[offset+1])<<8);
    };
    const uint32_t table=word(0xF4);
    const char* names[]={"fancytext","gametext","bigtext","pagertext"};
    if(!table||uint64_t(table)+16>data.size())return fonts;
    for(unsigned index=0;index<4;++index) {
        const uint32_t row=word(size_t(table)+index*4);
        if(!row||uint64_t(row)+16>data.size())continue;
        const uint16_t count=half(row),buttons=half(row+2);
        const uint32_t glyphs=word(row+8),special=word(row+12);
        CRetailFont font;font.width=half(row+4);font.height=half(row+6);
        font.uppercaseGlyphs=index==2;
        font.vcsPalette=true;
        if(!count||count>2048||buttons>128||!font.width||font.width>256||!font.height||font.height>256||
            !glyphs||uint64_t(glyphs)+uint64_t(count)*14>data.size())continue;
        const auto decode=[&](uint32_t pointer,uint16_t number,auto& destination) {
            if(!pointer||uint64_t(pointer)+uint64_t(number)*14>data.size())return;
            for(uint16_t glyph=0;glyph<number;++glyph) {
                const size_t entry=size_t(pointer)+size_t(glyph)*14;
                CRetailFontGlyph value{int16_t(half(entry)),int16_t(half(entry+2)),int16_t(half(entry+4)),
                    half(entry+6),half(entry+8),half(entry+10),half(entry+12)};
                if(value.bearing>=-256&&value.bearing<=256&&value.trailing>=-256&&value.trailing<=256&&
                    value.advance>=0&&value.advance<=256&&
                    ((value.code==32&&value.rasterWidth()>=0&&value.height<=256)||
                     (value.rasterWidth()>0&&value.rasterWidth()<=512&&value.height>0&&value.height<=256))&&value.u<2048&&value.v<2048) {
                    static constexpr uint16_t windows1252[32]={
                        0x20AC,0x81,0x201A,0x192,0x201E,0x2026,0x2020,0x2021,
                        0x2C6,0x2030,0x160,0x2039,0x152,0x8D,0x17D,0x8F,
                        0x90,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
                        0x2DC,0x2122,0x161,0x203A,0x153,0x9D,0x17E,0x178
                    };
                    if(value.code>=0x80&&value.code<=0x9F)value.code=windows1252[value.code-0x80];
                    destination.emplace(value.code,value);
                }
            }
        };
        decode(glyphs,count,font.glyphs);decode(special,buttons,font.specialGlyphs);
        if(font.glyphs.count(32)&&font.glyphs.size()>32)fonts.emplace(names[index],std::move(font));
    }
    return fonts;
}

inline CRetailFont VcsHudNumberFont(uint16_t width,uint16_t height,bool money) {
    CRetailFont font;
    font.vcsPalette=true;
    if(width<8||height<64)return font;
    // # Native 0x31EF08: eight columns, row pitch 17/64, digits 0..9 or 11..20.
    font.width=11;font.height=10;font.horizontalScale=17.0f/21.0f;
    const uint16_t cellWidth=width/8,cellHeight=uint16_t(unsigned(height)*17/64);
    const auto add=[&](uint16_t code,unsigned index,int16_t advance,int16_t rasterWidth) {
        font.glyphs.emplace(code,CRetailFontGlyph{0,advance,int16_t(rasterWidth-advance),10,code,
            uint16_t((index%8)*cellWidth),uint16_t((index/8)*cellHeight),cellWidth,cellHeight});
    };
    for(unsigned digit=0;digit<10;++digit)add(uint16_t('0'+digit),digit+(money?11:0),9,11);
    add(money?'$':':',money?21:10,money?9:5,11);
    add('*',22,12,14);
    return font;
}
