// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <charconv>
#include <cstring>

inline bool ParseGlVersion(const char* text,int& major,int& minor) {
    major=0;
    minor=0;
    if(!text)return false;
    const char* end=text+std::strlen(text);
    int parsedMajor=0,parsedMinor=0;
    const auto first=std::from_chars(text,end,parsedMajor);
    if(first.ec!=std::errc{}||first.ptr==end||*first.ptr!='.')return false;
    const auto second=std::from_chars(first.ptr+1,end,parsedMinor);
    if(second.ec!=std::errc{}||parsedMajor<0||parsedMinor<0)return false;
    major=parsedMajor;
    minor=parsedMinor;
    return true;
}
