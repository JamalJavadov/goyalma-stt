#pragma once
// Main window: shortcut, automatic typing and microphone access in one place. Real Win32 buttons and
// checkboxes stay underneath, so Tab, Space and screen readers work; only their look is drawn here.
#include "ui.h"
#include <commctrl.h>
#include <dwmapi.h>
#include <functional>

struct SettingsState {
    bool on = true, available = true, automatic = true;
    std::wstring first = L"Alt", second = L"Space";
};

class SettingsWindow {
public:
    enum { shortcutBox = 10, firstButton, secondButton, automaticBox, microphoneButton, githubButton, siteButton };
    static constexpr int width = 580, height = 566;
    std::function<SettingsState()> state;
    std::function<void(int)> action;
    HWND window = nullptr;

    void refresh() {
        if (!window) return;
        auto s = state();
        auto check = [&](int id, bool on) {
            SendDlgItemMessageW(window, id, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
        };
        check(shortcutBox, s.on);
        check(automaticBox, s.automatic);
        SetDlgItemTextW(window, firstButton, (L"1-ci düymə: " + s.first).c_str());
        SetDlgItemTextW(window, secondButton, (L"2-ci düymə: " + s.second).c_str());
        EnableWindow(GetDlgItem(window, firstButton), s.on);
        EnableWindow(GetDlgItem(window, secondButton), s.on);
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }

    bool open(HINSTANCE instance, UINT forcedDpi = 0) {
        if (window) {
            ShowWindow(window, SW_RESTORE);
            SetForegroundWindow(window);
            refresh();
            return true;
        }
        static bool registered = false;
        if (!registered) {
            WNDCLASSW wc{};
            wc.hInstance = instance;
            wc.lpfnWndProc = procedure;
            wc.lpszClassName = L"GoyAlmaSettingsWindow";
            wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(101));
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            if (!RegisterClassW(&wc)) return false;
            registered = true;
        }
        POINT cursor{};
        GetCursorPos(&cursor);
        MONITORINFO screen{sizeof screen};
        GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY), &screen);
        forced = forcedDpi != 0;
        dpi = forced ? forcedDpi : GetDpiForSystem();
        window = CreateWindowExW(0, L"GoyAlmaSettingsWindow", L"GöyAlma Speech to Text",
            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
            screen.rcWork.left, screen.rcWork.top, 100, 100, nullptr, nullptr, instance, this);
        if (!window) return false;
        if (!forced) dpi = GetDpiForWindow(window);
        BOOL dark = TRUE;
        COLORREF caption = RGB(0x0A, 0x11, 0x20);
        DwmSetWindowAttribute(window, 20, &dark, sizeof dark);       // dark title bar, Windows 10 2004+
        DwmSetWindowAttribute(window, 35, &caption, sizeof caption); // caption colour, Windows 11
        auto add = [&](const wchar_t* text, DWORD style, int id) {
            CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 10, 10, window,
                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        };
        add(L"Qısayolla başlat və bitir", BS_AUTOCHECKBOX, shortcutBox);
        add(L"1-ci düymə", BS_PUSHBUTTON, firstButton);
        add(L"2-ci düymə", BS_PUSHBUTTON, secondButton);
        add(L"Kursora avtomatik yaz", BS_AUTOCHECKBOX, automaticBox);
        add(L"Mikrofon icazəsini yoxla", BS_PUSHBUTTON, microphoneButton);
        add(L"GitHub", BS_PUSHBUTTON, githubButton);
        add(L"itsgoyalma.com", BS_PUSHBUTTON, siteButton);
        RECT frame{0, 0, px(width), px(height)};
        AdjustWindowRectExForDpi(&frame, static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE)), FALSE, 0, dpi);
        int w = frame.right - frame.left, h = frame.bottom - frame.top;
        auto& r = screen.rcWork;
        SetWindowPos(window, nullptr, std::max<int>(r.left, (r.left + r.right - w) / 2),
                     std::max<int>(r.top, (r.top + r.bottom - h) / 2), w, h, SWP_NOZORDER);
        place();
        refresh();
        ShowWindow(window, SW_SHOW);
        SetForegroundWindow(window);
        return true;
    }

    /// Client area as a picture, for screenshots and design review.
    bool picture(const std::wstring& file) {
        RECT r{};
        GetClientRect(window, &r);
        HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateCompatibleBitmap(screen, r.right, r.bottom);
        auto old = SelectObject(dc, bitmap);
        paint(dc, r);
        for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
            RECT c{};
            GetWindowRect(child, &c);
            MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&c), 2);
            SetViewportOrgEx(dc, c.left, c.top, nullptr);
            control(dc, child, 0);
            SetViewportOrgEx(dc, 0, 0, nullptr);
        }
        SelectObject(dc, old);
        bool ok;
        { Gdiplus::Bitmap image(bitmap, nullptr); ok = ui::savePng(image, file); }
        DeleteObject(bitmap);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        return ok;
    }

    /// What is really on the screen, controls included.
    bool photo(const std::wstring& file) {
        SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        auto end = GetTickCount64() + 600;
        MSG msg{};
        while (GetTickCount64() < end) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
            Sleep(10);
        }
        RECT r{};
        GetWindowRect(window, &r);
        HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateCompatibleBitmap(screen, r.right - r.left, r.bottom - r.top);
        auto old = SelectObject(dc, bitmap);
        BitBlt(dc, 0, 0, r.right - r.left, r.bottom - r.top, screen, r.left, r.top, SRCCOPY);
        SelectObject(dc, old);
        bool ok;
        { Gdiplus::Bitmap image(bitmap, nullptr); ok = ui::savePng(image, file); }
        DeleteObject(bitmap);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        return ok;
    }

private:
    UINT dpi = 96;
    bool forced = false;
    int px(int v) const { return MulDiv(v, static_cast<int>(dpi), 96); }

    void place() {
        auto put = [&](int id, int x, int y, int w, int h) {
            SetWindowPos(GetDlgItem(window, id), nullptr, px(x), px(y), px(w), px(h), SWP_NOZORDER);
        };
        put(shortcutBox, 498, 278, 42, 25);
        put(firstButton, 40, 330, 236, 36);
        put(secondButton, 304, 330, 236, 36);
        put(automaticBox, 498, 424, 42, 25);
        put(microphoneButton, 434, 478, 106, 30);
        put(githubButton, 402, 531, 44, 24);
        put(siteButton, 464, 531, 92, 24);
    }

    /// Background shared by the window and its controls, so rounded corners blend in.
    void paint(HDC target, RECT r) {
        using namespace Gdiplus;
        using namespace ui;
        Graphics g(target);
        REAL scale = dpi / 96.0f;
        SolidBrush ground(hex(base));
        g.FillRectangle(&ground, 0, 0, static_cast<INT>(r.right), static_cast<INT>(r.bottom));
        Canvas c(g, scale);
        {
            GraphicsPath glow;
            glow.AddEllipse(RectF(70, -470, 900, 900));
            PathGradientBrush light(&glow);
            Color outer[] = {hex(primary, 0)};
            int count = 1;
            light.SetCenterColor(hex(primary, 66));
            light.SetSurroundColors(outer, &count);
            g.FillPath(&light, &glow);
        }
        auto s = state();
        bool usable = s.on && s.available;
        c.write(L"GöyAlma Speech to Text", RectF(88, 20, 330, 26), 19, text, true);
        c.write(L"Azərbaycan dilində danış, mətn özü yazılsın", RectF(88, 44, 330, 20), 13, muted);
        c.box(RectF(460, 29, 96, 28), 14, hex(panel), hex(pale, 40));
        c.sign(true, 478, 43);
        c.write(L"Hazırdır", RectF(491, 29, 62, 27), 12.5f, text, true);

        c.gradient(RectF(24, 84, 532, 146), 16, hex(0x17306E), hex(0x0D1C44), hex(sky, 72), 20);
        if (usable) {
            const std::wstring words = L"bas və danış";
            REAL a = c.measure(s.first, 15, true) + 30, b = c.measure(s.second, 15, true) + 30, w = c.measure(words, 17, true);
            REAL x = (width - (a + b + w + 50)) / 2;
            c.keycap(s.first, x, 101, true);
            c.write(L"+", RectF(x + a, 101, 32, 37), 17, muted, true, 1);
            c.keycap(s.second, x + a + 32, 101, true);
            c.write(words, RectF(x + a + b + 50, 101, w + 4, 37), 17, text, true);
        } else {
            c.write(L"Saatın yanındakı göy almaya kliklə və danış", RectF(24, 101, 532, 37), 17, text, true, 1);
        }
        const std::wstring last = s.automatic ? L"Mətn kursora yazılır" : L"Mətn panoya köçürülür";
        struct { Icon icon; std::wstring title, detail; } steps[] = {
            {Icon::cursor, L"Kursoru qoy", L"Yazmaq istədiyin yerə"}, {Icon::wave, L"Danış", L"10 dəqiqəyə qədər"},
            {Icon::check, L"Space ilə bitir", last}};
        for (int i = 0; i < 3; ++i) {
            REAL x = 24 + i * 177.33f;
            c.icon(steps[i].icon, x + 88.66f, 163, hex(sky), 0.85f);
            c.write(steps[i].title, RectF(x, 176, 177.33f, 20), 13.5f, text, true, 1);
            c.write(steps[i].detail, RectF(x, 195, 177.33f, 20), 12.5f, 0xC3D0E8, false, 1);
        }

        c.write(L"Qısayol", RectF(28, 240, 300, 20), 13, muted, true);
        c.box(RectF(24, 264, 532, 114), 14, hex(panel), hex(pale, 31));
        c.write(L"Qısayolla başlat və bitir", RectF(40, 271, 430, 20), 14, text, true);
        bool clash = s.on && !s.available;
        if (clash) c.icon(Icon::alert, 45, 301, hex(bad), 0.75f);
        c.write(!s.on ? L"Söndürülüb. Saatın yanındakı göy almaya kliklə"
                : clash ? L"Bu birləşmə başqa proqramda məşğuldur. Başqa düymə seç"
                        : L"Eyni düymələr yazını həm başladır, həm bitirir",
                RectF(clash ? 54.0f : 40.0f, 291, 420, 20), 12.5f, clash ? bad : muted);
        Pen line(hex(pale, 31), 1);
        g.DrawLine(&line, 40.0f, 318.5f, 555.0f, 318.5f);
        c.write(L"+", RectF(276, 330, 28, 34), 15, muted, true, 1);

        c.write(L"Yazı və icazə", RectF(28, 388, 300, 20), 13, muted, true);
        c.box(RectF(24, 411, 532, 108), 14, hex(panel), hex(pale, 31));
        c.write(L"Kursora avtomatik yaz", RectF(40, 417, 430, 20), 14, text, true);
        c.write(L"Söndürsən, mətn yalnız panoya köçürülür (Ctrl + V)", RectF(40, 437, 440, 20), 12.5f, muted);
        g.DrawLine(&line, 40.0f, 465.5f, 555.0f, 465.5f);
        c.write(L"Mikrofon", RectF(40, 471, 380, 20), 14, text, true);
        c.write(L"Səsin gəlmirsə, Windows icazəsini burada yoxla", RectF(40, 491, 390, 20), 12.5f, muted);

        c.icon(Icon::lock, 34, 542, hex(muted), 0.72f);
        c.write(L"Səs və mətn bu kompüterdə qalır", RectF(46, 532, 230, 21), 12.5f, muted);
        c.write(L"Versiya " APP_VERSION L"   ·", RectF(270, 532, 126, 21), 12.5f, muted, false, 2);
        c.write(L"·", RectF(448, 532, 18, 21), 12.5f, muted, false, 1);
        HICON logo = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, px(50), px(50), 0));
        g.Flush(FlushIntentionSync);
        if (logo) {
            HDC dc = g.GetHDC();
            DrawIconEx(dc, px(26), px(17), logo, px(50), px(50), 0, nullptr, DI_NORMAL);
            g.ReleaseHDC(dc);
            DestroyIcon(logo);
        }
    }

    void control(HDC target, HWND child, UINT flags) {
        using namespace Gdiplus;
        using namespace ui;
        RECT area{}, client{}, own{};
        GetClientRect(child, &own);
        GetClientRect(window, &client);
        GetWindowRect(child, &area);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&area), 2);
        HDC dc = CreateCompatibleDC(target);
        HBITMAP bitmap = CreateCompatibleBitmap(target, own.right, own.bottom);
        auto old = SelectObject(dc, bitmap);
        SetViewportOrgEx(dc, -area.left, -area.top, nullptr);
        paint(dc, client);
        SetViewportOrgEx(dc, 0, 0, nullptr);
        {
            Graphics g(dc);
            REAL scale = dpi / 96.0f;
            Canvas c(g, scale);
            RectF r(0, 0, own.right / scale, own.bottom / scale);
            auto s = state();
            int id = GetDlgCtrlID(child);
            bool focus = (flags & CDIS_FOCUS) && !(SendMessageW(child, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);
            bool hot = (flags & CDIS_HOT) != 0, down = (flags & CDIS_SELECTED) != 0;
            if (id == shortcutBox || id == automaticBox) {
                bool on = id == shortcutBox ? s.on : s.automatic;
                c.box(r, 12.5f, hex(on ? primary : 0x24324F), focus ? hex(text) : on ? hex(sky, 140) : hex(edge), focus ? 2.0f : 1.0f);
                SolidBrush knob(hex(0xFFFFFF));
                g.FillEllipse(&knob, RectF(on ? r.Width - 21.5f : 3.5f, 3.5f, 18, 18));
            } else if (id == firstButton || id == secondButton) {
                bool clash = s.on && !s.available;
                int alpha = s.on ? 255 : 110;
                c.box(r, 9, hex(hot ? 0x22365F : raised, s.on ? 255 : 120), focus ? hex(text) : hex(clash ? bad : edge, alpha),
                      focus || clash ? 1.6f : 1.0f);
                c.write(id == firstButton ? L"1-ci düymə" : L"2-ci düymə", RectF(12, 0, 100, 35), 12.5f, muted, false, 0, alpha);
                c.write(id == firstButton ? s.first : s.second, RectF(100, 0, r.Width - 129, 35), 13.5f, text, true, 2, alpha);
                Pen arrow(hex(muted, alpha), 1.6f);
                arrow.SetStartCap(LineCapRound); arrow.SetEndCap(LineCapRound); arrow.SetLineJoin(LineJoinRound);
                PointF p[] = {{r.Width - 20, 16}, {r.Width - 16, 20}, {r.Width - 12, 16}};
                g.DrawLines(&arrow, p, 3);
            } else if (id == microphoneButton) {
                c.box(r, 8, hex(down ? 0x1C4FD5 : hot ? 0x2F68FF : primary), focus ? hex(text) : hex(primary), focus ? 2.0f : 1.0f);
                c.write(L"İcazəni yoxla", RectF(0, 0, r.Width, r.Height - 1), 13, 0xFFFFFF, true, 1);
            } else {
                c.write(id == githubButton ? L"GitHub" : L"itsgoyalma.com", RectF(0, 1, r.Width, 21), 12.5f, sky, false, id == githubButton ? 1 : 2);
                if (hot || focus) {
                    Pen under(hex(sky), focus ? 2.0f : 1.0f);
                    g.DrawLine(&under, 2.0f, r.Height - 3, r.Width - 1, r.Height - 3);
                }
            }
        }
        BitBlt(target, 0, 0, own.right, own.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }

    static LRESULT CALLBACK procedure(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
            return DefWindowProcW(w, msg, wp, lp);
        }
        auto self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(w, GWLP_USERDATA));
        if (!self || !self->window) return DefWindowProcW(w, msg, wp, lp);
        switch (msg) {
        case WM_COMMAND:
            if (LOWORD(wp) == IDCANCEL) { DestroyWindow(w); return 0; }
            if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) >= shortcutBox) self->action(LOWORD(wp));
            return 0;
        case WM_NOTIFY: {
            auto draw = reinterpret_cast<NMCUSTOMDRAW*>(lp);
            if (draw->hdr.code != static_cast<UINT>(NM_CUSTOMDRAW)) break;
            // Buttons announce the erase stage first; skipping the default there also skips the paint stage.
            if (draw->dwDrawStage != CDDS_PREERASE && draw->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
            self->control(draw->hdc, draw->hdr.hwndFrom, draw->uItemState);
            return CDRF_SKIPDEFAULT;
        }
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(w, &ps);
            RECT r{};
            GetClientRect(w, &r);
            HDC memory = CreateCompatibleDC(dc);
            HBITMAP bitmap = CreateCompatibleBitmap(dc, r.right, r.bottom);
            auto old = SelectObject(memory, bitmap);
            self->paint(memory, r);
            BitBlt(dc, 0, 0, r.right, r.bottom, memory, 0, 0, SRCCOPY);
            SelectObject(memory, old);
            DeleteObject(bitmap);
            DeleteDC(memory);
            EndPaint(w, &ps);
            return 0;
        }
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO*>(lp)->ptMaxTrackSize = {8000, 8000};
            return 0;
        case WM_DPICHANGED: {
            if (self->forced) return 0;
            self->dpi = HIWORD(wp);
            auto r = reinterpret_cast<RECT*>(lp);
            SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            self->place();
            RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
            return 0;
        }
        case WM_DESTROY:
            self->window = nullptr;
            return 0;
        }
        return DefWindowProcW(w, msg, wp, lp);
    }
};
