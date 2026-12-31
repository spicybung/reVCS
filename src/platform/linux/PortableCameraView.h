// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "GameSession.h"
#include "src/core/CameraFOV.h"
#include "src/core/CameraProjection.h"
#include "src/frontend/DisplaySettings.h"
#include "src/frontend/RetailScreen.h"

struct CPortableCameraView {
    CViewRectangle rectangle;
    CVector eye{}, target{}, up{0,0,1};
    float fieldOfView = 70;
    float nativeFieldOfView = 70;
    double nearClip = .1, farClip = 200;
    bool nativeCutscene = false, speedCamera = false, manualAim = false;
    CCamera lens;

    bool sphereVisible(const std::array<float,3>& point, float radius) const {
        const CVector center{point[0],point[1],point[2]};
        if (manualAim) return VcsCameraProjection::sphereVisible(lens,nativeFieldOfView,
            center,radius,float(nearClip),float(farClip),up);
        return CameraSphereVisible(lens,center,radius,float(rectangle.aspect()),
            float(nearClip),float(farClip),up);
    }

    bool screenPosition(const std::array<float,3>& point, std::array<float,2>& screen) const {
        return CameraScreenCoordinates(lens,{point[0],point[1],point[2]},float(rectangle.aspect()),screen,up);
    }
};

inline CPortableCameraView VcsPortableCameraView(CLinuxSession& session,
    int width, int height, eAspectRatio aspectRatio, float farClip) {
    const auto& env = session.environment;
    CPortableCameraView view;
    const int resolvedAspect = VcsRetailScreen::resolvedAspectMode(
        int(aspectRatio), session.active(), session.archive.isPsp());
    view.rectangle = FitView(width, height, eAspectRatio(resolvedAspect));
    const float aspect = float(view.rectangle.aspect());
    const bool croppedPs2Widescreen = VcsRetailScreen::hasNativePs2WidescreenCrop(
        int(aspectRatio), session.active(), session.archive.isPsp());
    const bool nativeManual = !env.camera.active && session.camera.manualAimActive;
    const bool nativeVehicle = !env.camera.active && session.camera.vehicleCameraActive;
    const bool nativeFollow = VcsCameraProjection::ps2FollowPed(session.vcs(),
        session.archive.isPsp(),env.camera.active,session.camera.manualAimActive,
        session.camera.aimLocked,session.camera.freeAimActive,session.camera.vehicleCameraActive);
    const float nativeHorizontal = VcsCameraFieldOfView(session.camera.fieldOfView,
        env.camera.vcsFieldOfViewOverride);
    const bool deathShot=session.camera.deathCameraActive;
    if (deathShot) {
        view.nativeFieldOfView=session.camera.fieldOfView;
        view.fieldOfView=float(VcsRetailScreen::ps2VerticalFieldOfView(
            view.nativeFieldOfView,aspect,croppedPs2Widescreen));
    } else if (nativeManual || nativeFollow || nativeVehicle) {
        view.nativeFieldOfView=nativeHorizontal;
        if (!VcsCameraProjection::verticalFieldOfView(nativeHorizontal,aspect,view.fieldOfView)) {
            session.mission.state = eMissionState::Fault;
            session.mission.diagnostic = "The camera field of view or screen proportions are invalid.";
            view.fieldOfView = 0;
            return view;
        }
    } else {
        const float calculated = env.camera.active ? env.camera.fieldOfView : session.camera.fieldOfView;
        const float defaultVertical = std::clamp(VcsCameraFieldOfView(calculated,
            env.camera.vcsFieldOfViewOverride), 5.f, 170.f);
        view.nativeFieldOfView=defaultVertical;
        const bool nativeVcsLock = !env.camera.active &&
            session.camera.nativeLockActive;
        view.fieldOfView = nativeVcsLock ? defaultVertical :
            float(VcsRetailScreen::ps2VerticalFieldOfView(
                defaultVertical, aspect, croppedPs2Widescreen));
    }
    const double nearClip = session.camera.vehicleCameraActive && !env.camera.active ?
        session.camera.vehicleNearClip : env.cameraNearClip;
    view.nearClip = deathShot ? DeathCameraNearClip(session.camera) : std::clamp(nearClip, .001, 50.0);
    view.farClip = farClip;
    auto& eye = view.eye;
    auto& target = view.target;
    auto& up = view.up;
    eye = session.camera.eye;
    target = session.camera.target;
    if(session.camera.vehicleCameraActive&&!env.camera.active)up=session.camera.vehicleUp;
    if (!session.camera.initialized) {
        eye = {session.playerPosition.x-4,session.playerPosition.y-6,session.playerPosition.z+3};
        target = {session.playerPosition.x,session.playerPosition.y,session.playerPosition.z+1};
    }
    if (!deathShot && env.camera.active && env.camera.positionSet && env.camera.targetSet) {
        if (session.camera.initialized) {
            eye = session.camera.eye;
            target = session.camera.target;
        } else {
            eye = {env.camera.x,env.camera.y,env.camera.z};
            target = {env.camera.targetX,env.camera.targetY,env.camera.targetZ};
        }
        up = {env.camera.upX,env.camera.upY,1+env.camera.upZ};
    }
    const float roll=deathShot?0.0f:env.camera.active?(env.camera.positionSet&&env.camera.targetSet?env.camera.roll:0.0f):
        (session.active()&&!session.paused?AdvancedSprintCameraRoll(session.runtime,session.camera,env):0.0f);
    if(std::isfinite(roll)&&roll!=0.0f) {
        const float dx=target.x-eye.x,dy=target.y-eye.y,dz=target.z-eye.z;
        const float span=std::hypot(dx,dy,dz);
        if (span>.00001f) {
            const CVector forward{dx/span,dy/span,dz/span};
            CVector right{forward.y*up.z-forward.z*up.y,
                forward.z*up.x-forward.x*up.z,forward.x*up.y-forward.y*up.x};
            const float rightLength=std::hypot(right.x,right.y,right.z);
            if (rightLength>.00001f) {
                right={right.x/rightLength,right.y/rightLength,right.z/rightLength};
                const CVector verticalUp{right.y*forward.z-right.z*forward.y,
                    right.z*forward.x-right.x*forward.z,right.x*forward.y-right.y*forward.x};
                const float angle=roll*VcsCameraProjection::DegreesToRadians;
                up={verticalUp.x*std::cos(angle)-right.x*std::sin(angle),
                    verticalUp.y*std::cos(angle)-right.y*std::sin(angle),
                    verticalUp.z*std::cos(angle)-right.z*std::sin(angle)};
            }
        }
    }
    view.nativeCutscene=env.cutscene.loaded&&(env.cutscene.playing||env.cutscene.finished)&&session.cutscene.scene().ready();
    const bool gameplayCamera=session.active()&&!session.paused&&!session.runtime.paused&&!session.runtime.pauseMenu&&
        !view.nativeCutscene;
    if(!deathShot&&gameplayCamera&&env.cameraShake.sampled&&env.cameraShake.sampledAt==env.gameMilliseconds) {
        const auto& shake=env.cameraShake.offset;
        eye.x+=shake[0];eye.y+=shake[1];eye.z+=shake[2];
        target.x+=shake[0];target.y+=shake[1];target.z+=shake[2];
    }
    view.speedCamera=gameplayCamera&&!env.camera.active&&!env.widescreen&&
        session.camera.vehicleCameraActive&&session.camera.vehicleMode>=0&&
        session.camera.vehicleMode<=3&&session.runtime.occupiedVehicle>=0;
    if(view.speedCamera) {
        const auto& shake=session.camera.speedEffects.shake;
        const auto& aimShift=session.camera.speedEffects.aimShift;
        eye.x+=shake.x;eye.y+=shake.y;eye.z+=shake.z;
        target.x+=shake.x+aimShift.x;target.y+=shake.y+aimShift.y;target.z+=shake.z+aimShift.z;
    }
    view.manualAim=nativeManual;
    view.lens=session.camera;
    view.lens.eye=eye;
    view.lens.target=target;
    view.lens.aimLocked=false;
    view.lens.fieldOfView=view.fieldOfView;
    view.lens.aspectRatio=aspect;
    return view;
}
