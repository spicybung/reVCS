// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/World.h"
#include "src/core/WantedRulesDispatch.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <vector>
#include <functional>

enum class eCrime { Gunshot, Assault, Killing, VehicleTheft, Shooting, Burning, Runover, Explosion, NastyAssault };
struct CCrimeEvent {
    eCrime type;
    CVector position;
    bool policeVictim=false;
    uint32_t source=0;
    bool policeDoesntCare=false;
    uint8_t crimeType() const {
        switch(type) {
        case eCrime::Gunshot:return 1;
        case eCrime::Assault:return policeVictim?3:2;
        case eCrime::Shooting:return policeVictim?5:4;
        case eCrime::VehicleTheft:return 6;
        case eCrime::Runover:return policeVictim?11:10;
        case eCrime::Burning:return policeVictim?14:13;
        case eCrime::Explosion:return 17;
        case eCrime::NastyAssault:return policeVictim?19:18;
        default:return 0;
        }
    }
    uint32_t lifetime() const {
        switch(type) {
        case eCrime::Assault:case eCrime::NastyAssault:return 2000;
        case eCrime::VehicleTheft:return 1500;
        case eCrime::Shooting:case eCrime::Burning:return 10000;
        default:return 1000;
        }
    }
};
struct CRegisteredCrimeEvent {
    uint8_t type=0,state=0; // Native event lifecycle: normal, clear, can-delete.
    uint32_t source=0,updatedAt=0,lifetime=0;
};
struct CQueuedCrime {
    uint8_t type=0;
    uint32_t source=0,startedAt=0;
    CVector position;
    bool reported=false,policeDoesntCare=false;
};
struct CCrimeState {
    std::vector<CCrimeEvent> events;
    std::array<float,9> nextReport{};
    std::array<CQueuedCrime,16> queuedCrimes{};
    std::array<CRegisteredCrimeEvent,64> registeredEvents{};
    uint32_t milliseconds=0,lastUpdateAt=0;
    // # Both Stories HUDs use this transient two-second wanted-level timer.
    uint32_t vcsWantedChangedAt=0;
    bool vcsWantedChangeKnown=false;
    double millisecondRemainder=0;
    float heat=0,unseenSeconds=0;
    int publishedWanted=0;
    // # Restored from the saved wanted state before crime reports are processed.
    float resprayHeatFloor=0;
    int resprayStarFloor=0;
    bool policeVisible=false,searching=false;
    bool policeNearby=false,policeAtCrime=false;
    bool vcs=true;
    std::function<bool(const CVector&,float)> policePresence;
    void report(eCrime type,CVector position,float now,bool policeVictim=false,
        uint32_t source=0,bool policeDoesntCare=false) {
        const size_t index=size_t(type);
        if(index>=nextReport.size()||!std::isfinite(now)||events.size()>=64)return;
        events.push_back({type,position,policeVictim,source,policeDoesntCare});
    }
    float threshold(int stars) const {
        return GetWantedRules(vcs).threshold(stars);
    }
    void setWantedLevel(int wanted) {
        const int level=std::clamp(wanted,0,6);
        heat=GetWantedRules(vcs).chaosForLevel(level);
        unseenSeconds=0;
        if(level!=publishedWanted) {
            vcsWantedChangedAt=milliseconds;
            vcsWantedChangeKnown=true;
        }
        publishedWanted=level;
        queuedCrimes={};
    }
    void synchronize(int wanted) {
        if(wanted!=publishedWanted)setWantedLevel(wanted);
    }
    void addChaos(uint8_t type,float multiplier,bool policeDoesntCare=false) {
        if(GetWantedRules(vcs).addCrime(heat,type,multiplier,policeDoesntCare)) {
            heat = std::max(heat, resprayHeatFloor);
            unseenSeconds=0;
        }
    }
    void witnessed(const CCrimeEvent& crime,float multiplier) {
        if(!std::isfinite(multiplier)||multiplier<=0)return;
        addChaos(crime.crimeType(),multiplier,crime.policeDoesntCare);
        if(crime.policeVictim&&crime.type==eCrime::Assault)setWantedNoDrop(1,6);
        if(crime.policeVictim&&(crime.type==eCrime::Shooting||crime.type==eCrime::NastyAssault))
            setWantedNoDrop(2,6);
    }
    int wantedLevel(int maximum) {
        const int level=GetWantedRules(vcs).levelForChaos(heat,maximum);
        if(level!=publishedWanted) {
            vcsWantedChangedAt=milliseconds;
            vcsWantedChangeKnown=true;
        }
        publishedWanted=level;
        return level;
    }
    void setWantedNoDrop(int level,int maximum) {
        const int target=std::clamp(std::max(level, resprayStarFloor),0,std::clamp(maximum,0,6));
        if(target>publishedWanted)synchronize(target);
    }
    bool queueCrime(const CCrimeEvent& event,bool reported) {
        const uint8_t type=event.crimeType();
        if(type==0)return true;
        for(auto& crime:queuedCrimes) {
            if(crime.type!=type||crime.source!=event.source)continue;
            if(crime.reported)return true;
            crime.reported=reported;
            return false;
        }
        for(auto& crime:queuedCrimes) {
            if(crime.type!=0)continue;
            crime={type,event.source,milliseconds,event.position,reported,event.policeDoesntCare};
            break;
        }
        return false;
    }
    void updateRegisteredEvents() {
        for(auto& event:registeredEvents) {
            if(event.type==0)continue;
            if(uint32_t(milliseconds-event.updatedAt)>event.lifetime||event.state==2)event={};
            else if(event.state==1)event.state=2;
        }
    }
    bool registerEvent(const CCrimeEvent& event) {
        const uint8_t type=event.crimeType();
        if(type==0)return false;
        for(auto& current:registeredEvents) {
            if(current.type!=type||current.source!=event.source)continue;
            // # CEventList refreshes an existing entity event and returns before CWanted reporting.
            current.updatedAt=milliseconds;current.lifetime=event.lifetime();
            return false;
        }
        for(auto& current:registeredEvents) {
            if(current.type!=0)continue;
            current={type,uint8_t(type==1?(2):0),event.source,milliseconds,event.lifetime()};
            break;
        }
        return true; // Native crime reporting still runs when the event pool is full.
    }
    void processEvents(float multiplier,int maximum,bool germanGame=false) {
        for(const auto& event:events) {
            if(!registerEvent(event))continue;
            // # Preserve the original immediate-report branch: it leaves the queue entry unreported until UpdateCrimesQ, unless SetWantedLevel clears it.
            const bool previouslyReported=queueCrime(event,false);
            const auto type=event.crimeType();
            const bool immediate=false;
            const bool present=immediate || (policePresence ? policePresence(event.position,14.0f) : policeAtCrime);
            if(present&&!previouslyReported) {
                addChaos(event.crimeType(),multiplier,event.policeDoesntCare);
                wantedLevel(maximum);
            }
            if(present||event.crimeType()==3)setWantedNoDrop(1,maximum);
            if(event.crimeType()==5||event.crimeType()==19)setWantedNoDrop(2,maximum);
        }
        events.clear();
    }
    void processQueue(float multiplier,int maximum) {
        for(auto& crime:queuedCrimes) {
            if(crime.type==0)continue;
            const uint32_t age=milliseconds-crime.startedAt;
            if(age>500&&!crime.reported) {
                addChaos(crime.type,multiplier,crime.policeDoesntCare);
                crime.reported=true;
                wantedLevel(maximum);
            }
            if(age>10000)crime={};
        }
    }
    int update(float seconds,int maximum,bool ignored,float multiplier=1.0f,bool germanGame=false) {
        if(!std::isfinite(seconds)||seconds<=0)return publishedWanted;
        if(maximum<=0) {
            if(publishedWanted!=0 || heat!=0)setWantedLevel(0);
            events.clear();
            queuedCrimes={};
            registeredEvents={};
            searching=false;
            return 0;
        }
        // # CWanted::Update and its sixteen-entry crime queue share these rules in both supplied PS2 executables (VCS 0x3AA760/0x3AB388).
        const double elapsed=double(seconds)*1000.0+millisecondRemainder;
        const double whole=std::floor(elapsed);
        millisecondRemainder=elapsed-whole;
        milliseconds+=uint32_t(std::fmod(whole,4294967296.0));
        wantedLevel(maximum);
        updateRegisteredEvents();
        processEvents(multiplier,maximum,germanGame);
        if(uint32_t(milliseconds-lastUpdateAt)>1000) {
            if(publishedWanted>1)lastUpdateAt=milliseconds;
            else if(!policeNearby) {
                lastUpdateAt=milliseconds;
                heat=std::max(0.0f,heat-1.0f);
                wantedLevel(maximum);
            }
            processQueue(multiplier,maximum);
        }
        // # Ignore flags suppress pursuit, not crime registration or chaos.
        searching=publishedWanted>0&&(!policeVisible||ignored);
        return publishedWanted;
    }
};
