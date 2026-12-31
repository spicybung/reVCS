// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static bool PspFrontendActive() {
    return gDtzArchive.isPsp() && gDtzArchive.gameVariant() == eDtzGameVariant::Vcs;
}

static void ApplyPspFrontendDefaults() {
    gPspMenuSettings = {};
    gMissionEnvironment.controllerMode = gPspMenuSettings.controllerMode();
    gMusicVolume = CVcsPspMenuSettings::musicVolume / 127.0f;
    gSfxVolume = CVcsPspMenuSettings::sfxVolume / 127.0f;
    gInvertLook = true;
    gRuntime.hud = true;
    gMissionEnvironment.missionAudioSubtitleEnabled = false;
    gMissionEnvironment.radarDisplayMode = 0;
    gRadioStation = 0;
    gRuntime.radioEnabled = !gRadioStations.empty();
}

static void ResetPspFrontendSettings() {
    ApplyPspFrontendDefaults();
    RetailFrontendPreferences(true);
    startVcsPlayTestRadio();
}

static int PspCustomTrackState() {
    if (gUserTracks.empty()) return 2;
    return gRadioStation < gRadioStations.size() &&
        gRadioStations[gRadioStation].key == "usertracks" ? 1 : 0;
}

static int PspFrontendValue(const std::string& hook) {
    if (hook == "HOOK_BRIGHTNESS") return gPspMenuSettings.brightness;
    if (hook == "HOOK_PAD_SETUP") return gPspMenuSettings.padSetup;
    if (hook == "HOOK_PAD_VIEW_ONFOOT") return gPspMenuSettings.viewOnFoot;
    if (hook == "HOOK_PAD_SWAP_ANALOGUE_AND_DPAD") return gPspMenuSettings.swapAnalogueAndDpad;
    if (hook == "HOOK_PAD_INVERT_LOOK") return !gInvertLook;
    if (hook == "HOOK_RADAR_MODE") return gMissionEnvironment.radarDisplayMode == 3 ? 2 :
        int(gMissionEnvironment.radarDisplayMode == 1);
    if (hook == "HOOK_USE_CUSTOM_TRACKS") return PspCustomTrackState();
    return -1;
}

static bool SetPspFrontendValue(const std::string& hook, int value) {
    if (hook == "HOOK_BRIGHTNESS") gPspMenuSettings.brightness = std::clamp(value,128,384);
    else if (hook == "HOOK_PAD_SETUP") gPspMenuSettings.padSetup = int(value != 0);
    else if (hook == "HOOK_PAD_VIEW_ONFOOT") gPspMenuSettings.viewOnFoot = value != 0;
    else if (hook == "HOOK_PAD_SWAP_ANALOGUE_AND_DPAD") gPspMenuSettings.swapAnalogueAndDpad = value != 0;
    else if (hook == "HOOK_PAD_INVERT_LOOK") gInvertLook = value == 0;
    else if (hook == "HOOK_RADAR_MODE") gMissionEnvironment.radarDisplayMode = value == 2 ? 3 : value;
    else if (hook == "HOOK_USE_CUSTOM_TRACKS") {
        if (gUserTracks.empty()) return true;
        const bool enable = PspCustomTrackState() == 0;
        const auto found = std::find_if(gRadioStations.begin(),gRadioStations.end(),
            [](const auto& station) { return station.key == "usertracks"; });
        if (found == gRadioStations.end()) return true;
        gRadioStation = enable ? size_t(found - gRadioStations.begin()) : 0;
        gRuntime.radioEnabled = true;
        startVcsPlayTestRadio();
    } else return false;
    if (hook == "HOOK_PAD_SETUP" || hook == "HOOK_PAD_SWAP_ANALOGUE_AND_DPAD")
        gMissionEnvironment.controllerMode = gPspMenuSettings.controllerMode();
    return true;
}
