// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace VcsUtf {

template<class Character>
std::basic_string<Character> fromUtf8(std::string_view text) {
    static_assert(sizeof(Character)==2||sizeof(Character)==4,"Expected UTF-16 or UTF-32 output");
    std::basic_string<Character> result;
    result.reserve(text.size());
    for(size_t offset=0;offset<text.size();) {
        const auto lead=static_cast<unsigned char>(text[offset++]);
        uint32_t code=lead;
        if(lead>=0x80) {
            unsigned continuation=0;
            uint32_t minimum=0;
            if(lead>=0xC2&&lead<=0xDF) {
                continuation=1;minimum=0x80;code=lead&0x1F;
            } else if(lead>=0xE0&&lead<=0xEF) {
                continuation=2;minimum=0x800;code=lead&0x0F;
            } else if(lead>=0xF0&&lead<=0xF4) {
                continuation=3;minimum=0x10000;code=lead&0x07;
            } else throw std::range_error("Invalid UTF-8 leading byte");
            if(text.size()-offset<continuation)throw std::range_error("Incomplete UTF-8 character");
            for(unsigned index=0;index<continuation;++index) {
                const auto byte=static_cast<unsigned char>(text[offset++]);
                if((byte&0xC0)!=0x80)throw std::range_error("Invalid UTF-8 continuation byte");
                code=(code<<6)|(byte&0x3F);
            }
            if(code<minimum||code>0x10FFFF||(code>=0xD800&&code<=0xDFFF))
                throw std::range_error("Invalid Unicode scalar value");
        }
        if constexpr(sizeof(Character)==2) {
            if(code>=0x10000) {
                code-=0x10000;
                result.push_back(static_cast<Character>(0xD800+(code>>10)));
                result.push_back(static_cast<Character>(0xDC00+(code&0x3FF)));
                continue;
            }
        }
        result.push_back(static_cast<Character>(code));
    }
    return result;
}

enum class InvalidInput { Reject, Replace };

template<class Character>
std::string toUtf8(std::basic_string_view<Character> text,InvalidInput invalid=InvalidInput::Reject) {
    static_assert(sizeof(Character)==2||sizeof(Character)==4,"Expected UTF-16 or UTF-32 input");
    std::string result;
    result.reserve(text.size());
    for(size_t index=0;index<text.size();++index) {
        uint32_t code=static_cast<uint32_t>(text[index]);
        if constexpr(sizeof(Character)==2) {
            if(code>=0xD800&&code<=0xDBFF&&index+1<text.size()) {
                const uint32_t low=static_cast<uint32_t>(text[index+1]);
                if(low>=0xDC00&&low<=0xDFFF) {
                    code=0x10000+((code-0xD800)<<10)+(low-0xDC00);
                    ++index;
                }
            }
        }
        if(code>0x10FFFF||(code>=0xD800&&code<=0xDFFF)) {
            if(invalid==InvalidInput::Reject)throw std::range_error("Invalid Unicode scalar value");
            code=0xFFFD;
        }
        if(code<0x80)result.push_back(static_cast<char>(code));
        else {
            if(code<0x800)result.push_back(static_cast<char>(0xC0|(code>>6)));
            else {
                if(code<0x10000)result.push_back(static_cast<char>(0xE0|(code>>12)));
                else {
                    result.push_back(static_cast<char>(0xF0|(code>>18)));
                    result.push_back(static_cast<char>(0x80|((code>>12)&0x3F)));
                }
                result.push_back(static_cast<char>(0x80|((code>>6)&0x3F)));
            }
            result.push_back(static_cast<char>(0x80|(code&0x3F)));
        }
    }
    return result;
}

}
