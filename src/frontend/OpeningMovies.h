// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/FileMgr.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <chrono>
#include <filesystem>
#include <exception>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

class COpeningMovieSkipInput {
public:
    void reset() { held=false;waitingForRelease=false; }
    void consume() { held=true; }
    void finish() { waitingForRelease=true; }
    bool controllerPressed(bool pressed) {
        if(!pressed)waitingForRelease=false;
        const bool edge=pressed&&!held;
        held=pressed;
        return edge;
    }
    bool blocksMenu() const { return waitingForRelease; }
private:
    bool held=false,waitingForRelease=false;
};

enum class eOpeningMovieRole { Sting, GameIntro, Studio, LegalCard };

struct COpeningMovieSource {
    std::filesystem::path path;
    float displayAspect=4.0f/3.0f;
};

struct COpeningMovie {
    eOpeningMovieRole role=eOpeningMovieRole::GameIntro;
    std::vector<COpeningMovieSource> sources;
};

struct COpeningMovieCrop {
    float left=0,top=0,right=1,bottom=1;
};

inline COpeningMovieCrop OpeningMovieCrop(
    float viewportWidth,float viewportHeight,float sourceAspect) {
    COpeningMovieCrop crop;
    if(!std::isfinite(viewportWidth)||!std::isfinite(viewportHeight)||
        !std::isfinite(sourceAspect)||viewportWidth<=0||viewportHeight<=0||sourceAspect<=0)
        return crop;
    const double viewportAspect=double(viewportWidth)/double(viewportHeight);
    if(double(sourceAspect)>viewportAspect) {
        const float span=float(viewportAspect/double(sourceAspect));
        crop.left=(1.0f-span)*.5f;
        crop.right=1.0f-crop.left;
    } else {
        const float span=float(double(sourceAspect)/viewportAspect);
        crop.top=(1.0f-span)*.5f;
        crop.bottom=1.0f-crop.top;
    }
    return crop;
}

struct COpeningMoviePresentation {
    COpeningMovieCrop background;
    COpeningMovieCrop foreground;
    bool margins=false;
};

inline COpeningMoviePresentation OpeningMoviePresentation(
    float viewportWidth,float viewportHeight,float sourceAspect) {
    COpeningMoviePresentation presentation;
    if(!std::isfinite(viewportWidth)||!std::isfinite(viewportHeight)||
        !std::isfinite(sourceAspect)||viewportWidth<=0||viewportHeight<=0||sourceAspect<=0)
        return presentation;
    presentation.background=OpeningMovieCrop(viewportWidth,viewportHeight,sourceAspect);
    const double viewportAspect=double(viewportWidth)/double(viewportHeight);
    if(double(sourceAspect)>viewportAspect) {
        const float span=float(viewportAspect/double(sourceAspect));
        presentation.foreground.top=(1.0f-span)*.5f;
        presentation.foreground.bottom=1.0f-presentation.foreground.top;
    } else {
        const float span=float(double(sourceAspect)/viewportAspect);
        presentation.foreground.left=(1.0f-span)*.5f;
        presentation.foreground.right=1.0f-presentation.foreground.left;
    }
    presentation.margins=presentation.foreground.left>0||presentation.foreground.top>0;
    return presentation;
}

inline std::filesystem::path OpeningMovieChild(const std::filesystem::path& directory,
    const std::string& name,bool folder) {
    std::error_code error;
    const auto direct=directory/name;
    if(folder?std::filesystem::is_directory(direct,error):std::filesystem::is_regular_file(direct,error))
        return direct;
    const auto wanted=NativePathLower(name);
    std::vector<std::filesystem::path> matches;
    error.clear();
    for(std::filesystem::directory_iterator entry(directory,error),end;
        !error&&entry!=end;entry.increment(error)) {
        if(NativePathLower(entry->path().filename().u8string())!=wanted)continue;
        std::error_code kindError;
        if(folder?entry->is_directory(kindError):entry->is_regular_file(kindError))
            matches.push_back(entry->path());
    }
    return matches.empty()?std::filesystem::path{}:*std::min_element(matches.begin(),matches.end());
}

inline std::filesystem::path FindPspOpeningMovie(const std::filesystem::path& root,
    const std::string& name) {
    if(name!="LOGO.PMF"&&name!="TITLES.PMF")return {};
    const auto folders=NativeGameFolders(root);
    for(const auto& folder:folders) {
        const auto movies=OpeningMovieChild(folder,"MOVIES",true);
        if(movies.empty())continue;
        const auto file=OpeningMovieChild(movies,name,false);
        if(!file.empty())return file;
    }
    for(const auto& folder:folders) {
        const auto file=OpeningMovieChild(folder,name,false);
        if(!file.empty())return file;
    }
    return {};
}

template<class ResolveRetail>
std::vector<COpeningMovie> ResolveOpeningMovies(bool pal,ResolveRetail resolveRetail,bool retailPs2) {
    std::vector<COpeningMovie> movies;
    const auto addSource=[](COpeningMovie& movie,std::filesystem::path path,float aspect) {
        if(path.empty())return;
        path=path.lexically_normal();
        for(const auto& source:movie.sources)if(source.path==path)return;
        movie.sources.push_back({std::move(path),aspect});
    };
    const auto addMovie=[&](COpeningMovie movie) {
        if(!movie.sources.empty())movies.push_back(std::move(movie));
    };
    const auto addNativeSources=[&](COpeningMovie& movie,const char* name,const char* pspName) {
        if(!retailPs2) {
            addSource(movie,resolveRetail(pspName),480.0f/272.0f);
            return;
        }
        addSource(movie,resolveRetail(std::string(name)+(pal?"P.pss":".pss")),4.0f/3.0f);
        addSource(movie,resolveRetail(std::string(name)+(pal?".pss":"P.pss")),4.0f/3.0f);
    };
    COpeningMovie sting{eOpeningMovieRole::Sting,{}};
    addNativeSources(sting,"stings","LOGO.PMF");
    addMovie(std::move(sting));
    COpeningMovie intro{eOpeningMovieRole::GameIntro,{}};
    addNativeSources(intro,"intro","TITLES.PMF");
    addMovie(std::move(intro));
    return movies;
}

inline std::vector<COpeningMovie> FindOpeningMovies(const std::filesystem::path& archive) {
    // # A complete disc layout has everything beside GAME.DTZ.
    const auto root = archive.parent_path();
    const auto movies = root / "MOVIES";
    std::error_code error;
    if (!root.empty() && std::filesystem::is_directory(movies, error)) {
        const auto movieFile = [&](const std::string& name) {
            const auto path = movies / name;
            return std::filesystem::is_regular_file(path, error) ? path : std::filesystem::path{};
        };
        if (std::filesystem::is_regular_file(root / "GTA3PSP.IMG", error)) {
            auto pair = ResolveOpeningMovies(false, movieFile, false);
            if (pair.size() == 2) return pair;
        } else {
            bool usDisc = false, palDisc = false;
            for (std::filesystem::directory_iterator file(root, error), end;
                 !error && file != end; file.increment(error)) {
                const auto name = NativePathLower(file->path().filename().u8string());
                if (name.rfind("slus", 0) == 0) usDisc = true;
                if (name.rfind("sles", 0) == 0 || name.rfind("sces", 0) == 0) palDisc = true;
            }
            if (!error && (usDisc || palDisc)) {
                auto pair = ResolveOpeningMovies(palDisc, movieFile, true);
                if (pair.size() == 2) return pair;
            }
        }
    }

    // # Older extractions can have the movies in separate folders.
    std::map<std::string, std::filesystem::path> films;
    bool pal = false;
    bool psp = false;
    bool ps2 = false;
    for (const auto& folder : NativeGameFolders(archive)) {
        const bool movies = NativePathLower(folder.filename().u8string()) == "movies";
        std::error_code error;
        std::filesystem::directory_iterator entry(folder,
            std::filesystem::directory_options::skip_permission_denied, error), end;
        for (; !error && entry != end; entry.increment(error)) {
            const auto name = NativePathLower(entry->path().filename().u8string());
            if (name.rfind("sles", 0) == 0 || name.rfind("sces", 0) == 0) pal = true;
            if (name == "gta3psp.img") psp = true;
            if (name == "gta3ps2.img") ps2 = true;
            if (name != "logo.pmf" && name != "titles.pmf" &&
                name != "stings.pss" && name != "stingsp.pss" &&
                name != "intro.pss" && name != "introp.pss") continue;
            std::error_code fileError;
            if (!entry->is_regular_file(fileError)) continue;
            auto& file = films[name];
            if (file.empty() || (movies &&
                NativePathLower(file.parent_path().filename().u8string()) != "movies"))
                file = entry->path();
        }
    }
    if (psp == ps2) {
        psp = films.count("logo.pmf") || films.count("titles.pmf");
        for (const auto& part : archive.parent_path()) {
            const auto name = NativePathLower(part.u8string());
            if (name == "psp" || name == "psp_game") psp = true;
            if (name == "ps2") psp = false;
        }
    }
    const auto resolve = [&](const std::string& name) {
        const auto file = films.find(NativePathLower(name));
        return file == films.end() ? std::filesystem::path{} : file->second;
    };
    return ResolveOpeningMovies(pal, resolve, !psp);
}

template<class Resolve>
std::vector<std::filesystem::path> ResolveVcsOpeningMovies(bool pal,Resolve resolve) {
    std::vector<std::filesystem::path> paths;
    for(const auto* base:{"stings","intro"}) {
        auto path=resolve(std::string(base)+(pal?"P.pss":".pss"));
        if(path.empty())path=resolve(std::string(base)+(pal?".pss":"P.pss"));
        if(!path.empty())paths.push_back(std::move(path));
    }
    return paths;
}

template<class Media>
class COpeningMovies {
public:
    COpeningMovies()=default;
    COpeningMovies(const COpeningMovies&)=delete;
    COpeningMovies& operator=(const COpeningMovies&)=delete;
    ~COpeningMovies() { stop(); }

    void begin(std::vector<COpeningMovie> movies) {
        stop();
        for(auto& movie:movies) {
            movie.sources.erase(std::remove_if(movie.sources.begin(),movie.sources.end(),
                [](const auto& source){return source.path.empty();}),movie.sources.end());
            if(!movie.sources.empty())sequence.push_back(std::move(movie));
        }
        index=0;
        sourceIndex=0;
        diagnostic.clear();
        prepareCurrent();
    }

    void begin(std::vector<std::filesystem::path> movies) {
        std::vector<COpeningMovie> sequence;
        for(auto& path:movies)sequence.push_back({eOpeningMovieRole::GameIntro,
            {{std::move(path),4.0f/3.0f}}});
        begin(std::move(sequence));
    }

    void stop() {
        cancelCurrent();
        if (nextTicket) nextTicket->cancelled->store(true, std::memory_order_release);
        nextTicket.reset();
        sequence.clear();
        index=0;
        sourceIndex=0;
    }

    bool active() const { return index<sequence.size(); }
    Media* current() { return playing.get(); }
    const Media* current() const { return playing.get(); }
    const std::string& status() const { return diagnostic; }
    const COpeningMovie* currentMovie() const {
        return active()?&sequence[index]:nullptr;
    }
    const COpeningMovieSource* currentSource() const {
        return active()?&sequence[index].sources[sourceIndex]:nullptr;
    }
    std::filesystem::path currentLegalCard() const {
        return active()&&sequence[index].role==eOpeningMovieRole::LegalCard?
            currentSource()->path:std::filesystem::path{};
    }
    float currentDisplayAspect(float decodedAspect=4.0f/3.0f) const {
        const auto* source=currentSource();
        return source&&std::isfinite(source->displayAspect)&&source->displayAspect>0?
            source->displayAspect:decodedAspect;
    }

    bool skip() {
        if(!active())return false;
        advance();
        return true;
    }

    void tick(float gain) {
        if(!active())return;
        if(sequence[index].role==eOpeningMovieRole::LegalCard) {
            if(std::chrono::steady_clock::now()-stillStarted>=std::chrono::seconds(3))advance();
            return;
        }
        try {
            if(!playing&&ticket&&ticket->ready.load(std::memory_order_acquire)) {
                if(!ticket->prepared) {
                    failCurrent(ticket->error);
                    return;
                }
                playing=std::move(ticket->media);
                playing->setPlaybackGain(gain);
                std::string error;
                if(!playing->play(error)) {
                    failCurrent(error);
                    return;
                }
            }
            if(playing) {
                playing->setPlaybackGain(gain);
                const auto audioError=playing->radioPlaybackError();
                if(!audioError.empty()) {
                    failCurrent(audioError);
                    return;
                }
                std::string error;
                const bool decoded=playing->tickVideo(error);
                if(!error.empty())failCurrent(error);
                else if(!decoded||!playing->isPlaying())advance();
                else if (!nextTicket && index + 1 < sequence.size() &&
                         sequence[index + 1].role == eOpeningMovieRole::GameIntro) {
                    // # Open the intro while the stings play. Start its sound only when it comes on screen.
                    nextTicket = prepare(index + 1, 0);
                }
            }
        } catch(const std::exception& exception) {
            failCurrent(exception.what());
        } catch(...) {
            failCurrent("Movie playback failed.");
        }
    }

private:
    struct Preparation {
        std::shared_ptr<std::atomic<bool>> cancelled=std::make_shared<std::atomic<bool>>(false);
        std::atomic<bool> ready{false};
        std::shared_ptr<Media> media;
        size_t movie=0;
        bool prepared=false;
        std::string error;
        ~Preparation() { if(media)media->close(); }
    };

    void cancelCurrent() {
        if(ticket)ticket->cancelled->store(true,std::memory_order_release);
        if(playing)playing->close();
        playing.reset();
        ticket.reset();
    }

    void advance() {
        cancelCurrent();
        ++index;
        sourceIndex=0;
        prepareCurrent();
    }

    void failCurrent(const std::string& error) {
        if(!active())return;
        if(!diagnostic.empty())diagnostic+='\n';
        diagnostic+=currentSource()->path.filename().u8string()+": "+
            (error.empty()?"Movie playback failed.":error);
        cancelCurrent();
        ++sourceIndex;
        if(sourceIndex>=sequence[index].sources.size()) {
            ++index;
            sourceIndex=0;
        }
        prepareCurrent();
    }

    void prepareCurrent() {
        if(!active())return;
        if(sequence[index].role==eOpeningMovieRole::LegalCard) {
            stillStarted=std::chrono::steady_clock::now();
            return;
        }
        if (nextTicket && nextTicket->movie == index && sourceIndex == 0)
            ticket = std::move(nextTicket);
        else
            ticket = prepare(index, sourceIndex);
    }

    std::shared_ptr<Preparation> prepare(size_t movie, size_t source) {
        auto pending = std::make_shared<Preparation>();
        pending->movie = movie;
        const auto path = sequence[movie].sources[source].path.wstring();
        try {
            std::thread([pending,path]() {
                try {
                    auto media=std::make_shared<Media>();
                    pending->prepared=media->prepareVideoPlayback(path,pending->error,pending->cancelled);
                    if(pending->cancelled->load(std::memory_order_acquire)) {
                        media->close();
                        return;
                    }
                    pending->media=std::move(media);
                } catch(const std::exception& exception) {
                    pending->error=exception.what();
                    pending->prepared=false;
                } catch(...) {
                    pending->error="Movie preparation failed.";
                    pending->prepared=false;
                }
                pending->ready.store(true,std::memory_order_release);
            }).detach();
        } catch(const std::exception& exception) {
            pending->error=exception.what();
            pending->ready.store(true,std::memory_order_release);
        }
        return pending;
    }

    std::chrono::steady_clock::time_point stillStarted{};
    std::vector<COpeningMovie> sequence;
    size_t index=0;
    size_t sourceIndex=0;
    std::shared_ptr<Preparation> ticket, nextTicket;
    std::shared_ptr<Media> playing;
    std::string diagnostic;
};
