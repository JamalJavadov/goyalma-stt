#include <windows.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <algorithm>
#include <thread>
#include <fstream>
#include <filesystem>
#include <intrin.h>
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

void updateIcon(bool create = false) {
    tray.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(recording ? 102 : 101));
    wcscpy_s(tray.szTip, recording ? L"Space ilə bitir" : busy ? L"Mətn hazırlanır…" : title);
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

void menu(HWND w) {
    HMENU m = CreatePopupMenu();
    if (recording) AppendMenuW(m, MF_STRING, 1, L"Yazını ləğv et");
    AppendMenuW(m, MF_STRING | (automatic ? MF_CHECKED : 0), 2, L"Kursora avtomatik yaz");
    AppendMenuW(m, MF_STRING, 3, L"Mikrofon icazələri");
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
    HWND w = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
        wc.lpszClassName, title, WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
    if (!w) return 1;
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
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (worker.joinable()) worker.join();
    DeleteObject(font);
    destination = {};
    api.Reset();
    CoUninitialize();
    CloseHandle(mutex);
    return 0;
}
