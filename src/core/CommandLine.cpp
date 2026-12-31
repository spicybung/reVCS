// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CommandLine.h"
#include "src/renderer/RendererPreferences.h"

#include <cmath>
#include <cwchar>
#include <string_view>

CCommandLine ParseCommandLine(int argc, const wchar_t* const* argv) {
    CCommandLine options;
    for (int i = 1; argv && i < argc; ++i) {
        const std::wstring_view argument(argv[i]);
        if (argument == L"--renderer" || argument.rfind(L"--renderer=", 0) == 0) {
            if (options.renderer) {
                options.error = L"Choose one version of DirectX.";
                break;
            }
            std::wstring name;
            if (argument == L"--renderer") {
                if (++i < argc) name = argv[i];
            } else {
                name = argument.substr(11);
            }
            options.renderer = RendererValue(name);
            if (options.renderer != 1 && options.renderer != 2)
                options.error = L"Use --renderer=dx9 or --renderer=dx11.";
        } else if (argument == L"--safe-mode") {
            options.safeMode = true;
        } else if (argument == L"--dx11-advanced-gameplay") {
            options.advancedDx11Gameplay = true;
        } else if (argument == L"--dx11-direct-gameplay") {
            options.advancedDx11Gameplay = false;
        } else if (argument == L"--trace") {
            if (++i == argc || !argv[i][0] || !options.tracePath.empty())
                options.error = L"Pass one output file with --trace.";
            else
                options.tracePath = argv[i];
        } else if (argument == L"--duration") {
            if (++i == argc || options.durationMilliseconds != 0) {
                options.error = L"Pass one duration in seconds.";
                break;
            }
            wchar_t* end = nullptr;
            const double seconds = std::wcstod(argv[i], &end);
            if (end == argv[i] || *end || !std::isfinite(seconds) || seconds <= 0 || seconds > 3600)
                options.error = L"Choose a duration above zero and up to 3600 seconds.";
            else
                options.durationMilliseconds = static_cast<std::uint32_t>(std::ceil(seconds * 1000.0));
        } else if (argument == L"--play-game" || argument == L"--hide-ui") {
            continue;
        } else {
            if (argument == L"--game")
                ++i;
            if (i == argc || !argv[i][0] || argv[i][0] == L'-' || !options.gamePath.empty())
                options.error = L"Choose one Vice City Stories folder, GAME.DTZ or GAME.BIN.";
            else
                options.gamePath = argv[i];
        }
        if (options.error)
            break;
    }
    if (options.safeMode) {
        options.renderer = 1;
        options.advancedDx11Gameplay = false;
    }
    return options;
}
