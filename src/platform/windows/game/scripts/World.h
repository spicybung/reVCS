// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static bool bindVcsWorldStreaming(HWND hwnd, CScriptWorld& environment) {
    environment.statistics=gRuntime.statistics;
    environment.loadSceneCollision=[](const std::array<float,3>& position,std::string& error) {
        return gDtzArchive.ensureNativeCollision({position[0],position[1],position[2]},error);
    };
    environment.loadScene = LoadGameScene;
    environment.worldStreamingComplete=[]() {
        if(!applyVcsBuildingSwaps())return false;
        bool hasGeometry=false;
        const auto check=[&](const CArchiveBrowser& browser) {
            if(browser.placements().empty())return true;
            hasGeometry=true;
            return browser.worldStreamingComplete(gMissionEnvironment.hour);
        };
        if(!check(gArchiveBrowser))return false;
        for(const auto& area:gAreaArchives)if(area.browser&&!check(*area.browser))return false;
        return hasGeometry;
    };
    environment.setClosestObjectVisibility=[](const std::array<float,3>& point,float radius,
        int32_t requestedModel,bool visible,std::string& error) {
        auto& world=gMissionEnvironment;
        std::vector<CArchiveBrowser*> browsers{&gArchiveBrowser};
        for(const auto& area:gAreaArchives)if(area.browser)browsers.push_back(area.browser.get());
        if(!SetClosestNativeObjectVisibility(world,gDtzArchive,browsers,
            point,radius,requestedModel,visible,error))return false;
        if(world.nativeObjectVisibilityChanged)gBuildingSwapsApplied=true;
        return true;
    };
    environment.applyGarageDoorTransform=[](const CScriptWorld::GarageDoor& door,
        const std::array<float,16>& matrix,std::string& error) {
        const auto& instances=gDtzArchive.nativeWorld().instances;
        const auto found=std::find_if(instances.begin(),instances.end(),[&](const auto& instance) {
            return (uint64_t(instance.poolHeader)<<32|instance.poolIndex)==door.worldKey;
        });
        if(found==instances.end()) {error="The garage door is no longer loaded.";return false;}
        const auto current=found->matrix;
        if(current==matrix&&matrix==door.originalMatrix) {
            error.clear();return true;
        }
        const bool ferris=gMissionEnvironment.ferrisWheel.wheelFound&&
            gMissionEnvironment.ferrisWheel.worldKey==door.worldKey;
        const auto apply=[&](CArchiveBrowser& browser) {
            if(browser.hasNativeScenery())return true;
            if(ferris)return ApplyVcsFerrisPlacements(browser,matrix,error);
            std::vector<CDynamicBinding> bindings;
            return FindDynamicPlacements(browser,door.model,door.originalMatrix,bindings,error,&current)&&
                ApplyDynamicTransform(browser,bindings,matrix);
        };
        if(!apply(gArchiveBrowser))return false;
        for(auto& area:gAreaArchives)if(area.browser&&!apply(*area.browser))return false;
        if(!gDtzArchive.setNativeInstanceTransform(door.worldKey,matrix)) {
            error="The garage door's collision shape could not be moved.";return false;
        }
        gBuildingSwapsApplied=true;return true;
    };
    environment.swapNearestBuilding=[](const std::array<float,3>& position,float radius,
        int32_t oldModel,int32_t newModel,std::string& error) {
        const auto resolveModel=[&](int32_t input,uint32_t& model) {
            if(input>=0) {model=uint32_t(input);return true;}
            std::string name=MissionModelName(input);
            name=name.substr(0,name.find_last_of('.'));
            return gDtzArchive.findModelIdByName(name,model);
        };
        uint32_t source=0,replacement=0;
        if(!resolveModel(oldModel,source)||!resolveModel(newModel,replacement)) {
            error="The script does not identify a model for this building replacement.";return false;
        }
        const auto& instances=gDtzArchive.nativeWorld().instances;
        if(instances.empty()) {error="Load the world objects before replacing this building.";return false;}
        const CNativeCollisionInstance* nearest=nullptr;
        const double radiusSquared=double(radius)*radius;
        double distance=4.0*radiusSquared;
        for(const auto& instance:instances) {
            if((instance.poolHeader!=0x24u&&instance.poolHeader!=0x28u)||instance.modelId!=source)continue;
            const double x=double(instance.matrix[12])-position[0];
            const double y=double(instance.matrix[13])-position[1];
            const double z=double(instance.matrix[14])-position[2];
            if(x*x+y*y>=radiusSquared)continue;
            const double candidate=x*x+y*y+z*z;
            if(candidate>=distance)continue;
            distance=candidate;nearest=&instance;
        }
        if(!nearest)return true; // Native command has no effect when no building is in range.
        const uint64_t key=(uint64_t(nearest->poolHeader)<<32)|nearest->poolIndex;
        auto& world=gMissionEnvironment;
        if(!world.buildingModelSwaps.count(key)&&world.buildingModelSwaps.size()>=80) {
            error="The game has reached its building replacement limit.";return false;
        }
        CScriptWorld::BuildingModelSwap swap;
        swap.originalModel=nearest->originalModelId;swap.replacementModel=replacement;
        swap.position={nearest->matrix[12],nearest->matrix[13],nearest->matrix[14]};
        bool changed=false;
        if(!applyVcsBuildingModelSwap(key,swap,changed,error))return false;
        if(gNativeSceneryNeedsRefresh&&!refreshVcsNativeScenery(error))return false;
        if(swap.originalModel==replacement)world.buildingModelSwaps.erase(key);
        else world.buildingModelSwaps[key]=swap;
        return true;
    };
    environment.clearAmbientArea=[](const std::array<float,6>& bounds,bool cars) {
        const size_t previousCars=gNativeVehicles.size(),previousPedestrians=gNativePedestrians.size();
        ClearMissionArea(gRuntime,gNativeVehicles,gNativePedestrians,
            gMissionEnvironment,bounds,cars);
        refreshVcsClearedActorPresentation(previousCars,previousPedestrians);
    };
    return true;
}

static void bindVcsObjectModels(CScriptWorld& environment) {
    environment.resolveObjectModel=[](int32_t model)->int32_t {
        if(model>=0)return model;
        std::string name=MissionModelName(model);name=name.substr(0,name.find_last_of('.'));
        uint32_t native=0;
        return gDtzArchive.findModelIdByName(name,native)&&native<=uint32_t(INT32_MAX)?int32_t(native):-1;
    };
}

static bool bindVcsBuildingSwaps(HWND hwnd, CScriptWorld& environment) {
    std::string ferrisError;
    if(!VcsFerrisWheel::configure(environment,gDtzArchive.unpackedBytes(),
        gMissionVm.vcs,ferrisError)) {
        gMissionVm.state=eMissionState::Unsupported;
        gMissionVm.diagnostic=ferrisError;
        InvalidateRect(hwnd, nullptr, FALSE);
        return false;
    }
    gDtzArchive.bindScriptCollisionWorld(&environment);
    environment.buildingSwapHandle = [](uint32_t hash,int32_t& handle,std::string& error) {
        if(!applyVcsBuildingSwaps()) {
            error=gMissionVm.diagnostic;
            return false;
        }
        handle=BuildingSwapHandle(gDtzArchive.nativeWorld(),
            gArchiveBrowser.buildingSwaps(),hash);
        for(const auto& area:gAreaArchives) {
            if(handle>=0)break;
            if(area.browser)handle=BuildingSwapHandle(gDtzArchive.nativeWorld(),
                area.browser->buildingSwaps(),hash);
        }
        error.clear();
        return true;
    };
    environment.buildingSwapBounds = [](uint32_t hash, std::array<float,3>& center, float& radius) {
        if (BuildingSwapBounds(gDtzArchive.nativeWorld(),
            gArchiveBrowser.buildingSwaps(), hash, center, radius)) {
            return true;
        }
        for (const auto& area : gAreaArchives) {
            if (area.browser && BuildingSwapBounds(gDtzArchive.nativeWorld(),
                area.browser->buildingSwaps(), hash, center, radius)) {
                return true;
            }
        }
        center = {};
        radius = 0;
        return false;
    };
    return true;
}

static void bindVcsWorldEffects(CScriptWorld& environment) {
    environment.nativeModelRadius = [](int32_t model, float& radius) {
        CVector center;
        return NativeModelSphere(model, center, radius);
    };
    environment.nativeModelOriginOffset = [](int32_t model,std::array<float,3>& offset) {
        if(model<0||!ensureVcsPlayTestVehicleModel(uint32_t(model)))return false;
        const auto definition=std::find_if(gRuntime.modelDefinitions.begin(),
            gRuntime.modelDefinitions.end(),
            [model](const auto& value){return value.modelId==uint32_t(model);});
        return definition!=gRuntime.modelDefinitions.end()&&
            VcsHelicopterOriginOffset(*definition,offset);
    };
    environment.createScriptParticles=[](const std::vector<CScriptWorld::ScriptParticle>& particles,
        std::string& error) {
        const size_t firstNew=gRuntime.particles.size();
        if(!CreateScriptParticles(gRuntime,gDtzArchive.unpackedBytes(),particles,error))
            return false;
        AddBalloonMist(particles,firstNew,gRuntime.particles);
        return true;
    };
    environment.prepareCredits=[](int32_t group,
        std::vector<CScriptWorld::CreditsLine>& lines,std::string& error) {
        return PrepareNativeCredits(gMissionGxt,gHudAssets,group,lines,error,gMissionVm.vcs);
    };
    environment.createScriptExplosion=[](CScriptWorld::ScriptExplosion& explosion,std::string& error) {
        return CreateGameExplosion(gRuntime,gDtzArchive.nativeWorld(),gNativeVehicles,
            gNativePedestrians,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},explosion,error);
    };
}

static void bindVcsObjectCollision(CScriptWorld& environment) {
    environment.objectTouchingCharacter=[](const CScriptWorld::Object& object,int32_t handle) {
        const auto& world=gMissionEnvironment;
        CVector point{world.x,world.y,world.z};float heading=world.heading;
        if(handle!=0) {
            const auto ped=world.missionCharacters.find(handle);if(ped==world.missionCharacters.end())return false;
            point={ped->second.x,ped->second.y,ped->second.z};heading=ped->second.heading;
        }
        const auto& models=gDtzArchive.nativeWorld().collisionModels;
        const auto bounds=models.find(uint32_t(object.model));if(bounds==models.end())return false;
        return object.collisionEnabled&&ScriptBoxesOverlap(
            {bounds->second.minimum,bounds->second.maximum,{object.x,object.y,object.z},object.heading,object.rotationX,object.rotationY},
            {{-.35f,-.35f,0},{.35f,.35f,1.8f},point,heading});
    };
    environment.objectOnScreen=[](const CScriptWorld::Object& object) {
        const auto& world=gMissionEnvironment;
        if(!world.sphereOnScreen)return false;
        CVector local{};float radius=0;
        const int32_t model=object.model<0&&world.resolveObjectModel?
            world.resolveObjectModel(object.model):object.model;
        if(!NativeModelSphere(model,local,radius))return false;
        const float x=local.x;
        const float y=local.y;
        const float z=local.z;
        const auto matrix=ScriptObjectMatrix(object.x,object.y,object.z,
            object.rotationX,object.rotationY,object.heading);
        const std::array<float,3> center{matrix[0]*x+matrix[4]*y+matrix[8]*z+matrix[12],
            matrix[1]*x+matrix[5]*y+matrix[9]*z+matrix[13],matrix[2]*x+matrix[6]*y+matrix[10]*z+matrix[14]};
        return world.sphereOnScreen(center,radius);
    };
    const auto objectCollision=[](int32_t handle,const std::array<float,3>& position,
        const std::array<float,16>* fromFrame,const std::array<float,16>* toFrame) -> int {
        auto& world=gMissionEnvironment;
        const auto object=std::find_if(world.objects.begin(),world.objects.end(),
            [&](const auto& value){return value.handle==handle;});
        if(object==world.objects.end())return -1;
        const auto& models=gDtzArchive.nativeWorld().collisionModels;
        const auto bounds=models.find(uint32_t(object->model));
        if(bounds==models.end())return -1;
        CScriptObjectBox moving{bounds->second.minimum,bounds->second.maximum,
            {position[0],position[1],position[2]},object->heading,object->rotationX,object->rotationY};
        auto original=moving;
        original.position={object->x,object->y,object->z};
        if(fromFrame&&toFrame&&
            (!ScriptObjectBoxFromFrame(bounds->second.minimum,bounds->second.maximum,*fromFrame,original)||
             !ScriptObjectBoxFromFrame(bounds->second.minimum,bounds->second.maximum,*toFrame,moving)))return 1;
        const auto overlaps=[&](int32_t model,CVector point,float heading,bool pedestrian) {
            const auto found=models.find(uint32_t(model));
            CScriptObjectBox other;
            if(found!=models.end())other={found->second.minimum,found->second.maximum,point,heading};
            else if(pedestrian)other={{-0.35f,-0.35f,0},{0.35f,0.35f,1.8f},point,heading};
            else return false;
            const bool noRotation=std::all_of(object->rotationVelocity.begin(),object->rotationVelocity.end(),
                [](float value){return value==0.0f;});
            if(pedestrian&&object->dynamic&&((fromFrame&&toFrame)||noRotation)) {
                if(ScriptBoxesOverlap(original,other))
                    return !ScriptBoxesSeparating(original,moving,other);
            }
            return ScriptBoxesOverlap(moving,other);
        };
        std::optional<CScriptVehicleContactQuery> vehicleContacts;
        const auto recordVehicle=[&](int32_t vehicle) {
            if(object->recordsCollisions) {
                object->collided=true;
                if(vehicle>=0&&object->collidedVehicles.size()<6&&std::find(object->collidedVehicles.begin(),
                    object->collidedVehicles.end(),vehicle)==object->collidedVehicles.end())
                    object->collidedVehicles.push_back(vehicle);
            }
            return 1;
        };
        for(size_t i=0;i<gNativeVehicles.size()&&i<gRuntime.vehicles.size();++i) {
            const auto& vehicle=gRuntime.vehicles[i];const auto& actor=gNativeVehicles[i];
            if(!vehicle.collisionEnabled||(object->ignoredVehicle>=0&&vehicle.scriptHandle==object->ignoredVehicle))continue;
            bool overlapsVehicle;
            if (object->dynamic && vehicle.nativeDefinition.collision) {
                if (!vehicleContacts) vehicleContacts.emplace(*object,position,bounds->second);
                overlapsVehicle = vehicleContacts->touches(vehicle,actor);
            } else if (models.count(vehicle.nativeDefinition.modelId)) {
                overlapsVehicle = overlaps(int32_t(vehicle.nativeDefinition.modelId),actor.position,actor.yaw-90,false);
            } else {
                overlapsVehicle = ScriptBoxesOverlap(moving,{{-vehicle.halfWidth,-vehicle.halfLength,0},
                    {vehicle.halfWidth,vehicle.halfLength,vehicle.bodyHeight},actor.position,actor.yaw-90});
            }
            const auto& impactSweep=vehicle.pedestrianSweep;
            const uint64_t impactIdentity=impactSweep.model==vehicle.nativeDefinition.modelId?
                impactSweep.identity:0;
            if(IgnoreSeparatingImpactVehicle(*object,int32_t(i),impactIdentity,overlapsVehicle))continue;
            if(overlapsVehicle)return recordVehicle(vehicle.scriptHandle);
        }
        for(const auto& entry:world.missionVehicles) {
            const auto& vehicle=entry.second;
            if(entry.first!=object->ignoredVehicle&&!vehicle.deleted&&vehicle.collisionEnabled&&vehicle.spawnedSlot<0&&overlaps(vehicle.model,
                {vehicle.x,vehicle.y,vehicle.z},vehicle.heading,false))return recordVehicle(entry.first);
        }
        if(gRuntime.occupiedVehicle<0&&overlaps(-1,
            {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading-90,true))return 1;
        for(size_t i=0;i<gNativePedestrians.size()&&i<gRuntime.pedestrians.size();++i) {
            const auto& ped=gRuntime.pedestrians[i];
            if(ped.renderAlpha==0)continue;
            int32_t model=-1;uint32_t nativeId=0;
            if(ped.model<gPedestrianAssets.size()&&
                gDtzArchive.findModelIdByName(gPedestrianAssets[ped.model].name,nativeId))model=int32_t(nativeId);
            const auto& actor=gNativePedestrians[i];
            if(overlaps(model,actor.position,actor.yaw-90,true))return 1;
        }
        for(const auto& entry:world.missionCharacters) {
            const auto& ped=entry.second;
            if(ped.vehicle<0&&!ped.attached&&overlaps(ped.model,{ped.x,ped.y,ped.z},ped.heading,true))return 1;
        }
        return VcsScriptObjectContact(world,models,*object,position)?1:0;
    };
    environment.objectSlideCollision=[objectCollision](int32_t handle,const std::array<float,3>& position) {
        return objectCollision(handle,position,nullptr,nullptr);
    };
    environment.objectPhysicalCollision=[objectCollision](int32_t handle,const std::array<float,16>& from,
        const std::array<float,16>& to) {
        return objectCollision(handle,{to[12],to[13],to[14]},&from,&to);
    };
}

static void bindVcsWorldQueries(CScriptWorld& environment) {
    environment.requestCollision=[](const std::array<float,3>& point,std::string& error) {
        if(!std::all_of(point.begin(),point.end(),[](float value){return std::isfinite(value);})) {
            error="Collision request has non-finite coordinates.";return false;
        }
        return gDtzArchive.ensureNativeCollision({point[0],point[1],point[2]},error);
    };
    environment.entityCollisionStreaming=[](int32_t kind,int32_t handle,bool enabled) {
        auto& world=gMissionEnvironment;
        std::array<float,3> position{};
        if(kind==1&&handle==0)position={world.x,world.y,world.z};
        else if(kind==1) {
            const auto found=world.missionCharacters.find(handle);
            if(found==world.missionCharacters.end())return false;
            position={found->second.x,found->second.y,found->second.z};
        } else if(kind==2) {
            const auto found=world.missionVehicles.find(handle);
            if(found==world.missionVehicles.end()||found->second.deleted)return false;
            position={found->second.x,found->second.y,found->second.z};
        } else return false;
        std::string error;
        return !enabled||(world.requestCollision&&world.requestCollision(position,error));
    };
    environment.activeCameraVectors=[](std::array<float,3>& eye,std::array<float,3>& target) {
        CCamera camera;CVector up;
        if(!ActiveGameLens(camera,up))return false;
        eye={camera.eye.x,camera.eye.y,camera.eye.z};
        target={camera.target.x,camera.target.y,camera.target.z};return true;
    };
    environment.activeBulletCameraFrame=[](CVcsBulletCameraFrame& frame) {
        CCamera camera;CVector up;
        if(!ActiveGameLens(camera,up))return false;
        return VcsBulletCameraFrame(
            {camera.eye.x,camera.eye.y,camera.eye.z},
            {camera.target.x,camera.target.y,camera.target.z},
            {up.x,up.y,up.z},0.0f,frame);
    };
    environment.activeCameraMode=[]() {
        const auto& world=gMissionEnvironment;
        if(world.camera.active)return world.cameraFocus.kind?world.cameraFocus.mode:int32_t(15);
        if(gCamera.manualAimActive)return gCamera.manualAimMode;
        if(gCamera.vehicleCameraActive) {
            if(gMissionEnvironment.cameraVehicleZoom==0)return int32_t(16);
            if(gCamera.vehicleMode==5) {
                const int32_t shot=gCamera.vehicleController.cinematicMode;
                if(shot==0)return int32_t(14);
                if(shot==1||shot==2||shot==3||shot==5)return int32_t(15);
            }
        }
        return gRuntime.occupiedVehicle>=0?18:4;
    };
    environment.sphereOnScreen=[](const std::array<float,3>& point,float radius) {
        RECT viewport{};GetClientRect(gPreview,&viewport);
        const float aspect=float(GameView(int(viewport.right-viewport.left),int(viewport.bottom-viewport.top)).aspect());
        CCamera camera;CVector up;
        if(!ActiveGameLens(camera,up))return false;
        if (!gMissionEnvironment.camera.active && camera.manualAimActive)
            return VcsCameraProjection::sphereVisible(camera,camera.fieldOfView,
                {point[0],point[1],point[2]},radius,
                float(GameProjectionNearClip(.05)),2000.0f,up);
        return CameraSphereVisible(camera,{point[0],point[1],point[2]},radius,aspect,
            float(GameProjectionNearClip(.05)),2000.0f,up);
    };
    environment.screenCoordinates=[](const std::array<float,3>& point,std::array<float,2>& screen) {
        RECT viewport{};GetClientRect(gPreview,&viewport);
        const float aspect=float(GameView(int(viewport.right-viewport.left),int(viewport.bottom-viewport.top)).aspect());
        CCamera camera;CVector up;
        if (!ActiveGameLens(camera,up)) return false;
        if (!gMissionEnvironment.camera.active && camera.manualAimActive) {
            double fieldOfView = 0;
            if (!GameProjectionFieldOfView(aspect,fieldOfView)) return false;
            camera.fieldOfView = float(fieldOfView);
        }
        return CameraScreenCoordinates(camera,{point[0],point[1],point[2]},aspect,screen,up);
    };
    environment.pedestrianPaths=&gDtzArchive.nativeWorld().paths;
    environment.currentWorldLevel=gWorldLevel;
    environment.groundHeightAt=[](const std::array<float,3>& position,float& height) {
        if(!applyVcsBuildingSwaps())return false;
        const float bottom=std::min(-1000.0f,position[2]-1000.0f);
        const float hit=TraceNativeMapGround(gDtzArchive.nativeWorld(),
            {position[0],position[1],position[2]},{position[0],position[1],bottom});
        if(hit>=1)return false;
        height=position[2]+(bottom-position[2])*hit;return true;
    };
}
