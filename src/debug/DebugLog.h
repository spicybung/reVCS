// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <chrono>
#include <ctime>
#include <deque>
#include <iomanip>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

enum class eLogLevel { Info, Warning, Error };

struct CLogEntry {
    std::string time;
    eLogLevel level = eLogLevel::Info;
    std::string source;
    std::string message;
};

class CDebugLog {
public:
    static constexpr size_t MaximumEntries = 2048;
    static constexpr size_t MaximumMessageLength = 2048;

    void add(eLogLevel level,const std::string& source,const std::string& message) {
        if(message.empty())return;
        const auto now=std::chrono::system_clock::now();
        const std::time_t raw=std::chrono::system_clock::to_time_t(now);
        std::tm time{};
#ifdef _WIN32
        localtime_s(&time,&raw);
#else
        localtime_r(&raw,&time);
#endif
        std::ostringstream stamp;
        stamp<<std::put_time(&time,"%H:%M:%S");
        const auto milliseconds=std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count()%1000;
        stamp<<'.'<<std::setw(3)<<std::setfill('0')<<milliseconds;
        std::string text=message.substr(0,MaximumMessageLength);
        if(message.size()>MaximumMessageLength)text+="...";
        std::lock_guard<std::mutex> guard(mutex_);
        if(entries_.size()>=MaximumEntries)entries_.pop_front();
        entries_.push_back({stamp.str(),level,source.substr(0,128),std::move(text)});
        ++revision_;
    }

    std::vector<CLogEntry> entries() const {
        std::lock_guard<std::mutex> guard(mutex_);
        return {entries_.begin(),entries_.end()};
    }

    void clear() {
        std::lock_guard<std::mutex> guard(mutex_);
        entries_.clear();
        ++revision_;
    }

    size_t revision() const {
        std::lock_guard<std::mutex> guard(mutex_);
        return revision_;
    }

    static const char* levelName(eLogLevel level) {
        switch(level) {
        case eLogLevel::Warning:return "Warning";
        case eLogLevel::Error:return "Error";
        default:return "Info";
        }
    }

    static std::string format(const std::vector<CLogEntry>& entries) {
        std::ostringstream output;
        for(const auto& entry:entries)
            output<<'['<<entry.time<<"] ["<<levelName(entry.level)<<"] ["<<entry.source<<"] "<<entry.message<<'\n';
        return output.str();
    }

private:
    mutable std::mutex mutex_;
    std::deque<CLogEntry> entries_;
    size_t revision_=0;
};

inline CDebugLog& VcsDebugLog() {
    static CDebugLog log;
    return log;
}

class CDebugLogObserver {
public:
    void update(bool active,bool vcs,const std::string& status,const std::string& diagnostic,
        const std::set<std::string>& scriptErrors,const std::string& audioStatus={},
        const std::string& applicationStatus={}) {
        auto& log=VcsDebugLog();
        if(active!=active_) {
            log.add(eLogLevel::Info,"Session",active?("VCS session started"):
                "Session stopped");
            active_=active;
            lastStatus_.clear();lastDiagnostic_.clear();lastAudio_.clear();lastApplication_.clear();lastScriptErrors_.clear();
        }
        observe(lastStatus_,status,eLogLevel::Info,"Session");
        observe(lastDiagnostic_,diagnostic,eLogLevel::Error,"Script");
        observe(lastAudio_,audioStatus,eLogLevel::Info,"Audio");
        observe(lastApplication_,applicationStatus,eLogLevel::Info,"Application");
        for(const auto& error:scriptErrors)
            if(!lastScriptErrors_.count(error))log.add(eLogLevel::Error,"Script",error);
        lastScriptErrors_=scriptErrors;
    }

private:
    static void observe(std::string& previous,const std::string& current,eLogLevel level,const char* source) {
        if(current==previous)return;
        previous=current;
        if(!current.empty())VcsDebugLog().add(level,source,current);
    }
    bool active_=false;
    std::string lastStatus_,lastDiagnostic_,lastAudio_,lastApplication_;
    std::set<std::string> lastScriptErrors_;
};
