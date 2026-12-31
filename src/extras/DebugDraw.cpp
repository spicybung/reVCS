// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DebugGame.h"
#include "src/core/Game.h"
#include "src/core/Camera.h"
#include "src/control/RunningScript.h"
#include "src/streaming/DtzArchive.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#endif

void UpdateDebugWeather(CDebugGame& game);

namespace {
std::string HeapReport()
{
    char text[160]{};
    constexpr double mb = 1024.0 * 1024.0;
#ifdef _WIN32
    HANDLE heap = GetProcessHeap();
    if (!heap || !HeapLock(heap)) return "The game heap is busy.";
    // # Finish counting before we make any new strings.
    PROCESS_HEAP_ENTRY entry{};
    uint64_t used = 0, available = 0;
    size_t blocks = 0;
    while (HeapWalk(heap, &entry)) {
        if (entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) {
            used += entry.cbData;
            ++blocks;
        } else if (!(entry.wFlags & (PROCESS_HEAP_REGION | PROCESS_HEAP_UNCOMMITTED_RANGE))) {
            available += entry.cbData;
        }
    }
    const DWORD result = GetLastError();
    const BOOL unlocked = HeapUnlock(heap);
    if (!unlocked || result != ERROR_NO_MORE_ITEMS) return "Could not read the game heap.";
    std::snprintf(text, sizeof(text), "Main heap  %.2f MB used   %.2f MB free   %zu blocks in use",
                  used / mb, available / mb, blocks);
#elif defined(__GLIBC__)
#if __GLIBC_PREREQ(2, 33)
    const auto heap = mallinfo2();
#else
    const auto heap = mallinfo();
    if (heap.uordblks < 0 || heap.hblkhd < 0 || heap.fordblks < 0 || heap.ordblks < 0)
        return "The game heap is too large to measure.";
#endif
    std::snprintf(text, sizeof(text), "Heap  %.2f MB used   %.2f MB free   %zu free blocks",
                  heap.uordblks / mb + heap.hblkhd / mb, heap.fordblks / mb, size_t(heap.ordblks));
#else
    std::ifstream maps("/proc/self/maps");
    std::string line;
    uint64_t bytes = 0;
    while (std::getline(maps, line)) {
        if (line.find("[heap]") == std::string::npos) continue;
        unsigned long long start = 0, end = 0;
        if (std::sscanf(line.c_str(), "%llx-%llx", &start, &end) == 2 && end > start)
            bytes += end - start;
    }
    if (!bytes) return "Could not find the game heap.";
    std::snprintf(text, sizeof(text), "Main heap  %.2f MB reserved", bytes / mb);
#endif
    return text;
}

void CopyCamera(CDebugMenu& menu, const CCamera& camera)
{
    const auto& eye = camera.eye;
    const auto& target = camera.target;
    char code[448]{};
    const int count = std::snprintf(code, sizeof(code),
        "camera.eye = {%.5ff, %.5ff, %.5ff}; camera.target = {%.5ff, %.5ff, %.5ff}; "
        "camera.fieldOfView = %.3ff;", eye.x, eye.y, eye.z, target.x, target.y, target.z, camera.fieldOfView);
    if (count > 0 && size_t(count) < sizeof(code)) {
        ImGui::SetClipboardText(code);
        const char* copied = ImGui::GetClipboardText();
        if (copied && std::strcmp(copied, code) == 0) {
            menu.Message("Camera position, target and field of view copied.");
            return;
        }
    }
    menu.Message("Could not copy the camera settings.");
}

unsigned MemoryInMB()
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) return 0;
    return unsigned(counters.WorkingSetSize / 1048576);
#else
    std::ifstream status("/proc/self/statm");
    uint64_t total = 0, resident = 0;
    if (!(status >> total >> resident)) return 0;
    return unsigned(resident * sysconf(_SC_PAGESIZE) / 1048576);
#endif
}

struct COverlay {
    const CDebugGame& game;
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    ImVec2 size = ImGui::GetIO().DisplaySize;

    bool Screen(const CVector& point, ImVec2& position) const
    {
        std::array<float, 2> screen;
        if (!game.world.screenCoordinates ||
            !game.world.screenCoordinates({point.x, point.y, point.z}, screen) ||
            (screen[0] == 0.f && screen[1] == 0.f)) return false;
        const float aspect = game.camera.aspectRatio > 0 ? game.camera.aspectRatio : size.x / size.y;
        const float w = std::min(size.x, size.y * aspect);
        const float h = w / aspect;
        position = {(size.x - w) * .5f + w * screen[0] / 480.f,
                    (size.y - h) * .5f + h * screen[1] / 272.f};
        return position.x >= -size.x && position.x <= size.x * 2.f &&
               position.y >= -size.y && position.y <= size.y * 2.f;
    }

    bool Near(const CVector& point, float distance) const
    {
        const auto& eye = game.camera.eye;
        const float x = point.x - eye.x, y = point.y - eye.y, z = point.z - eye.z;
        return x*x + y*y + z*z < distance * distance;
    }

    void DrawPaths(const CPathFind& paths) const
    {
        for (const auto& node : paths.nodes) {
            if (node.vehicle ? !DebugRender.carPaths && !DebugRender.carLinks : !DebugRender.pedPaths)
                continue;
            if (!Near(node.position, 115.f)) continue;
            ImVec2 start;
            if (!Screen(node.position, start)) continue;
            const ImU32 color = node.disabled ? IM_COL32(255, 65, 70, 255) :
                                node.vehicle ? IM_COL32(255, 208, 45, 255) : IM_COL32(80, 255, 166, 255);
            draw->AddCircleFilled(start, 2.7f, color);
            for (const auto& link : node.links) {
                if (link.target >= paths.nodes.size()) continue;
                ImVec2 end;
                if (!Screen(paths.nodes[link.target].position, end)) continue;
                if (node.vehicle && DebugRender.carLinks) {
                    const auto lanes = std::to_string(link.lanes);
                    draw->AddText({start.x * .67f + end.x * .33f, start.y * .67f + end.y * .33f},
                                  IM_COL32_WHITE, lanes.c_str());
                    if (link.nativeStopLine) {
                        ImVec2 point;
                        if (Screen(link.stopPosition, point))
                            draw->AddCircle(point, 4.f, IM_COL32(255, 100, 140, 255));
                    }
                }
                draw->AddLine(start, end, color, 1.25f);
            }
        }
    }

    void DrawCollision(const CWorld& world) const
    {
        int remaining = 6000;
        for (const auto& instance : world.instances) {
            if (!instance.nativeUsesCollision) continue;
            const auto& m = instance.matrix;
            if (!Near({m[12], m[13], m[14]}, 115.f)) continue;
            const auto found = world.collisionModels.find(instance.modelId);
            if (found == world.collisionModels.end() || !world.collisionModelEnabled(found->second)) continue;
            const auto transform = [&](const CVector& v) {
                return CVector{m[0]*v.x + m[4]*v.y + m[8]*v.z + m[12],
                               m[1]*v.x + m[5]*v.y + m[9]*v.z + m[13],
                               m[2]*v.x + m[6]*v.y + m[10]*v.z + m[14]};
            };
            const auto& model = found->second;
            const auto triangle = [&](const CVector& a, const CVector& b, const CVector& c) {
                if (!Near(a, 40.f) && !Near(b, 40.f) && !Near(c, 40.f)) return;
                ImVec2 p, q, r;
                if (!Screen(a, p) || !Screen(b, q) || !Screen(c, r)) return;
                if (DebugRender.collisionPolys)
                    draw->AddTriangleFilled(p, q, r, IM_COL32(46, 199, 255, 45));
                if (DebugRender.collisionLines)
                    draw->AddTriangle(p, q, r, IM_COL32(78, 246, 245, 190));
                --remaining;
            };
            for (const auto& face : model.triangles) {
                const auto& i = face.vertices;
                const auto& v = model.vertices;
                if (i[0] >= v.size() || i[1] >= v.size() || i[2] >= v.size()) continue;
                triangle(transform(v[i[0]]), transform(v[i[1]]), transform(v[i[2]]));
                if (remaining <= 0) return;
            }
            for (const auto& box : model.boxes) {
                CVector corners[8];
                for (int n = 0; n < 8; ++n)
                    corners[n] = transform({(n & 1) ? box.maximum.x : box.minimum.x,
                                            (n & 2) ? box.maximum.y : box.minimum.y,
                                            (n & 4) ? box.maximum.z : box.minimum.z});
                for (int axis : {1, 2, 4}) {
                    const int side = axis == 4 ? 1 : axis * 2;
                    const int other = 7 ^ axis ^ side;
                    for (int i : {0, axis}) {
                        triangle(corners[i], corners[i | side], corners[i | other]);
                        triangle(corners[i | side], corners[i | side | other], corners[i | other]);
                    }
                }
                if (remaining <= 0) return;
            }
        }
    }
};
}

void AddDebugInfoOptions(CDebugMenu& menu, CDebugGame& game)
{
    menu.AddAction("Debug", "Parse heap", [&menu] { menu.Message(HeapReport()); });
    if (game.active) {
        menu.AddAction("Cam", "Copy camera code", [&menu, &game] {
            CopyCamera(menu, game.camera);
        });
    }

    const auto group = [&menu](const char* name, std::vector<bool*> switches) {
        const bool all = std::all_of(switches.begin(), switches.end(), [](bool* flag) { return *flag; });
        const bool any = std::any_of(switches.begin(), switches.end(), [](bool* flag) { return *flag; });
        menu.AddValue("Debug Render", name, all ? "On" : any ? "Mixed" : "Off",
                      [switches, all](int) {
                          for (bool* flag : switches) *flag = !all;
                      });
    };
    auto& render = DebugRender;
    group("All paths", {&render.pedPaths, &render.carPaths, &render.carLinks});
    group("All collision", {&render.collisionLines, &render.collisionPolys});
    group("Roads and buildings", {&render.roads, &render.buildings, &render.bigBuildings});
    group("People and traffic", {&render.peds, &render.vehicles, &render.boats});
    menu.AddAction("Debug Render", "Show whole city", [] {
        auto& render = DebugRender;
        render.buildings = render.bigBuildings = render.roads = render.objects = render.fading = true;
        render.peds = render.vehicles = render.boats = render.water = true;
        render.wheelsOnly = false;
    });
    menu.AddAction("Debug Render", "Hide paths and collision", [] {
        DebugRender.pedPaths = DebugRender.carPaths = DebugRender.carLinks = false;
        DebugRender.collisionLines = DebugRender.collisionPolys = false;
    });
}

void DrawDebugInfo(CDebugGame& game)
{
    if (!DebugRender.enabled) return;
    UpdateDebugWeather(game);
    const COverlay overlay{game};
    if (overlay.size.x < 1.f || overlay.size.y < 1.f) return;
    if (game.active && (DebugRender.carPaths || DebugRender.carLinks || DebugRender.pedPaths))
        overlay.DrawPaths(game.archive.nativeWorld().paths);
    if (game.active && (DebugRender.collisionLines || DebugRender.collisionPolys))
        overlay.DrawCollision(game.archive.nativeWorld());

    auto* draw = overlay.draw;
    float y = 9.f;
    const float edge = overlay.size.x - 12.f;
    const auto line = [&](const char* format, auto... values) {
        char buffer[192];
        std::snprintf(buffer, sizeof(buffer), format, values...);
        const auto span = ImGui::CalcTextSize(buffer);
        draw->AddRectFilled({edge - span.x - 8, y - 2}, {edge + 4, y + span.y + 2}, IM_COL32(0, 0, 0, 179));
        draw->AddText({edge - span.x - 4, y}, IM_COL32_WHITE, buffer);
        y += span.y + 4.f;
    };
    if (DebugRender.version)
        line("reVCS 1.3.8  %s", game.archive.isPsp() ? "PSP" : "PS2");
    if (DebugRender.showDebug && game.active) {
        line("Player  %.2f  %.2f  %.2f", game.x, game.y, game.z);
        line("Heading  %.1f    Area  %d", game.heading, int(game.runtime.visibleArea));
        line("Peds  %zu    Vehicles  %zu", game.pedestrians.size(), game.vehicles.size());
        line("Script  %s    Position  %zu", game.mission.scriptName.c_str(), size_t(game.mission.pc));
    }
    if (DebugRender.cameraInfo && game.active) {
        const auto& eye = game.camera.eye;
        const auto& target = game.camera.target;
        line("Camera  %.2f  %.2f  %.2f", eye.x, eye.y, eye.z);
        line("Target  %.2f  %.2f  %.2f", target.x, target.y, target.z);
        line("Field of view  %.1f", game.camera.fieldOfView);
    }
    if (DebugRender.memory) line("Memory  %u MB", MemoryInMB());
    if (DebugRender.timebars) {
        const float ms = ImGui::GetIO().DeltaTime * 1000.f;
        line("%.1f FPS    %.1f ms", ImGui::GetIO().Framerate, ms);
        static std::array<float, 90> times{};
        static size_t cursor = 0;
        times[cursor] = ms;
        cursor = (cursor + 1) % times.size();
        draw->AddRectFilled({edge - 180.f, y}, {edge, y + 50.f}, IM_COL32(0, 0, 0, 165));
        for (size_t i = 0; i < times.size(); ++i) {
            const float frame = times[(cursor + i) % times.size()];
            const float x = edge - 180.f + i * 2.f;
            draw->AddLine({x, y + 50.f}, {x, y + 50.f - std::min(frame, 50.f)},
                          frame > 33.4f ? IM_COL32(255, 90, 115, 255) : IM_COL32(96, 255, 202, 255));
        }
    }
}
