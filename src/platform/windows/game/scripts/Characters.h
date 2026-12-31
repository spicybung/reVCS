// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void bindVcsPlayerModels(CScriptWorld& environment) {
    environment.currentPlayerModel=[]() -> int32_t {
        uint32_t model=0;
        return gDtzArchive.findModelIdByName(std::filesystem::path(gPlayerName).stem().u8string(),model)?int32_t(model):-1;
    };
    environment.residentPlayerModel=[]() -> int32_t {
        if (!gPlayerLoaded ||
            gPlayerModel.previewPoints().empty() ||
            gPlayerModel.previewTriangles().empty()) return -1;
        if (gRuntime.playerStats.valid &&
            gRuntime.playerStats.modelId <= uint32_t(INT32_MAX))
            return int32_t(gRuntime.playerStats.modelId);
        return gMissionEnvironment.currentPlayerModel ?
            gMissionEnvironment.currentPlayerModel() : -1;
    };
    environment.replaceCharacterSkin=[](int32_t handle,const std::string& requested,
        bool dressed,std::string& error) {
        auto& world=gMissionEnvironment;
        const bool vcs=gMissionVm.vcs;
        const bool player=handle==(0);
        const auto character=world.missionCharacters.find(handle);
        if(!player&&character==world.missionCharacters.end()) {
            error="The character must be in the game before its clothes can be changed.";return false;
        }
        int32_t model=player?0:character->second.model;
        std::string name=requested;
        {
            uint32_t namedModel=0;
            if(!dressed||!gDtzArchive.findModelIdByName(name,namedModel)||namedModel>INT32_MAX) {
                error="VCS clothing requires an existing named pedestrian model.";return false;
            }
            model=int32_t(namedModel);
        }
        if(!dressed) {
            if(!ValidateSpecialModelAsset(gDtzArchive,model,name,error))return false;
            if(player)gPlayerLoaded=false;
            else {character->second.removeFromWorld=true;gMissionCharacterBlends.erase(handle);}
            error.clear();return true;
        }
        CGameModel replacement;
        if(!LoadGameCharacterSkin(gDtzArchive,model,name,replacement,error))return false;
        CAnimationBlendState blend;
        blend.walkSpeed=gRuntime.walkSpeed;blend.runSpeed=gRuntime.runSpeed;
        std::vector<CModelPoint> points;
        auto& animation=player?gPlayerAnimation:gPedestrianAnimation;
        if(!animation.sampleTree(replacement.model,ePedMotion::Idle,
            gAnimationTime,blend,points,error))return false;
        if(player) {
            {
                gRuntime.playerStats=replacement.pedStats;
                gRuntime.armyFatigues=model==0;
            }
            // # Keep the mission's model name and status even while drawing Tommy.
            gPlayerName=replacement.name;
            if(gReplacementPlayerStock) {
                *gReplacementPlayerStock=std::move(replacement);
            } else {
                gStandardPlayerCharacter=std::move(replacement.standardCharacter);
                gPlayerModel=std::move(replacement.model);
                gPlayerImages=std::move(replacement.images);
                gPlayerTextureNames=std::move(replacement.textureNames);
                gPlayerBlend=std::move(blend);
                gPlayerMotion=ePedMotion::Idle;
                gPlayerAnimation.configureCombatDefinitions(gRuntime.weapons,&gPlayerModel);
            }
            gPlayerLoaded=true;
        } else {
            {
                character->second.model=model;
                character->second.pedStats=replacement.pedStats;
                character->second.pedStat=replacement.pedStats.statIndex;
                character->second.animationGroup=replacement.pedStats.animationGroup;
            }
            gMissionCharacterAssets[model]=std::move(replacement);
            gMissionCharacterBlends[handle]=std::move(blend);
            character->second.removeFromWorld=false;
        }
        world.residentModels.insert(model);
        ++gGraphicsRevision;
        error.clear();return true;
    };
}

static void bindVcsCharacterState(CScriptWorld& environment) {
    environment.applyWantedLevel=[](int32_t wanted) {
        gRuntime.crime.vcs=gMissionVm.vcs;
        SetGameWantedLevel(gRuntime,wanted);
    };
    environment.continuousSoundAvailable = [](uint16_t id) {
        const auto definition = VcsContinuousSound(id);
        return !definition.nativeSilent && definition.sample >= 0 &&
            gNativeAudio.vcsSharedSample(definition.bank, size_t(definition.sample),gDtzArchive.isPsp());
    };
}

static void bindVcsCharacterAssets(CScriptWorld& environment) {
    environment.validateSpecialModel = [](int32_t model, const std::string& name, std::string& error) {
        auto& world = gMissionEnvironment;
        if (!ValidateSpecialModelAsset(gDtzArchive, model, name, error)) {
            return false;
        }
        const auto alias = world.specialModelNames.find(model);
        if (alias != world.specialModelNames.end() && alias->second == name) {
            return true;
        }
        for (const auto& character : world.missionCharacters) {
            if (character.second.model == model) {
                error = "Special model cannot be replaced while a live script character uses it.";
                return false;
            }
        }
        for (const auto& object : world.objects) {
            if (object.model == model) {
                error = "Special model cannot be replaced while a live script object uses it.";
                return false;
            }
        }
        return true;
    };
    environment.characterCrouchWeaponAnimation=[](int32_t handle) {
        return CrouchWeaponAnimation(gRuntime,handle);
    };
    environment.characterCrouchWeaponActive=[](int32_t handle) {
        const int animation=CrouchWeaponAnimation(gRuntime,handle);
        return animation==215||animation==217;
    };
}

static void bindVcsCharacterPose(CScriptWorld& environment) {
    environment.characterBoneMatrix=[](int32_t handle,int32_t bone,std::array<float,16>& result) {
        if(bone<0)return false;
        auto& world=gMissionEnvironment;const bool player=handle==(0);
        const auto character=world.missionCharacters.find(handle);
        if(!player&&character==world.missionCharacters.end())return false;
        const CModelFile* model=&gPlayerModel;
        auto& animation=player?gPlayerAnimation:gPedestrianAnimation;
        auto blend=player?gPlayerBlend:gMissionCharacterBlends[handle];
        if(!player) {
            const int32_t id=character->second.model;
            auto asset=gMissionCharacterAssets.find(id);
            if(asset==gMissionCharacterAssets.end()) {
                std::string name,error;std::vector<CGameModel> assets;
                if(!MissionModelAssetName(id,name)||
                    !LoadWindowsGameplayModels(gDtzArchive,{name},assets,error)||assets.empty())return false;
                asset=gMissionCharacterAssets.emplace(id,std::move(assets.front())).first;
            }
            model=&asset->second.model;
        }
        const auto& crouch=player?world.playerCrouch:character->second.crouch;
        int32_t slot=player?gRuntime.occupiedVehicle:-1;
        int32_t seat=player?gRuntime.playerVehicleSeat:character->second.passengerSeat;
        if(!player&&!character->second.attached) {
            const auto car=world.missionVehicles.find(character->second.vehicle);
            if(car!=world.missionVehicles.end())slot=car->second.spawnedSlot;
        }
        std::vector<CModelPoint> points;std::string error;
        VehicleMatrix queryParent{};
        const bool vehicleQuery=player?
            SamplePlayerVehicleQueryPose(animation,*model,gRuntime,
                gNativeVehicles,gAnimationTime,blend,queryParent,error):
            SampleMissionVehicleQueryPose(animation,*model,gRuntime,
                gNativeVehicles,handle,world.gameMilliseconds,blend,queryParent,error);
        if(vehicleQuery) {
            const auto& bones=model->armatureBones();
            const auto node=std::find_if(bones.begin(),bones.end(),
                [bone](const auto& value){return value.boneId==uint32_t(bone);});
            if(node==bones.end()||blend.boneFrames.size()!=bones.size())return false;
            const auto orientation=ScriptObjectMatrix(0,0,0,0,0,
                90-PedModelForwardAngle(*model));
            result=VehicleMatrixProduct(queryParent,VehicleMatrixProduct(
                orientation,blend.boneFrames[size_t(node-bones.begin())]));
            return std::all_of(result.begin(),result.end(),[](float value){return std::isfinite(value);});
        }
        if(player&&gRuntime.vehicleAction==eVehicleAction::Exit&&gRuntime.vehicleTransitionPrepared&&
            gRuntime.transitionVehicle>=0&&size_t(gRuntime.transitionVehicle)<gRuntime.vehicles.size()&&
            size_t(gRuntime.transitionVehicle)<gNativeVehicles.size()&&VcsHelicopterBailout(
                gRuntime.vehicles[size_t(gRuntime.transitionVehicle)].nativeDefinition,gRuntime.vehicleEntryVariant)) {
            const auto& vehicle=gRuntime.vehicles[size_t(gRuntime.transitionVehicle)];
            const auto& actor=gNativeVehicles[size_t(gRuntime.transitionVehicle)];
            auto options=animation.vehicleAnimationOptions(vehicle.nativeDefinition,&vehicle.vcsJetSkiPose.sample,&gRuntime.vehiclePhysicsError);
            options.variant=gRuntime.vehicleEntryVariant;options.rootMotion=true;options.skinGeometry=false;
            if(!animation.sampleVehicleAction(*model,"exit",gRuntime.vehiclePhase.fraction,options,
                points,error,nullptr,&blend.boneFrames))return false;
            VehicleMatrix parent;
            if(!VcsHelicopterBailoutFrame(vehicle.nativeDefinition,
                {actor.position.x,actor.position.y,actor.position.z},actor.yaw,vehicle.suspension,
                vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,parent))return false;
            const auto& bones=model->armatureBones();
            const auto node=std::find_if(bones.begin(),bones.end(),
                [bone](const auto& value){return value.boneId==uint32_t(bone);});
            if(node==bones.end()||blend.boneFrames.size()!=bones.size())return false;
            const auto orientation=ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(*model));
            result=VehicleMatrixProduct(parent,VehicleMatrixProduct(
                orientation,blend.boneFrames[size_t(node-bones.begin())]));
            return std::all_of(result.begin(),result.end(),[](float value){return std::isfinite(value);});
        }
        if(slot>=0&&size_t(slot)<gRuntime.vehicles.size()&&size_t(slot)<gNativeVehicles.size()) {
            const auto& vehicle=gRuntime.vehicles[size_t(slot)];
            const auto& actor=gNativeVehicles[size_t(slot)];
            if(vehicle.model>=gVehicleAssets.size())return false;
            const auto& definition=gVehicleAssets[vehicle.model].vehicleDefinition;
            auto options=animation.vehicleAnimationOptions(definition,
                &vehicle.vcsJetSkiPose.sample,&gRuntime.vehiclePhysicsError);
            options.seatRelative=true;options.passenger=seat>=0;
            if(player)options.driveBySide=gRuntime.driveBySide;
            options.rightHandSide=seat>=0&&seat%2==0;options.boat=actor.water;
            SetDriverPose(options, vehicle);options.elapsedSeconds=gAnimationTime;
            options.transition=&blend.poseTransition;options.skinGeometry=false;
            std::array<float,16> driveByFrame{};
            const bool driveBy=player&&gRuntime.equippedWeapon<gRuntime.weapons.size()&&
                PlayerSeatedDriveByVehicle(world,gRuntime.weapons[gRuntime.equippedWeapon].nativeId,&driveByFrame);
            if(driveBy) {
                if(!animation.sampleSeatedDriveBy(*model,world.occupiedMissionVehicle,seat,
                    SeatedDriveByLocalTarget(world,driveByFrame,gRuntime.manualAimActive),
                    gAnimationTime,blend,points,error,false))return false;
            } else if(!animation.sampleVehicleAction(*model,"sit",0,options,points,error,nullptr,&blend.boneFrames))return false;
            const auto& bones=model->armatureBones();
            const auto node=std::find_if(bones.begin(),bones.end(),
                [bone](const auto& value){return value.boneId==uint32_t(bone);});
            if(node==bones.end()||blend.boneFrames.size()!=bones.size())return false;
            const auto parent=VehicleOccupantFrame(definition,
                {actor.position.x,actor.position.y,actor.position.z},actor.yaw,definition.previewMinimumZ,
                vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                seat<0?0u:unsigned(seat+1),actor.water,
                vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
            const auto orientation=ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(*model));
            if(!ApplyScriptedPedLook(world,gMissionVm.vcs,handle,*model,
                PedLookSeatFrame(*model,parent),{parent[12],parent[13],parent[14]},
                blend,points,error,false,true))return false;
            result=VehicleMatrixProduct(parent,VehicleMatrixProduct(
                orientation,blend.boneFrames[size_t(node-bones.begin())]));
            return std::all_of(result.begin(),result.end(),[](float value){return std::isfinite(value);});
        }
        bool ready=false;
        const auto fall=world.vcsPedFalls.find(handle);
        const auto combat=gRuntime.missionCombat.find(handle);
        const auto airPose=player?VcsPlayerAirPose(gRuntime):
            combat!=gRuntime.missionCombat.end()&&character->second.animationId<0?
                VcsMissionAirPose(combat->second):CVcsAirPose{};
        const auto* water=player?&gRuntime.playerWater:
            combat!=gRuntime.missionCombat.end()?&combat->second.water:nullptr;
        if(slot<0&&water&&water->active) {
            const bool alive=player?gRuntime.health>0:
                character->second.alive&&character->second.health>0;
            if(player&&alive&&water->diving&&!water->drowning&&gExtendedDivingAnimations.available)
                ready=SampleSaDivingPose(animation,*model,gExtendedDivingAnimations,
                    *water,points,error,&blend.boneFrames,&blend.poseTransition,gAnimationTime);
            else
                ready=SampleSurfaceSwimmingPose(animation,*model,*water,
                    alive,gAnimationTime,blend,points,error,false);
        }
        else if(player&&gRuntime.health>0&&
            (gRuntime.playerJetSkiFallActive||gRuntime.vehicleExitPose.active))
            ready=SamplePlayerVehicleExit(animation,*model,gRuntime,gNativeVehicles,
                gDtzArchive.nativeWorld(),{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},
                gPlayerHeading,gAnimationTime,blend,points,error,false);
        else if(!player&&fall!=world.vcsPedFalls.end()&&
            VehicleFallSupported(fall->second,gMissionVm.vcs))
            ready=SampleVehicleFall(animation,*model,gRuntime,gNativeVehicles,
                fall->second,gDtzArchive.nativeWorld(),{character->second.x,character->second.y,character->second.z},
                character->second.heading+90,gAnimationTime,blend,points,error,false);
        else if(player?PlayerBulletReactionOwnsMovement(gRuntime):
            MissionBulletReactionOwnsMovement(gRuntime,handle)) {
            const auto& hit=player?gRuntime.playerBulletReaction:
                gRuntime.missionCombat.at(handle).bulletReaction;
            ready=animation.sampleRetailAnimationId(*model,hit.animation,hit.time(gRuntime.elapsed),
                points,error,0,&blend.boneFrames,ePedMotion::Idle,-1,1,false,
                &blend.poseTransition,hit.blendRate());
        }
        else if(airPose.animation>=0&&
            !world.scriptedCharacterAnimations.count(handle)&&!world.cutscene.playing) {
            const CVector feet=player?CVector{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ}:
                CVector{character->second.x,character->second.y,character->second.z};
            ready=SampleVcsAirPose(animation,*model,airPose,gDtzArchive.nativeWorld(),feet,
                player?gPlayerHeading:character->second.heading+90,
                player?gRuntime.grounded:combat->second.grounded,gAnimationTime,
                blend,points,error,false);
        }
        else if((crouch.active||crouch.poseFade.present)&&
            (player||MissionTravelSpeed(character->second,blend)==0))
            ready=sampleVcsCrouch(handle,animation,*model,blend,points,error,false);
        else if(player) {
            ready=sampleVcsScriptAssociation(handle,animation,*model,blend,points,error,false);
            const auto request=world.pedAnimationRequests.find(handle);
            if(!ready&&request!=world.pedAnimationRequests.end()) {
                const auto& authored=request->second;
                if(authored.serial!=gPlayerScriptAnimationSerial) {
                    gPlayerScriptAnimationSerial=authored.serial;
                    gPlayerScriptAnimationStart=gAnimationTime;
                }
                const float duration=animation.retailAnimationDuration(authored.animationId,authored.animationGroup);
                float elapsed=gAnimationTime-gPlayerScriptAnimationStart;
                const bool waiting=world.playerWaitState&&world.playerWaitVersionB;
                const bool looping=authored.durationMilliseconds<0&&
                    animation.retailAnimationLoops(authored.animationId,authored.animationGroup);
                const bool active=waiting||looping||elapsed<std::min(float(authored.durationMilliseconds)*.001f,duration);
                if(waiting&&duration>0)elapsed=std::fmod(elapsed,duration);
                if(active)ready=animation.sampleRetailAnimationId(*model,authored.animationId,elapsed,
                    points,error,authored.animationGroup,&blend.boneFrames,ePedMotion::Idle,-1.0f,1.0f,false,&blend.poseTransition,
                    8,-1,-1,false,authored.vcsOpcodePartial);
            }
            const auto& stance=gRuntime.extendedMovement;
            if(!ready&&(gRuntime.advancedSaAnimations()||gExtendedCrouchAnimationsLoaded)&&(stance.crouched||stance.crouchStanceBlend>0))
                ready=animation.samplePlayerCrouch(*model,gExtendedCrouchAnimations,stance,
                    gRuntime.advancedSaAnimations(),gAnimationTime,blend,points,error,false);
            if(!ready)ready=gPlayerTurnBank.sampleLocomotion(gRuntime,animation,*model,
                gPlayerMotion,gAnimationTime,blend,points,error,false);
        }
        else {
            const auto& actor=character->second;
            const int32_t group=world.vcsFollowerLocomotionGroup(actor,actor.animationGroup);
            if(!animation.selectLocomotionGroup(group,error)&&
                !animation.selectLocomotionGroup(0,error))return false;
            const auto motion=MissionPedMotion(animation,actor,gMissionVm.vcs,blend);
            if(actor.animationId>=0)
                ready=animation.sampleScriptAnimation(*model,actor.animationId,
                    actor.animationGroup,world.characterAnimationTime(handle,actor.animationStartedAt),
                    actor.animationBlend,blend,points,error,false,motion,blend.locomotionPhase,
                    actor.vcsOpcodePartialGroup==actor.animationGroup&&actor.vcsOpcodePartialAnimation==actor.animationId);
            else ready=animation.sampleTree(*model,motion,gAnimationTime,blend,points,error,false);
        }
        if(!ready)return false;
        if(player?PlayerBulletReactionActive(gRuntime):
            MissionBulletReactionActive(gRuntime,handle)) {
            const auto& hit=player?gRuntime.playerBulletReaction:
                gRuntime.missionCombat.at(handle).bulletReaction;
            if(!animation.layerHitReaction(*model,hit,gRuntime.elapsed,blend,points,error,false))return false;
        }
        if((player?world.activeVcsCharacterAttachment(0):character->second.attached)) {
            std::array<float,16> root{};
            if(!VcsCharacterEntityFrame(world,handle,root))return false;
            const auto& bones=model->armatureBones();
            const auto node=std::find_if(bones.begin(),bones.end(),
                [bone](const auto& value){return value.boneId==uint32_t(bone);});
            if(node==bones.end()||blend.boneFrames.size()!=bones.size())return false;
            const auto orientation=ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(*model));
            result=VehicleMatrixProduct(root,VehicleMatrixProduct(
                orientation,blend.boneFrames[size_t(node-bones.begin())]));
            return std::all_of(result.begin(),result.end(),[](float value){return std::isfinite(value);});
        }
        const CVector position=player?CVector{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ}:
            CVector{character->second.x,character->second.y,character->second.z};
        if(!ApplyStandingPedLook(world,gMissionVm.vcs,handle,*model,position,
            player?gPlayerHeading:character->second.heading+90,
            blend,points,error,false,player?1.8f:1.75f))return false;
        return PoseBoneWorldFrame(*model,blend.boneFrames,uint32_t(bone),position,
            player?gPlayerHeading:character->second.heading+90.0f,
            1.8f,result);
    };
}

static void bindVcsCharacterQueries(CScriptWorld& environment) {
    environment.characterOnScreen=[](int32_t handle)->int32_t {
        const auto& world=gMissionEnvironment;
        if(!world.sphereOnScreen)return -1;
        int32_t model=-1;float x=world.x,y=world.y,z=world.z,heading=world.heading;
        if(handle==0) {
            if(world.modelIdByName)model=world.modelIdByName(world.playerOutfit);
        } else {
            const auto found=world.missionCharacters.find(handle);
            if(found==world.missionCharacters.end())return -1;
            const auto& ped=found->second;model=ped.model;x=ped.x;y=ped.y;z=ped.z;heading=ped.heading;
        }
        CVector local{};float radius=0;
        if(!NativeModelSphere(model,local,radius))return -1;
        return VcsCharacterSphereOnScreen(world,handle,{local.x,local.y,local.z},radius);
    };
    environment.characterBoundingSphere=[](int32_t handle,std::array<float,3>& center,float& radius) {
        const auto& world=gMissionEnvironment;
        int32_t model=-1;float x=world.x,y=world.y,z=world.z,heading=world.heading;
        if(handle==0) {
            if(world.modelIdByName)model=world.modelIdByName(world.playerOutfit);
        } else {
            const auto found=world.missionCharacters.find(handle);
            if(found==world.missionCharacters.end())return false;
            const auto& ped=found->second;model=ped.model;x=ped.x;y=ped.y;z=ped.z;heading=ped.heading;
        }
        CVector local{};
        if(!NativeModelSphere(model,local,radius))return false;
        const float angle=heading*.0174532925199433f,c=std::cos(angle),s=std::sin(angle);
        center={x+c*local.x-s*local.y,y+s*local.x+c*local.y,z+local.z};
        return true;
    };
    environment.characterOriginOffset=[](int32_t handle,float& offset) {
        const auto& world=gMissionEnvironment;
        int32_t model=-1;
        if(handle==(0)) {
            if(world.modelIdByName)model=world.modelIdByName(world.playerOutfit);
        } else {
            const auto found=world.missionCharacters.find(handle);
            if(found==world.missionCharacters.end())return false;
            model=found->second.model;
        }
        return ReadNativeModelBaseOffset(gDtzArchive.unpackedBytes(),
            gDtzArchive.nativeWorld(),model,offset);
    };
    environment.characterWorldMatrix=[](int32_t handle,std::array<float,16>& frame) {
        auto& world=gMissionEnvironment;
        const int occupied=gRuntime.occupiedVehicle;
        if(handle==0&&world.inVehicle&&!world.playerWarped&&occupied>=0&&
            size_t(occupied)<gRuntime.vehicles.size()&&size_t(occupied)<gNativeVehicles.size()) {
            const auto& vehicle=gRuntime.vehicles[size_t(occupied)];
            if(vehicle.nativeDefinition.vcsJetSki()) {
                if(gRuntime.vehicleAction!=eVehicleAction::None)return false;
                const auto& actor=gNativeVehicles[size_t(occupied)];
                frame=VehicleOccupantFrame(vehicle.nativeDefinition,
                    {actor.position.x,actor.position.y,actor.position.z},actor.yaw,
                    vehicle.nativeDefinition.previewMinimumZ,vehicle.suspension,
                    vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                    unsigned(gRuntime.playerVehicleSeat+1),actor.water,
                    vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
                return std::all_of(frame.begin(),frame.end(),[](float value){return std::isfinite(value);});
            }
        }
        const auto character=world.missionCharacters.find(handle);
        if(handle==0||character==world.missionCharacters.end()||
            character->second.attached||character->second.vehicle<0)
            return VcsCharacterEntityFrame(world,handle,frame);
        const auto& ped=character->second;
        const auto car=world.missionVehicles.find(ped.vehicle);
        const auto task=world.characterVehicleTasks.find(handle);
        float originOffset=0;
        if(car==world.missionVehicles.end()||car->second.deleted||
            (task!=world.characterVehicleTasks.end()&&task->second.animating)||
            !world.characterOriginOffset||!world.characterOriginOffset(handle,originOffset)||
            !std::isfinite(originOffset))return false;
        const int slot=car->second.spawnedSlot;
        if(slot<0||size_t(slot)>=gRuntime.vehicles.size()||size_t(slot)>=gNativeVehicles.size())return false;
        if(gRuntime.vehicles[size_t(slot)].nativeDefinition.vcsJetSki()) {
            const auto& vehicle=gRuntime.vehicles[size_t(slot)];const auto& actor=gNativeVehicles[size_t(slot)];
            frame=VehicleOccupantFrame(vehicle.nativeDefinition,
                {actor.position.x,actor.position.y,actor.position.z},actor.yaw,
                vehicle.nativeDefinition.previewMinimumZ,vehicle.suspension,
                vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                unsigned(ped.passengerSeat+1),actor.water,
                vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
            return std::all_of(frame.begin(),frame.end(),[](float value){return std::isfinite(value);});
        }
        auto asset=gMissionCharacterAssets.find(ped.model);
        std::string error;
        if(asset==gMissionCharacterAssets.end()) {
            std::string name;std::vector<CGameModel> loaded;
            if(!MissionModelAssetName(ped.model,name)||
                !LoadWindowsGameplayModels(gDtzArchive,{name},loaded,error)||loaded.empty())return false;
            asset=gMissionCharacterAssets.emplace(ped.model,std::move(loaded.front())).first;
        }
        const auto& vehicle=gRuntime.vehicles[size_t(slot)];
        const auto& actor=gNativeVehicles[size_t(slot)];
        if(vehicle.model>=gVehicleAssets.size())return false;
        const auto& definition=gVehicleAssets[vehicle.model].vehicleDefinition;
        const auto& model=asset->second.model;
        if(std::none_of(model.armatureBones().begin(),model.armatureBones().end(),
            [](const auto& bone){return bone.boneId==1;}))return false;
        auto& blend=gMissionCharacterBlends[handle];
        auto options=gPedestrianAnimation.vehicleAnimationOptions(definition,
            &vehicle.vcsJetSkiPose.sample,&gRuntime.vehiclePhysicsError);
        options.seatRelative=true;options.passenger=ped.passengerSeat>=0;
        options.rightHandSide=ped.passengerSeat>=0&&ped.passengerSeat%2==0;options.boat=actor.water;
        SetDriverPose(options, vehicle);options.elapsedSeconds=gAnimationTime;
        options.transition=&blend.poseTransition;options.skinGeometry=false;
        CVehicleRootMotion root;
        std::vector<CModelPoint> points;
        if(!gPedestrianAnimation.sampleVehicleAction(model,"sit",0,options,points,error,&root,
            &blend.boneFrames)||blend.boneFrames.size()!=model.armatureBones().size()||
            model.armatureBones().empty())return false;
        frame=VehicleOccupantFrame(definition,
            {actor.position.x,actor.position.y,actor.position.z},actor.yaw,definition.previewMinimumZ,
            vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
            unsigned(ped.passengerSeat+1),actor.water,vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
        const auto orientation=ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(model));
        const auto pelvis=VehicleTransformPoint(orientation,{root.current.x,root.current.y,root.current.z});
        for(size_t row=0;row<3;++row)
            frame[12+row]-=frame[row]*pelvis[0]+frame[4+row]*pelvis[1]+frame[8+row]*pelvis[2];
        return std::all_of(frame.begin(),frame.end(),[](float value){return std::isfinite(value);});
    };
    environment.characterSpeech=[](int32_t handle,uint16_t event) {
        EnsureCharacterSpeechIdentities(gRuntime,gMissionEnvironment);
        CSoundEvent sound(eSound::Damage);
        sound.nativeSpeech=event;
        sound.speaker=handle==0?-1:int(gRuntime.pedestrians.size())+handle;
        const auto actor=ResolveCharacterSpeechActor(gRuntime,
            gMissionEnvironment,gNativePedestrians,
            {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},sound.speaker);
        if(!actor.valid)return;
        sound.speakerIdentity=actor.identity;
        gRuntime.soundEvents.push_back(sound);
    };
    environment.setPlayerClipAmmunition=[](int32_t ammunition) {
        if(ammunition<0)return false;
        std::string error;
        if(!ApplyMissionWeapons(gRuntime,gMissionEnvironment,error,gMissionVm.vcs))return false;
        const size_t weapon=gRuntime.equippedWeapon;
        if(weapon>=gRuntime.inventory.size())return false;
        gRuntime.inventory[weapon].magazine=ammunition;
        return true;
    };
    environment.randomCharacterModel=[](int32_t vehicle,int32_t& model,int32_t& type) {
        auto& world=gMissionEnvironment;
        int32_t vehicleModel=-1,vehicleClass=-1;
        if(vehicle>=0) {
            const auto found=world.missionVehicles.find(vehicle);
            if(found==world.missionVehicles.end())return false;
            vehicleModel=int16_t(uint16_t(found->second.model));
            // # Cop/service/taxi and gang constructors have additional native role rules; this callback creates civilians.
            switch(vehicleModel) {
            case 183:case 191:case 193:case 194:case 204:case 207:
            case 218:case 219:case 226:case 227:case 234:case 246:
            case 261:case -959:case -937:return false;
            default:break;
            }
            for(const auto& gang:world.gangs)if(gang.carModel>0&&gang.carModel==vehicleModel)return false;
            const auto definition=DecodeVehicleDefinition(gDtzArchive.unpackedBytes(),
                uint32_t(found->second.model),gMissionVm.vcs);
            if(definition.domain!=eVehicleDomain::Road||definition.vehicleClass<0||definition.vehicleClass>=32)return false;
            vehicleClass=definition.vehicleClass;
        }
        std::vector<const CGameModel*> candidates;
        for(const auto& asset:gPedestrianAssets) {
            const auto& stats=asset.pedStats;
            if(vehicleClass>=0&&(!(stats.vehicleClassMask&(1u<<vehicleClass))||
                ((vehicleModel==231||vehicleModel==232)&&stats.pedType==5)))continue;
            if(stats.valid&&(stats.pedType==4||stats.pedType==5)&&
                ServicePedestrianRole(asset.name,gMissionVm.vcs,asset.pedStats)==eServiceRole::Civilian&&
                CivilianPedestrianModelAllowed(gRuntime.pedestrianGroups,stats.modelId))
                candidates.push_back(&asset);
        }
        if(candidates.empty())return false;
        const size_t chosen=size_t(world.nextNativeRandom())%candidates.size();
        model=int32_t(candidates[chosen]->pedStats.modelId);
        type=candidates[chosen]->pedStats.pedType;
        return true;
    };
}

static void bindVcsCharacterHitSpheres(CScriptWorld& environment) {
    environment.characterHitSpheres=[](int32_t handle,
        std::vector<CScriptWorld::CharacterHitSphere>& spheres) {
        const bool vcs=gDtzArchive.gameVariant()==eDtzGameVariant::Vcs;
        spheres.clear();
        const auto found=gMissionEnvironment.missionCharacters.find(handle);
        if(found==gMissionEnvironment.missionCharacters.end())return false;
        const auto& character=found->second;
        const auto asset=gMissionCharacterAssets.find(character.model);
        const auto pose=gMissionCharacterBlends.find(handle);
        {
            return asset!=gMissionCharacterAssets.end()&&VcsBoatDriverHitSpheres(
                gMissionEnvironment,gRuntime,handle,asset->second.model,
                gPedestrianAnimation,
                pose==gMissionCharacterBlends.end()?nullptr:&pose->second,spheres);
        }
    };
}
