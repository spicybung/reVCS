// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static bool ensureVcsPlayTestVehicleModel(uint32_t modelId) {
    if(VcsBonusCar(modelId) && (!gExtendedAndSaFeatures ||
        gDtzArchive.gameVariant()!=eDtzGameVariant::Vcs))return false;
    for(const auto& definition:gRuntime.modelDefinitions)
        if(definition.modelId==modelId)return true;
    static uint64_t revision=UINT64_MAX;
    static std::set<uint32_t> failed;
    if(revision!=gGraphicsRevision) {failed.clear();revision=gGraphicsRevision;}
    if(failed.count(modelId))return false;
    try {
        CGameModel asset;std::string error;
        if(!LoadGameVehicle(gDtzArchive,modelId,asset,error,gExtendedAndSaFeatures)) {
            failed.insert(modelId);gStatus=error;return false;
        }
        size_t textureBytes=0;
        for(const auto& vehicle:gVehicleAssets)for(const auto& image:vehicle.images)textureBytes+=rgbaImageDecodedBytes(image);
        for(const auto& image:asset.images)textureBytes+=rgbaImageDecodedBytes(image);
        if(gVehicleAssets.size()>=128||textureBytes>256u*1024u*1024u) {
            failed.insert(modelId);gStatus="Too many vehicles are loaded to add this one.";return false;
        }
        float width=.2f,length=.5f,low=1e9f,high=-1e9f;
        for(const auto& point:asset.model.previewPoints()) {
            width=std::max(width,std::fabs(point.x));length=std::max(length,std::fabs(point.y));
            low=std::min(low,point.z);high=std::max(high,point.z);
        }
        auto& definition=asset.vehicleDefinition;
        gPlayerAnimation.configureVehicleAnimations(definition,&gPlayerModel);
        gPlayerAnimation.alignMotorcycleDriver(definition,asset.model,gPlayerModel);
        const std::array<float,3> extent{std::clamp(width,.2f,12.0f),std::clamp(length,.5f,18.0f),
            std::clamp(definition.bodyRoofHeight(high-low),.5f,10.0f)};
        const float radius=DecodedWheelRadius(asset.model.previewPoints(),asset.model.previewTriangles());
        const size_t capacity=gVehicleAssets.size()+1;
        const size_t growth=std::max(capacity,std::max(size_t(16),gVehicleAssets.capacity()*2));
        if(capacity>gVehicleAssets.capacity())gVehicleAssets.reserve(growth);
        if(capacity>gRuntime.modelDefinitions.capacity())gRuntime.modelDefinitions.reserve(growth);
        if(capacity>gRuntime.modelExtents.capacity())gRuntime.modelExtents.reserve(growth);
        if(capacity>gRuntime.modelWheelRadii.capacity())gRuntime.modelWheelRadii.reserve(growth);
        if(VcsBonusCar(modelId))gRuntime.roadModels.reserve(capacity);
        gRuntime.modelServiceRoles.push_back(ServiceVehicleRole(asset.name));
        gRuntime.modelNames.push_back(ServiceModelStem(asset.name));
        gVehicleAssets.push_back(std::move(asset));
        gRuntime.modelDefinitions.push_back(gVehicleAssets.back().vehicleDefinition);
        gRuntime.modelExtents.push_back(extent);gRuntime.modelWheelRadii.push_back(radius);
        if(VcsBonusCar(modelId))gRuntime.roadModels.push_back(capacity-1);
        return true;
    } catch(const std::exception&) {
        failed.insert(modelId);gStatus="There is not enough memory to load this vehicle.";return false;
    }
}

static bool constructVcsMissionVehicle(int32_t handle, std::string& error) {
    const CVector player{gPlayerWorldX, gPlayerWorldY, gPlayerWorldZ};
    revcs::MissionVehicles pool{
        gRuntime, gMissionEnvironment, gNativeVehicles, gDtzArchive, player,
        gMissionVm.vcs, revcs::VehicleSpawn::Create,
        [](uint32_t model, std::string& message) {
            if (ensureVcsPlayTestVehicleModel(model)) return true;
            message = "Could not load the mission vehicle. " + gStatus;
            return false;
        },
        [](size_t previous) {
            refreshVcsClearedActorPresentation(previous, gNativePedestrians.size());
        }
    };
    return pool.construct(handle, error);
}

static bool ensureVcsCompiledScriptModel(uint32_t model,std::string& error) {
    synchronizeVcsCompiledScriptModels();
    if(gCompiledScriptModels.count(model))return true;
    CDynamicGeometry geometry;
    if(gArchiveBrowser.hasLvzContext()&&gArchiveBrowser.decodeDynamicModel(model,geometry,error)) {
        gCompiledScriptModels.insert(model);return true;
    }
    for(size_t index=0;index<gAreaArchives.size();++index) {
        const auto* browser=loadedDtzAreaBrowser(index);
        if(browser&&browser->decodeDynamicModel(model,geometry,error)) {
            gCompiledScriptModels.insert(model);return true;
        }
    }
    return false;
}

static bool applyVcsWorldMeshEffect(const CWorldMesh& mesh,const float* placement);
