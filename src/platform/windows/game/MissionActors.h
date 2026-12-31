// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void updateVcsMissionPoseAnchors() {
    auto& runtime=gRuntime;auto& world=gMissionEnvironment;
    const bool vcs=gDtzArchive.gameVariant()==eDtzGameVariant::Vcs;
    auto playerQueryBlend=gPlayerBlend;
    playerQueryBlend.setPedFrame({gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading);
    runtime.playerHeadValid=runtime.playerTorsoValid=runtime.playerShoulderValid=false;
    runtime.playerMuzzleValid=false;
    const auto muzzle=[&](const CModelFile& model,const CAnimationBlendState& blend,
        const std::array<float,16>& standingFrame,size_t weapon,CVector& result) {
        if(weapon>=runtime.weapons.size()||!runtime.weapons[weapon].fireOffsetValid)return false;
        std::array<float,16> frame;
        if(!WeaponAttachmentFrame(model.armatureBones(),blend.boneFrames,standingFrame,frame))return false;
        return WeaponFirePoint(frame,runtime.weapons[weapon].fireOffset,result);
    };
    VehicleMatrix playerVehicleFrame{};
    std::string vehicleQueryError;
    const bool playerVehiclePose=runtime.health>0&&SamplePlayerVehicleQueryPose(
        gPlayerAnimation,gPlayerModel,runtime,gNativeVehicles,gAnimationTime,
        playerQueryBlend,playerVehicleFrame,vehicleQueryError);
    if(playerVehiclePose) {
        runtime.playerHeadValid=NativeRootPoseBoneWorldPoint(gPlayerModel,
            playerQueryBlend.boneFrames,5,playerVehicleFrame,runtime.playerHead);
        runtime.playerTorsoValid=NativeRootPoseBoneWorldPoint(gPlayerModel,
            playerQueryBlend.boneFrames,3,playerVehicleFrame,runtime.playerTorso);
        runtime.playerShoulderValid=NativeRootPoseBoneWorldPoint(gPlayerModel,
            playerQueryBlend.boneFrames,22,playerVehicleFrame,runtime.playerShoulder);
        const auto oriented=VehicleMatrixProduct(playerVehicleFrame,
            ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(gPlayerModel)));
        runtime.playerMuzzleValid=muzzle(gPlayerModel,playerQueryBlend,oriented,
            runtime.equippedWeapon,runtime.playerMuzzle);
    }
    std::array<float,16> driveByFrame{};
    const bool seatedDriveBy=!playerVehiclePose&&runtime.health>0&&runtime.occupiedVehicle>=0&&
        size_t(runtime.occupiedVehicle)<runtime.vehicles.size()&&size_t(runtime.occupiedVehicle)<gNativeVehicles.size()&&
        runtime.vehicleAction==CGame::VehicleAction::None&&runtime.equippedWeapon<runtime.weapons.size()&&
        PlayerSeatedDriveByVehicle(world,runtime.weapons[runtime.equippedWeapon].nativeId,&driveByFrame);
    if(!seatedDriveBy)playerQueryBlend.seatedDriveBy={};
    const bool sideAim=!playerVehiclePose&&!seatedDriveBy&&runtime.driveBySide&&runtime.health>0&&
        runtime.lastDriveByWeapon<runtime.weapons.size()&&runtime.occupiedVehicle>=0&&
        size_t(runtime.occupiedVehicle)<runtime.vehicles.size()&&size_t(runtime.occupiedVehicle)<gNativeVehicles.size()&&
        runtime.vehicleAction==eVehicleAction::None;
    if(seatedDriveBy||sideAim) {
        const auto& vehicle=runtime.vehicles[size_t(runtime.occupiedVehicle)];
        const auto& actor=gNativeVehicles[size_t(runtime.occupiedVehicle)];
        std::vector<CModelPoint> points;std::string error;
        bool sampled=false;
        if(sideAim) {
            auto options=gPlayerAnimation.vehicleAnimationOptions(vehicle.nativeDefinition);
            options.seatRelative=true;options.passenger=runtime.playerVehicleSeat>=0;
            options.driveBySide=runtime.driveBySide;options.elapsedSeconds=gAnimationTime;
            options.skinGeometry=false;options.transition=&playerQueryBlend.poseTransition;
            sampled=gPlayerAnimation.sampleVehicleAction(gPlayerModel,"sit",0,options,
                points,error,nullptr,&playerQueryBlend.boneFrames);
        } else {
            sampled=gPlayerAnimation.sampleSeatedDriveBy(gPlayerModel,world.occupiedMissionVehicle,
                runtime.playerVehicleSeat,SeatedDriveByLocalTarget(world,driveByFrame,runtime.manualAimActive),
                gAnimationTime,playerQueryBlend,points,error,false);
        }
        if(sampled) {
            const auto seat=VehicleOccupantFrame(vehicle.nativeDefinition,
                {actor.position.x,actor.position.y,actor.position.z},actor.yaw,vehicle.nativeDefinition.previewMinimumZ,
                vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                unsigned(runtime.playerVehicleSeat+1),actor.water,vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
            const auto frame=VehicleMatrixProduct(seat,
                ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(gPlayerModel)));
            runtime.playerHeadValid=PoseBoneWorldPoint(gPlayerModel,playerQueryBlend.boneFrames,5,frame,runtime.playerHead);
            runtime.playerTorsoValid=PoseBoneWorldPoint(gPlayerModel,playerQueryBlend.boneFrames,3,frame,runtime.playerTorso);
            runtime.playerShoulderValid=PoseBoneWorldPoint(gPlayerModel,playerQueryBlend.boneFrames,22,frame,runtime.playerShoulder);
            const auto gun=sideAim?runtime.lastDriveByWeapon:runtime.equippedWeapon;
            runtime.playerMuzzleValid=(sideAim||playerQueryBlend.seatedDriveBy.ready)&&
                muzzle(gPlayerModel,playerQueryBlend,frame,gun,runtime.playerMuzzle);
        }
    }
    if(runtime.health>0&&!runtime.playerHeadValid&&runtime.occupiedVehicle>=0&&
        size_t(runtime.occupiedVehicle)<runtime.vehicles.size()&&size_t(runtime.occupiedVehicle)<gNativeVehicles.size()&&
        runtime.vehicleAction==eVehicleAction::None&&world.characterBoneMatrix) {
        VehicleMatrix frame;
        if(world.characterBoneMatrix(0,5,frame)) {
            runtime.playerHead={frame[12],frame[13],frame[14]};runtime.playerHeadValid=true;
        }
    }
    if(runtime.health>0&&runtime.vehicleAction==eVehicleAction::Exit&&runtime.vehicleTransitionPrepared&&
        runtime.transitionVehicle>=0&&size_t(runtime.transitionVehicle)<runtime.vehicles.size()&&
        VcsHelicopterBailout(runtime.vehicles[size_t(runtime.transitionVehicle)].nativeDefinition,
            runtime.vehicleEntryVariant)&&world.characterBoneMatrix) {
        const auto point=[&](int32_t bone,CVector& target) {
            VehicleMatrix frame;
            if(!world.characterBoneMatrix(0,bone,frame))return false;
            target={frame[12],frame[13],frame[14]};return true;
        };
        runtime.playerHeadValid=point(5,runtime.playerHead);
        runtime.playerTorsoValid=point(3,runtime.playerTorso);
        runtime.playerShoulderValid=point(22,runtime.playerShoulder);
    }
    if(runtime.health>0&&!world.inVehicle&&!playerVehiclePose) {
        std::vector<CModelPoint> points;std::string error;
        const bool crouched=world.playerCrouch.active||world.playerCrouch.poseFade.present;
        bool ready=false;
        if(runtime.playerWater.diving&&!runtime.playerWater.drowning&&gExtendedDivingAnimations.available) {
            ready=SampleSaDivingPose(gPlayerAnimation,gPlayerModel,
                gExtendedDivingAnimations,runtime.playerWater,points,error,&playerQueryBlend.boneFrames,
                &playerQueryBlend.poseTransition,gAnimationTime);
        } else if(SampleSurfaceSwimmingPose(gPlayerAnimation,gPlayerModel,
            runtime.playerWater,runtime.health>0,gAnimationTime,playerQueryBlend,points,error,false)) {
            ready=true;
        } else if(runtime.playerJetSkiFallActive||runtime.vehicleExitPose.active) {
            ready=SamplePlayerVehicleExit(gPlayerAnimation,gPlayerModel,
                runtime,gNativeVehicles,gDtzArchive.nativeWorld(),{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},
                gPlayerHeading,gAnimationTime,playerQueryBlend,points,error,false);
        }
        else if(PlayerBulletReactionOwnsMovement(runtime)) {
            const auto& hit=runtime.playerBulletReaction;
            playerQueryBlend.upperActive=false;playerQueryBlend.weaponAiming=false;
            playerQueryBlend.weaponAimBlend=0;
            ready=gPlayerAnimation.sampleRetailAnimationId(gPlayerModel,
                hit.animation,hit.time(runtime.elapsed),points,error,0,&playerQueryBlend.boneFrames,
                ePedMotion::Idle,-1,1,false,&playerQueryBlend.poseTransition,hit.blendRate());
        }
        else if(runtime.playerReaction.active()) {
            const auto pose=PlayerReactionPose(runtime.playerReaction);
            ready=gPlayerAnimation.sampleScriptAnimation(gPlayerModel,pose.animation,
                pose.group,pose.seconds,1,playerQueryBlend,points,error,false);
        } else if(const auto pose=VcsPlayerAirPose(runtime);pose.animation>=0&&
            !world.cutscene.playing&&!world.scriptedCharacterAnimations.count(0)) {
            ready=SampleVcsAirPose(gPlayerAnimation,gPlayerModel,pose,
                gDtzArchive.nativeWorld(),{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,
                runtime.grounded,gAnimationTime,playerQueryBlend,points,error,false);
        } else if(runtime.extendedMovement.busy()&&
            !world.cutscene.playing&&!world.scriptedCharacterAnimations.count(0)) {
            const auto& action=runtime.extendedMovement;
            const bool climb=action.climbing();
            auto& bank=climb?gExtendedClimbAnimations:gExtendedCrouchAnimations;
            const bool loaded=climb?gExtendedClimbAnimationsLoaded:gExtendedCrouchAnimationsLoaded;
            ready=loaded&&(climb?gPlayerAnimation.sampleExternalClimbPose(gPlayerModel,
                bank,ExtendedActionClip(action.action),action.elapsed,
                ExtendedActionLoops(action.action),gAnimationTime,playerQueryBlend,points,error):
                gPlayerAnimation.sampleExternalNamedClip(gPlayerModel,
                    bank,ExtendedActionClip(action.action),action.elapsed,
                    ExtendedActionLoops(action.action),points,error,&playerQueryBlend.boneFrames,true,
                    &playerQueryBlend.poseTransition,gAnimationTime));
            if(ready&&climb)AlignClimbVisual(gPlayerModel,action,
                {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,
                points,playerQueryBlend.boneFrames);
        } else if(!crouched&&(runtime.advancedSaAnimations()||gExtendedCrouchAnimationsLoaded)&&
            (runtime.extendedMovement.crouched||runtime.extendedMovement.crouchStanceBlend>0)&&
            !world.cutscene.playing&&!world.scriptedCharacterAnimations.count(0)) {
            const auto& crouch=runtime.extendedMovement;
            ready=gPlayerAnimation.samplePlayerCrouch(gPlayerModel,gExtendedCrouchAnimations,
                crouch,runtime.advancedSaAnimations(),gAnimationTime,playerQueryBlend,points,error,false,gPlayerTurnBank.weaponPose(runtime));
        } else if(runtime.playerSprint.pose(vcs)>=0&&runtime.grounded&&!crouched&&
            !world.cutscene.playing&&!world.scriptedCharacterAnimations.count(0)&&
            !world.scriptedCharacterAnimations.count(1)) {
            ready=gPlayerAnimation.sampleRetailAnimationId(gPlayerModel,
                runtime.playerSprint.pose(vcs),runtime.playerSprint.poseTime(),points,error,0,
                &playerQueryBlend.boneFrames,ePedMotion::Idle,-1,
                runtime.playerSprint.poseWeight(),false,&playerQueryBlend.poseTransition,4.0f);
        } else ready=(crouched?
            sampleVcsCrouch(0,gPlayerAnimation,gPlayerModel,playerQueryBlend,points,error,false):
            sampleVcsScriptAssociation(0,gPlayerAnimation,gPlayerModel,playerQueryBlend,points,error,false)||
            gPlayerTurnBank.sampleLocomotion(runtime,gPlayerAnimation,gPlayerModel,
                gPlayerMotion,gAnimationTime,playerQueryBlend,points,error,false));
        if(ready&&PlayerBulletReactionActive(runtime))
            ready=gPlayerAnimation.layerHitReaction(gPlayerModel,runtime.playerBulletReaction,
                runtime.elapsed,playerQueryBlend,points,error,false);
        if(ready) {
            const CVector position{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
            std::array<float,16> standingFrame;
            const bool standingFrameReady=PlayerPoseWorldFrame(vcs,world,gPlayerModel,position,
                gPlayerHeading,1.8f,standingFrame);
            if(standingFrameReady)CaptureSwimmingLimbs(runtime.playerWater,
                gPlayerModel,playerQueryBlend.boneFrames,standingFrame);
            runtime.playerHeadValid=standingFrameReady&&PoseBoneWorldPoint(gPlayerModel,playerQueryBlend.boneFrames,
                5,standingFrame,runtime.playerHead);
            runtime.playerTorsoValid=standingFrameReady&&PoseBoneWorldPoint(gPlayerModel,playerQueryBlend.boneFrames,
                3,standingFrame,runtime.playerTorso);
            runtime.playerShoulderValid=standingFrameReady&&PoseBoneWorldPoint(gPlayerModel,playerQueryBlend.boneFrames,
                22,standingFrame,runtime.playerShoulder);
            runtime.playerMuzzleValid=standingFrameReady&&muzzle(gPlayerModel,playerQueryBlend,
                standingFrame,runtime.equippedWeapon,runtime.playerMuzzle);
        }
    }
    CaptureAmbientDriverAnchors(runtime,gNativeVehicles,gPedestrianAssets,
        gPedestrianAnimation,gAnimationTime);
    for(size_t index=0;index<runtime.pedestrians.size();++index) {
        auto& ped=runtime.pedestrians[index];
        ped.headValid=false;ped.torsoValid=false;ped.nativeRootValid=false;
        if(index>=gNativePedestrians.size()||index>=gPedestrianBlends.size()||
            ped.health<=0||ped.scriptHandle>=0||gPedestrianAssets.empty())continue;
        const auto& actor=gNativePedestrians[index];
        const auto& model=gPedestrianAssets[ped.model%gPedestrianAssets.size()].model;
        if(ped.serviceVehicleIdentity) {
            VehicleMatrix seat;
            if(!VcsServicePassengerFrame(runtime,gNativeVehicles,ped,seat))continue;
            ped.headValid=NativeRootPoseBoneWorldPoint(model,gPedestrianBlends[index].boneFrames,5,seat,ped.head);
            ped.torsoValid=NativeRootPoseBoneWorldPoint(model,gPedestrianBlends[index].boneFrames,3,seat,ped.torso);
            ped.nativeRoot={seat[12],seat[13],seat[14]};ped.nativeRootValid=true;
            continue;
        }
        std::array<float,16> standingFrame;
        if(!StandingPedWorldFrame(model,actor.position,actor.yaw,1.8f,standingFrame,1.0f))continue;
        const auto& display=gPedestrianBlends[index];
        const auto* frames=&display.boneFrames;
        CaptureSwimmingLimbs(ped.water,model,*frames,standingFrame);
        ped.headValid=PoseBoneWorldPoint(model,*frames,5,standingFrame,ped.head);
        ped.torsoValid=PoseBoneWorldPoint(model,*frames,3,standingFrame,ped.torso);
        ped.nativeRoot={standingFrame[12],standingFrame[13],standingFrame[14]};
        ped.nativeRootValid=true;
    }
    for(const auto& entry:world.missionCharacters) {
        const auto& character=entry.second;
        auto& combat=runtime.missionCombat[entry.first];combat.anchorsValid=false;combat.muzzleValid=false;
        combat.nativeRootValid=false;
        if(!character.alive||character.health<=0||!character.visible)continue;
        const auto asset=gMissionCharacterAssets.find(character.model);
        if(asset==gMissionCharacterAssets.end())continue;
        auto blend=gMissionCharacterBlends[entry.first];
        const int32_t nativeWeapon=character.currentWeapon;
        const auto selected=std::find_if(runtime.weapons.begin(),runtime.weapons.end(),
            [&](const auto& weapon){return weapon.nativeId==nativeWeapon;});
        combat.weapon=selected==runtime.weapons.end()?SIZE_MAX:size_t(selected-runtime.weapons.begin());
        combat.nativeWeapon=nativeWeapon;
        VehicleMatrix vehicleFrame{};
        std::string queryError;
        if(SampleMissionVehicleQueryPose(gPedestrianAnimation,asset->second.model,
            runtime,gNativeVehicles,entry.first,world.gameMilliseconds,blend,vehicleFrame,queryError)) {
            combat.anchorsValid=NativeRootPoseBoneWorldPoint(asset->second.model,
                blend.boneFrames,5,vehicleFrame,combat.head)&&
                NativeRootPoseBoneWorldPoint(asset->second.model,
                    blend.boneFrames,3,vehicleFrame,combat.torso);
            combat.nativeRoot={vehicleFrame[12],vehicleFrame[13],vehicleFrame[14]};
            combat.nativeRootValid=true;
            const auto oriented=VehicleMatrixProduct(vehicleFrame,
                ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(asset->second.model)));
            combat.muzzleValid=muzzle(asset->second.model,blend,oriented,combat.weapon,combat.muzzle);
            continue;
        }
        if(character.vehicle>=0&&!character.attached) {
            const auto car=world.missionVehicles.find(character.vehicle);
            if(car==world.missionVehicles.end()||car->second.deleted||car->second.spawnedSlot<0)continue;
            const size_t slot=size_t(car->second.spawnedSlot);
            if(slot>=runtime.vehicles.size()||slot>=gNativeVehicles.size())continue;
            const auto& vehicle=runtime.vehicles[slot];const auto& actor=gNativeVehicles[slot];
            const auto& definition=vehicle.nativeDefinition;
            if(definition.nativeType!=(6))continue;
            const auto task=world.characterVehicleTasks.find(entry.first);
            if(task!=world.characterVehicleTasks.end()&&task->second.animating)continue;
            const auto frame=VehicleOccupantFrame(definition,
                {actor.position.x,actor.position.y,actor.position.z},actor.yaw,definition.previewMinimumZ,
                vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                character.passengerSeat<0?0u:unsigned(character.passengerSeat+1),actor.water,
                vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
            auto options=gPedestrianAnimation.vehicleAnimationOptions(definition);
            options.seatRelative=true;options.passenger=character.passengerSeat>=0;
            options.rightHandSide=character.passengerSeat>=0&&(character.passengerSeat%2==0);
            options.boat=actor.water;
            options.elapsedSeconds=gAnimationTime;options.transition=&blend.poseTransition;
            SetDriverPose(options, vehicle);
            float exitFraction=0;
            if(character.behavior.leavingVehicleToDie) {
                const float duration=gPedestrianAnimation.vehicleActionDuration("exit",options,true);
                if(duration>0)exitFraction=float(world.gameMilliseconds-character.behavior.dyingExitStartedAt)*.001f/duration;
            }
            std::vector<CModelPoint> points;std::string error;
            if(!gPedestrianAnimation.sampleVehicleAction(asset->second.model,
                character.behavior.leavingVehicleToDie?"exit":"sit",exitFraction,options,points,error,nullptr,&blend.boneFrames))continue;
            combat.anchorsValid=NativeRootPoseBoneWorldPoint(asset->second.model,blend.boneFrames,5,frame,combat.head)&&
                NativeRootPoseBoneWorldPoint(asset->second.model,blend.boneFrames,3,frame,combat.torso);
            combat.nativeRoot={frame[12],frame[13],frame[14]};
            combat.nativeRootValid=std::isfinite(frame[12])&&std::isfinite(frame[13])&&std::isfinite(frame[14]);
            continue;
        }
        std::vector<CModelPoint> points;std::string error;
        const bool crouched=MissionTravelSpeed(character,blend)==0&&
            (character.crouch.active||character.crouch.poseFade.present);
        const int32_t group=world.vcsFollowerLocomotionGroup(character,character.animationGroup);
        if(!gPedestrianAnimation.selectLocomotionGroup(group,error)&&
            !gPedestrianAnimation.selectLocomotionGroup(0,error))continue;
        prepareVcsMissionWeaponPose(entry.first,asset->second,blend);
        const auto scriptMotion=MissionPedMotion(gPedestrianAnimation,character,vcs,blend);
        const auto fall=world.vcsPedFalls.find(entry.first);
        const auto airPose=VcsMissionAirPose(combat);
        const bool shotReaction=MissionBulletReactionOwnsMovement(runtime,entry.first);
        if(shotReaction) {blend.upperActive=false;blend.weaponAiming=false;blend.weaponAimBlend=0;}
        const bool surfacePose=SampleSurfaceSwimmingPose(gPedestrianAnimation,
            asset->second.model,combat.water,character.alive&&character.health>0,
            gAnimationTime,blend,points,error,false);
        const bool ready=surfacePose?true:combat.water.active?
            gPedestrianAnimation.sampleTree(asset->second.model,
                VcsPedWaterMotion(vcs,combat.water,character.movementSpeed),
                gAnimationTime,blend,points,error,false):fall!=world.vcsPedFalls.end()&&
                VehicleFallSupported(fall->second,vcs)?
            SampleVehicleFall(gPedestrianAnimation,asset->second.model,runtime,
                gNativeVehicles,fall->second,gDtzArchive.nativeWorld(),{character.x,character.y,character.z},
                character.heading+90,gAnimationTime,blend,points,error,false):
            shotReaction?gPedestrianAnimation.sampleRetailAnimationId(asset->second.model,
                combat.bulletReaction.animation,combat.bulletReaction.time(runtime.elapsed),points,error,
                0,&blend.boneFrames,ePedMotion::Idle,-1,1,false,&blend.poseTransition,
                combat.bulletReaction.blendRate()):
            airPose.animation>=0&&character.animationId<0?
            SampleVcsAirPose(gPedestrianAnimation,asset->second.model,airPose,
                gDtzArchive.nativeWorld(),{character.x,character.y,character.z},character.heading+90,
                combat.grounded,gAnimationTime,blend,points,error,false):
            crouched?sampleVcsCrouch(entry.first,gPedestrianAnimation,asset->second.model,
            blend,points,error,false):character.animationId>=0?
            gPedestrianAnimation.sampleScriptAnimation(asset->second.model,character.animationId,
                character.animationGroup,world.characterAnimationTime(entry.first,character.animationStartedAt),
                character.animationBlend,blend,points,error,false,scriptMotion,blend.locomotionPhase,
                character.vcsOpcodePartialGroup==character.animationGroup && character.vcsOpcodePartialAnimation==character.animationId):combat.contact.active()?
            gPedestrianAnimation.sampleRetailAnimationId(asset->second.model,combat.contact.animation,
                combat.contact.animationTime,points,error,0,&blend.boneFrames,
                scriptMotion,
                blend.locomotionPhase,combat.contact.weight(),false,&blend.poseTransition,8):
            gPedestrianAnimation.sampleTree(asset->second.model,
                scriptMotion,
                gAnimationTime,blend,points,error,false);
        if(!ready)continue;
        if(MissionBulletReactionActive(runtime,entry.first)&&
            !gPedestrianAnimation.layerHitReaction(asset->second.model,combat.bulletReaction,
                runtime.elapsed,blend,points,error,false))continue;
        if(character.attached) {
            std::array<float,16> root{};
            if(!VcsCharacterEntityFrame(world,entry.first,root))continue;
            const auto frame=VehicleMatrixProduct(root,ScriptObjectMatrix(
                0,0,0,0,0,90-PedModelForwardAngle(asset->second.model)));
            combat.nativeRoot={root[12],root[13],root[14]};
            combat.nativeRootValid=true;
            combat.anchorsValid=PoseBoneWorldPoint(asset->second.model,blend.boneFrames,5,frame,combat.head)&&
                PoseBoneWorldPoint(asset->second.model,blend.boneFrames,3,frame,combat.torso);
            combat.muzzleValid=muzzle(asset->second.model,blend,frame,combat.weapon,combat.muzzle);
            continue;
        }
        const CVector position{character.x,character.y,character.z};
        const float height=1.8f;
        std::array<float,16> standingFrame;
        if(!StandingPedWorldFrame(asset->second.model,position,character.heading+90.0f,height,standingFrame))continue;
        CaptureSwimmingLimbs(combat.water,asset->second.model,blend.boneFrames,standingFrame);
        combat.nativeRoot={standingFrame[12],standingFrame[13],standingFrame[14]};
        combat.nativeRootValid=true;
        combat.anchorsValid=PoseBoneWorldPoint(asset->second.model,blend.boneFrames,5,standingFrame,combat.head)&&
            PoseBoneWorldPoint(asset->second.model,blend.boneFrames,3,standingFrame,combat.torso);
        combat.muzzleValid=muzzle(asset->second.model,blend,standingFrame,combat.weapon,combat.muzzle);
    }
}

static void drawVcsScriptFailure(const std::string& diagnostic) {
    const auto size = ImGui::GetIO().DisplaySize;
    if (size.x <= 0 || size.y <= 0) return;
    const float margin = std::min(20.0f, std::min(size.x, size.y) * 0.05f);
    const float width = std::max(1.0f, std::min(680.0f, size.x - margin * 2));
    const float padding = std::min(12.0f, width * 0.04f);
    const float wrapWidth = std::max(1.0f, width - padding * 2);
    const std::string message = "Script stopped\n" + diagnostic;
    auto* font = ImGui::GetFont();
    const float fontSize = ImGui::GetFontSize();
    const auto textSize = font->CalcTextSizeA(fontSize, std::numeric_limits<float>::max(),
        wrapWidth, message.c_str());
    const float height = std::min(textSize.y + padding * 2, size.y - margin * 2);
    const ImVec2 minimum((size.x - width) * 0.5f,
        std::min(175.0f, std::max(margin, size.y - height - margin)));
    const ImVec2 maximum(minimum.x + width, minimum.y + height);
    auto* draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(minimum, maximum, IM_COL32(38, 12, 24, 245), 6.0f);
    draw->AddRect(minimum, maximum, IM_COL32(233, 79, 151, 255), 6.0f);
    draw->PushClipRect(minimum, maximum, true);
    draw->AddText(font, fontSize, ImVec2(minimum.x + padding, minimum.y + padding),
        IM_COL32(255, 235, 240, 255), message.c_str(), nullptr, wrapWidth);
    draw->PopClipRect();
}


