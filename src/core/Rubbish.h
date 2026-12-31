// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

enum class eRubbishKind : uint8_t {
    NewspaperA,
    NewspaperB,
    LeafA,
    LeafB,
    Branch
};

struct CRubbishVehicle {
    CVector position{};
    float direction=0.0f;
    float speed=0.0f;
    float halfWidth=0.85f,halfLength=1.7f;
};

struct CRubbishSheet {
    eRubbishKind kind=eRubbishKind::NewspaperA;
    CVector origin{},destination{},position{};
    float width=0.35f,height=0.24f;
    float yaw=0.0f,roll=0.0f,spin=0.0f;
    float hopTime=0.0f,hopDuration=0.0f,hopHeight=0.0f;
    float cooldown=0.0f;
    float opacity=0.0f;
    bool flying=false;
};

class CPlayRubbish {
public:
    using GroundHeight=std::function<bool(const CVector&,float&)>;
    static constexpr size_t MaximumSheets=48;

    bool enabled=true;
    void reset();
    void update(const CVector& focus,const CVector& wind,
                const std::vector<CRubbishVehicle>& vehicles,float seconds,
                const GroundHeight& ground);
    const std::vector<CRubbishSheet>& sheets() const {return litter;}
    size_t movingCount() const;

private:
    uint32_t randomState=0xA2F9B413u;
    float spawnAccumulator=0.0f;
    std::vector<CRubbishSheet> litter;
    float random01();
    bool spawn(const CVector& focus,const GroundHeight& ground);
    void beginHop(CRubbishSheet& sheet,float distanceX,float distanceY,
                  float height,float duration);
};

const char* RubbishTextureName(eRubbishKind kind);
