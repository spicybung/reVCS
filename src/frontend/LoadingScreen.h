// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/textures/Texture.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

inline std::pair<int,int> VcsLoadingArtworkOrder(std::string name) {
    std::transform(name.begin(),name.end(),name.begin(),
        [](unsigned char value){return char(std::tolower(value));});
    const size_t prefix=name.compare(0,6,"loadsc")==0?6u:
        name.compare(0,6,"splash")==0?6u:0u;
    if(!prefix||name.size()==prefix)return {-1,-1};
    int number=0;
    for(size_t index=prefix;index<name.size();++index) {
        if(name[index]<'0'||name[index]>'9'||number>99)return {-1,-1};
        number=number*10+name[index]-'0';
    }
    return {name.compare(0,6,"loadsc")==0?0:1,number};
}

struct VcsLoadingScreen {
    std::filesystem::path source;
    std::string name;
    RgbaImage image;
    bool fillViewport = false;
    float displayAspect = 0;
};

inline std::pair<float,float> LoadingImageSize(const VcsLoadingScreen& screen,float width,float height) {
    if(screen.displayAspect<=0&&screen.fillViewport)return {width,height};
    const float aspect=screen.displayAspect>0?screen.displayAspect:float(screen.image.width)/std::max(1,screen.image.height);
    const float fittedHeight=std::min(height,width/aspect);
    return {fittedHeight*aspect,fittedHeight};
}

std::vector<VcsLoadingScreen> VcsReadLoadingScreens(
    const std::filesystem::path& gamePath, bool vcs = true,
    const std::filesystem::path& artworkDirectory = {}, bool pcMode = false);

inline std::vector<size_t> LoadingScreenSelection(
    const std::vector<VcsLoadingScreen>& screens, bool vcs, unsigned chapter = 1) {
    std::vector<size_t> selection;

    // # reVCS's chapter groups; the retail PS2 selector uses all six artwork pairs.
    static constexpr std::array<std::array<int, 6>, 3> chapterArtwork{{
        {{0, 4, 7, 9, 10, -1}},
        {{0, 1, 3, 7, 11, -1}},
        {{0, 2, 3, 5, 6, 8}}
    }};
    if (chapter < 1 || chapter > chapterArtwork.size()) chapter = 1;
    for (int number : chapterArtwork[chapter - 1]) {
        if (number < 0) continue;
        for (size_t index = 0; index < screens.size(); ++index) {
            const auto order = VcsLoadingArtworkOrder(screens[index].name);
            if (order.first >= 0 && order.second == number) {
                selection.push_back(index);
                break;
            }
        }
    }
    return selection;
}

template<class Runtime,class Environment>
void UpdateLevelSplash(Runtime& runtime,const Environment& environment) {
    runtime.suppressLevelSplash=environment.suppressLevelSplash;
    const bool scripted=environment.splashScreen!=runtime.lastScriptSplash;
    runtime.lastScriptSplash=environment.splashScreen;
    if(!scripted || environment.splashScreen.empty())return;
    runtime.splashScreen=environment.splashScreen;
    runtime.splashStartedAt=runtime.elapsed;
}

class CLoadingSequence {
public:
    static constexpr uint64_t screenMilliseconds=2000;

    void begin(size_t count) {
        screenCount=count;
        currentScreen=0;
        shownScreens=0;
        screenStartedAt=0;
        presented=false;
        finished=false;
        waitingForScene=false;
        running=true;
    }
    void reselect(size_t count,size_t selectedIndex,bool preserveCurrentScreen) {
        screenCount=count;
        currentScreen=selectedIndex<count?selectedIndex:0;
        shownScreens=std::min(shownScreens,count);
        if(!preserveCurrentScreen||selectedIndex>=count) {
            screenStartedAt=0;
            presented=false;
        }
    }
    void ready() {finished=true;}
    void cancel() {running=false;waitingForScene=false;}
    bool preparingScene() const {return running && waitingForScene;}
    bool active() const {return running;}
    bool workFinished() const {return finished;}
    size_t index() const {return currentScreen;}
    size_t shown() const {return shownScreens;}

    bool present(uint64_t now, bool scenePending=false) {
        if(!running)return false;
        // # Keep the splash up while the scene starts. Leave as soon as it's ready.
        waitingForScene=finished&&scenePending;
        if(finished&&!scenePending) {
            running=false;
            return false;
        }
        if(!screenCount)return true;
        if(!presented) {
            presented=true;
            screenStartedAt=now;
            if(shownScreens<screenCount)++shownScreens;
            return true;
        }
        const uint64_t elapsed=now>=screenStartedAt?now-screenStartedAt:0;
        if(elapsed<screenMilliseconds)return true;
        currentScreen=(currentScreen+1)%screenCount;
        shownScreens=std::min(shownScreens+1,screenCount);
        screenStartedAt=now;
        return true;
    }

private:
    size_t screenCount=0,currentScreen=0,shownScreens=0;
    uint64_t screenStartedAt=0;
    bool presented=false,finished=false,running=false,waitingForScene=false;
};
