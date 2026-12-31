// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

// # Nearby, opaque world triangles supplement the normal sun/moon maps. The worker owns its vertex copy; it never reads a live archive or GPU object.
#include "RayShadows.h"

struct CRayShadowWorld {
    std::vector<CGeometryAoPlacementKey> keys;
    std::array<float,3> tile{};
    uint64_t archive=0,graphics=0,textures=0,generation=0,pendingGeneration=0;
    HGLRC device=nullptr;
    bool enabled=false,uploaded=false;
    std::future<revcs_ray_shadows::Scene> pending;
};
static CRayShadowWorld gRayShadowWorld;

static void prepareVcsRayShadows(
    const std::vector<const CArchiveBrowser*>& browsers,
    const std::vector<uint8_t>& visibility,const std::vector<uint8_t>& detail,
    const CVector& eye,const CC2dWorldLightState& lights) {
    auto& state=gRayShadowWorld;
    if(!VcsDx::direct3D11()||
        !gActive||!gPlayerCameraEnabled||!gAeroEnabled||gAeroQuality!=4||
        gSafeGraphicsStartup||
        gOpeningMovies.active()||gOpenGlRenderMode!=eOpenGlRenderMode::Stories||
        gMeshEffects.enabled(eMeshCategory::World)||
        !std::isfinite(eye.x)||!std::isfinite(eye.y)||!std::isfinite(eye.z)) {
        if(state.enabled) {
            state.enabled=state.uploaded=false;
            state.keys.clear();
            ++state.generation;
            VcsDx::setAeroRayShadowScene(nullptr);
        }
        return;
    }
    struct Candidate {
        const CWorldMesh* mesh;
        const CWorldPlacement* placement;
        const CArchiveBrowser* browser;
        CGeometryAoPlacementKey key;
        float squaredDistance;
    };
    constexpr size_t triangleBudget=16000;
    constexpr size_t scanBudget=60000;
    constexpr float radius=42.0f;
    const std::array<float,3> tile{std::floor(eye.x/12.f)*12.f+6.f,
        std::floor(eye.y/12.f)*12.f+6.f,std::floor(eye.z/12.f)*12.f+6.f};
    std::vector<Candidate> selected;
    for(size_t area=0;area<browsers.size();++area) {
        const auto* browser=browsers[area];
        if(!browser||area+1>=residentWorldDetailPlan.sourceOffsets.size()||
            !WorldSectorOwnerVisible(*browser,gWorldLevel))continue;
        auto& lookup=residentWorldMeshLookup[browser];
        if(lookup.empty())for(const auto& mesh:browser->worldMeshes())
            lookup.emplace((uint64_t(mesh.sectorIndex)<<32)|mesh.resourceIndex,&mesh);
        const size_t offset=residentWorldDetailPlan.sourceOffsets[area];
        for(size_t index=0;index<browser->placements().size();++index) {
            const size_t id=offset+index;
            if(id>=UINT32_MAX||id>=visibility.size()||!visibility[id]||id>=detail.size()||!detail[id])continue;
            const auto& placement=browser->placements()[index];
            if(!WorldCastsShadow(placement)||placement.passName=="TRANSPARENT"||
                placement.passName=="LOD"||placement.passName=="SUPERLOD")continue;
            const auto found=lookup.find((uint64_t(placement.sectorIndex)<<32)|placement.resourceIndex);
            if(found==lookup.end()||!found->second)continue;
            const auto* mesh=browser->placementModelSwap(index);
            if(!mesh)mesh=found->second;
            if(!mesh->bounds.valid||mesh->vertices.empty()||mesh->triangles.empty()||
                mesh->nativeAlphaBlend||mesh->nativeAlphaTest||mesh->nativeVegetation||
                !lights.object(mesh->nativeModelInfoId,placement.nativePoolHeader,placement.nativePoolIndex).visible)
                continue;
            std::array<float,16> transform{};
            std::copy_n(placement.matrix,16,transform.begin());
            // # Moving garage meshes already use the regular shadow pass.
            if(placement.nativeInstanceIndex==UINT32_MAX&&
                revcsGarageMatrix(mesh->nativeModelInfoId,placement.matrix,transform))continue;
            revcs_render_bvh::Bounds local;
            for(unsigned axis=0;axis<3;++axis) {
                local.minimum[axis]=float(mesh->bounds.minimum[axis]);
                local.maximum[axis]=float(mesh->bounds.maximum[axis]);
            }
            const auto world=revcs_render_bvh::transformedBounds(local,transform);
            if(!revcs_render_bvh::finite(world.minimum)||!revcs_render_bvh::finite(world.maximum))
                continue;
            float squaredDistance=0.f;
            for(unsigned axis=0;axis<3;++axis) {
                const float distance=std::max({0.f,world.minimum[axis]-tile[axis],
                    tile[axis]-world.maximum[axis]});
                squaredDistance+=distance*distance;
            }
            if(squaredDistance>radius*radius)continue;
            selected.push_back({mesh,&placement,browser,
                GeometryAoPlacementKey(*mesh,transform.data(),uint32_t(id)),squaredDistance});
        }
    }
    std::sort(selected.begin(),selected.end(),[](const Candidate& a,const Candidate& b) {
        return a.squaredDistance==b.squaredDistance?a.key.id<b.key.id:a.squaredDistance<b.squaredDistance;
    });
    if(selected.size()>384)selected.resize(384);
    std::vector<CGeometryAoPlacementKey> keys;
    keys.reserve(selected.size());
    for(const auto& candidate:selected)keys.push_back(candidate.key);
    const auto device=wglGetCurrentContext();
    if(!state.enabled||state.archive!=gDtzArchive.contentRevision()||
        state.graphics!=gGraphicsRevision||state.textures!=gDtzWorldTextureGeneration||
        state.device!=device||state.tile!=tile||state.keys!=keys) {
        state.enabled=true;
        state.archive=gDtzArchive.contentRevision();state.graphics=gGraphicsRevision;
        state.textures=gDtzWorldTextureGeneration;state.device=device;state.tile=tile;
        state.keys=std::move(keys);++state.generation;
        state.uploaded=false;
    }
    if(state.pending.valid()&&state.pending.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
        try {
            const auto scene=state.pending.get();
            if(state.pendingGeneration==state.generation)
                state.uploaded=VcsDx::setAeroRayShadowScene(&scene);
        } catch(...) {
            // # The maps remain active if the optional scene cannot be built.
        }
    }
    if(state.uploaded) {
        VcsDx::activateAeroRayShadows(true);
        return;
    }
    if(state.pending.valid()||state.pendingGeneration==state.generation)return;
    state.pendingGeneration=state.generation;
    if(selected.empty())return;
    try {
        std::vector<revcs_ray_shadows::Triangle> triangles;
        triangles.reserve(triangleBudget);
        std::map<const CDirectTextureResource*,bool> opaqueTextures;
        size_t scanned=0;
        for(const auto& item:selected) {
            if(scanned>=scanBudget||triangles.size()>=triangleBudget)break;
            const auto& mesh=*item.mesh;
            const auto& matrix=item.key.transform;
            const auto position=[&](const CWorldMeshVertex& v) {
                return std::array<float,3>{
                    matrix[0]*v.x+matrix[4]*v.y+matrix[8]*v.z+matrix[12],
                    matrix[1]*v.x+matrix[5]*v.y+matrix[9]*v.z+matrix[13],
                    matrix[2]*v.x+matrix[6]*v.y+matrix[10]*v.z+matrix[14]};
            };
            auto& materials=residentWorldMaterialLookup[item.browser];
            if(materials.empty())for(const auto& texture:item.browser->directTextures())
                if(texture.materialId>=0)materials[uint32_t(texture.materialId)].push_back(&texture);
            std::map<uint32_t,bool> solidMaterials;
            for(const auto& t:mesh.triangles) {
                if(scanned++>=scanBudget||triangles.size()>=triangleBudget)break;
                if(t.a>=mesh.vertices.size()||t.b>=mesh.vertices.size()||t.c>=mesh.vertices.size())continue;
                const auto& a=mesh.vertices[t.a];const auto& b=mesh.vertices[t.b];const auto& c=mesh.vertices[t.c];
                if(std::min({WorldShadowVertexAlpha(a),WorldShadowVertexAlpha(b),
                    WorldShadowVertexAlpha(c)})<.99f)continue;
                const auto va=position(a),vb=position(b),vc=position(c);
                bool within=true;
                for(unsigned axis=0;axis<3;++axis)
                    if(std::min({va[axis],vb[axis],vc[axis]})>tile[axis]+radius||
                       std::max({va[axis],vb[axis],vc[axis]})<tile[axis]-radius)within=false;
                if(!within)continue;
                auto m=solidMaterials.find(t.textureId);
                if(m==solidMaterials.end()) {
                    bool solid=t.textureId==UINT32_MAX;
                    const auto found=materials.find(t.textureId);
                    const auto* texture=found==materials.end()?nullptr:
                        ResolveWorldTexture(found->second,mesh,*item.placement);
                    if(texture) {
                        auto known=opaqueTextures.find(texture);
                        if(known==opaqueTextures.end()) {
                            const auto& pixels=texture->rgba;
                            bool opaque=texture->width>0&&texture->height>0&&
                                pixels.size()==size_t(texture->width)*size_t(texture->height)*4u;
                            if(opaque)for(size_t j=3;j<pixels.size();j+=4u)
                                if(pixels[j]!=255u){opaque=false;break;}
                            known=opaqueTextures.emplace(texture,opaque).first;
                        }
                        solid=known->second;
                    }
                    m=solidMaterials.emplace(t.textureId,solid).first;
                }
                if(m->second)revcs_ray_shadows::appendTriangle(triangles,va.data(),vb.data(),vc.data());
            }
        }
        if(!triangles.empty())state.pending=std::async(std::launch::async,
            [triangles=std::move(triangles)]() mutable {
                return revcs_ray_shadows::build(std::move(triangles));
            });
    } catch(...) {
        // # An allocation or worker failure leaves the existing shadows alone.
    }
}
