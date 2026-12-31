// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "AudioManager.h"
#include "Version.h"
#include "src/debug/SimulationReport.h"
#include "src/vehicles/VehicleSiren.h"
#include "Language.h"
#include "Renderer.h"
#include "src/extras/debugmenu.h"
#include "src/extras/DebugGame.h"
#include "src/extras/DebugRender.h"
#include "LoadingPresentation.h"
#include "src/frontend/OpeningMovies.h"
#include "src/media/MoviePlayer.h"
#include "src/core/FileMgr.h"
#include "src/frontend/LoadingChapter.h"
#include "GameSession.h"
#include "src/core/GamePath.h"
#include "src/text/UnicodeFont.h"
#include "src/text/UIUtf8.h"
#include "src/weapons/Weapon.h"
#include "imgui.h"
#include "imgui_impl_opengl2.h"
#include "imgui_impl_sdl2.h"
#include <SDL.h>
#include <GL/gl.h>
#include <png.h>
#include "src/renderer/Gallery.h"
#include "src/core/UserDirectories.h"
#include "src/renderer/GameMenu.h"
#include "PortablePSPFrontend.h"
#include "src/control/scm/ScriptDebug.h"
#include "src/renderer/GraphicsQualityUI.h"
#include "src/renderer/ImguiViewport.h"
#include "src/renderer/FramePacing.h"
#include "src/renderer/VehicleInputUI.h"
#include "src/core/PCShoulderButtons.h"
#include "src/core/PCInput.h"
#include "src/core/BikeControls.h"
#include "Gamepad.h"
#include "src/core/RetailPCCamera.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
namespace {

std::filesystem::path linuxDocumentsDirectory() {
    const char* homeValue=std::getenv("HOME");
    if(!homeValue||!*homeValue)return {};
    const std::filesystem::path home=std::filesystem::u8path(homeValue);
    const char* configValue=std::getenv("XDG_CONFIG_HOME");
    const auto config=(configValue&&*configValue?std::filesystem::u8path(configValue):home/".config")/"user-dirs.dirs";
    std::ifstream file(config);
    std::string line;
    while(std::getline(file,line)) {
        const std::string prefix="XDG_DOCUMENTS_DIR=\"";
        if(line.rfind(prefix,0)!=0||line.size()<=prefix.size()||line.back()!='\"')continue;
        std::string value=line.substr(prefix.size(),line.size()-prefix.size()-1);
        if(value.rfind("$HOME",0)==0)value=home.u8string()+value.substr(5);
        const auto path=std::filesystem::u8path(value);
        if(path.is_absolute())return path;
    }
    return home/"Documents";
}

bool loadGalleryImage(const std::filesystem::path& path,int& width,int& height,
    std::vector<uint8_t>& pixels,std::string& error) {
    png_image image{};image.version=PNG_IMAGE_VERSION;
    if(!png_image_begin_read_from_file(&image,path.string().c_str())) {error=image.message;return false;}
    if(!image.width||!image.height||uint64_t(image.width)*image.height>67108864) {
        png_image_free(&image);error="Invalid photograph dimensions.";return false;
    }
    image.format=PNG_FORMAT_RGBA;
    pixels.resize(PNG_IMAGE_SIZE(image));
    if(!png_image_finish_read(&image,nullptr,pixels.data(),0,nullptr)) {
        error=image.message;png_image_free(&image);return false;
    }
    width=int(image.width);height=int(image.height);png_image_free(&image);error.clear();return true;
}

struct LaunchOptions {
    struct TimedCapture {
        double seconds = 0;
        std::filesystem::path path;
        bool saved = false;
    };
    std::filesystem::path game;
    std::filesystem::path capture;
    std::filesystem::path report;
    std::filesystem::path trace;
    std::vector<TimedCapture> captures;
    uint64_t frames = 0;
    double duration = 0;
    float fixedStep = 0;
    ePlayFrameMode frameMode = ePlayFrameMode::Fps60;
    bool frameModeExplicit=false,disableFrameLimiter=false;
    int width = 1280;
    int height = 800;
    bool fullScreen = true;
    bool playGame = false;
    bool audio = true;
    bool quitOnFault = false;
};

void printHelp() {
    std::cout << "Grand Theft Auto: Vice City Stories\n"
        "Usage: gta_vcs [--game] [PATH] [options]\n\n"
        "  --game PATH         Open a VCS folder, GAME.DTZ or GAME.BIN\n"
        "  --play-game         Start a new game without the main menu\n"
        "  --no-audio          Disable cutscene audio and sound effects\n"
        "  --windowed          Start with a resizable border\n"
        "  --width N           Window width (default 1280)\n"
        "  --height N          Window height (default 800)\n"
        "  --frames N          Close after N rendered frames\n"
        "  --duration N        Close after N seconds of the game clock\n"
        "  --fixed-step N      Advance N seconds per frame (0 uses real time)\n"
        "  --frame-mode MODE   30, 60, or 60-120 (60 FPS on a 120 Hz display)\n"
        "  --disable-frame-limiter  Allow more frames per second without changing game speed\n"
        "  --capture PATH      Save the final rendered frame as PNG\n"
        "  --capture-at N PATH Save a PNG at game second N\n"
        "  --report PATH       Write final game and renderer state as JSON\n"
        "  --trace PATH        Write frame, script, camera and audio state as JSONL\n"
        "  --quit-on-fault     Exit when a game script reports an error\n\n"
        "WASD or arrows move and drive. On bikes use W/S for throttle and brake, Up/Down for lean.\n"
        "I/J/K/L camera, Shift sprint, Left Alt walk.\n"
        "Use the right mouse button to aim, E to lock on, G or left mouse to fire, R to reload.\n"
        "On foot, Q cycles weapons and B recenters. In vehicles, Q/E aim left/right and R changes the radio station.\n"
        "Space jumps or applies the handbrake. F enters or exits a vehicle.\n"
        "Esc pauses.\n"
        "Alt+Enter switches between full screen and a bordered window.\n"
        "Shift+Enter opens or closes the shader menu.\n"
        "F12 saves a screenshot to the game's Gallery.\n";
}

LaunchOptions parseOptions(int argc, char** argv) {
    LaunchOptions options;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        const auto value = [&]() -> std::string {
            if (++index >= argc) throw std::runtime_error("Missing value for " + argument);
            return argv[index];
        };
        if (argument == "--game" || (!argument.empty() && argument.front() != '-')) {
            if (!options.game.empty())
                throw std::runtime_error("Choose one Vice City Stories folder or archive.");
            const auto path = argument == "--game" ? value() : argument;
            if (path.empty()) throw std::runtime_error("The game path is empty.");
            options.game = std::filesystem::u8path(path);
        }
        else if (argument == "--play-game") options.playGame = true;
        else if (argument == "--no-audio") options.audio = false;
        else if (argument == "--hide-ui") continue;
        else if (argument == "--quit-on-fault") options.quitOnFault = true;
        else if (argument == "--capture") options.capture = std::filesystem::u8path(value());
        else if (argument == "--report") options.report = std::filesystem::u8path(value());
        else if (argument == "--trace") options.trace = std::filesystem::u8path(value());
        else if (argument == "--capture-at") {
            LaunchOptions::TimedCapture capture;
            capture.seconds = std::stod(value());
            capture.path = std::filesystem::u8path(value());
            if (!std::isfinite(capture.seconds) || capture.seconds < 0 || capture.seconds > 86400)
                throw std::runtime_error("Capture time must be between 0 and 86400 seconds.");
            options.captures.push_back(std::move(capture));
        }
        else if (argument == "--frames") options.frames = std::stoull(value());
        else if (argument == "--duration") options.duration = std::stod(value());
        else if (argument == "--fixed-step") options.fixedStep = std::stof(value());
        else if (argument == "--frame-mode") {
            const auto mode=value();
            options.frameModeExplicit=true;
            if(mode=="30")options.frameMode=ePlayFrameMode::Fps30;
            else if(mode=="60")options.frameMode=ePlayFrameMode::Fps60;
            else if(mode=="60-120")options.frameMode=ePlayFrameMode::Fps60Hz120;
            else throw std::runtime_error("Frame mode must be 30, 60, or 60-120.");
        }
        else if (argument == "--disable-frame-limiter") options.disableFrameLimiter=true;
        else if (argument == "--windowed") options.fullScreen = false;
        else if (argument == "--width" || argument == "--height") {
            options.fullScreen = false;
            if (argument == "--width") options.width = std::stoi(value());
            else options.height = std::stoi(value());
        }
        else throw std::runtime_error("Unknown option: " + argument);
    }
    if (options.width < 320 || options.width > 8192 || options.height < 240 || options.height > 8192)
        throw std::runtime_error("Window dimensions are outside 320x240 to 8192x8192.");
    if (!std::isfinite(options.fixedStep) || options.fixedStep < 0 || options.fixedStep > 0.1f)
        throw std::runtime_error("The fixed frame step must be between 0 and 0.1 seconds.");
    if (!std::isfinite(options.duration) || options.duration < 0 || options.duration > 86400)
        throw std::runtime_error("Run duration must be between 0 and 86400 seconds.");
    return options;
}

const char* missionStateName(eMissionState state) {
    switch (state) {
    case eMissionState::Idle: return "idle";
    case eMissionState::Running: return "running";
    case eMissionState::Waiting: return "waiting";
    case eMissionState::Finished: return "finished";
    case eMissionState::Unsupported: return "unsupported";
    case eMissionState::Fault: return "fault";
    }
    return "unknown";
}

std::string jsonString(const std::string& value) {
    std::ostringstream result;
    result << '"';
    for (unsigned char character : value) {
        switch (character) {
        case '"': result << "\\\""; break;
        case '\\': result << "\\\\"; break;
        case '\n': result << "\\n"; break;
        case '\r': result << "\\r"; break;
        case '\t': result << "\\t"; break;
        default:
            if (character < 32)
                result << "\\u" << std::hex << std::setw(4) << std::setfill('0') << unsigned(character) << std::dec;
            else result << char(character);
            break;
        }
    }
    result << '"';
    return result.str();
}

bool captureFrame(const std::filesystem::path& path, int width, int height, std::string& error) {
    if (width <= 0 || height <= 0 || uint64_t(width) * uint64_t(height) > 67108864u) {
        error = "Could not take a picture because the view is empty or too large.";
        return false;
    }
    std::vector<uint8_t> pixels(size_t(width) * size_t(height) * 4);
    GLint alignment = 4;
    glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glPixelStorei(GL_PACK_ALIGNMENT, alignment);
    const size_t rowBytes = size_t(width) * 4;
    for (int row = 0; row < height / 2; ++row)
        for (size_t column = 0; column < rowBytes; ++column)
            std::swap(pixels[size_t(row) * rowBytes + column],
                pixels[size_t(height - row - 1) * rowBytes + column]);
    std::error_code filesystemError;
    if (!path.parent_path().empty())
        std::filesystem::create_directories(path.parent_path(), filesystemError);
    if (filesystemError) { error = filesystemError.message(); return false; }
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = png_uint_32(width);
    image.height = png_uint_32(height);
    image.format = PNG_FORMAT_RGBA;
    if (!png_image_write_to_file(&image, path.string().c_str(), 0, pixels.data(), 0, nullptr)) {
        error = image.message;
        png_image_free(&image);
        return false;
    }
    png_image_free(&image);
    error.clear();
    return true;
}

bool writeReport(const std::filesystem::path& path, const CLinuxSession& session,
    const CLinuxAudio& audio, uint64_t frames, double wallSeconds,
    const std::string& renderer, std::string& error) {
    std::error_code filesystemError;
    if (!path.parent_path().empty())
        std::filesystem::create_directories(path.parent_path(), filesystemError);
    if (filesystemError) { error = filesystemError.message(); return false; }
    std::ofstream output(path);
    if (!output) { error = "Could not open the report destination."; return false; }
    output << std::boolalpha << std::setprecision(9)
        << "{\n  \"version\": \"" REVCS_VERSION "\",\n"
        << "  \"source_id\": \"" REVCS_SOURCE_ID "\",\n"
        << "  \"platform\": \"Linux\",\n"
        << "  \"renderer\": " << jsonString(renderer) << ",\n"
        << "  \"rendered_frames\": " << frames << ",\n"
        << "  \"wall_runtime_seconds\": " << wallSeconds << ",\n"
        << "  \"average_render_fps\": " << (wallSeconds > 0 ? frames / wallSeconds : 0) << ",\n"
        << "  \"game_milliseconds\": " << session.environment.gameMilliseconds << ",\n"
        << "  \"simulation_frames\": " << session.environment.nativeFrameCounter << ",\n"
        << "  \"game_loaded\": " << session.loaded() << ",\n"
        << "  \"game_active\": " << session.active() << ",\n"
        << "  \"paused\": " << session.paused << ",\n"
        << "  \"game\": \"VCS\",\n"
        << "  \"status\": " << jsonString(session.status()) << ",\n"
        << "  \"script_state\": " << jsonString(missionStateName(session.mission.state)) << ",\n"
        << "  \"script_name\": " << jsonString(session.mission.scriptName) << ",\n"
        << "  \"script_diagnostic\": " << jsonString(session.mission.diagnostic) << ",\n"
        << "  \"script_pc\": " << session.mission.pc << ",\n"
        << "  \"script_instructions\": " << session.mission.instructions << ",\n"
        << "  \"program_status\": " << jsonString(session.program.status()) << ",\n"
        << "  \"background_script_errors\": [";
    bool firstError = true;
    for (const auto& diagnostic : session.program.threadErrors()) {
        if (!firstError) output << ',';
        firstError = false;
        output << jsonString(diagnostic);
    }
    output << "],\n";
    output << "  \"fade_alpha\": " << session.environment.fadeAlpha << ",\n"
        << "  \"cutscene\": " << jsonString(session.environment.cutscene.name) << ",\n"
        << "  \"cutscene_playing\": " << session.environment.cutscene.playing << ",\n"
        << "  \"cutscene_milliseconds\": " << session.environment.cutscene.elapsedMilliseconds << ",\n"
        << "  \"cutscene_actors\": " << session.cutscene.scene().actors().size() << ",\n"
        << "  \"mission_vehicle_count\": " << std::count_if(session.environment.missionVehicles.begin(),
            session.environment.missionVehicles.end(), [](const auto& item) { return !item.second.deleted; }) << ",\n"
        << "  \"vehicle_actor_slots\": " << session.vehicles.size() << ",\n"
        << "  \"mission_character_count\": " << session.environment.missionCharacters.size() << ",\n"
        << "  \"player_position\": [" << session.playerPosition.x << ", "
        << session.playerPosition.y << ", " << session.playerPosition.z << "],\n"
        << "  \"audio_enabled\": " << audio.isEnabled() << ",\n"
        << "  \"audio_playing\": " << audio.isPlaying() << ",\n"
        << "  \"audio_milliseconds\": " << audio.playbackMilliseconds() << ",\n"
        << "  \"radio_channel\": " << audio.currentRadioChannel(session.vcs(), session.archive.isPsp()) << ",\n"
        << "  \"radio_playing\": " << audio.radioIsPlaying() << ",\n"
        << "  \"radio_milliseconds\": " << audio.radioPlaybackMilliseconds() << ",\n"
        << "  \"audio_underruns\": " << audio.underrunCount() << ",\n"
        << "  \"maximum_audio_queue_bytes\": " << audio.maximumQueuedBytes() << ",\n"
        << "  \"audio_error\": " << jsonString(audio.missionError()) << ",\n"
        << "  \"audio_status\": " << jsonString(audio.status()) << "\n}\n";
    if (!output) { error = "Could not write the complete report."; return false; }
    return true;
}

void traceFrame(std::ostream& output, const CLinuxSession& session,
    const CLinuxAudio& audio, const CLinuxRenderer& renderer,
    uint64_t frame, float elapsed, const CSimulationStages& sample, const CFrameTraceStage& tick) {
    const auto& world = session.environment;
    const CVector camera = world.camera.active ?
        CVector{world.camera.x, world.camera.y, world.camera.z} : session.camera.eye;
    const CVector target = world.camera.active ?
        CVector{world.camera.targetX, world.camera.targetY, world.camera.targetZ} :
        session.camera.target;
    output << std::boolalpha << std::setprecision(9)
        << "{\"frame\":" << frame << ",\"game_ms\":" << world.gameMilliseconds
        << ",\"simulation_frame\":" << world.nativeFrameCounter
        << ",\"simulation_breakdown\":";
    if (tick.calls) WriteSimulationJson(output, sample, tick.milliseconds, jsonString);
    else output << "null";
    output << ",\"wall_frame_seconds\":" << elapsed
        << ",\"ps2_reflection_capture_ms\":" << renderer.ps2EnvironmentCaptureMilliseconds()
        << ",\"script\":" << jsonString(missionStateName(session.mission.state))
        << ",\"background_errors\":" << session.program.threadErrors().size()
        << ",\"pc\":" << session.mission.pc << ",\"mission\":" << session.program.activeMission()
        << ",\"fade\":" << world.fadeAlpha << ",\"cutscene\":" << jsonString(world.cutscene.name)
        << ",\"cutscene_playing\":" << world.cutscene.playing
        << ",\"cutscene_ms\":" << world.cutscene.elapsedMilliseconds
        << ",\"audio_ms\":" << audio.playbackMilliseconds()
        << ",\"audio_playing\":" << audio.isPlaying() << ",\"audio_underruns\":" << audio.underrunCount()
        << ",\"paused\":" << (session.paused || session.runtime.paused || session.runtime.pauseMenu)
        << ",\"audio_status\":" << jsonString(audio.status())
        << ",\"audio_error\":" << jsonString(audio.missionError())
        << ",\"radio_channel\":" << world.radioChannel << ",\"radio_position\":" << world.radioPosition
        << ",\"radio_playing\":" << audio.radioIsPlaying() << ",\"radio_ms\":" << audio.radioPlaybackMilliseconds()
        << ",\"player\":[" << session.playerPosition.x << ',' << session.playerPosition.y << ',' << session.playerPosition.z << ']'
        << ",\"player_control\":" << world.control << ",\"player_vehicle\":" << session.runtime.occupiedVehicle
        << ",\"player_aiming\":" << session.runtime.playerAiming
        << ",\"target_locked\":" << revcsHasTarget(session.runtime)
        << ",\"target_ped\":" << session.runtime.targetedPed
        << ",\"target_mission_kind\":" << int(world.playerTarget.kind)
        << ",\"target_mission_handle\":" << world.playerTarget.handle
        << ",\"manual_aim_mode\":" << session.runtime.manualAimMode
        << ",\"aim_direction_valid\":" << session.playerBlend.weaponAimDirectionValid
        << ",\"aim_yaw\":" << session.playerBlend.weaponAimYaw
        << ",\"aim_pitch\":" << session.playerBlend.weaponAimPitch
        << ",\"movement_speed\":" << session.playerBlend.measuredSpeed
        << ",\"movement_forward\":" << session.playerBlend.movementForward
        << ",\"movement_right\":" << session.playerBlend.movementRight
        << ",\"camera_active\":" << world.camera.active
        << ",\"camera\":[" << camera.x << ',' << camera.y << ',' << camera.z << ']'
        << ",\"target\":[" << target.x << ',' << target.y << ',' << target.z << ']'
        << ",\"status\":" << jsonString(session.status()) << ",\"vehicles\":[";
    bool first = true;
    for (const auto& [handle, vehicle] : world.missionVehicles) {
        if (!first) output << ',';
        first = false;
        output << "{\"handle\":" << handle << ",\"model\":" << vehicle.model
            << ",\"deleted\":" << vehicle.deleted << ",\"slot\":" << vehicle.spawnedSlot
            << ",\"position\":[" << vehicle.x << ',' << vehicle.y << ',' << vehicle.z << "]}";
    }
    output << "],\"render_stages_ms\":{";
    for(size_t stage=0;stage<CRenderPerformance::Count;++stage) {
        if(stage)output<<',';
        output<<jsonString(CRenderPerformance::names[stage])<<':'<<renderer.performance.milliseconds[stage];
    }
    output << "},\"mission_audio\":[";
    first = true;
    for (const auto& slot : world.audioSlots) {
        if (!first) output << ',';
        first = false;
        output << "{\"name\":" << jsonString(slot.name) << ",\"serial\":" << slot.serial
            << ",\"loaded\":" << slot.loaded << ",\"play\":" << slot.play
            << ",\"started\":" << slot.playbackStarted << ",\"finished\":" << slot.finished
            << ",\"duration_ms\":" << slot.durationMilliseconds << '}';
    }
    output << "]}\n" << std::flush;
}

void drawPresentation(const CLinuxSession& session, bool scriptFault) {
    if (!session.active() && !scriptFault) return;
    const auto& world = session.environment;
    const auto size = ImGui::GetIO().DisplaySize;
    // # Keep the script report visible during a fade.
    auto* draw = ImGui::GetBackgroundDrawList();
    if (world.widescreen) {
        const float bar = size.y * 0.12f;
        draw->AddRectFilled(ImVec2(0, 0), ImVec2(size.x, bar), IM_COL32_BLACK);
        draw->AddRectFilled(ImVec2(0, size.y - bar), size, IM_COL32_BLACK);
    }
    if (world.cutscene.playing) {
        if (const auto* subtitle = session.cutscene.scene().subtitleAt(world.cutscene.elapsedMilliseconds)) {
            float fontSize = std::max(16.0f, size.y / 36.0f);
            const float width = size.x * 0.82f;
            auto extent = ImGui::GetFont()->CalcTextSizeA(fontSize, width, width,
                subtitle->text.c_str());
            float top = size.y * 0.87f - extent.y;
            if (world.widescreen) {
                const float barHeight = size.y * 0.12f;
                const float padding = std::max(2.0f, size.y * 0.006f);
                const float availableHeight = std::max(1.0f, barHeight - padding * 2);
                for (unsigned pass = 0; pass < 4 && extent.y > availableHeight; ++pass) {
                    fontSize *= availableHeight / extent.y;
                    extent = ImGui::GetFont()->CalcTextSizeA(fontSize, width, width,
                        subtitle->text.c_str());
                }
                top = size.y - barHeight + (barHeight - extent.y) * 0.5f;
                draw->PushClipRect(ImVec2(0, size.y - barHeight), size, true);
            }
            const ImVec2 origin((size.x - extent.x) * 0.5f, top);
            draw->AddText(ImGui::GetFont(), fontSize, ImVec2(origin.x + 1, origin.y + 1),
                IM_COL32_BLACK, subtitle->text.c_str(), nullptr, width);
            draw->AddText(ImGui::GetFont(), fontSize, origin, IM_COL32_WHITE,
                subtitle->text.c_str(), nullptr, width);
            if (world.widescreen) draw->PopClipRect();
        }
    }
    if(!session.runtime.entryError.empty() &&
        session.runtime.elapsed < session.runtime.entryErrorUntil) {
        const auto size=ImGui::GetIO().DisplaySize;
        const auto extent=ImGui::CalcTextSize(session.runtime.entryError.c_str());
        const ImVec2 position((size.x-extent.x)*0.5f,size.y*0.78f);
        draw->AddText(ImVec2(position.x+1,position.y+1),IM_COL32_BLACK,session.runtime.entryError.c_str());
        draw->AddText(position,IM_COL32(255,190,190,255),session.runtime.entryError.c_str());
    }
    const float entryFade = std::clamp(session.runtime.entryFade, 0.0f, 1.0f);
    if (entryFade > 0) draw->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, int(entryFade * 255)));
    const auto fade=session.presentationFade();
    if (fade[3]) draw->AddRectFilled(ImVec2(0,0),size,IM_COL32(fade[0],fade[1],fade[2],fade[3]));
}

void drawScriptFailure(const CLinuxSession& session, const std::string& audioError = {}) {
    const std::string message = !audioError.empty() ? audioError : session.mission.state == eMissionState::Fault ||
        session.mission.state == eMissionState::Unsupported || session.program.threadErrors().empty() ?
        session.status() : *session.program.threadErrors().begin();
    const auto size = ImGui::GetIO().DisplaySize;
    const float width = std::min(660.0f, std::max(220.0f, size.x - 40.0f));
    const float fontSize = std::max(16.0f, size.y / 45.0f);
    const float inset = 20.0f;
    const float textWidth = width - inset * 2;
    const auto extent = ImGui::GetFont()->CalcTextSizeA(fontSize, textWidth, textWidth,
        message.c_str());
    const float height = extent.y + fontSize * 5.0f + inset * 2;
    const ImVec2 origin((size.x - width) * 0.5f, std::max(20.0f, (size.y - height) * 0.5f));
    auto* draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height), IM_COL32(28, 20, 27, 250), 8);
    draw->AddRect(origin, ImVec2(origin.x + width, origin.y + height), IM_COL32(231, 82, 151, 255), 8, 0, 2);
    draw->AddText(ImGui::GetFont(), fontSize * 1.2f, ImVec2(origin.x + inset, origin.y + inset),
        IM_COL32(255, 137, 184, 255), audioError.empty() ? "Game script stopped" : "Audio stopped");
    draw->AddText(ImGui::GetFont(), fontSize, ImVec2(origin.x + inset, origin.y + inset + fontSize * 2),
        IM_COL32_WHITE, message.c_str(), nullptr, textWidth);
    std::ostringstream detail;
    detail << "Script " << session.mission.scriptName << " | PC 0x" << std::hex << session.mission.pc
        << "\nPress F8 to open the script report.";
    draw->AddText(ImGui::GetFont(), fontSize * 0.85f,
        ImVec2(origin.x + inset, origin.y + inset + fontSize * 2.8f + extent.y),
        IM_COL32(204, 198, 207, 255), detail.str().c_str(), nullptr, textWidth);
}
}

int RunGame(int argc, char** argv) {
    std::cout.setf(std::ios::unitbuf);
    for (int index = 1; index < argc; ++index)
        if (std::string(argv[index]) == "--help" || std::string(argv[index]) == "-h") {
            printHelp();
            return 0;
        }
    LaunchOptions options;
    try {
        options = parseOptions(argc, argv);
        std::filesystem::path programDirectory;
        if (char* base = SDL_GetBasePath()) {
            programDirectory = std::filesystem::u8path(base);
            SDL_free(base);
        }
        options.game = FindGameArchive(options.game, programDirectory);
        if (options.game.empty())
            throw std::runtime_error("Choose a Vice City Stories folder, GAME.DTZ or GAME.BIN.");
    }
    catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 2;
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0) {
        std::cerr << "SDL initialization failed: " << SDL_GetError() << '\n';
        return 1;
    }
    if (options.audio && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        std::cerr << "Audio initialization failed: " << SDL_GetError() << '\n';
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_Window* window = SDL_CreateWindow(GameTitle,
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, options.width, options.height,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
        (options.fullScreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!window) {
        std::cerr << "Window creation failed: " << SDL_GetError() << '\n';
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(window, 320, 240);
    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context || SDL_GL_MakeCurrent(window, context) != 0) {
        std::cerr << "OpenGL context creation failed: " << SDL_GetError() << '\n';
        if (context) SDL_GL_DeleteContext(context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(0);
    const auto* rendererBytes = glGetString(GL_RENDERER);
    const std::string rendererName = rendererBytes ? reinterpret_cast<const char*>(rendererBytes) : "Unknown OpenGL renderer";
    std::cout << "reVCS " REVCS_VERSION " | " << rendererName << '\n';

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    InitializeUnicodeFont();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    ImGui::StyleColorsDark();
    auto& colors = ImGui::GetStyle().Colors;
    colors[ImGuiCol_Button] = ImVec4(0.51f, 0.10f, 0.30f, 1.0f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.70f, 0.16f, 0.42f, 1.0f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.80f, 0.20f, 0.48f, 1.0f);
    ImGui_ImplSDL2_InitForOpenGL(window, context);
    ImGui_ImplOpenGL2_Init();

    int exitCode = 0;
    {
        CLinuxSession session;
        CController gamepad;
        gamepad.select(eControllerMode::Gamepad);
        std::array<int,20> previousGamepad{};
        CLinuxRenderer renderer;
        CLinuxAudio audio;
        CLoadingPresentation loadingPresentation;
        COpeningMovies<CMoviePlayer> openingMovies;
        COpeningMovieSkipInput openingSkipInput;
        std::string openingDiagnostic;
        bool loadingAudioEnabled=options.audio;
        CGallery gallery;
        CGameMenu menu;
        CDebugMenu debugMenu;
        bool waitForDebugRelease = false;
        CDisplaySettings displaySettings;
        const auto documentsDirectory = linuxDocumentsDirectory();
        audio.setUserTracksRoot(documentsDirectory);
        std::string gamepadBindingsError;
        gamepad.loadBindings(GameUserDirectory(documentsDirectory),gamepadBindingsError);
        const auto languagePath=GameUserDirectory(documentsDirectory)/"language.cfg";
        LoadLinuxUiLanguage(languagePath);
        uint32_t lastGalleryPhoto=0;
        bool galleryCaptureRequested=false;
        std::string error;
        audio.setEnabled(options.audio);
        session.preloadWorldScene = [&](const std::array<float,3>& point, std::string& error) {
            return renderer.loadScene(session, point, error);
        };
        session.prepareCredits = [&](int32_t group,
            std::vector<CScriptWorld::CreditsLine>& lines,std::string& error) {
            return renderer.prepareCredits(session,group,lines,error);
        };
        session.cutsceneElapsedMilliseconds = [&](uint32_t milliseconds) {
            audio.synchronize(session);
            return audio.advance(milliseconds, session.paused || session.runtime.paused || session.runtime.pauseMenu);
        };
        session.currentRadioChannel = [&]() { return audio.currentRadioChannel(session.vcs(), session.archive.isPsp()); };
        session.currentRadioChannelPosition = [&](int32_t channel) {
            return audio.savedRadioChannelPosition(channel, session.archive.isPsp());
        };
        session.musicStreamPlaying = [&](int32_t stream) { return audio.musicStreamIsPlaying(stream); };
        session.musicStreamPositionMilliseconds = [&]() { return audio.scriptMusicPositionMilliseconds(); };
        session.playMissionTune = [&](int32_t stream,bool looping,std::string& error) {
            return audio.playMissionTune(session,stream,looping,error);
        };
        session.stopMissionTune = [&]() { audio.stopMissionTune(); };
        const bool settingsReady = displaySettings.load(GameUserDirectory(documentsDirectory),error);
        if(!options.frameModeExplicit)options.frameMode=displaySettings.frameMode;
        else displaySettings.frameMode=options.frameMode;
        if(options.disableFrameLimiter)displaySettings.disableFrameLimiter=true;
        renderer.aspectRatio = displaySettings.aspectRatio;
        renderer.graphicsQuality=displaySettings.graphicsQuality;
        renderer.trails=displaySettings.trails;
        std::string lastStatus;
        std::ofstream trace;
        if (!options.trace.empty()) {
            std::error_code pathError;
            if (!options.trace.parent_path().empty())
                std::filesystem::create_directories(options.trace.parent_path(), pathError);
            if (!pathError) trace.open(options.trace);
            if (pathError || !trace) {
                std::cerr << "Could not open the frame trace destination.\n";
                exitCode = 1;
            }
        }
        renderer.performance.enabled=trace.is_open();
        bool quit = false;
        const auto requestQuit = [&]() { quit = true; };
        uint64_t renderedFrames = 0;
        bool presentationDirty=true,presentationSynchronized=false;
        bool windowChangeRequested = false;
        bool altEnterHeld = false;
        const auto fullScreen = [&]() { return (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0; };
        const auto toggleWindow = [&]() {
            SDL_SetRelativeMouseMode(SDL_FALSE);
            if (SDL_SetWindowFullscreen(window, fullScreen() ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP) != 0) {
                std::cerr << "Could not switch window mode: " << SDL_GetError() << '\n';
                return;
            }
            presentationDirty = true;
        };
        const auto windowShortcut = [&](const SDL_Event& event) {
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                altEnterHeld = false;
            if (event.type != SDL_KEYDOWN && event.type != SDL_KEYUP) return false;
            if (event.key.keysym.sym != SDLK_RETURN && event.key.keysym.sym != SDLK_KP_ENTER) return false;
            if (event.type == SDL_KEYUP) {
                const bool consumed = altEnterHeld;
                altEnterHeld = false;
                return consumed;
            }
            if (!altEnterHeld && !(event.key.keysym.mod & KMOD_ALT)) return false;
            if (!event.key.repeat) toggleWindow();
            altEnterHeld = true;
            return true;
        };
        int presentationDisplay=-1;
        ePlayFrameMode presentationMode=ePlayFrameMode::Fps60;
        bool presentationUnlimited=false, presentationVsync=true;
        int presentationLimit=0;
        ePlayFrameMode simulationMode=options.frameMode;
        CSimulationCadence simulationCadence;
        bool pendingJump=false,pendingInteract=false,pendingFire=false,pendingAim=false;
        bool cameraCentreHeld=false,pendingCameraCentre=false;
        CPcActionButton qButton, eButton, rButton;
        int inputVehicle = -1;
        CVehicleInteractionButton vehicleButton;
        CVehicleSirenControls sirenControls;
        float pendingYaw=0,pendingPitch=0;
        std::array<int16_t,20> pendingButtons{};
        const auto prepareLoading = [&]() {
            if(!loadingPresentation.active())loadingAudioEnabled=audio.isEnabled();
            audio.setEnabled(false);
            simulationCadence.reset();
            SDL_SetRelativeMouseMode(SDL_FALSE);
        };
        const auto beginLoading = [&](const std::filesystem::path& path, bool vcs) {
            prepareLoading();
            loadingPresentation.start(path,vcs);
        };
        const auto beginOpening = [&]() {
            prepareLoading();
            loadingPresentation.startOpening();
        };
        const auto refreshLoadingChapter = [&]() {
            if(!loadingPresentation.active()||!session.active())return;
            const auto& globals=session.program.active()?
                session.program.persistentSaveGlobals():session.mission.globals;
            loadingPresentation.setChapter(
                ReadVcsLoadingChapter(session.script.rawBytes(),globals).value_or(1));
        };
        const auto cancelLoading = [&]() {
            loadingPresentation.cancel();
            audio.setEnabled(loadingAudioEnabled);
        };
        const auto skipHeld = [&]() {
            const auto* keys = SDL_GetKeyboardState(nullptr);
            return (!altEnterHeld && (keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER])) ||
                keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_ESCAPE] ||
                gamepad.state.down(12) || gamepad.state.down(16) || gamepad.state.down(17);
        };
        const auto drawLoadingFrame = [&](const char* stage) {
            SDL_Event loadingEvent;
            while(SDL_PollEvent(&loadingEvent)) {
                if (windowShortcut(loadingEvent)) continue;
                ImGui_ImplSDL2_ProcessEvent(&loadingEvent);
                if(loadingEvent.type==SDL_QUIT||(loadingEvent.type==SDL_WINDOWEVENT&&
                    loadingEvent.window.event==SDL_WINDOWEVENT_CLOSE))requestQuit();
                if(loadingEvent.type==SDL_DROPFILE)SDL_free(loadingEvent.drop.file);
            }
            if (quit) return;
            if (openingMovies.active()) {
                const Uint32 flags = SDL_GetWindowFlags(window);
                const bool headless = SDL_strcmp(SDL_GetCurrentVideoDriver(), "offscreen") == 0;
                const bool focused = headless || ((flags & SDL_WINDOW_INPUT_FOCUS) && !(flags & SDL_WINDOW_MINIMIZED));
                if (auto* movie = openingMovies.current()) movie->pause(!focused);
                gamepad.update(focused, false, false);
                if (!focused) {
                    openingSkipInput.consume();
                    SDL_Delay(20);
                    return;
                }
                if (openingSkipInput.controllerPressed(skipHeld())) openingMovies.skip();
                if (openingMovies.active()) openingMovies.tick(loadingAudioEnabled ? 1.0f : 0.0f);
                if (openingDiagnostic != openingMovies.status()) {
                    openingDiagnostic = openingMovies.status();
                    if (!openingDiagnostic.empty()) std::cerr << "Opening movies: " << openingDiagnostic << '\n';
                }
                if (!openingMovies.active()) {
                    openingSkipInput.finish();
                    return;
                }
            }
            int width=0,height=0;
            SDL_GL_GetDrawableSize(window,&width,&height);
            if(width<=0||height<=0) {SDL_Delay(20);return;}
            if(!loadingPresentation.beginFrame())return;
            ImGui_ImplOpenGL2_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
            glViewport(0,0,width,height);glDisable(GL_SCISSOR_TEST);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthMask(GL_TRUE);
            glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            if (openingMovies.active()) {
                auto* draw=ImGui::GetForegroundDrawList();
                draw->AddRectFilled(ImVec2(0,0),io.DisplaySize,IM_COL32_BLACK);
                const auto* movie=openingMovies.current();
                if(movie&&movie->texture()) {
                    const auto view=FitView(int(io.DisplaySize.x),int(io.DisplaySize.y),
                        renderer.aspectRatio);
                    const auto presentation=OpeningMoviePresentation(float(view.width),
                        float(view.height),openingMovies.currentDisplayAspect(movie->displayAspect()));
                    const auto& background=presentation.background;
                    const auto& foreground=presentation.foreground;
                    if(presentation.margins)draw->AddImage(ImTextureID(movie->texture()),
                        ImVec2(float(view.x),float(view.y)),
                        ImVec2(float(view.x+view.width),float(view.y+view.height)),
                        ImVec2(background.left,background.top),ImVec2(background.right,background.bottom),
                        IM_COL32(56,56,56,255));
                    draw->AddImage(ImTextureID(movie->texture()),
                        ImVec2(float(view.x)+foreground.left*view.width,
                            float(view.y)+foreground.top*view.height),
                        ImVec2(float(view.x)+foreground.right*view.width,
                            float(view.y)+foreground.bottom*view.height));
                }
            } else {
                loadingPresentation.draw(stage);
            }
            ImGui::Render();
            ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
            SDL_GL_SwapWindow(window);
            const auto* movie = openingMovies.current();
            const bool firstFrame = openingMovies.active() && (!movie || !movie->texture());
            SDL_Delay(firstFrame ? 1 : 8);
        };
        const auto openGame = [&](const std::filesystem::path& path, bool openingFrontend) {
            beginOpening();
            try {
                if (openingFrontend) {
                    audio.releaseOutput();
                    openingSkipInput.consume();
                    openingMovies.begin(FindOpeningMovies(path));
                    // # Put the first logo on screen before loading the city.
                    while (!quit && openingMovies.active() &&
                        (!openingMovies.current() || !openingMovies.current()->texture()))
                        drawLoadingFrame("Loading...");
                }
                if (quit) { cancelLoading(); return false; }
                auto opening = std::async(std::launch::async, [&, path]() {
                    return session.loadGame(path, error);
                });
                while (!quit && (openingMovies.active() ||
                    opening.wait_for(std::chrono::seconds(0)) != std::future_status::ready))
                    drawLoadingFrame("Loading...");
                if (!opening.get() || quit) { cancelLoading(); return false; }
                if (!openingFrontend) {
                    loadingPresentation.setProgress(.5f);
                    loadingPresentation.start(session.gameRoot(), session.vcs());
                }
                if (!session.archive.companionStatus().empty())
                    std::cout << "Archive: " << session.archive.companionStatus() << '\n';
                if (!openingFrontend || !openingSkipInput.blocksMenu()) drawLoadingFrame("Loading...");
                debugMenu.SetDefault(session.archive.isPsp());
                if(!renderer.initialize(session,debugMenu.Profile(),error)) {
                    cancelLoading();return false;
                }
                audio.setMode(session.archive.isPsp() ? eAudioMode::Psp : eAudioMode::Ps2);
                LoadPortablePspPreferences(session,displaySettings,
                    GameUserDirectory(documentsDirectory));
                if(!options.frameModeExplicit)options.frameMode=displaySettings.frameMode;
                else displaySettings.frameMode=options.frameMode;
                if(options.disableFrameLimiter)displaySettings.disableFrameLimiter=true;
                presentationDirty=true;
                renderer.aspectRatio=displaySettings.aspectRatio;
                renderer.graphicsQuality=displaySettings.graphicsQuality;
                renderer.trails=displaySettings.trails;
                session.runtime.hud=displaySettings.showHud;
                session.environment.missionAudioSubtitleEnabled=displaySettings.subtitles;
                if (openingFrontend) {
                    cancelLoading();
                    ImGui::SetWindowFocus(nullptr);
                } else {
                    loadingPresentation.ready();
                }
                return true;
            } catch(const std::exception& exception) {
                error=exception.what();cancelLoading();return false;
            }
        };
        if (!settingsReady || !openGame(options.game, !options.playGame) ||
            (options.playGame && !session.startGame(error))) {
            if (!quit) {
                std::cerr << error << '\n';
                exitCode = 1;
            }
        }
        refreshLoadingChapter();
        if (!session.active()) menu.showMain();
        const auto menuServices = [&]() {
            CGameMenuServices services;
            services.artwork = renderer.frontendAssets();
            services.loaded = session.hasGameData();
            const auto* mapHud=renderer.frontendAssets();
            if (session.active() &&
                mapHud && (mapHud->sprites.count("gta3_pause_map") ||
                    (mapHud->radarGrid>0 && mapHud->radarTileSize>0 && !mapHud->radarTiles.empty()))) {
                services.setMapActive = [&](bool active) { session.runtime.pauseMap = active; };
                services.updateMap = [&]() {
                    GameMenuUpdateMap(session.runtime.pauseMapZoom,session.runtime.pauseMapPanX,
                        session.runtime.pauseMapPanY,session.runtime.mapCollectibleLayer,
                        session.runtime.pauseMapWaypoint,
                        session.environment.invertedMap);
                };
            }
            services.frontendSound = [&](uint16_t event) {audio.playFrontendSound(session,event);};
            services.vcsVisualGlow = services.loaded;
            services.active = session.active() && session.isPlayingGame();
            services.title = GameTitle;
            services.canSave = session.canSaveGame(&services.saveRestriction);
            services.newGame = [&](std::string& failure) {
                audio.stop();
                if (session.active()) session.stopGame();
                beginLoading(session.gameRoot(),session.vcs());
                if (!session.startGame(failure)) {cancelLoading();return false;}
                session.runtime.hud=displaySettings.showHud;
                session.environment.missionAudioSubtitleEnabled=displaySettings.subtitles;
                refreshLoadingChapter();
                loadingPresentation.ready();
                session.paused = false;
                session.runtime.pauseMenu = false;
                ImGui::SetWindowFocus(nullptr);
                return true;
            };
            services.resume = [&]() {
                menu.close();
                session.paused = false;
                session.runtime.paused = false;
                session.runtime.pauseMenu = false;
                session.runtime.pauseMap = false;
                session.runtime.pauseOptions = false;
                ImGui::SetWindowFocus(nullptr);
            };
            services.returnToMain = [&]() {
                audio.stop(); session.stopGame();
            };
            services.exitGame = [&]() {
                menu.close();
                quit = true;
            };
            services.gallery = [&]() {
                gallery.open(GameUserDirectory(documentsDirectory));
            };
            services.slotExists = [&](int slot) { return session.hasGameSaveSlot(documentsDirectory,slot); };
            services.slotLabel = [](int) { return std::string("Saved game"); };
            services.loadGame = [&](int slot,std::string& failure) {
                audio.stop();
                beginLoading(session.gameRoot(),session.vcs());
                if (!session.loadGameSlot(documentsDirectory,slot,failure)) {cancelLoading();return false;}
                session.runtime.hud=displaySettings.showHud;
                session.environment.missionAudioSubtitleEnabled=displaySettings.subtitles;
                refreshLoadingChapter();
                loadingPresentation.ready();
                return true;
            };
            services.saveGame = [&](int slot,std::string& failure) {
                return session.saveGameSlot(documentsDirectory,slot,failure);
            };
            services.deleteGame = [&](int slot,std::string& failure) {
                return session.deleteGameSlot(documentsDirectory,slot,failure);
            };
            services.finishSaveMenu = [&]() {
                session.environment.saveMenuRequested = false;
                session.environment.saveGameFinished = true;
            };
            services.retailSettings.sections=PortableSettingsSections({},false);
            services.retailSettings.sourcePaths={session.gameRoot(),std::filesystem::path(session.archive.sourcePath())};
            services.retailSettings.inputEnabled=
                !loadingPresentation.active()&&!openingSkipInput.blocksMenu();
            const auto retailSettingValue=[&](const CFrontendElement& element) {
                const auto& hook=element.hook;
                if(hook=="HOOK_REVCS_GAME_AUDIO")return int(audio.isEnabled());
                if(hook=="HOOK_HUD_MODE")return int(displaySettings.showHud);
                if(hook=="HOOK_SHOW_SUBTITLES")return int(displaySettings.subtitles);
                if(hook=="HOOK_REVCS_ASPECT_RATIO")return int(displaySettings.aspectRatio);
                if(hook=="HOOK_TRAILS")return int(displaySettings.trails);
                if(hook=="HOOK_REVCS_FXAA")return int(displaySettings.graphicsQuality.fxaa);
                if(hook=="HOOK_REVCS_ANISOTROPY")return int(displaySettings.graphicsQuality.anisotropic16x);
                if(hook=="HOOK_REVCS_FRAME_MODE")return int(options.frameMode);
                if(hook=="HOOK_REVCS_FRAME_LIMITER")return int(displaySettings.disableFrameLimiter);
                return 0;
            };
            services.retailSettings.value=retailSettingValue;
            services.retailSettings.action=[&,retailSettingValue](const CFrontendAction& action,
                    const CFrontendElement& element) {
                int next=0;
                if(!RetailSettingsNextValue(action,element,retailSettingValue(element),next))return;
                const auto& hook=element.hook;
                bool saveDisplay=false;
                if(hook=="HOOK_REVCS_GAME_AUDIO") {
                    if(next&&!(SDL_WasInit(SDL_INIT_AUDIO)&SDL_INIT_AUDIO)&&SDL_InitSubSystem(SDL_INIT_AUDIO)!=0)
                        error=SDL_GetError();
                    else audio.setEnabled(next!=0);
                }else if(hook=="HOOK_HUD_MODE") {
                    displaySettings.showHud=next!=0;
                    session.runtime.hud=displaySettings.showHud;
                    saveDisplay=true;
                }else if(hook=="HOOK_SHOW_SUBTITLES") {
                    displaySettings.subtitles=next!=0;
                    session.environment.missionAudioSubtitleEnabled=displaySettings.subtitles;
                    saveDisplay=true;
                }else if(hook=="HOOK_REVCS_ASPECT_RATIO") {
                    displaySettings.aspectRatio=eAspectRatio(next);
                    renderer.aspectRatio=displaySettings.aspectRatio;
                    saveDisplay=true;
                }else if(hook=="HOOK_TRAILS") {
                    displaySettings.trails=next!=0;
                    renderer.trails=displaySettings.trails;
                    saveDisplay=true;
                }else if(hook=="HOOK_REVCS_FXAA"||hook=="HOOK_REVCS_ANISOTROPY") {
                    if(hook=="HOOK_REVCS_FXAA")displaySettings.graphicsQuality.fxaa=next!=0;
                    else displaySettings.graphicsQuality.anisotropic16x=next!=0;
                    renderer.graphicsQuality=displaySettings.graphicsQuality;
                    saveDisplay=true;
                }else if(hook=="HOOK_REVCS_FRAME_MODE") {
                    options.frameMode=ePlayFrameMode(next);
                    displaySettings.frameMode=options.frameMode;
                    presentationDirty=true;
                    saveDisplay=true;
                }else if(hook=="HOOK_REVCS_FRAME_LIMITER") {
                    displaySettings.disableFrameLimiter=next!=0;
                    presentationDirty=true;
                    saveDisplay=true;
                }
                if(saveDisplay)displaySettings.save(
                    GameUserDirectory(documentsDirectory),error);
            };
            services.retailSettings.status=[&]() {
                if(!error.empty())return error;
                if(displaySettings.graphicsQuality.fxaa&&!renderer.fxaaStatus().empty())return renderer.fxaaStatus();
                if(displaySettings.graphicsQuality.anisotropic16x&&renderer.maximumAnisotropy()<16.0f) {
                    if(renderer.maximumAnisotropy()<=1.0f)
                        return std::string("Sharper angled textures are not supported on this device.");
                    return std::string("This device supports texture filtering up to ")+
                        std::to_string(int(renderer.maximumAnisotropy()))+"x.";
                }
                return std::string{};
            };
            services.drawSettings = [&]() {
                if(ImGui::CollapsingHeader("Controller Setup")) {
                    ImGui::TextWrapped("Keyboard and connected gamepad controls are available during play.");
                    ImGui::TextWrapped("WASD move or drive | F enter or exit | Press F again to cancel entry | Esc pause");
                    ImGui::TextWrapped("Use the left stick to move and the right stick to control the camera.");
                }
                if(ImGui::CollapsingHeader("Audio Setup")) {
                    bool sound = audio.isEnabled();
                    if (ImGui::Checkbox(UiUtf8Id("Game audio").c_str(),&sound)) {
                        if (sound && !(SDL_WasInit(SDL_INIT_AUDIO)&SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO)!=0)
                            error = SDL_GetError();
                        else audio.setEnabled(sound);
                    }
                }
                if(ImGui::CollapsingHeader("Display Setup",ImGuiTreeNodeFlags_DefaultOpen)) {
                bool displayChanged=ImGui::Checkbox("HUD",&displaySettings.showHud);
                displayChanged|=ImGui::Checkbox("Subtitles",&displaySettings.subtitles);
                if(displayChanged) {
                    session.runtime.hud=displaySettings.showHud;
                    session.environment.missionAudioSubtitleEnabled=displaySettings.subtitles;
                    displaySettings.save(GameUserDirectory(documentsDirectory),error);
                }
                int aspect = int(displaySettings.aspectRatio);
                ImGui::TextUnformatted(UiUtf8("Aspect ratio").c_str());
                ImGui::SetNextItemWidth(-1);
                if (ImGui::Combo("##AspectRatio",&aspect,AspectRatioNames,5)) {
                    displaySettings.aspectRatio = eAspectRatio(aspect);
                    renderer.aspectRatio = displaySettings.aspectRatio;
                    displaySettings.save(GameUserDirectory(documentsDirectory),error);
                }
                ImGui::TextWrapped("The view fits inside the window. Black bars preserve the selected shape.");
                bool graphicsChanged=ImGui::Checkbox("Motion trails",&displaySettings.trails);
                graphicsChanged|=VcsDrawGraphicsAdvancedOptions(displaySettings.graphicsQuality,
                    renderer.maximumAnisotropy(),renderer.graphicsQualityApplies(),renderer.fxaaStatus());
                if(graphicsChanged) {
                    renderer.graphicsQuality=displaySettings.graphicsQuality;
                    renderer.trails=displaySettings.trails;
                    displaySettings.save(GameUserDirectory(documentsDirectory),error);
                }
                }
                if(ImGui::CollapsingHeader("Advanced")) {
                const char* frameModes[]={"30 FPS","60 FPS","60 FPS + 120 Hz"};
                int frameMode=int(options.frameMode);
                ImGui::SetNextItemWidth(-1);
                if(ImGui::Combo("Frame rate",&frameMode,frameModes,3)) {
                    options.frameMode=ePlayFrameMode(frameMode);
                    displaySettings.frameMode=options.frameMode;
                    displaySettings.save(GameUserDirectory(documentsDirectory),error);
                    presentationDirty=true;
                }
                if(ImGui::Checkbox(UiUtf8Id("Disable Frame Limiter").c_str(),&displaySettings.disableFrameLimiter)) {
                    displaySettings.save(GameUserDirectory(documentsDirectory),error);
                    presentationDirty=true;
                }
                if(ImGui::IsItemHovered())ImGui::SetTooltip(
                    "Allow more frames per second. Gameplay keeps its selected speed.");
                }
                if (!error.empty()) ImGui::TextWrapped("%s",error.c_str());
            };
            BindPortablePspMenu(services,session,audio,displaySettings,
                GameUserDirectory(documentsDirectory),error);
            return services;
        };
        if (exitCode) quit = true;
        auto previousTime = std::chrono::steady_clock::now();
        const auto startedAt = previousTime;
        double nextPresentation=0;
        while (!quit) {
            if (inputVehicle != session.runtime.occupiedVehicle) {
                qButton.suspend();
                eButton.suspend();
                rButton.suspend();
                inputVehicle = session.runtime.occupiedVehicle;
            }
            bool jumpPressed = false;
            bool interactPressed = false;
            bool debugInput = debugMenu.IsOpen() || waitForDebugRelease;
            const bool freeCamera = DebugRender.enabled && DebugRender.freeCam && session.active();
            const bool startingGame = loadingPresentation.active() || openingSkipInput.blocksMenu();
            if (windowChangeRequested) {
                toggleWindow();
                windowChangeRequested = false;
            }
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (windowShortcut(event)) continue;
                // # Keep Shift+Enter out of both menus and the game.
                const bool enter = event.type == SDL_KEYDOWN &&
                    (event.key.keysym.sym == SDLK_RETURN || event.key.keysym.sym == SDLK_KP_ENTER);
                if (enter && !startingGame && (event.key.keysym.mod & KMOD_SHIFT)) {
                    if (!event.key.repeat) {
                        debugMenu.Toggle();
                        debugInput = true;
                        SDL_SetRelativeMouseMode(SDL_FALSE);
                    }
                    continue;
                }
                if (debugInput && enter && event.key.repeat) continue;
                ImGui_ImplSDL2_ProcessEvent(&event);
                if(event.type==SDL_KEYDOWN||
                    (event.type==SDL_MOUSEBUTTONDOWN&&event.button.which!=SDL_TOUCH_MOUSEID))
                    renderer.helpBindings.keyboard=true;
                else if(event.type==SDL_CONTROLLERBUTTONDOWN||
                    (event.type==SDL_CONTROLLERAXISMOTION&&std::abs(int(event.caxis.value))>12000))
                    renderer.helpBindings.keyboard=false;
                if(event.type==SDL_WINDOWEVENT&&event.window.event==SDL_WINDOWEVENT_FOCUS_LOST) {
                    interactPressed=pendingInteract=false;
                    vehicleButton.held=true;
                    qButton.suspend();
                    eButton.suspend();
                    rButton.suspend();
                }
                if(event.type==SDL_DISPLAYEVENT||(event.type==SDL_WINDOWEVENT&&
                    event.window.event==SDL_WINDOWEVENT_DISPLAY_CHANGED))presentationDirty=true;
                if(startingGame || debugInput || freeCamera) {
                    if(event.type==SDL_QUIT||(event.type==SDL_WINDOWEVENT&&
                        event.window.event==SDL_WINDOWEVENT_CLOSE))requestQuit();
                    if(event.type==SDL_DROPFILE)SDL_free(event.drop.file);
                    if (freeCamera && !debugInput && !startingGame && event.type == SDL_KEYDOWN &&
                        !event.key.repeat && event.key.keysym.sym == SDLK_F12)
                        galleryCaptureRequested = true;
                    continue;
                }
                if (event.type == SDL_QUIT) requestQuit();
                if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE)
                    requestQuit();
                if (event.type==SDL_CONTROLLERBUTTONDOWN && session.active() && !session.paused &&
                    !menu.open() && !io.WantTextInput && !io.WantCaptureKeyboard &&
                    gamepad.isVehicleInteractionButton(event.cbutton)) interactPressed=true;
                if (event.type == SDL_KEYDOWN && !event.key.repeat && !io.WantTextInput) {
                    if(event.key.keysym.sym==SDLK_F12&&session.active())galleryCaptureRequested=true;
                    if(session.active()&&!menu.open()&&!session.paused&&session.environment.cutscene.playing&&!io.WantCaptureKeyboard&&
                        (event.key.keysym.sym==SDLK_ESCAPE||event.key.keysym.sym==SDLK_RETURN||event.key.keysym.sym==SDLK_SPACE)) {
                        session.requestCutsceneSkip();
                        audio.synchronize(session);
                        continue;
                    }
                    if (event.key.keysym.sym == SDLK_ESCAPE) {
                        if (ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId)) continue;
                        if (menu.open()) menu.back(menuServices());
                        else if (session.active() && !session.environment.pauseMenuDisabled &&
                            (!session.environment.widescreen || session.environment.allowPauseInWidescreen)) {
                            menu.showPause(); session.paused = true; session.runtime.pauseMenu = true;
                        } else if (!session.active()) menu.showMain();
                        continue;
                    }
                    if (!GameplayUiKeyboardBlocked() && !session.paused &&
                            (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) {
                        if (event.key.keysym.sym == SDLK_SPACE && session.runtime.occupiedVehicle < 0) jumpPressed = true;
                        if (event.key.keysym.sym == SDLK_f) interactPressed = true;
                        if (session.active() && !menu.open() && !session.environment.cutscene.playing) {
                            const bool inVehicle = session.runtime.occupiedVehicle >= 0;
                            const auto scan = event.key.keysym.scancode;
                            if (scan == SDL_SCANCODE_Q) qButton.press();
                            else if (scan == SDL_SCANCODE_E && inVehicle) eButton.press();
                            else if (scan == SDL_SCANCODE_R) rButton.press();
                            else if (inVehicle && event.key.keysym.sym == SDLK_RIGHTBRACKET) audio.cycleRadio(session, 1);
                            else if (inVehicle && event.key.keysym.sym == SDLK_LEFTBRACKET) audio.cycleRadio(session, -1);
                        }
                    }
                }
                if (event.type == SDL_DROPFILE) SDL_free(event.drop.file);
                if (event.type == SDL_CONTROLLERBUTTONDOWN && event.cbutton.button == SDL_CONTROLLER_BUTTON_START && session.active()) {
                    if (menu.open()) menu.back(menuServices());
                    else if (!session.environment.pauseMenuDisabled &&
                        (!session.environment.widescreen || session.environment.allowPauseInWidescreen)) {
                        menu.showPause(); session.paused = true; session.runtime.pauseMenu = true;
                    }
                }
                if (event.type == SDL_CONTROLLERBUTTONDOWN && event.cbutton.button == SDL_CONTROLLER_BUTTON_B && menu.open() &&
                    !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId))
                    menu.back(menuServices());
            }
            const auto now = std::chrono::steady_clock::now();
            const float elapsed = std::chrono::duration<float>(now - previousTime).count();
            previousTime = now;
            const float seconds = options.fixedStep > 0 ? options.fixedStep : std::clamp(elapsed, 0.0f, 0.1f);
            ImGui_ImplOpenGL2_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
            CSimulationStages simulationSample;
            CFrameTraceStage simulationTick;
            ImGui::BeginDisabled(startingGame);
            if (session.active() && menu.mainContext()) menu.close();
            if (!startingGame && session.active() && session.environment.saveMenuRequested) {
                session.environment.saveMenuRequested = false;
                session.paused = true; session.runtime.pauseMenu = true;
                menu.showSave(true);
            }
            if (!startingGame && menu.open() && session.active()) {
                session.paused = true; session.runtime.pauseMenu = true;
            }
            if (!startingGame && !menu.open() && session.active() && session.paused && error.empty())
                menu.showPause();

            if (!error.empty()) {
                std::cerr<<error<<'\n';
                error.clear();
            }
            if (!debugInput) {
                if (!startingGame) menu.draw(menuServices());
                gallery.draw(loadGalleryImage);
            }
            ImGui::EndDisabled();
            refreshLoadingChapter();
            const bool wasLoading=loadingPresentation.active();
            const bool scenePending = !session.scenePresentationReady() && !ScmDebugger.paused &&
                session.program.threadErrors().empty();
            const bool loadingFrame=loadingPresentation.beginFrame(scenePending);
            const bool advanceScene=!loadingFrame || loadingPresentation.preparingScene();
            if (wasLoading && advanceScene) audio.setEnabled(loadingAudioEnabled);

            CPadState playerInput;
            CCameraInput cameraInput;
            bool aimHeld = false;
            bool fireHeld = false;
            int pendingPspWeaponCycle = 0;
            CPspCameraInput pspCamera;
            bool captureAimMouse = false;
            const bool mouseWasCaptured=SDL_GetRelativeMouseMode()==SDL_TRUE;
            std::array<int16_t,20> missionPad{};
            const Uint8* keyboard = SDL_GetKeyboardState(nullptr);
            const bool inputEnabled = !debugInput && !freeCamera &&
                (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) &&
                !GameplayUiKeyboardBlocked() &&
                !session.paused&&!loadingFrame&&!openingSkipInput.blocksMenu();
            const bool gamepadGameplayEnabled=inputEnabled&&!menu.open();
            cameraInput.suspended=!gamepadGameplayEnabled;
            cameraInput.activity=gamepadGameplayEnabled&&
                (std::any_of(keyboard,keyboard+SDL_NUM_SCANCODES,[](Uint8 key){return key!=0;})||
                 SDL_GetMouseState(nullptr,nullptr)!=0);
            const Uint32 windowFlags = SDL_GetWindowFlags(window);
            const bool focused = (windowFlags & SDL_WINDOW_INPUT_FOCUS) && !(windowFlags & SDL_WINDOW_MINIMIZED);
            gamepad.update(gamepadGameplayEnabled || (openingSkipInput.blocksMenu() && focused), false, false);
            if (openingSkipInput.blocksMenu() && focused) openingSkipInput.controllerPressed(skipHeld());
            const bool pspGamepadControls = session.archive.isPsp();
            ConfigureLinuxPspGamepad(gamepad.state, pspGamepadControls,
                gamepadGameplayEnabled, session.pspPreferences);
            const bool emulatorKeys = gamepad.mode == eControllerMode::Pcsx2 ||
                gamepad.mode == eControllerMode::Ppsspp;
            const bool arrowMovement = gamepadGameplayEnabled && !emulatorKeys;
            const bool moveLeft = keyboard[SDL_SCANCODE_A] || (arrowMovement && keyboard[SDL_SCANCODE_LEFT]);
            const bool moveRight = keyboard[SDL_SCANCODE_D] || (arrowMovement && keyboard[SDL_SCANCODE_RIGHT]);
            const bool moveUp = arrowMovement && keyboard[SDL_SCANCODE_UP];
            const bool moveDown = arrowMovement && keyboard[SDL_SCANCODE_DOWN];
            if (inputEnabled) {
                const bool driving=session.runtime.occupiedVehicle>=0||session.environment.remoteVehicle>=0||
                    session.environment.remoteControl.vehicle>=0;
                const auto movementKeys=PcMovementKeys(driving,
                    ControlledVehicleIsMotorcycle(session.runtime),
                    keyboard[SDL_SCANCODE_W],keyboard[SDL_SCANCODE_S],
                    moveUp,moveDown,
                    keyboard[SDL_SCANCODE_KP_9],keyboard[SDL_SCANCODE_KP_6]);
                playerInput.forward = movementKeys.forward;
                playerInput.backward = movementKeys.backward;
                playerInput.left = moveLeft;
                playerInput.right = moveRight;
                playerInput.running = !keyboard[SDL_SCANCODE_LALT];
                playerInput.sprinting = keyboard[SDL_SCANCODE_LSHIFT] && playerInput.running;
                playerInput.handbrake = keyboard[SDL_SCANCODE_SPACE];
                playerInput.bikeLean=movementKeys.bikeLean;
                cameraInput.up = keyboard[SDL_SCANCODE_I];
                cameraInput.down = keyboard[SDL_SCANCODE_K];
                cameraInput.left = keyboard[SDL_SCANCODE_J];
                cameraInput.right = keyboard[SDL_SCANCODE_L];
                int mouseX = 0, mouseY = 0;
                const Uint32 mouse = SDL_GetMouseState(&mouseX, &mouseY);
                const auto inputView = FitView(int(io.DisplaySize.x),int(io.DisplaySize.y),renderer.aspectRatio);
                const bool mouseInView = mouseWasCaptured||inputView.contains(float(mouseX),float(mouseY));
                const bool gameMouse=mouseInView&&(!io.WantCaptureMouse||mouseWasCaptured);
                aimHeld = !driving&&keyboard[SDL_SCANCODE_E];
                fireHeld = keyboard[SDL_SCANCODE_G] ||
                    (gameMouse && (mouse & SDL_BUTTON(SDL_BUTTON_LEFT)));
                cameraInput.freeAim=!driving&&(aimHeld||(gameMouse&&(mouse&SDL_BUTTON(SDL_BUTTON_RIGHT))));
                captureAimMouse=(!DebugRender.enabled || DebugRender.mouseCam) &&
                    cameraInput.freeAim&&session.active()&&session.environment.control&&
                    session.environment.cameraControlEnabled&&!session.environment.camera.active&&
                    !session.environment.cutscene.playing&&session.runtime.health>0;
                if(captureAimMouse) {
                    int relativeX=0,relativeY=0;
                    if(!mouseWasCaptured) {
                        SDL_SetRelativeMouseMode(SDL_TRUE);
                        SDL_GetRelativeMouseState(&relativeX,&relativeY);
                    } else {
                        SDL_GetRelativeMouseState(&relativeX,&relativeY);
                        cameraInput.yawDelta=-float(relativeX)*.16f;
                        cameraInput.pitchDelta=float(relativeY)*.16f;
                    }
                }
                const auto axis=[](bool negative,bool positive) {
                    return int16_t(128*(int(positive)-int(negative)));
                };
                missionPad[0]=axis(moveLeft,moveRight);
                missionPad[1]=movementKeys.nativeVertical;
                missionPad[2]=axis(cameraInput.left,cameraInput.right);
                missionPad[3]=axis(cameraInput.up,cameraInput.down);
                const auto shoulders=PcShoulderButtons(driving,keyboard[SDL_SCANCODE_Q],
                    keyboard[SDL_SCANCODE_E],keyboard[SDL_SCANCODE_R],keyboard[SDL_SCANCODE_Z],
                    keyboard[SDL_SCANCODE_C],keyboard[SDL_SCANCODE_SPACE],aimHeld||cameraInput.freeAim,
                    keyboard[SDL_SCANCODE_B]);
                const auto button=[&](size_t index,bool down) {missionPad[index]=down?255:0;};
                button(4,shoulders.l1);button(5,shoulders.l2);
                button(6,shoulders.r1);button(7,shoulders.r2);
                if (emulatorKeys) {
                    button(8,keyboard[SDL_SCANCODE_UP]);button(9,keyboard[SDL_SCANCODE_DOWN]);
                    button(10,keyboard[SDL_SCANCODE_LEFT]);button(11,keyboard[SDL_SCANCODE_RIGHT]);
                }
                button(12,keyboard[SDL_SCANCODE_ESCAPE]);button(13,keyboard[SDL_SCANCODE_V]);
                button(14,driving?movementKeys.backward:keyboard[SDL_SCANCODE_SPACE]);
                button(15,keyboard[SDL_SCANCODE_F]);
                button(16,(!altEnterHeld&&keyboard[SDL_SCANCODE_RETURN])||
                    (driving?movementKeys.forward:keyboard[SDL_SCANCODE_LSHIFT]));
                button(17,fireHeld);button(18,keyboard[SDL_SCANCODE_H]);
                button(19,keyboard[SDL_SCANCODE_LCTRL]||keyboard[SDL_SCANCODE_RCTRL]);
                const int vehicleSlot = session.runtime.occupiedVehicle;
                const bool pspAircraft = vehicleSlot >= 0 &&
                    size_t(vehicleSlot) < session.runtime.vehicles.size() &&
                    session.runtime.vehicles[size_t(vehicleSlot)].nativeDefinition.domain ==
                        eVehicleDomain::Air;
                pspCamera = ConfigureLinuxPspCamera(gamepad.state, pspGamepadControls,
                    driving, pspAircraft, session.pspPreferences, cameraInput, seconds);
                MergeLinuxGamepad(gamepad.state,driving,playerInput,missionPad);
                if(driving&&session.archive.isPsp()) {
                    playerInput.handbrake=keyboard[SDL_SCANCODE_SPACE]||
                        session.pspPreferences.vehicleHandbrake(gamepad.state.down(6),
                            gamepad.state.down(16),gamepad.state.down(14));
                }
                const auto gamepadPressed=[&](size_t button) {
                    return gamepad.state.down(button) && previousGamepad[button]==0;
                };
                const bool pspPrevious = pspGamepadControls && gamepadPressed(10);
                const bool pspNext = pspGamepadControls && gamepadPressed(11);
                if (!driving) {
                    jumpPressed = jumpPressed || gamepadPressed(14);
                    aimHeld = aimHeld || (gamepad.state.down(6) &&
                        !pspCamera.freeAim && !pspCamera.lookBehind);
                    if (!gamepad.state.down(6) && pspPrevious != pspNext)
                        pendingPspWeaponCycle = pspNext ? 1 : -1;
                } else if (pspGamepadControls) {
                    if (pspPrevious != pspNext)
                        audio.cycleRadio(session, pspNext ? 1 : -1);
                } else if (gamepadPressed(4)) {
                    audio.cycleRadio(session, 1);
                }

                fireHeld = fireHeld || gamepad.state.down(17);
            }
            const bool vehicleInputEnabled=gamepadGameplayEnabled&&session.active()&&!session.environment.cutscene.playing;
            interactPressed=vehicleButton.update(keyboard[SDL_SCANCODE_F]||gamepad.state.down(15),
                interactPressed,vehicleInputEnabled);
            if(!vehicleInputEnabled) {pendingInteract=false;session.runtime.vehicleEntryInput={};}
            if (pendingPspWeaponCycle)
                CyclePlayerWeapon(session.runtime, pendingPspWeaponCycle);
            const bool centreCamera=inputEnabled&&session.active()&&session.environment.cameraControlEnabled&&
                session.runtime.occupiedVehicle<0&&session.environment.remoteVehicle<0&&
                !aimHeld&&!cameraInput.freeAim&&(keyboard[SDL_SCANCODE_B]||
                    (gamepad.state.down(4)&&(!pspGamepadControls||
                        (!pspCamera.lookBehind&&gamepad.state.pad[0]==0&&gamepad.state.pad[1]==0))));
            cameraInput.refocus=RetailCameraCentrePressed(centreCamera,cameraCentreHeld);
            previousGamepad=gamepad.state.pad;
            const bool captureCameraMouse = freeCamera && DebugRender.mouseCam && !debugInput &&
                !startingGame && !menu.open() && focused;
            if (captureCameraMouse && !mouseWasCaptured) SDL_SetRelativeMouseMode(SDL_TRUE);
            if (!captureCameraMouse && !captureAimMouse && mouseWasCaptured) SDL_SetRelativeMouseMode(SDL_FALSE);
            const auto key=[&](SDL_Scancode code) {return inputEnabled&&keyboard[code]!=0;};
            session.environment.creditsFastForward=key(SDL_SCANCODE_TAB);
            audio.setVehicleHornHeld(sirenControls.update(session.runtime,
                keyboard[SDL_SCANCODE_H]!=0||gamepad.state.down(18),
                gamepadGameplayEnabled&&session.active(),seconds));
            if(advanceScene) {
            audio.synchronize(session);
            audio.advanceSilently(seconds);
            session.camera.aspectRatio = float(FitView(int(io.DisplaySize.x),int(io.DisplaySize.y),renderer.aspectRatio).aspect());
            if(session.environment.invertedMap) InvertPlayControls(playerInput,cameraInput);
            if(simulationMode!=options.frameMode) {
                simulationMode=options.frameMode;
                simulationCadence.reset();
            }
            if(!inputEnabled) {
                pendingJump=pendingInteract=pendingFire=pendingAim=false;
                pendingCameraCentre=false;
                pendingYaw=pendingPitch=0;
                pendingButtons.fill(0);
            } else {
                pendingJump|=jumpPressed;pendingInteract|=interactPressed;
                pendingFire|=fireHeld;pendingAim|=aimHeld;
                pendingCameraCentre|=cameraInput.refocus;
                pendingYaw+=cameraInput.yawDelta;pendingPitch+=cameraInput.pitchDelta;
                for(size_t button=4;button<pendingButtons.size();++button)
                    pendingButtons[button]=std::max(pendingButtons[button],missionPad[button]);
            }
            const bool advancing=session.active();
            const float timeScale = advancing && DebugRender.enabled ? std::max(0.f, DebugRender.timeScale) : 1.f;
            const float simulationSeconds=advancing?
                float(simulationCadence.advance(seconds,options.frameMode)) * timeScale : seconds;
            if(!advancing)simulationCadence.reset();
            const bool actionInput = vehicleInputEnabled && !ScmDebugger.paused &&
                inputVehicle == session.runtime.occupiedVehicle && !session.runtime.playerWater.active &&
                session.environment.remoteVehicle < 0 && session.environment.remoteControl.vehicle < 0;
            const bool onFoot = inputVehicle < 0;
            const bool qPressed = qButton.update(keyboard[SDL_SCANCODE_Q], actionInput, simulationSeconds > 0);
            const bool ePressed = eButton.update(keyboard[SDL_SCANCODE_E], actionInput && !onFoot, simulationSeconds > 0);
            const bool rPressed = rButton.update(keyboard[SDL_SCANCODE_R], actionInput, simulationSeconds > 0);
            bool reloadPressed = rPressed && onFoot;
            if(simulationSeconds>0) {
                if (actionInput && !onFoot) {
                    const bool left = qPressed || key(SDL_SCANCODE_Q);
                    const bool right = ePressed || key(SDL_SCANCODE_E);
                    playerInput.driveBySide = int(right) - int(left);
                    if (left) missionPad[5] = 255;
                    if (right) missionPad[7] = 255;
                    if (rPressed) audio.cycleRadio(session, 1);
                }
                playerInput.pcControls=gamepad.mode==eControllerMode::Current;
                playerInput.grab=key(SDL_SCANCODE_LCTRL)||key(SDL_SCANCODE_RCTRL);
                playerInput.grabCharge=key(SDL_SCANCODE_G);
                playerInput.grabQuickStrike=key(SDL_SCANCODE_F)||
                    (inputEnabled&&!io.WantCaptureMouse&&
                        (SDL_GetMouseState(nullptr,nullptr)&SDL_BUTTON(SDL_BUTTON_LEFT))!=0);
                playerInput.grabBodyStrike=actionInput&&onFoot&&(key(SDL_SCANCODE_R)||reloadPressed);
                playerInput.scopeToggle=session.runtime.occupiedVehicle<0&&key(SDL_SCANCODE_N);
                playerInput.cancelAim=key(SDL_SCANCODE_X);
                if (qPressed && onFoot) CyclePlayerWeapon(session.runtime);
                cameraInput.yawDelta=pendingYaw;cameraInput.pitchDelta=pendingPitch;
                cameraInput.refocus=pendingCameraCentre;
                for(size_t button=4;button<pendingButtons.size();++button)
                    missionPad[button]=std::max(missionPad[button],pendingButtons[button]);
                {
                    CSimulationCapture capture(trace.is_open() ? &simulationSample : nullptr, simulationTick);
                    session.tick(simulationSeconds,playerInput,cameraInput,pendingJump,pendingInteract,
                        pendingAim,pendingFire,reloadPressed,&missionPad);
                }
                pendingJump=pendingInteract=pendingFire=pendingAim=false;
                pendingCameraCentre=false;
                pendingYaw=pendingPitch=0;
                pendingButtons.fill(0);
            }
            if(simulationSeconds>0||!advancing)audio.serviceNativeVcsAudio(session);
            audio.synchronize(session);
            } else {
                simulationCadence.reset();
                qButton.suspend();
                eButton.suspend();
                rButton.suspend();
                pendingJump=pendingInteract=pendingFire=pendingAim=false;
                pendingCameraCentre=false;
                pendingYaw=pendingPitch=0;
                pendingButtons.fill(0);
            }
            if (simulationTick.calls) {
                simulationSample.mission = session.program.activeMission();
                simulationSample.area = session.runtime.visibleArea;
                simulationSample.health = session.runtime.health;
                simulationSample.swimming = session.runtime.playerWater.active;
                simulationSample.cutscenePlaying = session.environment.cutscene.playing;
            }
            if (session.status() != lastStatus) {
                lastStatus = session.status();
                std::cout << "reVCS: " << lastStatus << '\n';
            }
            const bool scriptFault = session.mission.state == eMissionState::Fault ||
                session.mission.state == eMissionState::Unsupported ||
                !session.program.threadErrors().empty();
            int width = 0;
            int height = 0;
            SDL_GL_GetDrawableSize(window, &width, &height);
            if (width > 0 && height > 0) {
                if(!session.loaded()||loadingFrame) {
                    glViewport(0,0,width,height);glDisable(GL_SCISSOR_TEST);
                    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthMask(GL_TRUE);
                    glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                }
                renderer.geometryAoTargetFps=options.frameMode==ePlayFrameMode::Fps30?30u:60u;
                renderer.performance.enabled = trace.is_open();
                if (freeCamera && !loadingFrame) UpdateDebugCamera(session.camera);
                if(!loadingFrame)renderer.draw(session, width, height);
                if(loadingFrame)galleryCaptureRequested=false;
                else if(!session.active()){lastGalleryPhoto=0;galleryCaptureRequested=false;}
                else if(session.runtime.photographSerial!=lastGalleryPhoto||galleryCaptureRequested) {
                    lastGalleryPhoto=session.runtime.photographSerial;
                    const bool requested=galleryCaptureRequested;galleryCaptureRequested=false;
                    if(lastGalleryPhoto||requested) {
                        gallery.setDirectory(GameUserDirectory(linuxDocumentsDirectory()));
                        const auto photo=gallery.nextPath(error);
                        if(photo.empty()||!captureFrame(photo,width,height,error)) {
                            if(!photo.empty()){std::error_code ignored;std::filesystem::remove(photo,ignored);}
                            std::cerr<<"Gallery: "<<error<<'\n';
                        }
                    }
                }
                if (!menu.open()&&!loadingFrame&&session.scenePresentationReady()&&!scriptFault) {
                    CImGuiViewport viewport(FitView(int(io.DisplaySize.x),int(io.DisplaySize.y),renderer.aspectRatio));
                    drawPresentation(session, scriptFault);
                }
                if (scriptFault&&!loadingFrame) drawScriptFailure(session, audio.missionError());
                if(loadingFrame) {
                    loadingPresentation.draw();
                }
                CDebugGame game{session.runtime,session.environment,session.archive,session.script,
                    session.program,session.mission,session.camera,session.vehicles,session.pedestrians,
                    session.vehicleAssets,session.playerPosition.x,session.playerPosition.y,
                    session.playerPosition.z,session.playerHeading,session.active()};
                DrawDebugInfo(game);
                if (debugMenu.IsOpen()) {
                    if (!DebugRender.limitChanged) {
                        DebugRender.frameLimiter = !displaySettings.disableFrameLimiter;
                        DebugRender.maxFPS = int(std::round(1.0 / PresentationFrameSeconds(options.frameMode)));
                    }
                    if (!DebugRender.syncChanged) DebugRender.vsync = DebugRender.frameLimiter;
                    if (!DebugRender.trailsChanged) DebugRender.trails = renderer.trails;
                    debugMenu.Prepare(game);
                    debugMenu.AddValue("Render", "Window mode", fullScreen() ? "Full screen" : "Bordered",
                        [&](int) { windowChangeRequested = true; });
                    debugMenu.Draw();
                    if (debugMenu.Profile() != renderer.shaderProfile() &&
                        !renderer.setShaderProfile(debugMenu.Profile(), error))
                        debugMenu.SetProfile(renderer.shaderProfile());
                }
                // # Let go of the menu keys before returning control to the player.
                waitForDebugRelease = debugInput && !debugMenu.IsOpen() &&
                    (keyboard[SDL_SCANCODE_RETURN] || keyboard[SDL_SCANCODE_KP_ENTER] ||
                     keyboard[SDL_SCANCODE_LSHIFT] || keyboard[SDL_SCANCODE_RSHIFT] ||
                     keyboard[SDL_SCANCODE_ESCAPE] || keyboard[SDL_SCANCODE_BACKSPACE] ||
                     keyboard[SDL_SCANCODE_LEFT] || keyboard[SDL_SCANCODE_RIGHT] ||
                     keyboard[SDL_SCANCODE_UP] || keyboard[SDL_SCANCODE_DOWN] ||
                     (SDL_GetMouseState(nullptr, nullptr) & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)));
                ImGui::Render();
                ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
                if(!loadingFrame)++renderedFrames;
                if (!loadingFrame&&trace.is_open()) traceFrame(trace, session, audio, renderer, renderedFrames, elapsed, simulationSample, simulationTick);
                const double gameSeconds = session.environment.gameMilliseconds / 1000.0;
                for (auto& capture : options.captures) {
                    if (loadingFrame||capture.saved || gameSeconds < capture.seconds) continue;
                    capture.saved = true;
                    if (!captureFrame(capture.path, width, height, error)) {
                        std::cerr << "Timed capture failed: " << error << '\n';
                        exitCode = 1;
                    } else std::cout << "Captured game second " << gameSeconds << ": " << capture.path << '\n';
                }
                const bool lastFrame = quit || (!loadingFrame&&((options.frames && renderedFrames >= options.frames) ||
                    (options.duration > 0 && gameSeconds >= options.duration) ||
                    (options.quitOnFault && scriptFault)));
                if (lastFrame && !options.capture.empty() && !captureFrame(options.capture, width, height, error)) {
                    std::cerr << "Capture failed: " << error << '\n';
                    exitCode = 1;
                }
                const int display=SDL_GetWindowDisplayIndex(window);
                const auto mode=session.active()?options.frameMode:ePlayFrameMode::Fps60;
                const bool debugRate = session.active() && DebugRender.enabled && DebugRender.limitChanged;
                const bool unlimited = debugRate ? !DebugRender.frameLimiter :
                    session.active() && displaySettings.disableFrameLimiter;
                const bool vsync = session.active() && DebugRender.enabled && DebugRender.syncChanged ?
                    DebugRender.vsync : !unlimited;
                const int limit = debugRate && !unlimited ? std::clamp(DebugRender.maxFPS, 1, 1000) : 0;
                const double period = limit ? 1.0 / limit : PresentationFrameSeconds(mode, unlimited);
                if(presentationDirty||display!=presentationDisplay||mode!=presentationMode||
                    unlimited!=presentationUnlimited||vsync!=presentationVsync||limit!=presentationLimit) {
                    presentationDirty=false;presentationDisplay=display;presentationMode=mode;
                    presentationUnlimited=unlimited;
                    presentationLimit=limit;
                    presentationVsync=vsync;
                    SDL_DisplayMode displayMode{};
                    const int refresh=SDL_GetCurrentDisplayMode(display,&displayMode)==0?displayMode.refresh_rate:0;
                    int interval=PresentationSwapInterval(mode,refresh,unlimited);
                    if (limit) {
                        const int swaps = refresh / limit;
                        interval = swaps >= 1 && swaps <= 4 && refresh % limit == 0 ? swaps : 0;
                    }
                    if (options.frames || !vsync) interval=0;
                    const int requested=options.frames||!vsync?0:(interval>0?interval:1);
                    const bool accepted=SDL_GL_SetSwapInterval(requested)==0;
                    presentationSynchronized=interval>0&&accepted&&SDL_GL_GetSwapInterval()==interval;
                    if(!accepted&&!options.frames&&vsync)SDL_GL_SetSwapInterval(1);
                    nextPresentation=std::chrono::duration<double>(std::chrono::steady_clock::now()-startedAt).count();
                }
                SDL_GL_SwapWindow(window);
                if (lastFrame) quit = true;
                if (!loadingFrame&&scriptFault && options.quitOnFault) exitCode = 1;
                if(loadingFrame&&options.frames)SDL_Delay(8);
                if(!quit&&!options.frames) {
                    const double completed=std::chrono::duration<double>(std::chrono::steady_clock::now()-startedAt).count();
                    nextPresentation=NextPresentationTime(nextPresentation,completed,period,presentationSynchronized);
                    if(!presentationSynchronized&&!unlimited)
                        std::this_thread::sleep_until(startedAt+std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                            std::chrono::duration<double>(nextPresentation)));
                }
            } else {
                ImGui::EndFrame();
                SDL_Delay(20);
            }
        }
        const double wallSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - startedAt).count();
        if (trace.is_open()) {
            trace.flush();
            if (!trace) { std::cerr << "Could not write the complete frame trace.\n"; exitCode = 1; }
            trace.close();
        }
        if (!options.report.empty() && !writeReport(options.report, session, audio, renderedFrames, wallSeconds, rendererName, error)) {
            std::cerr << "Report failed: " << error << '\n';
            exitCode = 1;
        }
        openingMovies.stop();
        loadingPresentation.cancel();
        audio.stop();
        gallery.releaseTexture();
        renderer.shutdown();
    }
    ImGui_ImplOpenGL2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return exitCode;
}
