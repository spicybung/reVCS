// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

struct CWindowsGeometryAoState {
    struct Target {
        CWorldMesh mesh;
        std::array<float,16> transform{};
        CGeometryAoPlacementKey key;
        uint32_t id=UINT32_MAX;
        float distance=0;
    };
    std::unique_ptr<CRenderGeometryWorker> scene;
    std::unique_ptr<CGeometryAoWorker> worker;
    std::vector<CGeometryAoPlacementKey> keys;
    std::vector<CGeometryAoTextureKey> textures;
    std::vector<uint32_t> unresolvedIds;
    std::vector<Target> targets;
    std::map<uint32_t,std::shared_ptr<const CGeometryAoWorker::Result>> patches;
    std::map<uint32_t,CGeometryAoPlacementKey> targetKeys;
    std::set<uint32_t> scheduled,included;
    std::shared_ptr<const CRenderGeometryWorker::Result> ready;
    CGeometryAoBudget budgeting;
    uint64_t generation=0,archiveRevision=UINT64_MAX,graphicsRevision=UINT64_MAX;
    uint64_t textureRevision=UINT64_MAX;
    std::array<float,3> tile{};
    float radius=0;
    bool enabled=false;
};

static CWindowsGeometryAoState gWindowsGeometryAo;

static void prepareVcsWindowsGeometryAo(
    const std::vector<const CArchiveBrowser*>& browsers,
    const std::vector<uint8_t>& visibility,const std::vector<uint8_t>& detail,
    const CVector& eye,const CC2dWorldLightState& lights) {
    auto& state=gWindowsGeometryAo;
    const bool active=gActive&&gPlayerCameraEnabled&&gAeroEnabled&&gAeroQuality>=3&&
        !VcsDx::active()&&gOpenGlRenderMode==eOpenGlRenderMode::Stories&&
        pglClientActiveTexture&&pglUniform1i&&pglGetUniformLocation&&
        !gMeshEffects.enabled(eMeshCategory::World);
    if(!active) {
        if(state.enabled) {
            ++state.generation;
            state.scene->cancel();state.worker->activate(state.generation);
            state.keys.clear();state.textures.clear();state.unresolvedIds.clear();state.targets.clear();state.patches.clear();
            state.targetKeys.clear();state.scheduled.clear();state.included.clear();state.ready.reset();
            state.enabled=false;
        }
        return;
    }
    struct Candidate {
        const CWorldMesh* mesh=nullptr;
        const CWorldPlacement* placement=nullptr;
        std::array<float,16> transform{};
        revcs_render_bvh::Bounds bounds;
        size_t area=0;
        uint32_t id=UINT32_MAX;
        float distance=0;
    };
    const std::array<float,3> tile{std::floor(eye.x/32.0f)*32.0f+16.0f,
        std::floor(eye.y/32.0f)*32.0f+16.0f,std::floor(eye.z/32.0f)*32.0f+16.0f};
    std::vector<Candidate> nearby,candidates;
    std::vector<revcs_render_bvh::Bounds> unresolved;
    std::vector<CGeometryAoPlacementKey> unresolvedKeys;
    std::vector<uint32_t> unresolvedIds;
    for(size_t area=0;area<browsers.size();++area) {
        const auto* browser=browsers[area];
        if(!browser||area+1>=residentWorldDetailPlan.sourceOffsets.size())continue;
        auto& lookup=residentWorldMeshLookup[browser];
        if(lookup.empty())for(const auto& mesh:browser->worldMeshes())
            lookup.emplace((uint64_t(mesh.sectorIndex)<<32)|mesh.resourceIndex,&mesh);
        const size_t offset=residentWorldDetailPlan.sourceOffsets[area];
        for(size_t index=0;index<browser->placements().size();++index) {
            const size_t global=offset+index;
            if(global>=UINT32_MAX||global>=visibility.size()||!visibility[global]||
                global>=detail.size()||!detail[global])continue;
            const auto& placement=browser->placements()[index];
            if(placement.passName=="LIGHTS")continue;
            const bool unsupportedPass=placement.passName=="TRANSPARENT"||placement.passName=="NOZWRITE";
            const auto found=lookup.find((uint64_t(placement.sectorIndex)<<32)|placement.resourceIndex);
            if(found==lookup.end()||!found->second)continue;
            const auto* source=browser->placementModelSwap(index);
            if(!source)source=found->second;
            if(source->vertices.empty()||source->triangles.empty()||!source->bounds.valid)continue;
            const bool unsupportedGeometry=unsupportedPass||source->nativeAlphaBlend||source->nativeVegetation;
            const auto light=lights.object(source->nativeModelInfoId,
                placement.nativePoolHeader,placement.nativePoolIndex);
            if(!light.visible)continue;
            Candidate candidate;
            candidate.area=area;candidate.id=uint32_t(global);candidate.placement=&placement;
            std::copy_n(placement.matrix,16,candidate.transform.begin());
            if(placement.nativeInstanceIndex==UINT32_MAX)
                revcsGarageMatrix(source->nativeModelInfoId,placement.matrix,candidate.transform);
            std::array<float,16> inverse{};
            if(!revcs_render_bvh::inverseAffine(candidate.transform,inverse))continue;
            revcs_render_bvh::Bounds bounds;
            for(unsigned axis=0;axis<3;++axis) {
                bounds.minimum[axis]=float(source->bounds.minimum[axis]);
                bounds.maximum[axis]=float(source->bounds.maximum[axis]);
            }
            candidate.bounds=revcs_render_bvh::transformedBounds(bounds,candidate.transform);
            if(!revcs_render_bvh::finite(candidate.bounds.minimum)||
                !revcs_render_bvh::finite(candidate.bounds.maximum))continue;
            float distanceSquared=0;
            for(unsigned axis=0;axis<3;++axis) {
                const float coordinate=std::clamp(tile[axis],candidate.bounds.minimum[axis],candidate.bounds.maximum[axis]);
                const float delta=tile[axis]-coordinate;distanceSquared+=delta*delta;
            }
            candidate.distance=std::sqrt(distanceSquared);
            if(!std::isfinite(candidate.distance)||candidate.distance>36.0f)continue;
            if(unsupportedGeometry) {
                unresolved.push_back(candidate.bounds);
                unresolvedKeys.push_back(GeometryAoPlacementKey(*source,candidate.transform.data(),candidate.id));
                unresolvedIds.push_back(candidate.id);
                continue;
            }
            // The world renderer uses the authored mesh directly. GPU
            // tessellation is not available to the CPU AO worker, so the AO
            // scene uses that same base mesh as its bounded approximation.
            candidate.mesh=source;
            nearby.push_back(std::move(candidate));
        }
    }
    float radius=36.0f;
    for(const float candidateRadius:{36.0f,28.0f,20.0f,12.0f}) {
        candidates.clear();std::set<const CWorldMesh*> unique;
        size_t triangles=0;
        for(const auto& candidate:nearby)if(candidate.distance<=candidateRadius) {
            candidates.push_back(candidate);
            if(unique.insert(candidate.mesh).second)triangles+=candidate.mesh->triangles.size();
        }
        radius=candidateRadius;
        if(candidates.size()<=512&&triangles<=250000)break;
    }
    std::vector<CGeometryAoPlacementKey> keys;
    keys.reserve(candidates.size());
    for(const auto& candidate:candidates)
        keys.push_back(GeometryAoPlacementKey(*candidate.mesh,candidate.transform.data(),candidate.id));
    keys.insert(keys.end(),unresolvedKeys.begin(),unresolvedKeys.end());
    std::vector<CGeometryAoTextureKey> textureKeys;
    for(const auto* browser:browsers)if(browser)
        for(const auto& texture:browser->directTextures())
            textureKeys.push_back(GeometryAoTextureKey(texture));
    // # Unsupported geometry is tracked by identity and bounds so changes to the visible scene invalidate earlier snapshots.
    const auto archiveRevision=gDtzArchive.contentRevision();
    if(!state.enabled||state.archiveRevision!=archiveRevision||state.graphicsRevision!=gGraphicsRevision||
        state.textureRevision!=gDtzWorldTextureGeneration||state.tile!=tile||state.radius!=radius||
        state.keys!=keys||state.textures!=textureKeys||state.unresolvedIds!=unresolvedIds) {
        if(!state.scene)state.scene=std::make_unique<CRenderGeometryWorker>();
        if(!state.worker)state.worker=std::make_unique<CGeometryAoWorker>();
        state.enabled=true;state.archiveRevision=archiveRevision;state.graphicsRevision=gGraphicsRevision;
        state.textureRevision=gDtzWorldTextureGeneration;state.tile=tile;state.radius=radius;
        state.keys=std::move(keys);state.textures=std::move(textureKeys);state.unresolvedIds=std::move(unresolvedIds);
        ++state.generation;state.scene->cancel();state.worker->activate(state.generation);
        state.targets.clear();state.patches.clear();state.targetKeys.clear();state.scheduled.clear();
        state.included.clear();state.ready.reset();
        std::set<const CWorldMesh*> unique;size_t triangleBudget=0;
        for(const auto& candidate:candidates)
            if(unique.insert(candidate.mesh).second)triangleBudget+=candidate.mesh->triangles.size();
        if(candidates.size()<=512&&triangleBudget<=250000) {
            CRenderGeometrySnapshotBuilder builder(state.generation);
            std::map<const CWorldMesh*,std::vector<uint32_t>> materialIds;
            std::vector<std::pair<CWindowsGeometryAoState::Target,revcs_render_bvh::Bounds>> pendingTargets;
            for(const auto& candidate:candidates) {
                auto foundIds=materialIds.find(candidate.mesh);
                if(foundIds==materialIds.end()) {
                    std::set<uint32_t> ids;
                    for(const auto& triangle:candidate.mesh->triangles)ids.insert(triangle.textureId);
                    foundIds=materialIds.emplace(candidate.mesh,std::vector<uint32_t>(ids.begin(),ids.end())).first;
                }
                const auto* browser=browsers[candidate.area];
                auto& lookup=residentWorldMaterialLookup[browser];
                if(lookup.empty())for(const auto& texture:browser->directTextures())
                    if(texture.materialId>=0&&texture.width>0&&texture.height>0&&!texture.rgba.empty())
                        lookup[uint32_t(texture.materialId)].push_back(&texture);
                std::vector<CRenderGeometrySnapshot::Material> materials;
                for(const auto id:foundIds->second) {
                    CRenderGeometrySnapshot::Material material;material.id=id;
                    const auto found=lookup.find(id);
                    const auto* source=found==lookup.end()?nullptr:
                        ResolveWorldTexture(found->second,*candidate.mesh,*candidate.placement);
                    if(source) {
                        material.textured=true;material.rgba=source->rgba;
                        material.width=source->width;material.height=source->height;
                        material.known=source->width>0&&source->height>0&&
                            source->rgba.size()==size_t(source->width)*size_t(source->height)*4u;
                        if(WorldUvAnimation(source).animated())material.known=false;
                    }
                    materials.push_back(std::move(material));
                }
                const bool known=std::all_of(materials.begin(),materials.end(),
                    [](const auto& material){return material.known;});
                if(!known) {unresolved.push_back(candidate.bounds);continue;}
                const bool native=candidate.placement->nativeInstanceIndex!=UINT32_MAX;
                builder.add(*candidate.mesh,candidate.transform.data(),candidate.id,std::move(materials),
                    true,native,true,true);
                if(candidate.mesh->vertices.size()<=4096&&candidate.mesh->triangles.size()<=8192) {
                    CWindowsGeometryAoState::Target target;
                    target.mesh=*candidate.mesh;target.transform=candidate.transform;target.id=candidate.id;
                    target.distance=candidate.distance;
                    target.key=GeometryAoPlacementKey(*candidate.mesh,candidate.transform.data(),candidate.id);
                    pendingTargets.emplace_back(std::move(target),candidate.bounds);
                }
            }
            for(auto& pending:pendingTargets) {
                bool safe=true;
                for(const auto& unknown:unresolved) {
                    float distanceSquared=0;
                    for(unsigned axis=0;axis<3;++axis) {
                        const float delta=std::max({0.0f,unknown.minimum[axis]-pending.second.maximum[axis],
                            pending.second.minimum[axis]-unknown.maximum[axis]});
                        distanceSquared+=delta*delta;
                    }
                    if(distanceSquared<=25.0f){safe=false;break;}
                }
                if(safe)state.targets.push_back(std::move(pending.first));
            }
            std::sort(state.targets.begin(),state.targets.end(),
                [](const auto& first,const auto& second){return first.distance<second.distance;});
            state.scene->submit(builder.finish());
        }
    }
    const unsigned fps=ViewportFrameSeconds()>=1.0/31.0?30:60;
    const bool work=state.budgeting.update(std::chrono::steady_clock::now(),fps);
    state.scene->setPaused(!work);state.worker->setPaused(!work);
    if(!state.ready) {
        state.ready=state.scene->result(state.generation);
        if(state.ready)state.included.insert(state.ready->includedPlacements.begin(),state.ready->includedPlacements.end());
    }
    if(state.ready) {
        for(auto entry=state.scheduled.begin();entry!=state.scheduled.end();) {
            auto result=state.worker->take(state.generation,*entry);
            if(!result){++entry;continue;}
            state.patches[*entry]=std::move(result);entry=state.scheduled.erase(entry);
        }
        for(const auto& target:state.targets) {
            if(state.patches.size()+state.scheduled.size()>=64)break;
            if(!state.included.count(target.id)||state.patches.count(target.id)||state.scheduled.count(target.id))continue;
            CGeometryAoWorker::Job job;
            job.geometry=state.ready;job.mesh=target.mesh;job.transform=target.transform;
            job.generation=state.generation;job.placement=target.id;
            job.radius=5;job.bias=.02f;job.samples=16;
            job.limitReceivers=true;job.receiverCenter=state.tile;
            job.receiverRadius=std::max(0.0f,state.radius-job.radius);
            if(!state.worker->submit(std::move(job)))break;
            state.targetKeys[target.id]=target.key;state.scheduled.insert(target.id);
        }
    }
}
