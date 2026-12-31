// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

#include "GamePath.h"

#ifdef _WIN32
#include <windows.h>
#include "Version.h"

namespace BuildInfo {
const char version[] = REVCS_VERSION;
const char sourceId[] = REVCS_SOURCE_ID;
const wchar_t userAgent[] = L"reVCS/" REVCS_VERSION_WIDE;
}

int RunGame(HINSTANCE instance, int showCommand);

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int showCommand) {
    return RunGame(instance, showCommand);
}
#else
int RunGame(int argc, char** argv);

int main(int argc, char** argv) {
    return RunGame(argc, argv);
}
#endif
