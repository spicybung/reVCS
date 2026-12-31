// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/debug/FrameTrace.h"
#include "GLVersion.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <string_view>

class CWorldGpuTimer {
public:
    using GetProc = void* (*)(const char*);
    enum Boundary { Begin, OpaqueEnd, ResolveEnd, WorldEnd };

    void begin(GetProc getProc, CWorldGpuTiming& timing) {
        timing = {};
        if (!checked_) initialize(getProc);
        if (!counter_) return;
        timing.supported = true;
        ++sequence_;
        for (auto& slot : slots_) {
            if (slot.sequence == 0) continue;
            GLint available = 0;
            getAvailable_(slot.ids[WorldEnd], resultAvailable, &available);
            if (!available) continue;

            // # Timestamp results of the same target complete in issue order.
            if (slot.sequence > latestSequence_) {
                std::array<std::uint64_t,4> timestamps{};
                for (size_t i = 0; i < timestamps.size(); ++i)
                    getResult_(slot.ids[i], result, &timestamps[i]);
                for (size_t i = 0; i < latestMs_.size(); ++i)
                    latestMs_[i] = double((timestamps[i + 1] - timestamps[i]) & counterMask_) / 1.0e6;
                latestSequence_ = slot.sequence;
            }
            slot.sequence = 0;
        }
        if (latestSequence_) {
            timing.milliseconds = latestMs_;
            timing.framesAgo = sequence_ - latestSequence_;
        }
        // # If the driver is still processing the entire ring, skip this frame.
        for (auto& slot : slots_) {
            if (slot.sequence) continue;
            active_ = &slot;
            mark(Begin);
            break;
        }
    }

    void mark(Boundary boundary) {
        if (!active_) return;
        counter_(active_->ids[boundary], timestamp);
        if (boundary == WorldEnd) {
            active_->sequence = sequence_;
            active_ = nullptr;
        }
    }

    void deactivate() {
        active_ = nullptr;
        sequence_ = latestSequence_ = 0;
        for (auto& slot : slots_) slot.sequence = 0;
    }

    void release(bool contextCurrent) {
        if (contextCurrent && deleteQueries_)
            for (auto& slot : slots_)
                if (slot.ids.front()) deleteQueries_(GLsizei(slot.ids.size()), slot.ids.data());
        *this = {};
    }

private:
    using GenQueries = void (APIENTRY*)(GLsizei,GLuint*);
    using DeleteQueries = void (APIENTRY*)(GLsizei,const GLuint*);
    using QueryCounter = void (APIENTRY*)(GLuint,GLenum);
    using GetQuery = void (APIENTRY*)(GLenum,GLenum,GLint*);
    using GetAvailable = void (APIENTRY*)(GLuint,GLenum,GLint*);
    using GetResult = void (APIENTRY*)(GLuint,GLenum,std::uint64_t*);
    static constexpr GLenum timestamp = 0x8E28, counterBits = 0x8864;
    static constexpr GLenum result = 0x8866, resultAvailable = 0x8867;
    struct Slot {
        std::array<GLuint,4> ids{};
        std::uint64_t sequence = 0;
    };

    void initialize(GetProc getProc) {
        checked_ = true;
        int major = 0, minor = 0;
        const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        if (!ParseGlVersion(version,major,minor)) return;
        if (major < 3 || (major == 3 && minor < 3)) {
            const auto* extensions = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
            const std::string_view list = extensions ? extensions : "";
            constexpr std::string_view name = "GL_ARB_timer_query";
            const size_t start = list.find(name);
            if (start == list.npos || (start && list[start-1] != ' ') ||
                (start+name.size() < list.size() && list[start+name.size()] != ' ')) return;
        }
        const auto gen = reinterpret_cast<GenQueries>(getProc("glGenQueries"));
        const auto query = reinterpret_cast<GetQuery>(getProc("glGetQueryiv"));
        const auto counter = reinterpret_cast<QueryCounter>(getProc("glQueryCounter"));
        deleteQueries_ = reinterpret_cast<DeleteQueries>(getProc("glDeleteQueries"));
        getAvailable_ = reinterpret_cast<GetAvailable>(getProc("glGetQueryObjectiv"));
        getResult_ = reinterpret_cast<GetResult>(getProc("glGetQueryObjectui64v"));
        if (!gen || !query || !counter || !deleteQueries_ || !getAvailable_ || !getResult_) return;
        GLint bits = 0;
        query(timestamp, counterBits, &bits);
        if (bits <= 0 || bits > 64) return;
        counterMask_ = ~std::uint64_t(0) >> (64 - bits);
        for (auto& slot : slots_) {
            gen(GLsizei(slot.ids.size()),slot.ids.data());
            if (!slot.ids.front()) {
                release(true);
                checked_ = true;
                return;
            }
        }
        counter_ = counter;
    }

    std::array<Slot,4> slots_{};
    Slot* active_ = nullptr;
    DeleteQueries deleteQueries_ = nullptr;
    QueryCounter counter_ = nullptr;
    GetAvailable getAvailable_ = nullptr;
    GetResult getResult_ = nullptr;
    std::uint64_t sequence_ = 0, latestSequence_ = 0, counterMask_ = 0;
    std::array<double,3> latestMs_{};
    bool checked_ = false;
};
