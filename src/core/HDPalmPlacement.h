// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/DtzArchive.h"
#include "DynamicPlacement.h"
#include <limits>
#include <unordered_map>

namespace HdPalm {

inline constexpr std::array<const char*,7> christmasModels{
    "veg_palm01","veg_palm02","veg_palm03","veg_palm04","veg_palmbig14","veg_palwee01","veg_palwee02"
};

struct Model {
    int christmasVariant=-1;
    CVector root{};
    float height=0;
    std::array<float,3> center{}, scale{};
};

inline Model measure(const CColModel& collision) {
    Model result;
    result.root={0,0,collision.minimum.z};
    result.height=collision.maximum.z-collision.minimum.z;
    result.center={collision.boundingCenter.x,collision.boundingCenter.y,collision.boundingCenter.z};
    const float low[]={collision.minimum.x,collision.minimum.y,collision.minimum.z};
    const float high[]={collision.maximum.x,collision.maximum.y,collision.maximum.z};
    for(size_t axis=0;axis<3;++axis) {
        const float extent=std::max(high[axis]-result.center[axis],result.center[axis]-low[axis]);
        if(!(extent>0)||!std::isfinite(extent))return {};
        result.scale[axis]=std::exp2(std::ceil(std::log2(extent)));
    }
    // # Canopies are frequently asymmetrical. Locate the trunk at the lowest collision ring or primitive, independently of the crown's centre.
    float base=std::numeric_limits<float>::infinity();
    for(const auto& box:collision.boxes)base=std::min(base,box.minimum.z);
    for(const auto& sphere:collision.spheres)base=std::min(base,sphere.center.z-sphere.radius);
    for(const auto& vertex:collision.vertices)base=std::min(base,vertex.z);
    int count=0;
    const float band=std::clamp(result.height*.0125f,.03f,.35f);
    const auto include=[&](float x,float y,float z) {
        if(z<=base+band) {result.root.x+=x;result.root.y+=y;++count;}
    };
    for(const auto& box:collision.boxes)
        include((box.minimum.x+box.maximum.x)*.5f,(box.minimum.y+box.maximum.y)*.5f,box.minimum.z);
    for(const auto& sphere:collision.spheres)include(sphere.center.x,sphere.center.y,sphere.center.z-sphere.radius);
    for(const auto& vertex:collision.vertices)include(vertex.x,vertex.y,vertex.z);
    if(count) {result.root.x/=float(count);result.root.y/=float(count);}
    return result;
}

inline std::array<float,16> fit(const Model& model,const std::array<float,16>& matrix,
    const CVector& sourceRoot,float sourceHeight) {
    const float scale=sourceHeight>0?model.height/sourceHeight:1.f;
    const std::array<float,3> offset{model.root.x-scale*sourceRoot.x,model.root.y-scale*sourceRoot.y,
        model.root.z-scale*sourceRoot.z};
    return NormalizedPlacement(matrix,{scale,scale,scale},offset);
}

inline size_t variant(const CNativeCollisionInstance& tree) {
    uint32_t hash=tree.poolIndex ^ (tree.poolHeader*0x9e3779b9u) ^ (tree.originalModelId*0x85ebca6bu);
    hash^=hash>>16;hash*=0x7feb352du;hash^=hash>>15;hash*=0x846ca68bu;hash^=hash>>16;
    return hash%5;
}

class Models {
    struct Candidate {size_t index;std::array<float,16> expected;};
    std::map<int32_t,Model> definitions;
    std::unordered_map<uint64_t,std::vector<Candidate>> cells;
    const CDtzArchive* source=nullptr;
    const CNativeCollisionInstance* instances=nullptr;
    uint64_t revision=0;
    size_t count=0;
    // # The compiled pivot and COL sphere centre may differ slightly even when all nine basis coefficients agree (0.12 m on veg_palmkb1 in VCS PSP).
    static constexpr float pivotTolerance=.16f;
    static int cell(float value) {return int(std::floor(value*.25f));}
    static uint64_t key(int x,int y) {return (uint64_t(uint32_t(x))<<32)|uint32_t(y);}

public:
    const Model* find(int32_t id) const {
        const auto item=definitions.find(id);
        return item==definitions.end()?nullptr:&item->second;
    }

    bool contains(int32_t id) const {return find(id)!=nullptr;}

    void update(const CDtzArchive& archive,bool enabled) {
        if(!enabled||archive.gameVariant()!=eDtzGameVariant::Vcs) {
            if(source)*this={};
            return;
        }
        const auto& world=archive.nativeWorld();
        if(source==&archive&&revision==archive.contentRevision()&&instances==world.instances.data()&&
            count==world.instances.size())return;
        *this={};
        source=&archive;revision=archive.contentRevision();instances=world.instances.data();count=world.instances.size();
        std::vector<std::string> names(christmasModels.begin(),christmasModels.end());
        names.insert(names.end(),{"veg_palwee03","veg_palmkb1","veg_palmkb2","veg_palmkb3","veg_palmkb4","veg_palmkb5",
            "veg_palmkb7","veg_palmkb8","veg_palmkb9","veg_palmkb10","veg_palmkbb11","veg_palmkb13","veg_palmkb14"});
        const auto ids=archive.findModelIdsByNames(names);
        for(size_t index=0;index<ids.size();++index) {
            const auto id=ids[index];
            const auto shape=world.collisionModels.find(uint32_t(id));
            if(id<0||shape==world.collisionModels.end())continue;
            auto model=measure(shape->second);
            if(index<christmasModels.size())model.christmasVariant=int(index);
            if(model.height>0&&std::isfinite(model.height))definitions.emplace(id,model);
        }
        for(size_t index=0;index<count;++index) {
            const auto& item=world.instances[index];
            const auto* model=find(int32_t(item.originalModelId));
            if(!model)continue;
            const auto matrix=NormalizedPlacement(item.originalMatrix,model->scale,model->center);
            const float x=matrix[12],y=matrix[13];
            if(!std::isfinite(x)||!std::isfinite(y))continue;
            for(int cy=cell(y-pivotTolerance);cy<=cell(y+pivotTolerance);++cy)
                for(int cx=cell(x-pivotTolerance);cx<=cell(x+pivotTolerance);++cx)
                    cells[key(cx,cy)].push_back({index,matrix});
        }
    }

    const CNativeCollisionInstance* instance(const CDtzArchive& archive,
        const CWorldPlacement& placement,int32_t meshModelId) const {
        if(source!=&archive||(meshModelId>=0&&!contains(meshModelId)))return nullptr;
        const auto& world=archive.nativeWorld();
        if(placement.nativeInstanceIndex<world.instances.size()) {
            const auto& item=world.instances[placement.nativeInstanceIndex];
            return contains(int32_t(item.modelId))&&(meshModelId<0||item.modelId==uint32_t(meshModelId))?&item:nullptr;
        }
        const float* matrix=placement.matrix;
        if(!std::isfinite(matrix[12])||!std::isfinite(matrix[13]))return nullptr;
        const auto nearby=cells.find(key(cell(matrix[12]),cell(matrix[13])));
        if(nearby==cells.end())return nullptr;
        const CNativeCollisionInstance* match=nullptr;
        for(const auto& candidate:nearby->second) {
            if(candidate.index>=world.instances.size())continue;
            const auto& item=world.instances[candidate.index];
            if(item.modelId!=item.originalModelId||(meshModelId>=0&&uint32_t(meshModelId)!=item.modelId))continue;
            const auto& expected=candidate.expected;
            if(std::fabs(expected[12]-matrix[12])>pivotTolerance||std::fabs(expected[13]-matrix[13])>pivotTolerance||
                std::fabs(expected[14]-matrix[14])>pivotTolerance)continue;
            bool aligned=true;
            for(size_t axis=0;axis<3&&aligned;++axis) {
                const size_t column=axis*4;
                const float tolerance=.0001f*std::hypot(expected[column],expected[column+1],expected[column+2]);
                for(size_t row=0;row<3;++row) {
                    if(std::fabs(expected[column+row]-matrix[column+row])>tolerance) {aligned=false;break;}
                }
            }
            if(!aligned)continue;
            // # Retail BEAC has two pool records for one palm at exactly the same transform. Its material passes must select the same owner.
            if(match) {
                if(match->originalModelId==item.originalModelId&&match->originalMatrix==item.originalMatrix&&
                    match->matrix==item.matrix)continue;
                return nullptr;
            }
            match=&item;
        }
        return match;
    }
};

}
