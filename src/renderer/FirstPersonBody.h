// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Subdivision.h"
#include "src/peds/DismembermentMesh.h"
#include "src/peds/HeadCheats.h"

struct CFirstPersonBody {
    std::vector<float> headWeight;

    bool hides(const CModelTriangle& face) const {
        const auto head=[&](uint32_t i){return i<headWeight.size() && headWeight[i]>=.35f;};
        return head(face.a) || head(face.b) || head(face.c);
    }

    void prepare(const CModelFile& model,const VcsDismemberment::Surface* surface=nullptr,
        const CSubdivMesh* subdivision=nullptr) {
        const auto& points=model.previewPoints();
        const auto& bones=model.armatureBones();
        const auto& skin=model.previewSkinWeights();
        if(points.empty())return;
        headWeight.assign(points.size(),0);
        std::vector<bool> headRoots(bones.size()),headBones(bones.size());
        for(size_t i=0;i<bones.size();++i) {
            const auto name=HeadBoneName(bones[i].name);
            headRoots[i]=bones[i].boneId==5 || name=="head" || name=="jaw";
        }
        for(size_t i=0;i<bones.size();++i) {
            uint32_t parent=uint32_t(i);
            for(size_t level=0;level<bones.size() && parent<bones.size();++level) {
                const auto& bone=bones[parent];
                if(headRoots[parent]) {
                    headBones[i]=true;
                    break;
                }
                if(bone.parentIndex==parent)break;
                parent=bone.parentIndex;
            }
        }
        CSkinBoneBinding binding;
        std::string error;
        if(skin.size()==points.size() && ResolveSkinBoneBinding(model,binding,error)) {
            for(size_t i=0;i<skin.size();++i) {
                float sum=0,head=0;
                const auto& vertex=skin[i];
                for(size_t j=0;vertex.valid && j<std::min(vertex.influenceCount,CModelSkinWeights::MaxInfluences);++j) {
                    const auto& influence=vertex.influences[j];
                    const auto bone=binding.boneIndex(influence);
                    if(bone>=bones.size()||!std::isfinite(influence.weight)||influence.weight<=0)continue;
                    sum+=influence.weight;
                    if(headBones[bone])head+=influence.weight;
                }
                if(sum>0)headWeight[i]=head/sum;
            }
        }
        if(std::none_of(headWeight.begin(),headWeight.end(),[](float w){return w>=.35f;})) {
            // # Older unskinned player replacements still have a standing bind pose.
            const auto limits=std::minmax_element(points.begin(),points.end(),[](const auto& a,const auto& b){return a.z<b.z;});
            const float neckline=limits.first->z+(limits.second->z-limits.first->z)*.84f;
            for(size_t i=0;i<points.size();++i)headWeight[i]=points[i].z>neckline?1.f:0.f;
        }
        if(surface) {
            std::vector<float> sampled(surface->vertices.size());
            for(size_t i=0;i<sampled.size();++i) {
                const auto& vertex=surface->vertices[i];
                for(size_t j=0;j<vertex.indices.size();++j)
                    if(vertex.indices[j]<headWeight.size())sampled[i]+=vertex.weights[j]*headWeight[vertex.indices[j]];
            }
            headWeight.swap(sampled);
        } else if(subdivision) {
            std::vector<float> refined(subdivision->stencils.size());
            for(size_t i=0;i<refined.size();++i)
                for(const auto& weight:subdivision->stencils[i])
                    if(weight.source<headWeight.size())refined[i]+=weight.weight*headWeight[weight.source];
            headWeight.swap(refined);
        }
    }
};
