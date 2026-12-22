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
#define APP_VERSION L"1.4.0"
#include "settings.h"
using ui::Phase;

bool audible(const std::vector<float>&);
std::wstring recognize(const std::vector<float>&);

constexpr UINT trayEvent = WM_APP + 1, complete = WM_APP + 2, showSettings = WM_APP + 4;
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
ui::Hud hud;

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
HWND mainWindow = nullptr;
SettingsWindow settings;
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

/// Paints the panel into a per-pixel-alpha layered window: smooth corners at any scale.
void drawHud(HWND w) {
    UINT dpi = GetDpiForWindow(w);
    POINT cursor{};
    GetCursorPos(&cursor);
    static POINT corner{};
    static UINT anchored = 0;
    HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
    int width = MulDiv(ui::hudWidth, static_cast<int>(dpi), 96), height = MulDiv(ui::hudHeight, static_cast<int>(dpi), 96);
    // Keep the panel still while it is visible; choose the screen only when it appears.
    if (!IsWindowVisible(w) || anchored != dpi) {
        MONITORINFO screen{sizeof screen};
        GetMonitorInfoW(monitor, &screen);
        corner = {(screen.rcWork.left + screen.rcWork.right - width) / 2, screen.rcWork.bottom - height - MulDiv(24, static_cast<int>(dpi), 96)};
        SetWindowPos(w, HWND_TOPMOST, corner.x, corner.y, width, height, SWP_NOACTIVATE);
        anchored = dpi;
        if (GetDpiForWindow(w) != dpi) { drawHud(w); return; }
    }
    BITMAPINFO info{};
    info.bmiHeader = {sizeof info.bmiHeader, width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* pixels = nullptr;
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (bitmap) {
        auto old = SelectObject(dc, bitmap);
        {
            Gdiplus::Bitmap image(width, height, width * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(pixels));
            Gdiplus::Graphics graphics(&image);
            ui::drawHud(graphics, hud, dpi / 96.0f);
        }
        SIZE size{width, height};
        POINT origin{};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(w, screen, &corner, &size, dc, &origin, 0, &blend, ULW_ALPHA);
        SelectObject(dc, old);
        DeleteObject(bitmap);
    }
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
}

void show(HWND w, Phase phase, const wchar_t* title_, const wchar_t* detail = L"", bool brief = true) {
    KillTimer(w, 1);
    KillTimer(w, 3);
    hud.phase = phase;
    hud.title = title_;
    hud.detail = detail;
    SetWindowTextW(w, detail[0] ? (hud.title + L". " + detail).c_str() : title_);
    drawHud(w);
    SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    NotifyWinEvent(EVENT_SYSTEM_ALERT, w, OBJID_WINDOW, CHILDID_SELF);
    if (brief) SetTimer(w, 1, 3300, nullptr);
    BOOL motion = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &motion, 0);
    if (phase == Phase::working && motion) SetTimer(w, 3, 33, nullptr);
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
    if (!audible(samples)) { destination = {}; show(w, Phase::problem, L"Nitq eşidilmədi", L"Mikrofona yaxınlaşıb yenidən danış"); return; }
    busy = true;
    discard = false;
    updateIcon();
    show(w, Phase::working, L"Mətn hazırlanır…", L"Bu kompüterdə, internetsiz", false);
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
        show(w, Phase::problem, L"Səs emal olunmadı", L"Yenidən cəhd et");
    }
}

void toggle(HWND w) {
    if (busy) return;
    if (recording) { stop(w); return; }
    destination = Destination::capture(api.Get());
    if (destination.secure) { show(w, Phase::problem, L"Şifrə sahəsi", L"Başqa mətn sahəsi seç"); return; }
    if (!mic.start(w)) { show(w, Phase::problem, L"Mikrofon açılmadı", L"Mikrofonu və icazəni yoxla"); return; }
    recording = true;
    started = GetTickCount64();
    updateIcon();
    shortcut = RegisterHotKey(w, 1, MOD_NOREPEAT, VK_SPACE) != FALSE;
    hud.levels = {};
    hud.seconds = 0;
    hud.finish = shortcut ? L"Space" : L"İkon";
    show(w, Phase::listening, L"Dinləyirəm", L"", false);
    SetTimer(w, 2, 66, nullptr);
}

void setAutomatic(bool on) {
    automatic = on;
    writeSetting(L"Paste", on);
}

/// Key list under a field. Letters, digits and F keys sit in their own columns.
void chooseKey(bool first) {
    HMENU m = CreatePopupMenu();
    auto keys = keyChoices();
    if (first) for (int i = 0; i < 4; ++i)
        AppendMenuW(m, MF_STRING | (modifierChoices[i].value == hotkeyMod ? MF_CHECKED : 0), i + 1, modifierChoices[i].name);
    else for (size_t i = 0; i < keys.size(); ++i)
        AppendMenuW(m, MF_STRING | (keys[i].value == hotkeyKey ? MF_CHECKED : 0) |
                    (i == 3 || i == 16 || i == 29 || i == 39 ? MF_MENUBARBREAK : 0), i + 1, keys[i].name);
    RECT r{};
    GetWindowRect(GetDlgItem(settings.window, first ? SettingsWindow::firstButton : SettingsWindow::secondButton), &r);
    int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTBUTTON, r.left, r.bottom + 4, 0, settings.window, nullptr);
    DestroyMenu(m);
    if (!id) return;
    if (first) hotkeyMod = modifierChoices[id - 1].value; else hotkeyKey = keys[id - 1].value;
}

void settingsAction(int id) {
    switch (id) {
    case SettingsWindow::shortcutBox: hotkeyOn = !hotkeyOn; break;
    case SettingsWindow::firstButton: chooseKey(true); break;
    case SettingsWindow::secondButton: chooseKey(false); break;
    case SettingsWindow::automaticBox: setAutomatic(!automatic); settings.refresh(); return;
    case SettingsWindow::microphoneButton:
        ShellExecuteW(nullptr, L"open", L"ms-settings:privacy-microphone", nullptr, nullptr, SW_SHOW); return;
    case SettingsWindow::githubButton:
        ShellExecuteW(nullptr, L"open", L"https://github.com/JamalJavadov/goyalma-stt", nullptr, nullptr, SW_SHOW); return;
    case SettingsWindow::siteButton:
        ShellExecuteW(nullptr, L"open", L"https://itsgoyalma.com", nullptr, nullptr, SW_SHOW); return;
    }
    writeSetting(L"ShortcutOn", hotkeyOn);
    writeSetting(L"ShortcutModifier", hotkeyMod);
    writeSetting(L"ShortcutKey", hotkeyKey);
    applyShortcut(mainWindow);
    updateIcon();
    settings.refresh();
}

void openSettings() {
    settings.state = [] { return SettingsState{hotkeyOn, hotkeyActive, automatic, modifierName(hotkeyMod), keyName(hotkeyKey)}; };
    settings.action = settingsAction;
    settings.open(GetModuleHandleW(nullptr));
}

void menu(HWND w) {
    HMENU m = CreatePopupMenu();
    if (recording) {
        AppendMenuW(m, MF_STRING, 6, L"Bitir və yaz");
        AppendMenuW(m, MF_STRING, 1, L"Ləğv et");
    } else {
        AppendMenuW(m, MF_STRING | (automatic ? MF_CHECKED : 0), 2, L"Kursora avtomatik yaz");
        AppendMenuW(m, MF_STRING, 5, L"Ayarlar…");
        SetMenuDefaultItem(m, 5, FALSE);
    }
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, busy ? MF_GRAYED : MF_STRING, 4, L"Çıxış");
    POINT p{};
    GetCursorPos(&p);
    SetForegroundWindow(w);
    int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, w, nullptr);
    DestroyMenu(m);
    PostMessageW(w, WM_NULL, 0, 0);
    if (id == 1) stop(w, true);
    if (id == 6) stop(w);
    if (id == 2) { setAutomatic(!automatic); settings.refresh(); }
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
        if (recording && !mic.refill()) { stop(w, true); show(w, Phase::problem, L"Mikrofon bağlantısı kəsildi", L"Mikrofonu yoxla"); }
        return 0;
    case showSettings:
        openSettings();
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
            hud.seconds = seconds;
            std::rotate(hud.levels.begin(), hud.levels.begin() + 1, hud.levels.end());
            // Speech peaks sit around 0.02-0.5; the square root keeps quiet voices visible.
            hud.levels.back() = std::min(1.0f, std::sqrt(mic.level()) * 1.35f);
            drawHud(w);
        }
        if (wp == 3) {
            if (!busy) KillTimer(w, 3);
            else { hud.turn = std::fmod(hud.turn + 11.0f, 360.0f); drawHud(w); }
        }
        return 0;
    case complete:
        if (!busy || !worker.joinable()) return 0;
        worker.join();
        busy = false;
        updateIcon();
        if (discard) ShowWindow(w, SW_HIDE);
        else if (failed) show(w, Phase::problem, L"Səs emal olunmadı", L"Boş yaddaşı yoxla, proqramı yenidən aç");
        else if (transcript.empty()) show(w, Phase::problem, L"Nitq eşidilmədi", L"Mikrofona yaxınlaşıb yenidən danış");
        else {
            switch (destination.deliver(w, api.Get(), transcript, automatic)) {
            case Outcome::typed: show(w, Phase::done, L"Mətn yazıldı", L"Panoda da var: Ctrl + V"); break;
            case Outcome::copied: show(w, Phase::done, L"Mətn kopyalandı", L"Yapışdırmaq üçün Ctrl + V bas"); break;
            case Outcome::failed: show(w, Phase::problem, L"Kopyalama alınmadı", L"Yenidən cəhd et"); break;
            }
            PlaySoundW(MAKEINTRESOURCEW(201), GetModuleHandleW(nullptr), SND_RESOURCE | SND_ASYNC | SND_NODEFAULT);
        }
        transcript.clear();
        destination = {};
        return 0;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND) { stop(w, true); discard = true; }
        return TRUE;
    case WM_CLOSE:
        if (!busy) DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        UnregisterHotKey(w, 2);
        if (settings.window) DestroyWindow(settings.window);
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

/// `--preview <folder>`: writes every window and state as PNG with sample values. Touches no settings.
int preview(const std::wstring& folder) {
    CreateDirectoryW(folder.c_str(), nullptr);
    struct { const wchar_t* name; Phase phase; const wchar_t* title; const wchar_t* detail; } states[] = {
        {L"listening", Phase::listening, L"Dinləyirəm", L""},
        {L"working", Phase::working, L"Mətn hazırlanır…", L"Bu kompüterdə, internetsiz"},
        {L"done", Phase::done, L"Mətn yazıldı", L"Panoda da var: Ctrl + V"},
        {L"copied", Phase::done, L"Mətn kopyalandı", L"Yapışdırmaq üçün Ctrl + V bas"},
        {L"silent", Phase::problem, L"Nitq eşidilmədi", L"Mikrofona yaxınlaşıb yenidən danış"},
        {L"secure", Phase::problem, L"Şifrə sahəsi", L"Başqa mətn sahəsi seç"},
        {L"start", Phase::note, L"GöyAlma hazırdır", L"Saatın yanındakı göy almaya bax"}};
    bool ok = true;
    for (auto& s : states) {
        ui::Hud sample;
        sample.phase = s.phase;
        sample.title = s.title;
        sample.detail = s.detail;
        sample.seconds = 12;
        sample.turn = 250;
        for (int i = 0; i < ui::bars; ++i)
            sample.levels[i] = std::sqrt(std::abs(std::sin(i * 0.55f) * std::cos(i * 0.21f)) * 0.42f + 0.01f) * 1.35f;
        Gdiplus::Bitmap image(ui::hudWidth * 3, ui::hudHeight * 3, PixelFormat32bppPARGB);
        { Gdiplus::Graphics graphics(&image); ui::drawHud(graphics, sample, 3); }
        ok &= ui::savePng(image, folder + L"\\" + s.name + L".png");
    }
    struct { const wchar_t* name; SettingsState state; } windows[] = {
        {L"window", {}}, {L"window-conflict", {true, false, true}}, {L"window-off", {false, true, false}}};
    for (auto& s : windows) {
        SettingsWindow sample;
        sample.state = [&s] { return s.state; };
        sample.action = [](int) {};
        ok &= sample.open(GetModuleHandleW(nullptr), 288) && sample.picture(folder + L"\\" + s.name + L".png");
        if (sample.window) DestroyWindow(sample.window);
    }
    SettingsWindow live;
    live.state = [] { return SettingsState{}; };
    live.action = [](int) {};
    ok &= live.open(GetModuleHandleW(nullptr), 96) && live.photo(folder + L"\\live.png");
    if (live.window) DestroyWindow(live.window);
    return ok ? 0 : 5;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (wcscmp(args, L"--test") == 0) return test(false);
    if (wcscmp(args, L"--verify-model") == 0) return test(true);
    if (!IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE)) {
        MessageBoxW(nullptr, L"AVX2 dəstəyi olan prosessor tələb olunur.", title, MB_ICONERROR);
        return 1;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ULONG_PTR graphics = 0;
    Gdiplus::GdiplusStartupInput startup;
    if (Gdiplus::GdiplusStartup(&graphics, &startup, nullptr) != Gdiplus::Ok) return 1;
    if (wcsncmp(args, L"--preview ", 10) == 0) return preview(args + 10);
    auto mutex = CreateMutexW(nullptr, FALSE, L"Local\\GoyAlmaSTT1");
    if (!mutex) return 0;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // Opening the app again shows the window of the copy that is already running.
        if (HWND running = FindWindowW(L"GoyAlmaSpeechWindow", nullptr)) {
            DWORD process = 0;
            GetWindowThreadProcessId(running, &process);
            AllowSetForegroundWindow(process);
            PostMessageW(running, showSettings, 0, 0);
        }
        return 0;
    }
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
    loadShortcut();
    HWND w = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_LAYERED,
        wc.lpszClassName, title, WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
    if (!w) return 1;
    mainWindow = w;
    applyShortcut(w);
    tray.cbSize = sizeof tray;
    tray.hWnd = w;
    tray.uID = 1;
    tray.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    tray.uCallbackMessage = trayEvent;
    updateIcon(true);
    show(w, Phase::note, L"GöyAlma hazırdır", L"Saatın yanındakı göy almaya bax");
    if (!readSetting(L"Welcomed", 0)) {
        writeSetting(L"Welcomed", 1);
        openSettings();
    }
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (settings.window && IsDialogMessageW(settings.window, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (worker.joinable()) worker.join();
    destination = {};
    api.Reset();
    CoUninitialize();
    Gdiplus::GdiplusShutdown(graphics);
    CloseHandle(mutex);
    return 0;
}
