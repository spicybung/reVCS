// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void updateVcsCutsceneVideo() {
    if (!gCutscenePending.empty()) {
        const std::wstring path = std::move(gCutscenePending);
        gCutscenePending.clear();
        gCutsceneVideo.close();
        gCutsceneAudio.close();
        std::string error;
        if (gCutsceneVideo.loadFromFile(path, error) &&
            gCutsceneVideo.kind() == eMediaKind::Video) {
            gCutsceneActive = true;
            gCutsceneVideo.setPlaybackGain(gRuntime.sounds?gSfxVolume:0.0f);
            if (!gCutsceneVideo.play(error)) {
                gCutsceneVideo.close();
                gCutsceneAudio.close();
                gCutsceneActive = false;
                gCutsceneStatus = error.empty() ? "The requested cutscene video could not start." : error;
                if (gScmCutsceneVideoActive) {
                    gMissionVm.state = eMissionState::Unsupported;
                    gMissionVm.diagnostic = gCutsceneStatus;
                    gMissionEnvironment.cutscene.playing = false;
                    gScmCutsceneVideoActive = false;
                }
            }
        } else {
            gCutsceneActive = false;
            gCutsceneStatus = error.empty() ? "The requested cutscene video could not be read." : error;
            if (gScmCutsceneVideoActive) {
                gMissionVm.state = eMissionState::Unsupported;
                gMissionVm.diagnostic = gCutsceneStatus;
                gMissionEnvironment.cutscene.playing = false;
                gScmCutsceneVideoActive = false;
            }
        }
    }
    if(gCutsceneSkippingVideo&&!gNativeCutscene.skipping()) {
        gCutsceneVideo.close();gCutsceneAudio.close();
        gCutsceneActive=gScmCutsceneVideoActive=gCutsceneSkippingVideo=false;
    }
    if (gCutsceneActive&&!gCutsceneSkippingVideo) {
        std::string error;
        const auto audioError=gCutsceneVideo.radioPlaybackError();
        gCutsceneStatus=audioError.empty()?"Game video and audio":"Video audio: "+audioError;
        if (!gCutsceneVideo.tickVideo(error) || !gCutsceneVideo.isPlaying()) {
            gCutsceneVideo.close();
            gCutsceneAudio.close();
            gCutsceneActive = false;
            if (!error.empty()) {
                gCutsceneStatus = error;
                if (gScmCutsceneVideoActive) {
                    gMissionVm.state = eMissionState::Unsupported;
                    gMissionVm.diagnostic = "Cutscene video: " + error;
                    gMissionEnvironment.cutscene.playing = false;
                    gScmCutsceneVideoActive = false;
                }
            }
        }
    }
}
