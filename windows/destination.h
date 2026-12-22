#pragma once
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <string>
#include <vector>
using Microsoft::WRL::ComPtr;

enum class Outcome { typed, copied, failed };

struct Destination {
    HWND window = nullptr;
    HWND focus = nullptr;
    DWORD process = 0;
    bool secure = false;
    ComPtr<IUIAutomationElement> element;

    static Destination capture(IUIAutomation* api) {
        Destination dst;
        dst.window = GetForegroundWindow();
        GUITHREADINFO info{sizeof info};
        if (!dst.window || !GetGUIThreadInfo(GetWindowThreadProcessId(dst.window, &dst.process), &info))
            return dst;
        dst.focus = info.hwndFocus;
        if (!api || FAILED(api->GetFocusedElement(&dst.element)) || !dst.element) return dst;
        BOOL password = FALSE;
        if (SUCCEEDED(dst.element->get_CurrentIsPassword(&password))) dst.secure = password != FALSE;
        int pid = 0;
        // Only keep the element when it belongs to the foreground app (UI Automation can lag behind).
        if (FAILED(dst.element->get_CurrentProcessId(&pid)) || static_cast<DWORD>(pid) != dst.process)
            dst.element.Reset();
        return dst;
    }

    // Same foreground window and process. The focused control is compared only when both reads
    // succeed: Chromium, Electron and many custom editors expose no caret or edit control.
    bool unchanged(IUIAutomation* api) const {
        if (!window || GetForegroundWindow() != window) return false;
        auto now = capture(api);
        if (now.secure || now.window != window || now.process != process) return false;
        if (focus && now.focus && now.focus != focus) return false;
        if (element && now.element && api) {
            BOOL same = FALSE;
            if (SUCCEEDED(api->CompareElements(element.Get(), now.element.Get(), &same)) && !same) return false;
        }
        return true;
    }

    static bool modifiersHeld() {
        for (int key : {VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN})
            if (GetAsyncKeyState(key) & 0x8000) return true;
        return false;
    }

    Outcome deliver(HWND owner, IUIAutomation* api, const std::wstring& text, bool automatic) {
        const auto fail = Outcome::failed;
        auto size = (text.size() + 1) * sizeof(wchar_t);
        auto mem = GlobalAlloc(GMEM_MOVEABLE, size);
        auto data = mem ? GlobalLock(mem) : nullptr;
        if (!data) { if (mem) GlobalFree(mem); return fail; }
        memcpy(data, text.c_str(), size);
        GlobalUnlock(mem);
        bool open = false;
        for (int i = 0; i < 10 && !(open = OpenClipboard(owner) != FALSE); ++i) Sleep(30);
        if (!open) { GlobalFree(mem); return fail; }
        bool ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem);
        CloseClipboard();
        if (!ok) { GlobalFree(mem); return fail; }
        const auto copied = Outcome::copied;
        if (!automatic) return copied;
        // A click on the tray icon (or our menu) moves the foreground to the taskbar or to this app.
        // Give it back to the window where dictation started; Windows restores its focused control.
        HWND front = GetForegroundWindow();
        if (front != window && IsWindow(window) && !IsIconic(window)) {
            wchar_t name[64]{};
            if (front) GetClassNameW(front, name, 64);
            DWORD owner_process = 0;
            if (front) GetWindowThreadProcessId(front, &owner_process);
            if (!front || owner_process == GetCurrentProcessId() || !wcscmp(name, L"Shell_TrayWnd") ||
                !wcscmp(name, L"Shell_SecondaryTrayWnd") || !wcscmp(name, L"NotifyIconOverflowWindow") ||
                !wcscmp(name, L"TopLevelWindowForOverflowXamlIsland")) {
                SetForegroundWindow(window);
                for (int i = 0; i < 10 && GetForegroundWindow() != window; ++i) Sleep(30);
            }
        }
        // Wait for the stop shortcut's keys (e.g. Alt) to be released, or Ctrl+V becomes Ctrl+Alt+V.
        for (int i = 0; i < 30 && modifiersHeld(); ++i) Sleep(50);
        Sleep(40);
        if (modifiersHeld() || !unchanged(api)) return copied;
        INPUT keys[4]{};
        for (int i = 0; i < 4; ++i) {
            keys[i].type = INPUT_KEYBOARD;
            keys[i].ki.wVk = (i == 0 || i == 3) ? VK_CONTROL : 'V';
            if (i >= 2) keys[i].ki.dwFlags = KEYEVENTF_KEYUP;
        }
        if (GetForegroundWindow() != window) return copied;
        return SendInput(4, keys, sizeof(INPUT)) == 4 ? Outcome::typed : copied;
    }
};
