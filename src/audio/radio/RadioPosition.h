// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cmath>
#include <cstdint>
#include <limits>
#include <atomic>
#include <cstddef>
#include <algorithm>
#include <chrono>
#include <random>

struct CRadioCues {
    const uint32_t* times=nullptr;
    size_t count=0;
    uint32_t duration=0;

    static CRadioCues forVb(uint64_t bytes) {
        static constexpr uint32_t emotion[]{
            180160,488300,787100,995450,1263680,1549330,1777980,2043980,
            2294790,2500610,2794360,3074740,3289990,3561210,3781080,3961320};
        static constexpr uint32_t flash[]{
            249480,482000,672920,957910,1169470,1382400,1655050,1845320,2046260,
            2243690,2454530,2681950,2866900,3076500,3256610,3473540,3685540};
        static constexpr uint32_t wave[]{
            279660,562560,805540,1045950,1276590,1596430,1823920,
            2101770,2523430,2797660,3001010,3214320,3439130};
        static constexpr uint32_t vrock[]{
            586830,1079690,1420470,1680760,2193390,2462550,2676470,2971180,3312010};
        static constexpr uint32_t vcfl[]{
            201670,443550,620020,795760,943410,1388160,1642120,1904790,2128350};
        static constexpr uint32_t paradise[]{
            168230,417500,588500,1104960,1585910,1949520,2116100,2281330,2477370};
        static constexpr uint32_t fresh[]{345000,516750,740940,1077670,1235550,1582350};
        const auto cues=[bytes](const auto& times) {
            return CRadioCues{times,sizeof(times)/sizeof(times[0]),uint32_t(bytes/16384u*448u)};
        };
        switch(bytes) {
            case 151650304:return cues(emotion);
            case 142262272:return cues(flash);
            case 131645440:return cues(wave);
            case 130940928:return cues(vrock);
            case 90603520:return cues(paradise);
            case 85377024:return cues(vcfl);
            case 65257472:return cues(fresh);
            default:return {};
        }
    }

    uint32_t after(uint32_t start,unsigned originals) const {
        if(!count)return 0;
        start%=duration;
        // # Tuning in just before a break does not count as hearing a song.
        const unsigned minimum=110000;
        const uint32_t first=start+minimum;
        size_t index=size_t(std::lower_bound(times,times+count,first%duration)-times);
        index+=std::clamp(originals,1u,2u)-1;
        return (first/duration+uint32_t(index/count))*duration+times[index%count]-start;
    }
};

class CRadioBreaks {
    uint64_t samples=0,quiet=0,lastBreak=0;
    unsigned remaining=2;
    std::atomic<uint32_t> boundary{0};
    CRadioCues markers;
    uint32_t sourceStart=0;
    std::atomic<bool> zeroToHero{false};
    unsigned chooseOriginals() const {
        // # Separate from the script, retail startup and station shuffle generators.
        static thread_local std::mt19937 generator{uint32_t(
            std::chrono::steady_clock::now().time_since_epoch().count())};
        // # One retail song used to win 100 of 300 rolls. Add 10 points, then another 6.
        const unsigned threshold=zeroToHero.load()?148u:130u;
        return std::uniform_int_distribution<unsigned>(0,299)(generator)<threshold?1u:2u;
    }
public:
    void setZeroToHero(bool passed) { zeroToHero.store(passed); }
    void reset(unsigned originals=0,uint64_t vbBytes=0,uint32_t start=0) {
        samples=quiet=lastBreak=0;
        remaining=originals?originals:chooseOriginals();
        markers=CRadioCues::forVb(vbBytes);
        sourceStart=start;
        boundary=markers.after(start,remaining);
    }
    void observe(const int16_t* pcm,size_t count,unsigned rate,unsigned channels) {
        // # For unmeasured broadcasts and other editions require a genuine gap.
        if(markers.count)return;
        const uint64_t perSecond=uint64_t(rate)*channels;
        if(!perSecond)return;
        for(size_t i=0;i<count;++i) {
            ++samples;
            if(pcm[i]<-230||pcm[i]>230) {quiet=0;continue;}
            if(++quiet!=perSecond*42/100||samples-lastBreak<perSecond*110)continue;
            lastBreak=samples;
            if(remaining>1) {--remaining;continue;}
            boundary=uint32_t((samples-perSecond/4)*1000/perSecond);
            remaining=chooseOriginals();
        }
    }
    bool due(uint32_t played) {
        uint32_t at=boundary.load();
        if(!at)return false;
        if(markers.count) {
            // # Use the audible cursor, not queued buffers. A missed transition (pause, frame hitch, scripted news) must never cut into a song.
            if(played+25u<at)return false;
            boundary=played+markers.after(sourceStart+played,chooseOriginals());
            return played<=at+28u;
        }
        if(played<at||!boundary.compare_exchange_strong(at,0))return false;
        return played-at<230;
    }
};

inline uint32_t RadioSourcePosition(double startSeconds, uint32_t elapsedMilliseconds,
    double durationSeconds, bool looping) {
    if(!std::isfinite(startSeconds) || startSeconds<0) startSeconds=0;
    double position=startSeconds*1000.0+double(elapsedMilliseconds);
    if(looping && std::isfinite(durationSeconds) && durationSeconds>0)
        position=std::fmod(position,durationSeconds*1000.0);
    const double maximum=double(std::numeric_limits<uint32_t>::max());
    if(!std::isfinite(position) || position>=maximum) return std::numeric_limits<uint32_t>::max();
    return uint32_t(position);
}
