// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

struct CWorldFiles {
    std::vector<CAreaArchive> areas;
    CNativeSceneryReport report;
    std::wstring sceneryStatus;
};

static std::future<CWorldFiles> WorldFiles;

static CWorldFiles ReadWorldFiles(const CDtzArchive& archive) {
    CWorldFiles files;
    const std::filesystem::path dtzPath(archive.sourcePath());
    struct FoundArea {
        std::wstring stem;
        std::filesystem::path lvz;
    };
    std::vector<FoundArea> found;
    for(const auto& lvz:FindNativeWorldAreas(dtzPath))
        found.push_back({AreaStem(lvz.stem().wstring()),lvz});

    auto areaPriority = [](const std::wstring& stem) {
        if (sameWideNoCase(stem, L"MAINLA")) return 0;
        if (sameWideNoCase(stem, L"BEACH")) return 1;
        if (sameWideNoCase(stem, L"MALL")) return 2;
        return 10;
    };
    std::stable_sort(found.begin(), found.end(), [&](const FoundArea& a, const FoundArea& b) {
        const int pa = areaPriority(a.stem);
        const int pb = areaPriority(b.stem);
        if (pa != pb) return pa < pb;
        std::wstring al = a.stem, bl = b.stem;
        std::transform(al.begin(), al.end(), al.begin(), [](wchar_t c) { return wchar_t(towlower(c)); });
        std::transform(bl.begin(), bl.end(), bl.begin(), [](wchar_t c) { return wchar_t(towlower(c)); });
        return al < bl;
    });

    for(const auto& file:found) {
        auto previous=std::find_if(files.areas.begin(),files.areas.end(),
            [&](const CAreaArchive& area){return sameWideNoCase(area.name,file.stem);});
        if(previous!=files.areas.end()&&previous->browser)continue;
        CAreaArchive area;
        area.name=file.stem;
        try {
            auto browser=std::make_unique<CArchiveBrowser>();
            std::string error;
            if(browser->loadLvzWithCompanionImg(file.lvz.wstring(),error)) {
                browser->applyVerifiedVcsWorldNames(archive);
                area.browser=std::move(browser);
            } else area.loadError=widen(error);
        } catch(const std::bad_alloc&) {
            throw;
        } catch(const std::exception& error) {
            area.loadError=widen(error.what());
        }
        if(previous==files.areas.end())files.areas.push_back(std::move(area));
        else if(area.browser)*previous=std::move(area);
    }
    if(archive.hasCompanionImg()) {
        CAreaArchive scenery;
        scenery.name=L"Vegetation and objects";
        auto browser=std::make_unique<CArchiveBrowser>();
        std::string error;
        if(browser->loadNativeScenery(archive,files.report,error)) {
            files.sceneryStatus=widen(files.report.summary());
            if(!browser->placements().empty())scenery.browser=std::move(browser);
        } else {
            scenery.loadError=widen(error);
            files.sceneryStatus=scenery.loadError;
        }
        if(scenery.browser||!scenery.loadError.empty())files.areas.push_back(std::move(scenery));
    }
    return files;
}

static const CArchiveBrowser* loadedDtzAreaBrowser(size_t index) {
    if (index >= gAreaArchives.size() || !gAreaArchives[index].browser) return nullptr;
    return int(index) == gActiveAreaArchive ? &gArchiveBrowser : gAreaArchives[index].browser.get();
}

