#pragma once
// GöyAlma palette and drawing helpers (GDI+). Same tokens as Theme.swift on macOS.
#include <windows.h>
#include <objidl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>

namespace ui {
using namespace Gdiplus;
inline Color hex(unsigned rgb, int alpha = 255) {
    return Color(static_cast<BYTE>(alpha), static_cast<BYTE>(rgb >> 16), static_cast<BYTE>(rgb >> 8), static_cast<BYTE>(rgb));
}
constexpr unsigned base = 0x0A1120, panel = 0x0F1A30, raised = 0x1A2A4C, edge = 0x7485A6, text = 0xF8FAFF, muted = 0xA9B5CC,
                   primary = 0x1E5BFF, sky = 0x89BEFF, good = 0x4ADE9B, bad = 0xFF8A8A, record = 0xFF6B6B, pale = 0xDCEAFF;

enum class Phase { listening, working, done, note, problem };
enum class Icon { mic, cursor, wave, check, info, alert, lines, lock };

inline std::unique_ptr<GraphicsPath> rounded(RectF r, REAL radius) {
    auto path = std::make_unique<GraphicsPath>();
    REAL d = std::min({radius * 2, r.Width, r.Height});
    path->AddArc(r.X, r.Y, d, d, 180, 90);
    path->AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    path->AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    path->AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    path->CloseFigure();
    return path;
}

/// Draws in 96-dpi units; the scale is set once on the Graphics object.
struct Canvas {
    Graphics& g;
    explicit Canvas(Graphics& graphics, REAL scale) : g(graphics) {
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        g.ScaleTransform(scale, scale);
    }
    void box(RectF r, REAL radius, Color fill, Color border, REAL width = 1) {
        SolidBrush brush(fill);
        g.FillPath(&brush, rounded(r, radius).get());
        r.Inflate(-width / 2, -width / 2);
        Pen pen(border, width);
        g.DrawPath(&pen, rounded(r, radius - width / 2).get());
    }
    void gradient(RectF r, REAL radius, Color from, Color to, Color border, REAL angle = 90) {
        RectF area = r;
        area.Inflate(1, 1);
        LinearGradientBrush brush(area, from, to, angle);
        g.FillPath(&brush, rounded(r, radius).get());
        r.Inflate(-0.5f, -0.5f);
        Pen pen(border, 1);
        g.DrawPath(&pen, rounded(r, radius - 0.5f).get());
    }
    /// align: 0 left, 1 centre, 2 right. Vertically centred in the rectangle. Returns the drawn width.
    REAL write(const std::wstring& s, RectF r, REAL size, unsigned color, bool strong = false, int align = 0, int alpha = 255) {
        FontFamily family(L"Segoe UI Semibold"), plain(L"Segoe UI");
        bool semibold = strong && family.IsAvailable();
        Font font(semibold ? &family : &plain, size, strong && !semibold ? FontStyleBold : FontStyleRegular, UnitPixel);
        StringFormat format(StringFormat::GenericTypographic());
        format.SetFormatFlags(format.GetFormatFlags() | StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
        format.SetTrimming(StringTrimmingEllipsisCharacter);
        format.SetLineAlignment(StringAlignmentCenter);
        format.SetAlignment(align == 1 ? StringAlignmentCenter : align == 2 ? StringAlignmentFar : StringAlignmentNear);
        SolidBrush brush(hex(color, alpha));
        if (r.Width > 0) g.DrawString(s.c_str(), -1, &font, r, &format, &brush);
        RectF size_;
        g.MeasureString(s.c_str(), -1, &font, PointF(0, 0), &format, &size_);
        return size_.Width;
    }
    REAL measure(const std::wstring& s, REAL size, bool strong) { return write(s, RectF(0, 0, 0, 0), size, text, strong); }

    REAL keycap(const std::wstring& s, REAL x, REAL y, bool large) {
        REAL size = large ? 15.0f : 11.5f, height = large ? 38.0f : 22.0f, radius = large ? 9.0f : 6.0f;
        REAL width = measure(s, size, true) + (large ? 30 : 16);
        SolidBrush shadow(hex(0, 115));
        g.FillPath(&shadow, rounded(RectF(x, y + (large ? 2.5f : 1.5f), width, height), radius).get());
        gradient(RectF(x, y, width, height), radius, hex(0x2A3D68), hex(raised), hex(pale, 61));
        write(s, RectF(x, y, width, height - 1), size, text, true, 1);
        return width;
    }
    /// Line icon in a 20-unit square centred on (cx, cy).
    void icon(Icon kind, REAL cx, REAL cy, Color color, REAL zoom = 1) {
        auto state = g.Save();
        g.TranslateTransform(cx, cy);
        g.ScaleTransform(zoom, zoom);
        Pen pen(color, 2);
        pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound); pen.SetLineJoin(LineJoinRound);
        SolidBrush brush(color);
        switch (kind) {
        case Icon::mic:
            g.FillPath(&brush, rounded(RectF(-3.2f, -9, 6.4f, 11), 3.2f).get());
            g.DrawArc(&pen, RectF(-6, -7, 12, 12), 0, 180);
            g.DrawLine(&pen, 0.0f, 5.0f, 0.0f, 8.0f);
            g.DrawLine(&pen, -3.5f, 8.4f, 3.5f, 8.4f);
            break;
        case Icon::cursor:
            g.DrawLine(&pen, 0.0f, -7.0f, 0.0f, 7.0f);
            g.DrawLine(&pen, -3.0f, -8.0f, 3.0f, -8.0f);
            g.DrawLine(&pen, -3.0f, 8.0f, 3.0f, 8.0f);
            break;
        case Icon::wave: {
            const REAL h[] = {2.5f, 6, 8.5f, 5, 2.5f};
            for (int i = 0; i < 5; ++i) g.DrawLine(&pen, (i - 2) * 4.0f, -h[i], (i - 2) * 4.0f, h[i]);
            break;
        }
        case Icon::check: {
            PointF p[] = {{-6, 0.5f}, {-1.8f, 5}, {6.5f, -5}};
            g.DrawLines(&pen, p, 3);
            break;
        }
        case Icon::info:
            g.FillEllipse(&brush, RectF(-1.5f, -7.5f, 3, 3));
            g.DrawLine(&pen, 0.0f, -1.5f, 0.0f, 6.5f);
            break;
        case Icon::alert:
            g.DrawLine(&pen, 0.0f, -7.0f, 0.0f, 1.5f);
            g.FillEllipse(&brush, RectF(-1.5f, 5, 3, 3));
            break;
        case Icon::lines:
            for (int i = 0; i < 4; ++i) g.DrawLine(&pen, -7.0f, -6.0f + i * 4, i % 2 ? 2.0f : 7.0f, -6.0f + i * 4);
            break;
        case Icon::lock:
            g.FillPath(&brush, rounded(RectF(-5, -1, 10, 8), 1.8f).get());
            g.DrawArc(&pen, RectF(-3, -8, 6, 7), 180, 180);
            g.DrawLine(&pen, -3.0f, -4.5f, -3.0f, 0.0f);
            g.DrawLine(&pen, 3.0f, -4.5f, 3.0f, 0.0f);
            break;
        }
        g.Restore(state);
    }
    /// Filled dot with a mark inside: the "given / ready" and "attention" signs.
    void sign(bool ok, REAL cx, REAL cy) {
        SolidBrush brush(hex(ok ? good : sky));
        g.FillEllipse(&brush, RectF(cx - 7, cy - 7, 14, 14));
        icon(ok ? Icon::check : Icon::alert, cx, cy, hex(base), 0.52f);
    }
};

constexpr int hudWidth = 392, hudHeight = 76, bars = 30;
struct Hud {
    Phase phase = Phase::note;
    std::wstring title, detail, finish = L"Space";
    int seconds = 0;
    REAL turn = 0;
    std::array<REAL, bars> levels{};
};

inline void drawHud(Graphics& graphics, const Hud& hud, REAL scale) {
    graphics.Clear(Color(0, 0, 0, 0));
    Canvas c(graphics, scale);
    c.gradient(RectF(0, 0, hudWidth, hudHeight), 22, hex(0x13213D), hex(base), hex(pale, 60));
    unsigned tint = hud.phase == Phase::listening ? record : hud.phase == Phase::done ? good : hud.phase == Phase::problem ? bad : sky;
    RectF badge(15, 15, 46, 46);
    SolidBrush soft(hex(tint, 41));
    c.g.FillEllipse(&soft, badge);
    badge.Inflate(-0.75f, -0.75f);
    Pen ring(hex(tint, hud.phase == Phase::working ? 64 : 153), 1.5f);
    c.g.DrawEllipse(&ring, badge);
    if (hud.phase == Phase::working) {
        Pen arc(hex(tint), 2.5f);
        arc.SetStartCap(LineCapRound); arc.SetEndCap(LineCapRound);
        c.g.DrawArc(&arc, badge, hud.turn, 100);
    }
    Icon icon = hud.phase == Phase::listening ? Icon::mic : hud.phase == Phase::working ? Icon::lines
              : hud.phase == Phase::done ? Icon::check : hud.phase == Phase::problem ? Icon::alert : Icon::info;
    c.icon(icon, 38, 38, hex(tint), 1.05f);
    bool listening = hud.phase == Phase::listening;
    REAL room = listening ? 170.0f : hudWidth - 75 - 18.0f;
    c.write(hud.title, RectF(75, 15, room, 22), 15.5f, text, true);
    if (!listening) { c.write(hud.detail, RectF(75, 38, room, 20), 13, muted); return; }
    for (int i = 0; i < bars; ++i) {
        REAL h = std::max(3.0f, hud.levels[i] * 22);
        SolidBrush brush(hex(sky, 115 + 140 * i / bars));
        c.g.FillPath(&brush, rounded(RectF(75 + i * 5.5f, 50 - h / 2, 3, h), 1.5f).get());
    }
    wchar_t clock[16]{};
    swprintf_s(clock, L"%02d:%02d", hud.seconds / 60, hud.seconds % 60);
    c.write(clock, RectF(hudWidth - 98, 14, 80, 20), 14.5f, text, true, 2);
    REAL word = c.measure(L"bitir", 12.5f, false), key = c.measure(hud.finish, 11.5f, true) + 16;
    c.write(L"bitir", RectF(hudWidth - 18 - word, 39, word + 2, 22), 12.5f, muted);
    c.keycap(hud.finish, hudWidth - 18 - word - 6 - key, 39, false);
}

inline bool savePng(Bitmap& bitmap, const std::wstring& file) {
    CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    return bitmap.Save(file.c_str(), &png) == Ok;
}
}
