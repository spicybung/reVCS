// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/DtzArchive.h"
#include <cctype>

inline std::string ArchiveModelStem(std::string name) {
    const auto slash=name.find_last_of("/\\");
    if(slash!=std::string::npos)name.erase(0,slash+1);
    const auto dot=name.find_last_of('.');
    if(dot!=std::string::npos)name.resize(dot);
    for(auto& ch:name)ch=char(std::tolower(static_cast<unsigned char>(ch)));
    return name;
}

enum class eArchiveModelSelection { Found, Missing, Ambiguous };

inline eArchiveModelSelection SelectArchiveModel(
    const std::vector<CDtzDirEntry>& directory,const std::string& request,
    std::size_t pinned,bool unique,std::size_t& selected) {
    using Result=eArchiveModelSelection;
    const auto model=[](const CDtzDirEntry& entry) {
        return entry.detectedExtension==".mdl"||entry.detectedExtension==".dff";
    };
    selected=SIZE_MAX;
    if(pinned!=SIZE_MAX) {
        if(pinned>=directory.size()||!model(directory[pinned]))return Result::Missing;
        selected=pinned;
        return Result::Found;
    }
    const auto stem=ArchiveModelStem(request);
    for(std::size_t i=0;i<directory.size();++i) {
        const auto& entry=directory[i];
        if(!model(entry)||ArchiveModelStem(entry.name)!=stem)continue;
        if(selected!=SIZE_MAX) {selected=SIZE_MAX;return Result::Ambiguous;}
        selected=i;
        if(!unique)break;
    }
    return selected==SIZE_MAX?Result::Missing:Result::Found;
}
