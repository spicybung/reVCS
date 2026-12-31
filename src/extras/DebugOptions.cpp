// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DebugGame.h"
#include "DebugLights.h"
#include "DebugGraphics.h"
#include "src/core/PadSelect.h"
#include "src/core/Camera.h"
#include "src/core/Clock.h"
#include "src/core/Environment.h"
#include "src/core/Game.h"
#include "src/core/Weather.h"
#include "src/control/RunningScript.h"
#include "src/streaming/DtzArchive.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

void AddHudOptions(CDebugMenu& menu);
void ResetHudOptions();
void AddDebugInfoOptions(CDebugMenu& menu, CDebugGame& game);

namespace {
bool fastWeather = false;
int extraColour = 0;
int cameraMode = 0;
bool captureCamera = true;
CVector cameraEye;
float cameraYaw = 0.f;
float cameraPitch = 0.f;
float cameraSpeed = 12.f;
float cameraFov = 70.f;
int menuFrame = -2;

void SetClock(CDebugGame& game, int hour, int minute)
{
    const float time = VcsSetClockHour((hour + 24) % 24, (minute + 60) % 60);
    game.runtime.clockHour = game.world.hour = time;
    game.runtime.clockProgress.reset(time);
    game.world.weatherState.interpolation = VcsClockFraction(ClockParts(time),
                                                                     game.world.vcsWeatherPsp);
}

void SetWeather(CDebugGame& game, bool previous, int direction)
{
    auto& state = game.world.weatherState;
    auto& type = previous ? state.previous : state.current;
    type = int16_t((type + direction + 8) % 8);
    state.rain = VcsWeather::rainFor(state.current);
    game.world.forcedWeather = state.current;
    game.world.weatherChanged = true;
    game.world.weatherRestoreRequested = false;
}

std::string Decimal(float number)
{
    char value[24];
    std::snprintf(value, sizeof(value), "%.1f", number);
    return value;
}

void AddGraphics(CDebugMenu& menu, CDebugGame& game)
{
    AddHudOptions(menu);
    auto& graphics = DebugGraphics;
    if (menu.Profile() == 2) {
        menu.AddToggle("Render", "Colour filter", graphics.filter);
        char intensity[16];
        std::snprintf(intensity, sizeof(intensity), "%.2f", graphics.intensity);
        menu.AddValue("Render", "Filter intensity", intensity, [&graphics](int d) {
            const int step = int(std::round(graphics.intensity * 20.f)) + d;
            graphics.intensity = std::clamp(step, 0, 200) * .05f;
        });
        menu.AddToggle("Render", "Blur", graphics.blur);
    }
    menu.AddToggle("Render", "Motion blur", graphics.motionBlur);
    if (game.active) {
        const int sway = int(std::round(game.world.drunkCameraIntensity * 20.f / 255.f));
        menu.AddValue("Render", "Drunkenness", std::to_string(sway * 5) + "%", [&game, sway](int d) {
            game.world.drunkCameraIntensity = uint8_t((std::clamp(sway + d, 0, 20) * 255 + 10) / 20);
        });
    }
    if (menu.Profile() == 4) {
        static const char* const modes[] = {"Neo", "Vertex colours", "Sun and sky"};
        const auto lighting = [&menu](const char* name, int& mode) {
            menu.AddValue("Render", name, modes[mode], [&mode](int d) { mode = (mode + d + 3) % 3; });
        };
        lighting("World lighting", graphics.world);
        lighting("Vehicle lighting", graphics.vehicle);
        menu.AddToggle("Render", "Light reflections", graphics.reflectLight);
        menu.AddToggle("Render", "Flip reflections", graphics.flipReflection);
        menu.AddToggle("Render", "Tint reflections with paint", graphics.paintReflection);
        menu.AddToggle("Render", "Show reflection map", graphics.showReflection);
        menu.AddToggle("Render", "Glass cars", graphics.glassCars);
        menu.AddToggle("Render", "Neo ped rim light", graphics.rimLight);
        menu.AddValue("Render", "Rim light strength", Decimal(graphics.rimStrength), [&graphics](int d) {
            const int step = int(std::round(graphics.rimStrength * 10.f)) + d;
            graphics.rimStrength = std::clamp(step, 0, 100) * .1f;
        });
    }
    AddLightOptions(menu, game);
}

void SetCamera(CDebugGame& game, int mode)
{
    cameraMode = mode;
    DebugRender.freeCam = mode != 0;
    DebugRender.enabled = true;
    captureCamera = true;
    if (!mode) {
        game.camera.initialized = false;
        game.camera.idle = {};
    }
}
}

void AddDebugOptions(CDebugMenu& menu, CDebugGame& game)
{
    menuFrame = ImGui::GetFrameCount();
    auto& settings = DebugRender;
    const auto toggle = [&](const char* name, bool& value, bool& changed) {
        menu.AddValue("Render", name, value ? "On" : "Off", [&value, &changed](int) {
            value = !value;
            changed = true;
        });
    };

    if (game.active) {
        const auto time = ClockParts(game.runtime.clockHour);
        const char* section = "Time & Weather";
        menu.AddValue(section, "Current hour", std::to_string(time.hour), [&game, time](int d) {
            SetClock(game, int(time.hour) + d, int(time.minute));
        });
        menu.AddValue(section, "Current minute", std::to_string(time.minute), [&game, time](int d) {
            SetClock(game, int(time.hour), int(time.minute) + d);
        });
        const auto& state = game.world.weatherState;
        menu.AddValue(section, "Old weather", NativeWeatherName(state.previous, true),
                      [&game](int d) { SetWeather(game, true, d); });
        menu.AddValue(section, "New weather", NativeWeatherName(state.current, true),
                      [&game](int d) { SetWeather(game, false, d); });
        menu.AddAction(section, "Resume normal weather", [&game] {
            game.world.forcedWeather = -1;
            fastWeather = false;
        });
        if (game.world.extraColor >= 0) extraColour = game.world.extraColor;
        menu.AddValue(section, "Extra colours", game.world.extraColor >= 0 ? "On" : "Off", [&game](int) {
            game.world.extraColor = game.world.extraColor < 0 ? extraColour : -1;
            game.world.extraColorFade = false;
        });
        menu.AddValue(section, "Extra colour", std::to_string(extraColour + 1), [&game](int d) {
            extraColour = (extraColour + d + 24) % 24;
            game.world.extraColor = extraColour;
            game.world.extraColorFade = false;
        });
        menu.AddValue(section, "Time scale", Decimal(settings.timeScale), [&settings](int d) {
            const auto tenths = std::clamp(int(std::round(10.f * settings.timeScale)) + d, 0, 100);
            settings.timeScale = tenths / 10.f;
        });
        menu.AddToggle(section, "Freeze clock", game.world.timeFrozen);
    }

    menu.AddToggle("Render", "Draw HUD", settings.hud);
    menu.AddValue("Render", "Brightness", std::to_string(settings.brightness), [&settings](int d) {
        settings.brightnessChanged = true;
        settings.brightness = std::clamp(settings.brightness + 16 * d, 0, 700);
    });
    toggle("Backface culling", settings.backfaceCulling, settings.cullingChanged);
    toggle("PS2 alpha test", settings.alphaTest, settings.alphaChanged);
    toggle("Frame limiter", settings.frameLimiter, settings.limitChanged);
    toggle("VSync", settings.vsync, settings.syncChanged);
    menu.AddValue("Render", "Max FPS", std::to_string(settings.maxFPS), [&settings](int d) {
        settings.limitChanged = settings.frameLimiter = true;
        settings.maxFPS = std::clamp(settings.maxFPS + d * (ImGui::GetIO().KeyShift ? 10 : 1), 1, 1000);
    });
    toggle("Motion trails", settings.trails, settings.trailsChanged);
    AddGraphics(menu, game);
    menu.AddAction("Render", "Reset display options", [&game, &menu] {
        ResetLightOptions();
        ResetHudOptions();
        DebugGraphics = {};
        DebugRender = {};
        fastWeather = false;
        if (cameraMode != 0) SetCamera(game, 0);
        menu.SetDefault(game.archive.isPsp());
    });

    menu.AddToggle("Debug Render", "Ped paths", settings.pedPaths);
    menu.AddToggle("Debug Render", "Car paths", settings.carPaths);
    menu.AddToggle("Debug Render", "Car path links", settings.carLinks);
    menu.AddToggle("Debug Render", "Collision lines", settings.collisionLines);
    menu.AddToggle("Debug Render", "Collision polygons", settings.collisionPolys);
    menu.AddToggle("Debug Render", "Roads", settings.roads);
    menu.AddToggle("Debug Render", "Buildings", settings.buildings);
    menu.AddToggle("Debug Render", "Big buildings", settings.bigBuildings);
    menu.AddToggle("Debug Render", "Objects", settings.objects);
    menu.AddToggle("Debug Render", "Fading objects", settings.fading);
    menu.AddToggle("Debug Render", "Peds", settings.peds);
    menu.AddToggle("Debug Render", "Vehicles", settings.vehicles);
    menu.AddToggle("Debug Render", "Boats", settings.boats);
    menu.AddToggle("Debug Render", "Water", settings.water);

    menu.AddToggle("Debug", "Version text", settings.version);
    menu.AddToggle("Debug", "Player and world info", settings.showDebug);
    menu.AddToggle("Debug", "Time bars", settings.timebars);
    menu.AddToggle("Debug", "Memory usage", settings.memory);
    AddDebugInfoOptions(menu, game);
    menu.AddToggle("Debug", "Pad 1 to pad 2", UseSecondPad);
    if (!game.active) return;

    menu.AddToggle("Cam", "Use mouse", settings.mouseCam);
    menu.AddValue("Cam", "Free cam", settings.freeCam ? "On" : "Off", [&game](int) {
        SetCamera(game, DebugRender.freeCam ? 0 : 1);
    });
    menu.AddToggle("Cam", "Show camera info", settings.cameraInfo);
    static constexpr const char* modes[] = {"Normal", "Free", "Overhead", "Follow"};
    menu.AddValue("Cam", "Cam mode", modes[cameraMode], [&game](int d) {
        SetCamera(game, (cameraMode + d + 4) % 4);
    });
    menu.AddValue("Cam", "Speed", Decimal(cameraSpeed), [](int d) {
        cameraSpeed = std::clamp(cameraSpeed + d * 2.f, 2.f, 120.f);
    });
    menu.AddValue("Cam", "Field of view", Decimal(cameraFov), [](int d) {
        cameraFov = std::clamp(cameraFov + 2.f * d, 20.f, 120.f);
    });
    menu.AddAction("Cam", "Normal", [&game] { SetCamera(game, 0); });
    menu.AddAction("Cam", "Reset camera", [&game] {
        SetCamera(game, 0);
        cameraSpeed = 12.f;
        cameraFov = 70.f;
        game.camera = {};
    });

    const auto speed = [&menu](const char* name, float scale) {
        menu.AddAction("Cheats", name, [scale] {
            DebugRender.enabled = true;
            DebugRender.timeScale = DebugRender.timeScale == scale ? 1.f : scale;
        });
    };
    speed("Fast time", 2.f);
    speed("Slow time", .5f);
    const auto weather = [&menu, &game](const char* name, eCheatAction action) {
        menu.AddAction("Cheats", name, [&menu, &game, action] {
            if (!ApplyCheat(game.runtime, action)) menu.Message("Weather cannot change right now.");
        });
    };
    weather("Sunny weather", eCheatAction::WeatherSunny);
    weather("Cloudy weather", eCheatAction::WeatherOvercast);
    weather("Rainy weather", eCheatAction::WeatherRainy);
    weather("Foggy weather", eCheatAction::WeatherFoggy);
    menu.AddToggle("Cheats", "Fast weather", fastWeather);
    menu.AddToggle("Cheats", "Only render wheels", settings.wheelsOnly);
}

void UpdateDebugWeather(CDebugGame& game)
{
    if (!game.active) {
        fastWeather = false;
        return;
    }
    if (!fastWeather) return;
    static double nextChange = 0;
    if (ImGui::GetTime() >= nextChange) {
        game.world.weatherState.previous = game.world.weatherState.current;
        SetWeather(game, false, 1);
        game.world.forcedWeather = -1;
        nextChange = ImGui::GetTime() + 5.0;
    }
}

void UpdateDebugCamera(CCamera& camera)
{
    if (!DebugRender.freeCam || !ImGui::GetCurrentContext()) return;
    if (!DebugRender.freeCam) return;
    if (captureCamera) {
        cameraEye = camera.eye;
        const float dx = camera.target.x - camera.eye.x, dy = camera.target.y - camera.eye.y;
        cameraYaw = std::atan2(dy, dx);
        cameraPitch = std::atan2(camera.target.z - camera.eye.z, std::hypot(dx, dy));
        captureCamera = false;
    }
    const auto& io = ImGui::GetIO();
    const float dt = std::clamp(io.DeltaTime, 0.f, .1f);
    const auto key = [](ImGuiKey k) { return float(ImGui::IsKeyDown(k)); };
    const bool moving = ImGui::GetFrameCount() > menuFrame + 1;
    if (moving) {
        cameraYaw += (key(ImGuiKey_LeftArrow) - key(ImGuiKey_RightArrow)) * dt * 1.7f;
        cameraPitch += (key(ImGuiKey_UpArrow) - key(ImGuiKey_DownArrow)) * dt * 1.7f;
        if (DebugRender.mouseCam) {
            cameraYaw -= io.MouseDelta.x * .003f;
            cameraPitch -= io.MouseDelta.y * .003f;
        }
        cameraPitch = std::clamp(cameraPitch, -1.54f, 1.54f);
    }
    const CVector front{std::cos(cameraPitch) * std::cos(cameraYaw),
                        std::cos(cameraPitch) * std::sin(cameraYaw), std::sin(cameraPitch)};
    if (cameraMode == 2) {
        cameraEye = {camera.target.x, camera.target.y - .1f, camera.target.z + 30.f};
    } else if (cameraMode == 3) {
        cameraEye = {camera.target.x - front.x * 9.f, camera.target.y - front.y * 9.f,
                     camera.target.z - front.z * 9.f};
    } else {
        if (moving) {
            const float step = dt * cameraSpeed * (io.KeyShift ? 3.f : 1.f);
            const float forward = step * (key(ImGuiKey_W) - key(ImGuiKey_S));
            const float side = step * (key(ImGuiKey_D) - key(ImGuiKey_A));
            cameraEye.x += forward * front.x + side * std::sin(cameraYaw);
            cameraEye.y += forward * front.y - side * std::cos(cameraYaw);
            cameraEye.z += forward * front.z + step * (key(ImGuiKey_E) - key(ImGuiKey_Q));
        }
        camera.target = {cameraEye.x + front.x, cameraEye.y + front.y, cameraEye.z + front.z};
    }
    camera.initialized = true;
    camera.eye = camera.stringEye = cameraEye;
    camera.fieldOfView = cameraFov;
    camera.vehicleCameraActive = false;
    camera.vehicleUp = {0, 0, 1};
}
