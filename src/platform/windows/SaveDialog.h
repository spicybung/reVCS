// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static std::wstring saveFileDialogWithInitial(const wchar_t* filter, const wchar_t* defaultExt, const std::wstring& initialPath) {
    wchar_t fileName[MAX_PATH] = {};
    if (!initialPath.empty()) {
        wcsncpy_s(fileName, initialPath.c_str(), MAX_PATH - 1);
    }

    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = gMainWindow;
    ofn.lpstrFilter = filter;
    ofn.lpstrDefExt = defaultExt;
    ofn.lpstrFile = fileName;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return L"";
    return fileName;
}

