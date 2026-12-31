// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SaveMenu.h"
#include <commdlg.h>
#include <algorithm>
#include <utility>

namespace SaveMenu {
namespace {
constexpr int List = 101;
constexpr int Browse = 102;
constexpr int Width = 640;
constexpr int Height = 544;
constexpr int Margin = 24;
constexpr int ListTop = 106;
constexpr int RowHeight = 44;
constexpr int ButtonTop = 480;
constexpr COLORREF Night = RGB(12, 21, 43);
constexpr COLORREF Aqua = RGB(91, 234, 219);
constexpr COLORREF Pink = RGB(253, 121, 180);
constexpr COLORREF White = RGB(250, 250, 255);
constexpr COLORREF Muted = RGB(170, 191, 211);

struct Dialog {
    eSaveMenuMode mode;
    const std::array<Slot, 8>& slots;
    int selected;
    bool playing;
    Choice choice;
    int scale = 100;
    bool opening = true;
    int closing = 0;
    HFONT title = nullptr;
    HFONT label = nullptr;
    HFONT small = nullptr;

    ~Dialog() {
        if (title) DeleteObject(title);
        if (label) DeleteObject(label);
        if (small) DeleteObject(small);
    }

    int px(int value) const { return MulDiv(value, scale, 100); }

    const wchar_t* action() const {
        if (mode == eSaveMenuMode::Save) return L"Save";
        if (mode == eSaveMenuMode::Delete) return L"Delete";
        return L"Load";
    }

    const wchar_t* heading() const {
        if (mode == eSaveMenuMode::Save) return L"Save Game";
        if (mode == eSaveMenuMode::Delete) return L"Delete Game";
        return L"Load Game";
    }
};

void fill(HDC dc, RECT bounds, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void text(HDC dc, HFONT font, RECT bounds, COLORREF color, const wchar_t* value, UINT align = DT_LEFT) {
    const auto old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, value, -1, &bounds, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old);
}

HFONT font(int height, int weight, bool italic = false) {
    return CreateFontW(-height, 0, 0, 0, weight, italic, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

void paintHeading(HWND window, const Dialog& menu) {
    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(window, &paint);
    RECT client{};
    GetClientRect(window, &client);
    fill(dc, client, Night);
    const auto px = [&](int value) { return menu.px(value); };
    // # A sunset over the waterfront.
    const auto brush = SelectObject(dc, GetStockObject(DC_BRUSH));
    const auto pen = SelectObject(dc, GetStockObject(NULL_PEN));
    SetDCBrushColor(dc, Pink);
    Ellipse(dc, px(491), px(13), px(564), px(86));
    for (int y = 46; y < 86; y += 7)
        fill(dc, {px(489), px(y), px(566), px(y + 2)}, Night);
    SelectObject(dc, pen);
    SelectObject(dc, brush);
    constexpr int roofs[] = {74, 59, 66, 42, 65, 76, 66, 77, 71, 80, 74, 53, 37, 56, 69, 51, 61};
    for (int index = 0; index < 17; ++index) {
        const int left = 412 + index * 12;
        fill(dc, {px(left), px(roofs[index]), px(left + 11), px(87)}, RGB(32, 75, 101));
        for (int y = roofs[index] + 4; y < 84; y += 9)
            fill(dc, {px(left + 3), px(y), px(left + 6), px(y + 2)}, Aqua);
    }
    fill(dc, {px(Margin), px(87), px(Width - Margin), px(89)}, Aqua);
    text(dc, menu.small, {px(Margin), px(11), px(380), px(34)}, Aqua, L"VICE CITY STORIES");
    text(dc, menu.title, {px(Margin - 2), px(31), px(405), px(80)}, White, menu.heading());
    EndPaint(window, &paint);
}

void drawSlot(const Dialog& menu, const DRAWITEMSTRUCT& item) {
    if (item.itemID >= menu.slots.size()) return;
    const auto& slot = menu.slots[item.itemID];
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    const COLORREF background = selected ? Pink : (item.itemID % 2 ? RGB(20, 39, 61) : RGB(26, 47, 70));
    auto row = item.rcItem;
    fill(item.hDC, row, Night);
    row.bottom -= menu.px(2);
    fill(item.hDC, row, background);
    const wchar_t number[] = {L'0', wchar_t(L'1' + item.itemID), 0};
    RECT index = row;
    index.right = menu.px(54);
    text(item.hDC, menu.label, index, selected ? Night : Aqua, number, DT_CENTER);
    fill(item.hDC, {index.right, row.top + menu.px(10), index.right + menu.px(1), row.bottom - menu.px(10)},
         selected ? RGB(167, 66, 119) : RGB(56, 94, 111));
    row.left = menu.px(70);
    row.right -= menu.px(16);
    if (!slot.date.empty()) {
        RECT date = row;
        date.left = row.right - menu.px(166);
        text(item.hDC, menu.small, date, selected ? Night : Muted, slot.date.c_str(), DT_RIGHT);
        row.right = date.left - menu.px(10);
    }
    text(item.hDC, menu.label, row, selected ? Night : slot.occupied ? White : Muted, slot.name.c_str());
}

void drawButton(const Dialog& menu, const DRAWITEMSTRUCT& item) {
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    const bool primary = item.CtlID == IDOK && !disabled;
    const COLORREF background = pressed ? Pink : primary ? Aqua : RGB(35, 55, 82);
    fill(item.hDC, item.rcItem, background);
    wchar_t caption[32]{};
    GetWindowTextW(item.hwndItem, caption, 32);
    text(item.hDC, menu.label, item.rcItem, pressed || primary ? Night : disabled ? Muted : White,
         caption, DT_CENTER);
    if (item.itemState & ODS_FOCUS) {
        auto border = item.rcItem;
        InflateRect(&border, -menu.px(4), -menu.px(4));
        DrawFocusRect(item.hDC, &border);
    }
}

void selectSlot(HWND window, Dialog& menu) {
    const auto index = SendDlgItemMessageW(window, List, LB_GETCURSEL, 0, 0);
    if (index < 0 || size_t(index) >= menu.slots.size()) return;
    menu.selected = int(index) + 1;
    EnableWindow(GetDlgItem(window, IDOK), menu.mode == eSaveMenuMode::Save || menu.slots[index].occupied);
}

void setup(HWND window, Dialog& menu) {
    const HWND owner = GetWindow(window, GW_OWNER);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT area = monitor.rcWork;
    RECT frame{}, client{}, game{};
    GetWindowRect(window, &frame);
    GetClientRect(window, &client);
    GetWindowRect(owner, &game);
    const int borderX = frame.right - frame.left - client.right;
    const int borderY = frame.bottom - frame.top - client.bottom;
    const HDC dc = GetDC(window);
    const int scale = MulDiv(GetDeviceCaps(dc, LOGPIXELSY), 100, 96);
    ReleaseDC(window, dc);
    menu.scale = std::max(50, std::min({scale, int((area.right - area.left - borderX) * 100 / Width),
                                               int((area.bottom - area.top - borderY) * 100 / Height)}));
    const auto px = [&](int value) { return menu.px(value); };
    const int width = px(Width) + borderX;
    const int height = px(Height) + borderY;
    const int x = std::max<int>(area.left, std::min<int>(area.right - width, (game.left + game.right - width) / 2));
    const int y = std::max<int>(area.top, std::min<int>(area.bottom - height, (game.top + game.bottom - height) / 2));
    SetWindowPos(window, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowTextW(window, menu.heading());
    SendMessageW(window, WM_SETICON, ICON_SMALL, SendMessageW(owner, WM_GETICON, ICON_SMALL, 0));
    menu.title = font(px(39), FW_BOLD, true);
    menu.label = font(px(18), FW_SEMIBOLD);
    menu.small = font(px(14), FW_SEMIBOLD);
    const HWND list = GetDlgItem(window, List);
    SendMessageW(list, LB_SETITEMHEIGHT, 0, px(RowHeight));
    MoveWindow(list, px(Margin), px(ListTop), px(Width - 2 * Margin), px(RowHeight) * 8, FALSE);
    for (size_t index = 0; index < menu.slots.size(); ++index) {
        const auto caption = std::to_wstring(index + 1) + L"  " + menu.slots[index].name;
        SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(caption.c_str()));
    }
    SetDlgItemTextW(window, IDOK, menu.action());
    ShowWindow(GetDlgItem(window, Browse), menu.mode == eSaveMenuMode::Load ? SW_SHOW : SW_HIDE);
    MoveWindow(GetDlgItem(window, Browse), px(Margin), px(ButtonTop), px(138), px(40), FALSE);
    MoveWindow(GetDlgItem(window, IDCANCEL), px(348), px(ButtonTop), px(122), px(40), FALSE);
    MoveWindow(GetDlgItem(window, IDOK), px(482), px(ButtonTop), px(134), px(40), FALSE);
    SendMessageW(list, LB_SETCURSEL, menu.selected - 1, 0);
    selectSlot(window, menu);
    SendMessageW(window, DM_SETDEFID, IDOK, 0);
    SetFocus(list);
}

bool browseFile(HWND window, Choice& choice) {
    std::wstring file(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrTitle = L"Load Game";
    dialog.lpstrFilter = L"Saved games\0*.b;*.slsav\0All files\0*.*\0";
    dialog.lpstrFile = file.data();
    dialog.nMaxFile = DWORD(file.size());
    dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) return false;
    choice.file = file.c_str();
    return true;
}

bool keyHeld() {
    return ((GetAsyncKeyState(VK_RETURN) | GetAsyncKeyState(VK_SPACE) | GetAsyncKeyState(VK_ESCAPE)) & 0x8000) != 0;
}

void dismiss(HWND window, Dialog& menu, int result) {
    // # Keep the last key press out of the game.
    if (keyHeld() && SetTimer(window, 1, 20, nullptr)) {
        menu.closing = result;
        return;
    }
    EndDialog(window, result);
}

void choose(HWND window, Dialog& menu, bool browse) {
    const Slot& slot = menu.slots[menu.selected - 1];
    Choice choice{menu.selected, {}};
    if (browse) {
        if (menu.mode != eSaveMenuMode::Load || !browseFile(window, choice)) return;
    } else if (menu.mode != eSaveMenuMode::Save && !slot.occupied) {
        return;
    }

    std::wstring question;
    const auto name = L"Slot " + std::to_wstring(menu.selected) + L"  " + slot.name + L"\n\n";
    if (menu.mode == eSaveMenuMode::Save && slot.occupied)
        question = name + L"Overwrite this saved game?";
    if (menu.mode == eSaveMenuMode::Delete)
        question = name + (slot.hasOlderCopy ? L"Delete this saved game and its older copies?"
                                              : L"Delete this saved game?");
    if (menu.mode == eSaveMenuMode::Load && menu.playing)
        question = L"Load this saved game?\n\nAny unsaved progress will be lost.";
    if (!question.empty() && MessageBoxW(window, question.c_str(), menu.heading(),
                                         MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
        return;
    menu.choice = std::move(choice);
    dismiss(window, menu, IDOK);
}

INT_PTR CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* menu = reinterpret_cast<Dialog*>(GetWindowLongPtrW(window, DWLP_USER));
    try {
        if (message == WM_MEASUREITEM && wParam == List) {
            reinterpret_cast<MEASUREITEMSTRUCT*>(lParam)->itemHeight = RowHeight;
            return TRUE;
        }
        if (message == WM_INITDIALOG) {
            menu = reinterpret_cast<Dialog*>(lParam);
            SetWindowLongPtrW(window, DWLP_USER, lParam);
            setup(window, *menu);
            // # Let go of the key that opened the menu first.
            menu->opening = keyHeld() && SetTimer(window, 1, 20, nullptr) != 0;
            return FALSE;
        }
        if (!menu) return FALSE;
        switch (message) {
        case WM_TIMER:
            if (wParam == 1 && !keyHeld()) {
                KillTimer(window, 1);
                menu->opening = false;
                if (menu->closing) EndDialog(window, menu->closing);
            }
            return TRUE;
        case WM_ERASEBKGND:
            return TRUE;
        case WM_PAINT:
            paintHeading(window, *menu);
            return TRUE;
        case WM_DRAWITEM: {
            const auto& item = *reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item.CtlID == List) drawSlot(*menu, item);
            else drawButton(*menu, item);
            return TRUE;
        }
        case WM_COMMAND:
            if (menu->closing) return TRUE;
            if (LOWORD(wParam) == List && HIWORD(wParam) == LBN_SELCHANGE) {
                selectSlot(window, *menu);
                return TRUE;
            }
            if (menu->opening) return TRUE;
            if (LOWORD(wParam) == IDCANCEL) {
                dismiss(window, *menu, IDCANCEL);
                return TRUE;
            }
            if (LOWORD(wParam) == IDOK || LOWORD(wParam) == Browse ||
                (LOWORD(wParam) == List && HIWORD(wParam) == LBN_DBLCLK)) {
                choose(window, *menu, LOWORD(wParam) == Browse);
                return TRUE;
            }
            break;
        case WM_CLOSE:
            EndDialog(window, IDCANCEL);
            return TRUE;
        }
    } catch (...) {
        EndDialog(window, -1);
        return TRUE;
    }
    return FALSE;
}
}

Choice Show(HWND owner, eSaveMenuMode mode, const std::array<Slot, 8>& slots, int selected, bool playing) {
    Dialog menu{mode, slots, std::clamp(selected, 1, int(slots.size())), playing, {}};
    const auto result = DialogBoxParamW(GetModuleHandleW(nullptr), L"VCS_SAVE_MENU", owner, dialogProc,
                                        reinterpret_cast<LPARAM>(&menu));
    if (result == -1)
        MessageBoxW(owner, L"The saved games menu could not be opened.", menu.heading(), MB_ICONERROR);
    return result == IDOK ? menu.choice : Choice{};
}
}
