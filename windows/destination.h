#pragma once
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <string>
#include <vector>
using Microsoft::WRL::ComPtr;

struct Destination {
    HWND window = nullptr;
    HWND focus = nullptr;
    RECT caret{};
    DWORD process = 0;
    DWORD sequence = 0;
    bool secure = false;
    bool editable = false;
    ComPtr<IUIAutomationElement> element;

    static Destination capture(IUIAutomation* api) {
        Destination dst;
        dst.window = GetForegroundWindow();
        dst.sequence = GetClipboardSequenceNumber();
        GUITHREADINFO info{sizeof info};
        if (!dst.window || !GetGUIThreadInfo(GetWindowThreadProcessId(dst.window, &dst.process), &info))
            return dst;
        dst.focus = info.hwndFocus;
        dst.caret = info.rcCaret;
        if (!api || FAILED(api->GetFocusedElement(&dst.element)) || !dst.element) return dst;
        BOOL password = FALSE;
        CONTROLTYPEID role = 0;
        int pid = 0;
        if (FAILED(dst.element->get_CurrentIsPassword(&password))) return dst;
        dst.secure = password != FALSE;
        dst.editable = !dst.secure && dst.focus && !info.flags &&
            SUCCEEDED(dst.element->get_CurrentProcessId(&pid)) && static_cast<DWORD>(pid) == dst.process &&
            SUCCEEDED(dst.element->get_CurrentControlType(&role)) &&
            (role == UIA_EditControlTypeId || role == UIA_DocumentControlTypeId);
        return dst;
    }

    bool unchanged(IUIAutomation* api) const {
        if (!editable || !api || GetForegroundWindow() != window) return false;
        auto now = capture(api);
        BOOL same = FALSE;
        return now.editable && now.window == window && now.process == process && now.focus == focus &&
            EqualRect(&caret, &now.caret) && SUCCEEDED(api->CompareElements(element.Get(), now.element.Get(), &same)) && same;
    }

    const wchar_t* deliver(HWND owner, IUIAutomation* api, const std::wstring& text, bool automatic) {
        bool paste = automatic && sequence == GetClipboardSequenceNumber() && unchanged(api);
        const wchar_t* fail = L"Panoya köçürmək alınmadı";
        auto size = (text.size() + 1) * sizeof(wchar_t);
        auto mem = GlobalAlloc(GMEM_MOVEABLE, size);
        auto data = mem ? GlobalLock(mem) : nullptr;
        if (!data) { if (mem) GlobalFree(mem); return fail; }
        memcpy(data, text.c_str(), size);
        GlobalUnlock(mem);
        if (!OpenClipboard(owner)) { GlobalFree(mem); return fail; }
        bool ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem);
        DWORD written = GetClipboardSequenceNumber();
        CloseClipboard();
        if (!ok) { GlobalFree(mem); return fail; }
        const wchar_t* copied = L"Kopyalandı  ·  Ctrl + V";
        if (!paste || !unchanged(api) || !written || written != GetClipboardSequenceNumber()) return copied;
        for (int key : {VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN})
            if (GetAsyncKeyState(key) & 0x8000) return copied;
        INPUT keys[4]{};
        for (int i = 0; i < 4; ++i) {
            keys[i].type = INPUT_KEYBOARD;
            keys[i].ki.wVk = (i == 0 || i == 3) ? VK_CONTROL : 'V';
            if (i >= 2) keys[i].ki.dwFlags = KEYEVENTF_KEYUP;
        }
        if (GetForegroundWindow() != window) return copied;
        return SendInput(4, keys, sizeof(INPUT)) == 4 ? L"Mətn göndərildi" : copied;
    }
};
