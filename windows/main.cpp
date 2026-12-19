#include <windows.h>
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#include <shellapi.h>
#include <mmsystem.h>
#include <algorithm>
#include <thread>
#include <fstream>
#include <filesystem>
#include <intrin.h>
#include <string>
#include <vector>
#include "destination.h"
#include "recorder.h"

bool audible(const std::vector<float>&);
std::wstring recognize(const std::vector<float>&);

constexpr UINT trayEvent = WM_APP + 1, complete = WM_APP + 2;
const UINT restart = RegisterWindowMessageW(L"TaskbarCreated");
constexpr auto title = L"GöyAlma Speech to Text";
NOTIFYICONDATAW tray{};
ComPtr<IUIAutomation> api;
Recorder mic;
Destination destination;
std::thread worker;
std::wstring transcript;
bool shortcut = false;
bool recording = false, busy = false, automatic = true, failed = false, discard = false;
ULONGLONG started = 0;
HFONT font = nullptr;

struct Choice { const wchar_t* name; UINT value; };
const Choice modifierChoices[] = {{L"Alt", MOD_ALT}, {L"Ctrl", MOD_CONTROL}, {L"Shift", MOD_SHIFT}, {L"Win", MOD_WIN}};
std::vector<Choice> keyChoices() {
    static std::vector<Choice> list;
    if (!list.empty()) return list;
    static const wchar_t* fixed[] = {L"Space", L"Enter", L"Tab"};
    const UINT codes[] = {VK_SPACE, VK_RETURN, VK_TAB};
    for (int i = 0; i < 3; ++i) list.push_back({fixed[i], codes[i]});
    static wchar_t names[36 + 12][4]{};
    int n = 0;
    for (wchar_t c = L'A'; c <= L'Z'; ++c, ++n) { names[n][0] = c; list.push_back({names[n], static_cast<UINT>(c)}); }
    for (wchar_t c = L'0'; c <= L'9'; ++c, ++n) { names[n][0] = c; list.push_back({names[n], static_cast<UINT>(c)}); }
    for (int f = 1; f <= 12; ++f, ++n) {
        swprintf_s(names[n], L"F%d", f);
        list.push_back({names[n], static_cast<UINT>(VK_F1 + f - 1)});
    }
    return list;
}
bool hotkeyOn = true, hotkeyActive = false;
UINT hotkeyMod = MOD_ALT, hotkeyKey = VK_SPACE;
HWND settingsWindow = nullptr, mainWindow = nullptr;
HFONT uiFont = nullptr;
constexpr auto settingsKey = L"Software\\GoyAlmaSTT";

const wchar_t* modifierName(UINT value) {
    for (auto& c : modifierChoices) if (c.value == value) return c.name;
    return L"Alt";
}
const wchar_t* keyName(UINT value) {
    for (auto& c : keyChoices()) if (c.value == value) return c.name;
    return L"Space";
}
std::wstring shortcutTitle() { return std::wstring(modifierName(hotkeyMod)) + L" + " + keyName(hotkeyKey); }

DWORD readSetting(const wchar_t* name, DWORD fallback) {
    DWORD value = fallback, size = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, settingsKey, name, RRF_RT_REG_DWORD, nullptr, &value, &size)) return fallback;
    return value;
}
void writeSetting(const wchar_t* name, DWORD value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, settingsKey, name, REG_DWORD, &value, sizeof value);
}
void loadShortcut() {
    hotkeyOn = readSetting(L"ShortcutOn", 1) != 0;
    UINT mod = readSetting(L"ShortcutModifier", MOD_ALT), key = readSetting(L"ShortcutKey", VK_SPACE);
    hotkeyMod = MOD_ALT;
    for (auto& c : modifierChoices) if (c.value == mod) hotkeyMod = mod;
    hotkeyKey = VK_SPACE;
    for (auto& c : keyChoices()) if (c.value == key) hotkeyKey = key;
}
bool applyShortcut(HWND w) {
    UnregisterHotKey(w, 2);
    hotkeyActive = hotkeyOn && RegisterHotKey(w, 2, hotkeyMod | MOD_NOREPEAT, hotkeyKey) != FALSE;
    return !hotkeyOn || hotkeyActive;
}

void updateIcon(bool create = false) {
    tray.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(recording ? 102 : 101));
    std::wstring tip = recording ? L"Space ilə bitir" : busy ? L"Mətn hazırlanır…" : title;
    if (!recording && !busy && hotkeyActive) tip += L"  ·  " + shortcutTitle();
    wcsncpy_s(tray.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(create ? NIM_ADD : NIM_MODIFY, &tray);
}

void show(HWND w, const wchar_t* text, bool brief = true) {
    KillTimer(w, 1);
    SetWindowTextW(w, text);
    POINT cursor{};
    GetCursorPos(&cursor);
    MONITORINFO screen{sizeof screen};
    GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY), &screen);
    auto r = screen.rcWork;
    int scale = static_cast<int>(GetDpiForWindow(w));
    int width = MulDiv(380, scale, 96), height = MulDiv(64, scale, 96);
    SetWindowPos(w, HWND_TOPMOST, (r.left + r.right - width) / 2, r.bottom - height - 28,
                 width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(w, nullptr, TRUE);
    if (brief) SetTimer(w, 1, 3300, nullptr);
}

void openSettings();

void stop(HWND w, bool cancel = false) {
    if (!recording) return;
    recording = false;
    KillTimer(w, 2);
    UnregisterHotKey(w, 1);
    auto samples = mic.finish();
    updateIcon();
    if (cancel) { destination = {}; ShowWindow(w, SW_HIDE); return; }
    if (!audible(samples)) { destination = {}; show(w, L"Nitq eşidilmədi"); return; }
    busy = true;
    discard = false;
    updateIcon();
    show(w, L"Mətn hazırlanır…", false);
    try {
        worker = std::thread([w, audio = std::move(samples)] {
            failed = false;
            try { transcript = recognize(audio); }
            catch (...) { failed = true; }
            PostMessageW(w, complete, 0, 0);
        });
    } catch (...) {
        busy = false;
        updateIcon();
        show(w, L"Emal baş tutmadı");
    }
}

void toggle(HWND w) {
    if (busy) return;
    if (recording) { stop(w); return; }
    destination = Destination::capture(api.Get());
    if (destination.secure) { show(w, L"Şifrə sahəsi · Başqa sahə seç"); return; }
    if (!mic.start(w)) { show(w, L"Mikrofonu və icazələri yoxla"); return; }
    recording = true;
    started = GetTickCount64();
    updateIcon();
    shortcut = RegisterHotKey(w, 1, MOD_NOREPEAT, VK_SPACE) != FALSE;
    SetTimer(w, 2, 1000, nullptr);
    SendMessageW(w, WM_TIMER, 2, 0);
}

void refreshSettings() {
    if (!settingsWindow) return;
    bool on = IsDlgButtonChecked(settingsWindow, 10) == BST_CHECKED;
    EnableWindow(GetDlgItem(settingsWindow, 11), on);
    EnableWindow(GetDlgItem(settingsWindow, 12), on);
    std::wstring text;
    if (!hotkeyOn) text = L"Qısayol söndürülüb. Saatın yanındakı ikona kliklə başla.";
    else if (hotkeyActive) text = shortcutTitle() + L" bas: danışmağa başla. Yenidən bas və ya Space: bitir.";
    else text = shortcutTitle() + L" başqa proqramda istifadə olunur. Başqa düymə seç.";
    SetDlgItemTextW(settingsWindow, 13, text.c_str());
}

void settingsChanged() {
    hotkeyOn = IsDlgButtonChecked(settingsWindow, 10) == BST_CHECKED;
    auto first = SendDlgItemMessageW(settingsWindow, 11, CB_GETCURSEL, 0, 0);
    auto second = SendDlgItemMessageW(settingsWindow, 12, CB_GETCURSEL, 0, 0);
    if (first >= 0 && first < 4) hotkeyMod = modifierChoices[first].value;
    auto keys = keyChoices();
    if (second >= 0 && second < static_cast<LRESULT>(keys.size())) hotkeyKey = keys[second].value;
    writeSetting(L"ShortcutOn", hotkeyOn);
    writeSetting(L"ShortcutModifier", hotkeyMod);
    writeSetting(L"ShortcutKey", hotkeyKey);
    applyShortcut(mainWindow);
    updateIcon();
    refreshSettings();
}

LRESULT CALLBACK settingsProcedure(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_COMMAND:
        if ((LOWORD(wp) == 10 && HIWORD(wp) == BN_CLICKED) ||
            ((LOWORD(wp) == 11 || LOWORD(wp) == 12) && HIWORD(wp) == CBN_SELCHANGE)) settingsChanged();
        if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL || LOWORD(wp) == 14) DestroyWindow(w);
        return 0;
    case WM_CTLCOLORSTATIC: {
        auto dc = reinterpret_cast<HDC>(wp);
        bool warning = reinterpret_cast<HWND>(lp) == GetDlgItem(w, 13) && hotkeyOn && !hotkeyActive;
        SetTextColor(dc, warning ? RGB(178, 58, 72) : GetSysColor(COLOR_WINDOWTEXT));
        SetBkColor(dc, GetSysColor(COLOR_WINDOW));
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    }
    case WM_DESTROY:
        settingsWindow = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

void openSettings() {
    if (settingsWindow) { SetForegroundWindow(settingsWindow); return; }
    HINSTANCE instance = GetModuleHandleW(nullptr);
    UINT dpi = GetDpiForSystem();
    auto px = [dpi](int v) { return MulDiv(v, static_cast<int>(dpi), 96); };
    RECT frame{0, 0, px(440), px(230)};
    AdjustWindowRectExForDpi(&frame, WS_CAPTION | WS_SYSMENU, FALSE, 0, dpi);
    int width = frame.right - frame.left, height = frame.bottom - frame.top;
    settingsWindow = CreateWindowExW(0, L"GoyAlmaSettingsWindow", L"GöyAlma Speech to Text · Ayarlar",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, (GetSystemMetrics(SM_CXSCREEN) - width) / 2,
        (GetSystemMetrics(SM_CYSCREEN) - height) / 2, width, height, nullptr, nullptr, instance, nullptr);
    if (!settingsWindow) return;
    if (uiFont) DeleteObject(uiFont);
    uiFont = CreateFontW(-MulDiv(10, static_cast<int>(dpi), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    auto add = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int cx, int cy, int id) {
        HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(cx), px(cy),
                                 settingsWindow, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        return c;
    };
    add(L"STATIC", L"Qısayol", 0, 24, 18, 390, 22, 0);
    add(L"BUTTON", L"Qısayolla başlat və bitir", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 46, 390, 24, 10);
    add(L"STATIC", L"1-ci düymə", 0, 24, 80, 170, 20, 0);
    add(L"STATIC", L"2-ci düymə", 0, 246, 80, 170, 20, 0);
    HWND first = add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 24, 102, 170, 300, 11);
    add(L"STATIC", L"+", SS_CENTER, 196, 105, 48, 22, 0);
    HWND second = add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 246, 102, 170, 300, 12);
    add(L"STATIC", L"", 0, 24, 140, 392, 40, 13);
    add(L"BUTTON", L"Bağla", BS_DEFPUSHBUTTON | WS_TABSTOP, 316, 188, 100, 30, 14);
    for (int i = 0; i < 4; ++i) {
        SendMessageW(first, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(modifierChoices[i].name));
        if (modifierChoices[i].value == hotkeyMod) SendMessageW(first, CB_SETCURSEL, i, 0);
    }
    auto keys = keyChoices();
    for (size_t i = 0; i < keys.size(); ++i) {
        SendMessageW(second, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(keys[i].name));
        if (keys[i].value == hotkeyKey) SendMessageW(second, CB_SETCURSEL, i, 0);
    }
    CheckDlgButton(settingsWindow, 10, hotkeyOn ? BST_CHECKED : BST_UNCHECKED);
    refreshSettings();
    ShowWindow(settingsWindow, SW_SHOW);
    SetForegroundWindow(settingsWindow);
}

void menu(HWND w) {
    HMENU m = CreatePopupMenu();
    if (recording) AppendMenuW(m, MF_STRING, 1, L"Yazını ləğv et");
    AppendMenuW(m, MF_STRING | (automatic ? MF_CHECKED : 0), 2, L"Kursora avtomatik yaz");
    AppendMenuW(m, MF_STRING, 3, L"Mikrofon icazələri");
    AppendMenuW(m, MF_STRING, 5, L"Ayarlar…");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, busy ? MF_GRAYED : MF_STRING, 4, L"Çıxış");
    POINT p{};
    GetCursorPos(&p);
    SetForegroundWindow(w);
    int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, w, nullptr);
    DestroyMenu(m);
    PostMessageW(w, WM_NULL, 0, 0);
    if (id == 1) stop(w, true);
    if (id == 2) {
        automatic = !automatic;
        DWORD value = automatic;
        RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\GoyAlmaSTT", L"Paste", REG_DWORD, &value, sizeof value);
    }
    if (id == 3) ShellExecuteW(nullptr, L"open", L"ms-settings:privacy-microphone", nullptr, nullptr, SW_SHOW);
    if (id == 4 && !busy) DestroyWindow(w);
    if (id == 5) openSettings();
}

LRESULT CALLBACK procedure(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == restart) { updateIcon(true); return 0; }
    switch (msg) {
    case trayEvent:
        if (lp == WM_LBUTTONUP) toggle(w);
        if (lp == WM_RBUTTONUP) menu(w);
        return 0;
    case WM_APP + 3:
        if (recording && !mic.refill()) { stop(w, true); show(w, L"Mikrofon bağlantısı kəsildi"); }
        return 0;
    case WM_HOTKEY:
        if (wp == 1) stop(w);
        if (wp == 2) toggle(w);
        return 0;
    case WM_TIMER:
        if (wp == 1 && !recording && !busy) ShowWindow(w, SW_HIDE);
        if (wp == 2 && recording) {
            int seconds = static_cast<int>((GetTickCount64() - started) / 1000);
            if (seconds >= 600) { stop(w); return 0; }
            wchar_t line[128]{};
            swprintf_s(line, L"Dinləyirəm   %02d:%02d   ·   %ls", seconds / 60, seconds % 60,
                       shortcut ? L"Space ilə bitir" : L"İkonla bitir");
            show(w, line, false);
        }
        return 0;
    case complete:
        if (!busy || !worker.joinable()) return 0;
        worker.join();
        busy = false;
        updateIcon();
        if (discard) ShowWindow(w, SW_HIDE);
        else if (failed) show(w, L"Modeli və boş yaddaşı yoxla");
        else if (transcript.empty()) show(w, L"Nitq eşidilmədi");
        else {
            show(w, destination.deliver(w, api.Get(), transcript, automatic));
            PlaySoundW(MAKEINTRESOURCEW(201), GetModuleHandleW(nullptr), SND_RESOURCE | SND_ASYNC | SND_NODEFAULT);
        }
        transcript.clear();
        destination = {};
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(w, &ps);
        RECT rect{};
        GetClientRect(w, &rect);
        auto brush = CreateSolidBrush(RGB(13, 31, 75));
        FillRect(dc, &rect, brush);
        DeleteObject(brush);
        auto old = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(245, 250, 255));
        wchar_t line[160]{};
        GetWindowTextW(w, line, 160);
        DrawTextW(dc, line, -1, &rect, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
        SelectObject(dc, old);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND) { stop(w, true); discard = true; }
        return TRUE;
    case WM_CLOSE:
        if (!busy) DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        UnregisterHotKey(w, 2);
        if (settingsWindow) DestroyWindow(settingsWindow);
        stop(w, true);
        Shell_NotifyIconW(NIM_DELETE, &tray);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

int test(bool installed) {
    if (audible({}) || audible(std::vector<float>(16000)) ||
        !audible(std::vector<float>(16000, 0.04f))) return 1;
    if (!RegisterHotKey(nullptr, 1, MOD_NOREPEAT, VK_SPACE)) return 2;
    UnregisterHotKey(nullptr, 1);
    if (keyChoices().size() != 51 || wcscmp(keyName(VK_F12), L"F12") || wcscmp(keyName('Q'), L"Q")) return 4;
    try { recognize(std::vector<float>(16000, 0.04f)); } catch (...) { return installed ? 3 : 0; }
    return installed ? 0 : 3;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (wcscmp(args, L"--test") == 0) return test(false);
    if (wcscmp(args, L"--verify-model") == 0) return test(true);
    if (!IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE)) {
        MessageBoxW(nullptr, L"AVX2 dəstəyi olan prosessor tələb olunur.", title, MB_ICONERROR);
        return 1;
    }
    auto mutex = CreateMutexW(nullptr, FALSE, L"Local\\GoyAlmaSTT1");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&api));
    DWORD value = 1, size = sizeof value;
    if (!RegGetValueW(HKEY_CURRENT_USER, L"Software\\GoyAlmaSTT", L"Paste", RRF_RT_REG_DWORD, nullptr, &value, &size))
        automatic = value != 0;
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = procedure;
    wc.lpszClassName = L"GoyAlmaSpeechWindow";
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(101));
    if (!RegisterClassW(&wc)) return 1;
    WNDCLASSW sc{};
    sc.hInstance = instance;
    sc.lpfnWndProc = settingsProcedure;
    sc.lpszClassName = L"GoyAlmaSettingsWindow";
    sc.hIcon = wc.hIcon;
    sc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    sc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    if (!RegisterClassW(&sc)) return 1;
    loadShortcut();
    HWND w = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
        wc.lpszClassName, title, WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
    if (!w) return 1;
    mainWindow = w;
    applyShortcut(w);
    font = CreateFontW(-MulDiv(14, GetDpiForWindow(w), 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE,
                       FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    tray.cbSize = sizeof tray;
    tray.hWnd = w;
    tray.uID = 1;
    tray.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    tray.uCallbackMessage = trayEvent;
    updateIcon(true);
    show(w, L"GöyAlma hazırdır  ·  Saatın yanına bax");
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (settingsWindow && IsDialogMessageW(settingsWindow, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (worker.joinable()) worker.join();
    DeleteObject(font);
    if (uiFont) DeleteObject(uiFont);
    destination = {};
    api.Reset();
    CoUninitialize();
    CloseHandle(mutex);
    return 0;
}
