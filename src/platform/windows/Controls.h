// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void initializeVcsDearImGui(HWND viewportWindow) {
    if (gDearImGuiReady) return;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    InitializeUnicodeFont();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    static std::string imguiSettingsPath;
    io.IniFilename = nullptr;
    const std::filesystem::path settingsDirectory = ControlsDirectory();
    if (!settingsDirectory.empty()) {
        std::error_code directoryError;
        std::filesystem::create_directories(settingsDirectory, directoryError);
        if (!directoryError) {
            imguiSettingsPath = (settingsDirectory / L"imgui.ini").u8string();
            io.IniFilename = imguiSettingsPath.c_str();
        }
    }
    if (!ImGui_ImplWin32_Init(viewportWindow)) {
        ImGui::DestroyContext();
        return;
    }
    if (!ImGui_ImplOpenGL2_Init()) {
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        return;
    }
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 13.0f;
    style.ChildRounding = 10.0f;
    style.FrameRounding = 10.0f;
    style.PopupRounding = 12.0f;
    style.GrabRounding = 9.0f;
    style.TabRounding = 9.0f;
    style.FramePadding = ImVec2(11, 7);
    style.ItemSpacing = ImVec2(9, 8);
    style.WindowPadding = ImVec2(13, 12);
    style.WindowTitleAlign = ImVec2(0.5f, 0.5f);
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.095f, 0.133f, 0.95f);
    style.Colors[ImGuiCol_TitleBg] = ImVec4(0.13f, 0.19f, 0.28f, 1.0f);
    style.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.17f, 0.27f, 0.39f, 1.0f);
    style.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.12f, 0.19f, 0.29f, 0.98f);
    style.Colors[ImGuiCol_FrameBg] = ImVec4(0.16f, 0.23f, 0.34f, 0.92f);
    style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.25f, 0.37f, 0.54f, 0.96f);
    style.Colors[ImGuiCol_Border] = ImVec4(0.32f, 0.48f, 0.67f, 0.40f);
    style.Colors[ImGuiCol_Button] = ImVec4(0.24f, 0.39f, 0.59f, 0.96f);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.37f, 0.57f, 0.78f, 1.0f);
    style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.20f, 0.32f, 0.50f, 1.0f);
    style.Colors[ImGuiCol_Header] = ImVec4(0.22f, 0.36f, 0.56f, 0.75f);
    style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.33f, 0.51f, 0.73f, 0.92f);
    style.Colors[ImGuiCol_HeaderActive] = ImVec4(0.25f, 0.43f, 0.64f, 1.0f);
    style.Colors[ImGuiCol_TableRowBgAlt] = ImVec4(0.19f, 0.26f, 0.37f, 0.32f);
    style.Colors[ImGuiCol_CheckMark] = ImVec4(0.61f, 0.81f, 1.0f, 1.0f);
    style.Colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.08f, 0.11f, 0.16f, 0.0f);
    gDearImGuiReady = true;
    SetTimer(viewportWindow, 0x4C53u, 16u, nullptr);
}

static bool DearImGuiFullWorkspace() { return false; }

static std::string UiTextUtf8(const wchar_t* english) {
    return narrow(UiText(english));
}

static std::string UiWindowTitle(const wchar_t* english, const char* stableId) {
    return UiTextUtf8(english) + "###" + stableId;
}

static std::string WindowsMissingWorldFiles() {
    if (gDtzArchive.hasCompanionImg()) return {};
    return gDtzArchive.isPsp() ? "Place GTA3PSP.IMG beside the PSP game files." :
        "Place GTA3PS2.IMG beside the PS2 game files.";
}

static bool GameControlsAvailable() {
    return gActive || gFrontendBootPending || gFrontend;
}

static void DrawManual() {
    if (!GameControlsAvailable()) gManual.close();
    gManual.draw([](const std::filesystem::path& path, int& width, int& height,
        std::vector<uint8_t>& pixels, std::string& error) {
        RgbaImage image;
        if (!loadImageWithWic(path.wstring(), image, error)) return false;
        width = image.width;
        height = image.height;
        pixels = std::move(image.rgba);
        return true;
    });
}

static void applyVcsDearImGuiColors() {
    ImGuiStyle& style = ImGui::GetStyle();
    const COLORREF accent = PaneBorderColor();
    const auto color = [accent](int percent, float alpha = 1.0f) {
        const COLORREF mixed = BlendUiColor(RGB(23, 23, 27), accent, percent);
        return ImVec4(GetRValue(mixed) / 255.0f, GetGValue(mixed) / 255.0f,
            GetBValue(mixed) / 255.0f, alpha);
    };
    style.Colors[ImGuiCol_WindowBg] = color(8, 0.96f);
    style.Colors[ImGuiCol_ChildBg] = color(5, 0.96f);
    style.Colors[ImGuiCol_PopupBg] = color(12, 0.98f);
    style.Colors[ImGuiCol_TitleBg] = color(25);
    style.Colors[ImGuiCol_TitleBgActive] = color(65);
    style.Colors[ImGuiCol_TitleBgCollapsed] = color(20);
    style.Colors[ImGuiCol_MenuBarBg] = color(22);
    style.Colors[ImGuiCol_FrameBg] = color(22);
    style.Colors[ImGuiCol_FrameBgHovered] = color(45);
    style.Colors[ImGuiCol_FrameBgActive] = color(65);
    style.Colors[ImGuiCol_Border] = color(65, 0.70f);
    style.Colors[ImGuiCol_Button] = color(55);
    style.Colors[ImGuiCol_ButtonHovered] = color(80);
    style.Colors[ImGuiCol_ButtonActive] = color(65);
    style.Colors[ImGuiCol_Header] = color(40, 0.85f);
    style.Colors[ImGuiCol_HeaderHovered] = color(65);
    style.Colors[ImGuiCol_HeaderActive] = color(80);
    style.Colors[ImGuiCol_Tab] = color(30);
    style.Colors[ImGuiCol_TabHovered] = color(80);
    style.Colors[ImGuiCol_TabSelected] = color(65);
    style.Colors[ImGuiCol_TabDimmed] = color(15);
    style.Colors[ImGuiCol_TabDimmedSelected] = color(40);
    style.Colors[ImGuiCol_TableHeaderBg] = color(28);
    style.Colors[ImGuiCol_TableRowBgAlt] = color(20, 0.35f);
    style.Colors[ImGuiCol_CheckMark] = ImVec4(1.0f, 0.92f, 0.98f, 1.0f);
    style.Colors[ImGuiCol_SliderGrab] = color(85);
    style.Colors[ImGuiCol_SliderGrabActive] = color(100);
    style.Colors[ImGuiCol_Separator] = color(45);
    style.Colors[ImGuiCol_SeparatorHovered] = color(80);
    style.Colors[ImGuiCol_SeparatorActive] = color(100);
    style.Colors[ImGuiCol_ResizeGrip] = color(50, 0.65f);
    style.Colors[ImGuiCol_ResizeGripHovered] = color(80);
    style.Colors[ImGuiCol_ResizeGripActive] = color(100);
    style.Colors[ImGuiCol_TextSelectedBg] = color(60, 0.65f);
    style.Colors[ImGuiCol_DockingPreview] = color(85, 0.70f);
}

