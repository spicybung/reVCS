// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "imgui.h"
#include "imgui_impl_opengl2.h"
#include "DirectX.h"

// # Compile the unmodified backend with reVCS's OpenGL dispatch.
#define ImGui_ImplOpenGL2_Init InitializeOpenGLBackend
#include "imgui_impl_opengl2.cpp"
#undef ImGui_ImplOpenGL2_Init

bool ImGui_ImplOpenGL2_Init() {
    if(!InitializeOpenGLBackend())return false;
    if(VcsDx::active()) {
        auto& io=ImGui::GetIO();
        io.BackendRendererName=VcsDx::direct3D11()?"revcs_direct3d11":"revcs_direct3d9";
        io.BackendFlags&=~ImGuiBackendFlags_RendererHasViewports;
        ImGui::GetPlatformIO().Renderer_RenderWindow=nullptr;
    }
    return true;
}
