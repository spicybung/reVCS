// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Dismemberment.h"
#include "src/core/Camera.h"

namespace VcsDismemberment {

inline void emitHeadFragments(std::vector<HeadFragment>& pieces, const CVector& center,
    float headRadius, const CVector& impulse, int32_t area, uint32_t seed) {
    if (pieces.size() + HeadBurstSize > MaximumHeadFragments)
        pieces.erase(pieces.begin(), pieces.begin() + (pieces.size() + HeadBurstSize - MaximumHeadFragments));
    const auto unit = [&]() { return float(randomValue(seed) >> 8u) / 16777216.0f; };
    const float spread = unit() * 6.2831853f;
    for (size_t index = 0; index < HeadBurstSize; ++index) {
        HeadFragment piece;
        piece.skull = index < 3;
        const float azimuth = spread + 6.2831853f * (float(index) + .32f * unit()) / float(HeadBurstSize);
        const float x = std::cos(azimuth), y = std::sin(azimuth);
        piece.scale = std::clamp(headRadius,.07f,.21f) * (.21f + .14f * unit());
        piece.position = {center.x + x * piece.scale, center.y + y * piece.scale, center.z + (unit() - .5f) * piece.scale};
        const float speed = .75f + 1.25f * unit();
        piece.velocity = {impulse.x * .56f + x * speed, impulse.y * .56f + y * speed, 1.1f + 1.8f * unit()};
        piece.angles = {unit() * 6.28f, unit() * 6.28f, azimuth};
        piece.spin = {(unit() - .5f) * 14, (unit() - .5f) * 13, (unit() - .5f) * 10};
        piece.remaining = 3.25f + 1.25f * unit();
        piece.area = area;
        pieces.push_back(piece);
    }
}

// # Sweep a short ballistic arc as one chord. Between queries gravity and spin remain continuous at the host frame rate. Resting pieces only age.
template<class Trace>
inline void advanceHeadFragment(HeadFragment& piece, float seconds, Trace&& trace) {
    piece.remaining -= seconds;
    if (piece.remaining <= 0 || piece.resting) return;
    constexpr float gravity = 9.81f;
    float time = std::min(seconds,.25f);
    for (unsigned iteration = 0; iteration < 8 && time > .00001f; ++iteration) {
        if (piece.sweepRemaining <= .00001f) {
            const auto start = piece.position;
            // # Splitting at the apex prevents a short upward rebound from sampling a chord that re-enters the floor while still rising.
            const float horizon = piece.velocity.z > .001f ? std::min(.12f,piece.velocity.z/gravity) : .12f;
            CVector end{start.x + piece.velocity.x * horizon, start.y + piece.velocity.y * horizon,
                start.z + piece.velocity.z * horizon - .5f * gravity * horizon * horizon};
            const float support = piece.scale * (piece.skull ? .30f : .65f);
            CVector from = start, to = end;
            from.z -= support; to.z -= support;
            const float hit = trace(from,to,piece.normal);
            piece.willBounce = hit >= 0 && hit < 1;
            piece.sweepRemaining = horizon;
            if (piece.willBounce) {
                const float length = std::hypot(piece.normal.x,piece.normal.y,piece.normal.z);
                if (length > .0001f) {
                    piece.normal.x /= length; piece.normal.y /= length; piece.normal.z /= length;
                } else piece.normal = {0,0,1};
                const CVector chord{end.x-start.x,end.y-start.y,end.z-start.z};
                float travel = chord.x*piece.normal.x+chord.y*piece.normal.y+chord.z*piece.normal.z;
                if (travel > 0) {
                    piece.normal = {-piece.normal.x,-piece.normal.y,-piece.normal.z};
                    travel = -travel;
                }
                // # The trace finds the plane. Solve contact on the ballistic arc so a low rebound moving downhill cannot be reflected early.
                const float distance = -hit * travel;
                const float approach = piece.velocity.x*piece.normal.x+piece.velocity.y*piece.normal.y+
                    piece.velocity.z*piece.normal.z;
                float lo=0,hi=horizon;
                for (unsigned i=0;i<10;++i) {
                    const float mid=.5f*(lo+hi);
                    if (distance+mid*(approach-.5f*gravity*mid*piece.normal.z)>0) lo=mid;
                    else hi=mid;
                }
                piece.sweepRemaining=hi;
                piece.contact={start.x+piece.velocity.x*hi,start.y+piece.velocity.y*hi,
                    start.z+piece.velocity.z*hi-.5f*gravity*hi*hi};
            }
        }
        const float dt = std::min(time,piece.sweepRemaining);
        piece.position.x += piece.velocity.x * dt; piece.position.y += piece.velocity.y * dt;
        piece.position.z += piece.velocity.z * dt - .5f * gravity * dt * dt;
        piece.velocity.z -= gravity * dt;
        piece.angles.x += piece.spin.x * dt; piece.angles.y += piece.spin.y * dt; piece.angles.z += piece.spin.z * dt;
        piece.sweepRemaining -= dt;
        time -= dt;
        if (piece.sweepRemaining > .00001f || !piece.willBounce) continue;
        auto n = piece.normal;
        float incoming = piece.velocity.x*n.x + piece.velocity.y*n.y + piece.velocity.z*n.z;
        if (incoming > 0) { n = {-n.x,-n.y,-n.z}; incoming = -incoming; }
        piece.position = {piece.contact.x+.003f*n.x,piece.contact.y+.003f*n.y,piece.contact.z+.003f*n.z};
        const float slide = piece.skull ? .58f : .36f;
        const float bounce = piece.skull ? .30f : .12f;
        const float normalChange = (slide + bounce) * incoming;
        piece.velocity = {slide*piece.velocity.x-normalChange*n.x,slide*piece.velocity.y-normalChange*n.y,
            slide*piece.velocity.z-normalChange*n.z};
        piece.spin = {slide*piece.spin.x,slide*piece.spin.y,slide*piece.spin.z};
        if (n.z > .45f && std::hypot(piece.velocity.x,piece.velocity.y,piece.velocity.z) < .42f) {
            piece.resting = true;
            piece.velocity = {};
            const float c = std::cos(piece.angles.z), s = std::sin(piece.angles.z);
            const float localY = -s*n.x + c*n.y;
            piece.angles.x = -std::asin(std::clamp(localY,-1.0f,1.0f));
            piece.angles.y = std::atan2(c*n.x+s*n.y,n.z);
            break;
        }
    }
}

}
