// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <SDL.h>
#include <zlib.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace VcsImprovedLighting {
struct Source {
    const char* name;
    int side;
};
inline constexpr std::array<Source,4> sources{{
    {"coronaheadlightline",1024},{"coronastar",2048},{"streek",800},{"shad_exp",512}
}};

inline size_t index(std::string_view name) {
    for(size_t i=0;i<sources.size();++i)if(name==sources[i].name)return i;
    return sources.size();
}

inline std::vector<uint8_t> read(const Source& source) {
    namespace fs=std::filesystem;
    const auto relative=fs::path("vcs")/"improved_lighting"/(std::string(source.name)+".rgba.z");
    std::vector<fs::path> paths;
    if(char* base=SDL_GetBasePath()) {
        paths.emplace_back(fs::u8path(base)/"assets"/relative);
        SDL_free(base);
    }
    paths.emplace_back(fs::path("assets")/relative);
#ifdef __ANDROID__
    paths.push_back(relative);
#endif
    size_t count=0;
    for(int side=source.side;side;side/=2)count+=size_t(side)*side*4u;
    for(const auto& path:paths) {
        using File=std::unique_ptr<SDL_RWops,decltype(&SDL_RWclose)>;
        File input(SDL_RWFromFile(path.u8string().c_str(),"rb"),SDL_RWclose);
        if(!input)continue;
        const auto size=SDL_RWsize(input.get());
        if(size<=0||size>4*1024*1024)continue;
        std::vector<uint8_t> bytes(static_cast<size_t>(size)),rgba(count);
        if(SDL_RWread(input.get(),bytes.data(),1,bytes.size())!=bytes.size())continue;
        uLongf decoded=static_cast<uLongf>(count);
        if(uncompress(rgba.data(),&decoded,bytes.data(),static_cast<uLong>(bytes.size()))==Z_OK&&decoded==count)
            return rgba;
    }
    return {};
}
}
