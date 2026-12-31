// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/Archive.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <limits>
#include <string_view>
#include <unordered_map>
#include <vector>

inline std::array<double,3> ViewerEye(const double* matrix) {
    // Invert the affine eye transform, including the orbit viewer's scale.
    const double a=matrix[0],b=matrix[4],c=matrix[8];
    const double d=matrix[1],e=matrix[5],f=matrix[9];
    const double g=matrix[2],h=matrix[6],i=matrix[10];
    const double det=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if(!std::isfinite(det)||std::abs(det)<1.0e-25) {
        const auto unknown=std::numeric_limits<double>::quiet_NaN();
        return {unknown,unknown,unknown};
    }
    const double x=-matrix[12],y=-matrix[13],z=-matrix[14];
    return {((e*i-f*h)*x+(c*h-b*i)*y+(b*f-c*e)*z)/det,
            ((f*g-d*i)*x+(a*i-c*g)*y+(c*d-a*f)*z)/det,
            ((d*h-e*g)*x+(b*g-a*h)*y+(a*e-b*d)*z)/det};
}

inline bool ViewerNativePlacementVisible(const CWorldPlacement& placement,uint8_t area=0) {
    // The editor applies its own detail policy. Keep native hide/area state,
    // but don't run the gameplay min/max distances on a viewer fallback.
    return placement.nativeInstanceIndex==UINT32_MAX || (placement.nativeVisible &&
        (!placement.nativeAreaRestricted||placement.nativeArea==area||placement.nativeArea==13));
}

struct CViewerCoarseLayers {
    bool lod=false;
    bool slod=false;
};

class CViewerPlacementRange {
    using Box=CMeshBounds;
    using Buckets=std::unordered_map<uint64_t,std::vector<uint32_t>>;
    struct Entry { Box bounds; uint8_t rank=3; bool local=false; };
    static constexpr double Cell=128.0, Nearby=125.0;
    static constexpr int Limit=1<<24;
    static int coord(double x) {
        return int(std::clamp(std::floor(x/Cell),-double(Limit),double(Limit)));
    }
    static uint64_t key(int x,int y) {
        return (uint64_t(uint32_t(x))<<32)|uint32_t(y);
    }
    static bool finite(const std::array<double,3>& p) {
        return std::all_of(p.begin(),p.end(),[](double v){return std::isfinite(v);});
    }
    static bool starts(std::string_view name,std::string_view prefix) {
        return name.compare(0,prefix.size(),prefix)==0;
    }
    static Entry classify(const CWorldPlacement& p,const CWorldMesh* m,std::string name) {
        Entry result;
        for(char& c:name)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        const auto stem=std::string_view(name).substr(name.find_last_of("/\\")+1);
        const bool structuralPass=p.passName=="ROADS"||p.passName=="UNDERWATER";
        if(!structuralPass) {
            if(p.passName=="SUPERLOD"||starts(stem,"slod")||starts(stem,"superlod"))result.rank=1;
            else if(p.passName=="LOD"||p.nativeMinDrawDistance>0.f||starts(stem,"lod_"))result.rank=2;
            result.local=p.nativePoolHeader==0x2c || (m&&m->nativeVegetation);
            for(std::string_view prefix:{"veg_","vegitation","vegetation","tree_","tree1","tree2","tree3",
                "tree4","tree5","tree6","tree7","tree8","tree9","new_bush","bush_","pinetree","pine_tree",
                "palm_tree","palmtr","pottedplant","pot_plant","plantpot","lampost","lamppost","streetlamp",
                "streetlight","phonebooth","stonebench","parkbench","bench_","trashcan","trashbin","firehydrant",
                "parkingmeter","trafficlight","mtraffic","telgrphpole","mpostbox","postbox","roadsign","bollard",
                "newsstand","mailbox"}) result.local=result.local||starts(stem,prefix);
        }
        if(m&&m->bounds.valid&&!m->vertices.empty()&&!m->triangles.empty()) {
            result.bounds.valid=true;
            for(unsigned row=0;row<3;++row) {
                double lo=p.matrix[12+row],hi=lo;
                for(unsigned column=0;column<3;++column) {
                    const double k=p.matrix[column*4+row];
                    const double a=k*m->bounds.minimum[column], b=k*m->bounds.maximum[column];
                    lo+=std::min(a,b);hi+=std::max(a,b);
                }
                result.bounds.minimum[row]=lo;
                result.bounds.maximum[row]=hi;
            }
            result.bounds.valid=finite(result.bounds.minimum)&&finite(result.bounds.maximum);
        }
        return result;
    }
    static bool addCells(Buckets& bins,const Box& box,uint32_t id) {
        if(!box.valid)return false;
        const int x0=coord(box.minimum[0]),x1=coord(box.maximum[0]);
        const int y0=coord(box.minimum[1]),y1=coord(box.maximum[1]);
        if(x1<x0||y1<y0||x1-x0>15||y1-y0>15)return false;
        for(int x=x0;x<=x1;++x)for(int y=y0;y<=y1;++y)bins[key(x,y)].push_back(id);
        return true;
    }
    bool covered(const Box& box,const Buckets& bins) const {
        if(!box.valid||box.maximum[0]-box.minimum[0]<1.0||box.maximum[1]-box.minimum[1]<1.0)
            return false;
        // All nine interior samples must have real higher-detail geometry
        // at a similar elevation. Missing chunks or edge-only overlap keep
        // a fallback; roads, greenery and props cannot erase a building.
        for(double fx:{.15,.5,.85})for(double fy:{.15,.5,.85}) {
            const double x=box.minimum[0]+fx*(box.maximum[0]-box.minimum[0]);
            const double y=box.minimum[1]+fy*(box.maximum[1]-box.minimum[1]);
            const auto cell=bins.find(key(coord(x),coord(y)));
            if(cell==bins.end())return false;
            if(std::none_of(cell->second.begin(),cell->second.end(),[&](uint32_t id) {
                const auto& fine=objects[id].bounds;
                return fine.minimum[0]<=x&&fine.maximum[0]>=x&&fine.minimum[1]<=y&&fine.maximum[1]>=y&&
                    fine.minimum[2]<=box.minimum[2]+6.0&&fine.maximum[2]>=box.maximum[2]-6.0;
            }))return false;
        }
        return true;
    }
    static bool inRange(const Box& box,const std::array<double,3>& eye) {
        double sq=0.0;
        for(unsigned axis=0;axis<3;++axis) {
            const double d=std::max({box.minimum[axis]-eye[axis],0.0,eye[axis]-box.maximum[axis]});
            sq+=d*d;
        }
        return sq<=Nearby*Nearby;
    }
public:
    template<class Name>
    void build(const std::vector<CWorldPlacement>& placements,
               const std::vector<CWorldMesh>& meshes,Name name,
               const std::vector<bool>* staticSectors=nullptr) {
        objects.clear();overflow.clear();localCells.clear();allLocal.clear();
        for(auto& layer:baseLayers)layer.clear();
        auto& base=baseLayers[0];
        objects.reserve(placements.size());
        std::unordered_map<uint64_t,const CWorldMesh*> geometry;
        geometry.reserve(meshes.size());
        for(const auto& m:meshes)geometry[(uint64_t(m.sectorIndex)<<32)|m.resourceIndex]=&m;
        std::unordered_map<uint32_t,std::string> names;
        Buckets cover;
        std::vector<uint32_t> lod,slod;
        for(size_t i=0;i<placements.size();++i) {
            const auto& p=placements[i];
            const auto m=geometry.find((uint64_t(p.sectorIndex)<<32)|p.resourceIndex);
            auto known=names.find(p.resourceIndex);
            if(known==names.end())known=names.emplace(p.resourceIndex,name(p.resourceIndex)).first;
            auto e=classify(p,m!=geometry.end()?m->second:nullptr,known->second);
            const auto id=uint32_t(i);
            if(e.local) {
                if(!e.bounds.valid) {
                    const auto center=std::array<double,3>{p.x,p.y,p.z};
                    if(finite(center)) { e.bounds={};e.bounds.valid=true;
                        e.bounds.minimum=center;e.bounds.maximum=center; }
                }
                allLocal.push_back(id);
                if(!addCells(localCells,e.bounds,id))overflow.push_back(id);
            } else if(e.rank==1)slod.push_back(id);
            else if(e.rank==2)lod.push_back(id);
            else {
                base.push_back(id);
                if((p.passName=="NORMAL"||p.passName.empty())&&!p.nativeModelTime.timed&&
                    (!staticSectors||CArchiveBrowser::placementVisible(p,*staticSectors)))
                    addCells(cover,e.bounds,id);
            }
            objects.push_back(e);
        }
        // Classify all same-rank entries against the same higher rank before
        // adding fallback coverage, so overlapping LODs do not hide each other.
        std::vector<uint32_t> keep;
        for(uint32_t id:lod)if(!covered(objects[id].bounds,cover))keep.push_back(id);
        for(uint32_t id:keep) {
            base.push_back(id);
            if(!placements[id].nativeModelTime.timed&&(!staticSectors||
                CArchiveBrowser::placementVisible(placements[id],*staticSectors)))
                addCells(cover,objects[id].bounds,id);
        }
        for(uint32_t id:slod)if(!covered(objects[id].bounds,cover))base.push_back(id);
        std::sort(base.begin(),base.end());
        // Both lists were filled in placement order. Union only the requested
        // distance layer(s), retaining unique fallback entries from base.
        std::set_union(base.begin(),base.end(),lod.begin(),lod.end(),std::back_inserter(baseLayers[1]));
        std::set_union(base.begin(),base.end(),slod.begin(),slod.end(),std::back_inserter(baseLayers[2]));
        const auto& withLod=baseLayers[1];
        std::set_union(withLod.begin(),withLod.end(),slod.begin(),slod.end(),std::back_inserter(baseLayers[3]));
    }

    void update(const CArchiveBrowser& browser,uint64_t renderRevision=0) {
        const auto& p=browser.placements(); const auto& m=browser.worldMeshes();
        if(owner==&browser&&archiveRevision==browser.viewerPlacementRevision()&&sourceRevision==renderRevision&&
            p.data()==placementData&&m.data()==meshData&&p.size()==objects.size()&&m.size()==meshCount)return;
        const auto sectors=browser.visibleSectors(false);
        build(p,m,[&](uint32_t resource){return browser.resourceDisplayName(resource);},&sectors);
        owner=&browser; archiveRevision=browser.viewerPlacementRevision();sourceRevision=renderRevision;
        placementData=p.data();meshData=m.data();meshCount=m.size();
    }

    CWorldPlacementRange select(const std::array<double,3>& eye,size_t selected=SIZE_MAX,
        CViewerCoarseLayers layers={}) {
        const auto& base=baseLayers[unsigned(layers.lod)+2u*unsigned(layers.slod)];
        nearbyIndices.clear();
        if(finite(eye)) {
            for(int x=coord(eye[0]-Nearby);x<=coord(eye[0]+Nearby);++x)
                for(int y=coord(eye[1]-Nearby);y<=coord(eye[1]+Nearby);++y) {
                    const auto cell=localCells.find(key(x,y));
                    if(cell==localCells.end())continue;
                    for(uint32_t id:cell->second)if(inRange(objects[id].bounds,eye))nearbyIndices.push_back(id);
                }
            for(uint32_t id:overflow)if(!objects[id].bounds.valid||inRange(objects[id].bounds,eye))nearbyIndices.push_back(id);
        } else nearbyIndices=allLocal;
        if(selected<objects.size())nearbyIndices.push_back(uint32_t(selected));
        std::sort(nearbyIndices.begin(),nearbyIndices.end());
        nearbyIndices.erase(std::unique(nearbyIndices.begin(),nearbyIndices.end()),nearbyIndices.end());
        visible.clear();
        visible.reserve(base.size()+nearbyIndices.size());
        std::set_union(base.begin(),base.end(),nearbyIndices.begin(),nearbyIndices.end(),std::back_inserter(visible));
        return {&visible,visible.size()};
    }
private:
    const CArchiveBrowser* owner=nullptr;
    const CWorldPlacement* placementData=nullptr;
    const CWorldMesh* meshData=nullptr;
    uint64_t archiveRevision=0,sourceRevision=0;
    size_t meshCount=0;
    std::vector<Entry> objects;
    Buckets localCells;
    std::array<std::vector<uint32_t>,4> baseLayers;
    std::vector<uint32_t> overflow,allLocal,nearbyIndices,visible;
};
