// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Language.h"
#include "Text.h"
#include "src/core/FileMgr.h"

// # Search one game at a time. A broken mod must not hide a working retail file.
namespace VcsGameText {
inline std::vector<std::string> names(eUiLanguage language) {
    switch(language) {
    case eUiLanguage::Russian:return {"RUSSIAN.GXT","RUS.GXT","RU.GXT","RU_RU.GXT","RUSSIAN_RU.GXT","GERMAN.GXT","ENGLISH.GXT"};
    case eUiLanguage::FrenchQuebec:return {"FRENCH.GXT","FRE.GXT","FR.GXT"};
    case eUiLanguage::Italian:return {"ITALIAN.GXT","ITA.GXT","IT.GXT"};
    default:return {"ENGLISH.GXT","ENG.GXT","EN.GXT"};
    }
}

inline bool load(CGxtFile& result,const std::filesystem::path& root,
    eUiLanguage language,const std::string& game,
    const std::vector<std::filesystem::path>& extra={}) {
    if(root.empty()&&extra.empty())return false;
    const auto wanted=names(language);
    std::vector<std::filesystem::path> candidates=extra;
    if(!root.empty())for(const auto& folder:NativeGameFolders(root)) {
        std::error_code ec;
        std::filesystem::directory_iterator it(folder,std::filesystem::directory_options::skip_permission_denied,ec),end;
        for(;!ec&&it!=end;it.increment(ec)) {
            const auto path=it->path();
            if(NativePathLower(path.extension().u8string())==".gxt")candidates.push_back(path);
        }
    }
    std::set<std::filesystem::path> tried;
    for(const auto& name:wanted) {
        const auto key=NativePathLower(name);
        for(const auto& path:candidates) {
            if(NativePathLower(path.filename().u8string())!=key||!tried.insert(path).second)continue;
            CGxtFile file;
            std::string error;
            if(!file.loadFromFile(path.wstring(),error)||file.format()!=eGxtFormat::Stories||
                file.entries().empty())continue;
            if(!game.empty()&&file.family()!=game)continue;
            // # Some Russian patches replace ENGLISH.GXT with UTF-16 Cyrillic.
            const bool replacement=language==eUiLanguage::Russian&&(key=="german.gxt"||key=="english.gxt");
            const bool custom=file.encoding()==eGxtEncoding::RussianStories;
            bool cyrillic=language==eUiLanguage::Russian&&!replacement;
            if(!cyrillic)for(const auto& entry:file.entries()) {
                if(std::any_of(entry.units.begin(),entry.units.end(),[](char16_t c){return c>=0x400&&c<=0x52f;})) {
                    cyrillic=true;
                    break;
                }
            }
            if(replacement&&!custom&&!cyrillic)continue;
            if(cyrillic&&!custom)file.setEncoding(eGxtEncoding::Windows1251);
            result=std::move(file);
            return true;
        }
    }
    return false;
}
}
