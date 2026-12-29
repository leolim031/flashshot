#include "common.h"
#include "ui/ui.h"
#include "gfx/gfx.h"
#include <map>
#include <tuple>

using namespace ui;

void UiRes::Init(ID2D1DeviceContext* ctx, float s) {
    dc = ctx;
    scale = s;
    brush = nullptr;
    dc->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), brush.put());
}

IDWriteTextFormat* TextFormat(const wchar_t* family, float size, int weight) {
    struct Key {
        std::wstring fam;
        int size10, weight;
        bool operator<(const Key& o) const { return std::tie(fam, size10, weight) < std::tie(o.fam, o.size10, o.weight); }
    };
    static std::map<Key, com_ptr<IDWriteTextFormat>> cache;
    Key k{ family, (int)std::lround(size * 10), weight };
    auto it = cache.find(k);
    if (it != cache.end()) return it->second.get();
    com_ptr<IDWriteTextFormat> f;
    G().dw->CreateTextFormat(family, nullptr, (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                             k.size10 / 10.f, L"", f.put());
    if (f) f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    return (cache[k] = f).get();
}

D2D1_SIZE_F MeasureText(const std::wstring& text, float size, int weight, const wchar_t* family) {
    auto* f = TextFormat(family, size, weight);
    com_ptr<IDWriteTextLayout> layout;
    if (!f || FAILED(G().dw->CreateTextLayout(text.c_str(), (UINT32)text.size(), f, 8192.f, 8192.f, layout.put()))) return {};
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    return { m.widthIncludingTrailingWhitespace, m.height };
}

void DrawLabel(UiRes& r, const std::wstring& text, const D2D1_RECT_F& rc, float size, const D2D1_COLOR_F& col, int align,
               int weight, const wchar_t* family) {
    auto* f = TextFormat(family, size, weight);
    if (!f) return;
    f->SetTextAlignment(align < 0 ? DWRITE_TEXT_ALIGNMENT_LEADING : align > 0 ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    r.dc->DrawText(text.c_str(), (UINT32)text.size(), f, rc, r.Color(col), D2D1_DRAW_TEXT_OPTIONS_NONE);
}

ID2D1StrokeStyle* RoundStroke() {
    static com_ptr<ID2D1StrokeStyle> s;
    if (!s) {
        G().d2d->CreateStrokeStyle(
            D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND),
            nullptr, 0, s.put());
    }
    return s.get();
}

ID2D1StrokeStyle* DashStroke() {
    static com_ptr<ID2D1StrokeStyle> s;
    if (!s) {
        const float dashes[] = { 2.2f, 2.0f };
        G().d2d->CreateStrokeStyle(
            D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_ROUND, 10.f,
                                        D2D1_DASH_STYLE_CUSTOM, 0.f),
            dashes, 2, s.put());
    }
    return s.get();
}

void DrawPanel(UiRes& r, const D2D1_RECT_F& rc, float radius) {
    r.dc->FillRoundedRectangle(D2D1::RoundedRect(rc, radius, radius), r.Color(Rgb(kPanel, 0.97f)));
    D2D1_RECT_F in = D2D1::RectF(rc.left + 0.5f, rc.top + 0.5f, rc.right - 0.5f, rc.bottom - 0.5f);
    r.dc->DrawRoundedRectangle(D2D1::RoundedRect(in, radius, radius), r.Color(Rgb(0xFFFFFF, 0.14f)), 1.f);
}

static const wchar_t* IconFont() {
    static const wchar_t* name = [] {
        com_ptr<IDWriteFontCollection> fc;
        UINT32 idx = 0;
        BOOL exists = FALSE;
        if (SUCCEEDED(G().dw->GetSystemFontCollection(fc.put())) &&
            SUCCEEDED(fc->FindFamilyName(L"Segoe Fluent Icons", &idx, &exists)) && exists)
            return L"Segoe Fluent Icons";
        return L"Segoe MDL2 Assets";
    }();
    return name;
}

void DrawIcon(UiRes& r, Icon ic, const D2D1_RECT_F& box, const D2D1_COLOR_F& col) {
    auto* dc = r.dc;
    auto* br = r.Color(col);
    const float s = (box.right - box.left) / 20.f;
    auto X = [&](float v) { return box.left + v * s; };
    auto Y = [&](float v) { return box.top + v * s; };
    auto P = [&](float x, float y) { return D2D1::Point2F(X(x), Y(y)); };
    auto R = [&](float l, float t, float rr, float b) { return D2D1::RectF(X(l), Y(t), X(rr), Y(b)); };
    const float sw = std::max(1.f, 1.5f * s);
    auto* rs = RoundStroke();
    auto line = [&](float x0, float y0, float x1, float y1) { dc->DrawLine(P(x0, y0), P(x1, y1), br, sw, rs); };
    wchar_t glyph = 0;

    switch (ic) {
    case Icon::ModeRect:
        dc->DrawRoundedRectangle(D2D1::RoundedRect(R(3, 5, 17, 15), 1.5f * s, 1.5f * s), br, sw, DashStroke());
        break;
    case Icon::ModeWindow:
        dc->DrawRoundedRectangle(D2D1::RoundedRect(R(3, 4, 17, 16), 1.5f * s, 1.5f * s), br, sw);
        dc->FillRectangle(R(3, 4, 17, 7.5f), br);
        break;
    case Icon::ModeFull:
        dc->DrawRoundedRectangle(D2D1::RoundedRect(R(2.5f, 4, 17.5f, 13.5f), 1.2f * s, 1.2f * s), br, sw);
        line(10, 13.5f, 10, 16.5f);
        line(6.5f, 16.5f, 13.5f, 16.5f);
        break;
    case Icon::ModeFree: {
        com_ptr<ID2D1PathGeometry> g;
        com_ptr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(G().d2d->CreatePathGeometry(g.put())) && SUCCEEDED(g->Open(sink.put()))) {
            sink->BeginFigure(P(5, 8), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddBezier(D2D1::BezierSegment(P(4, 3), P(11, 2), P(13, 5)));
            sink->AddBezier(D2D1::BezierSegment(P(15, 8), P(18.5f, 9), P(16.5f, 13)));
            sink->AddBezier(D2D1::BezierSegment(P(14.5f, 17.5f), P(8, 18), P(5, 15)));
            sink->AddBezier(D2D1::BezierSegment(P(3, 13), P(6, 11), P(5, 8)));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            dc->DrawGeometry(g.get(), br, sw, DashStroke());
        }
        break;
    }
    case Icon::AlignLeft:
    case Icon::AlignCenter:
    case Icon::AlignRight: {   // four lines of text, alternately long and short, lined up on one side or the middle
        const int a = (int)ic - (int)Icon::AlignLeft;
        for (int i = 0; i < 4; ++i) {
            const float len = i % 2 ? 9.f : 13.f, y = 5.f + i * 3.4f;
            const float x0 = a == 0 ? 3.5f : a == 1 ? 10 - len / 2 : 16.5f - len;
            line(x0, y, x0 + len, y);
        }
        break;
    }
    case Icon::AlignTop:
    case Icon::AlignMiddle:
    case Icon::AlignBottom: {   // a box with two lines of text at its top, middle or bottom
        const int a = (int)ic - (int)Icon::AlignTop;
        dc->DrawRoundedRectangle(D2D1::RoundedRect(R(3, 3, 17, 17), 1.5f * s, 1.5f * s), br, std::max(1.f, 1.1f * s));
        const float y = a == 0 ? 6.8f : a == 1 ? 8.5f : 10.2f;
        line(6, y, 14, y);
        line(6, y + 3.4f, 11.5f, y + 3.4f);
        break;
    }
    case Icon::List:
    case Icon::AddList:   // a grid of pictures; the last one is a plus when adding
        for (int i = 0; i < (ic == Icon::List ? 4 : 3); ++i) {
            const float x = i % 2 ? 11.2f : 3.2f, y = i / 2 ? 11.2f : 3.2f;
            dc->DrawRoundedRectangle(D2D1::RoundedRect(R(x, y, x + 5.6f, y + 5.6f), 1.2f * s, 1.2f * s), br, sw);
        }
        if (ic == Icon::AddList) {
            line(14, 10.8f, 14, 17.2f);
            line(10.8f, 14, 17.2f, 14);
        }
        break;
    case Icon::Close:
        line(5.5f, 5.5f, 14.5f, 14.5f);
        line(14.5f, 5.5f, 5.5f, 14.5f);
        break;
    case Icon::Check:   // heavier than Done, like Cross
        dc->DrawLine(P(4, 10.5f), P(8.2f, 14.7f), br, 2.6f * s, rs);
        dc->DrawLine(P(8.2f, 14.7f), P(16, 5.5f), br, 2.6f * s, rs);
        break;
    case Icon::Cross:   // heavier than Close: this is the mark itself
        dc->DrawLine(P(5, 5), P(15, 15), br, 2.6f * s, rs);
        dc->DrawLine(P(15, 5), P(5, 15), br, 2.6f * s, rs);
        break;
    case Icon::Done:
        line(4, 10.5f, 8.2f, 14.7f);
        line(8.2f, 14.7f, 16, 6);
        break;
    case Icon::Select: {
        com_ptr<ID2D1PathGeometry> g;
        com_ptr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(G().d2d->CreatePathGeometry(g.put())) && SUCCEEDED(g->Open(sink.put()))) {
            const D2D1_POINT_2F pts[] = { P(5.5f, 16), P(8.6f, 12.9f), P(10.8f, 17.6f), P(12.8f, 16.6f), P(10.7f, 12.1f), P(15, 12) };
            sink->BeginFigure(P(5.5f, 3), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLines(pts, 6);
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            dc->DrawGeometry(g.get(), br, sw, rs);
        }
        break;
    }
    case Icon::Rect:
        dc->DrawRoundedRectangle(D2D1::RoundedRect(R(3.5f, 5, 16.5f, 15), 1.f * s, 1.f * s), br, sw);
        break;
    case Icon::Ellipse:
        dc->DrawEllipse(D2D1::Ellipse(P(10, 10), 7 * s, 5.5f * s), br, sw);
        break;
    case Icon::Arrow:
        line(4.5f, 15.5f, 15, 5);
        line(15, 5, 9, 5);
        line(15, 5, 15, 11);
        break;
    case Icon::Line:
        line(4.5f, 15.5f, 15.5f, 4.5f);
        break;
    case Icon::Mosaic:
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i) {
                D2D1_RECT_F c = R(4 + i * 4.f, 4 + j * 4.f, 8 + i * 4.f, 8 + j * 4.f);
                if ((i + j) % 2 == 0) dc->FillRectangle(c, br);
            }
        dc->DrawRectangle(R(4, 4, 16, 16), br, std::max(1.f, s));
        break;
    case Icon::Number:
        dc->DrawEllipse(D2D1::Ellipse(P(10, 10), 7 * s, 7 * s), br, sw);
        DrawLabel(r, L"1", R(3, 3, 17, 17), 10.5f * s, col, 0, 700);
        break;
    case Icon::Ruler:
    case Icon::Protractor: {
        D2D1_MATRIX_3X2_F old;
        dc->GetTransform(&old);
        if (ic == Icon::Ruler) {
            dc->SetTransform(D2D1::Matrix3x2F::Rotation(-45.f, P(10, 10)) * old);
            dc->DrawRoundedRectangle(D2D1::RoundedRect(R(1.5f, 7, 18.5f, 13), 1.f * s, 1.f * s), br, sw);
            for (float x = 4.5f; x < 17; x += 2.75f) line(x, 7, x, 9.4f);
        } else {
            com_ptr<ID2D1PathGeometry> g;
            com_ptr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(G().d2d->CreatePathGeometry(g.put())) && SUCCEEDED(g->Open(sink.put()))) {
                sink->BeginFigure(P(2.5f, 14.5f), D2D1_FIGURE_BEGIN_HOLLOW);
                sink->AddArc(D2D1::ArcSegment(P(17.5f, 14.5f), D2D1::SizeF(7.5f * s, 7.5f * s), 0, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                              D2D1_ARC_SIZE_SMALL));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close();
                dc->DrawGeometry(g.get(), br, sw, rs);
            }
            line(10, 14.5f, 10, 11.5f);
        }
        dc->SetTransform(old);
        break;
    }
    case Icon::Timer:
        dc->DrawEllipse(D2D1::Ellipse(P(10, 11), 6.3f * s, 6.3f * s), br, sw);
        line(10, 11, 10, 7.3f);
        line(10, 11, 12.6f, 11);
        line(8.3f, 2.6f, 11.7f, 2.6f);
        break;
    case Icon::Ocr:
        line(3, 6.5f, 3, 3); line(3, 3, 6.5f, 3);
        line(13.5f, 3, 17, 3); line(17, 3, 17, 6.5f);
        line(17, 13.5f, 17, 17); line(17, 17, 13.5f, 17);
        line(6.5f, 17, 3, 17); line(3, 17, 3, 13.5f);
        line(7, 7.2f, 13, 7.2f);
        line(10, 7.2f, 10, 13.4f);
        break;
    case Icon::Blur:
        dc->FillEllipse(D2D1::Ellipse(P(10, 10), 7.5f * s, 7.5f * s), r.Color(D2D1::ColorF(col.r, col.g, col.b, col.a * 0.28f)));
        dc->FillEllipse(D2D1::Ellipse(P(10, 10), 5 * s, 5 * s), r.Color(D2D1::ColorF(col.r, col.g, col.b, col.a * 0.45f)));
        dc->FillEllipse(D2D1::Ellipse(P(10, 10), 2.6f * s, 2.6f * s), r.Color(col));
        break;
    case Icon::Save: glyph = 0xE74E; break;
    case Icon::Copy: glyph = 0xE8C8; break;
    case Icon::Undo: glyph = 0xE7A7; break;
    case Icon::Redo: glyph = 0xE7A6; break;
    case Icon::Pen: glyph = 0xE70F; break;
    case Icon::Highlighter: glyph = 0xE7E6; break;
    case Icon::Eraser: glyph = 0xE75C; break;
    case Icon::Text: glyph = 0xE8D2; break;
    case Icon::Crop: glyph = 0xE7A8; break;
    case Icon::Open: glyph = 0xE8E5; break;
    case Icon::Paste: glyph = 0xE77F; break;
    case Icon::Settings: glyph = 0xE713; break;
    case Icon::Picker: glyph = 0xEF3C; break;
    default: break;
    }
    if (glyph) {
        const wchar_t str[2] = { glyph, 0 };
        DrawLabel(r, str, box, 16.f * s, col, 0, 400, IconFont());
    }
}

// ---------------------------------------------------------------- Toolbar

namespace {
const float kBtn = 34.f, kPad = 4.f, kGap = 2.f, kSep = 9.f, kIconSz = 20.f, kChip = 28.f;
float ItemWidth(const TbItem& i) {
    if (!i.label.empty()) return std::max(i.minWidth, std::ceil(MeasureText(i.label, 12.5f).width) + 24.f);
    return i.separator ? kSep : (i.swatch || i.dot > 0 || i.ring != 0) ? kChip : kBtn;
}
}

TbItem* Toolbar::Find(int id) {
    for (auto& i : items)
        if (!i.separator && i.id == id) return &i;
    return nullptr;
}

D2D1_SIZE_F Toolbar::Measure() const {
    float w = kPad * 2;
    bool first = true;
    for (auto& i : items) {
        if (!first) w += kGap;
        w += ItemWidth(i);
        first = false;
    }
    return { w * scale, (kBtn + kPad * 2) * scale };
}

void Toolbar::Layout(float x, float y) {
    x = std::round(x);
    y = std::round(y);
    D2D1_SIZE_F sz = Measure();
    bounds = D2D1::RectF(x, y, x + sz.width, y + sz.height);
    float cx = x + kPad * scale;
    for (auto& i : items) {
        float w = ItemWidth(i) * scale;
        i.rc = D2D1::RectF(cx, y + kPad * scale, cx + w, y + (kPad + kBtn) * scale);
        cx += w + kGap * scale;
    }
}

int Toolbar::Hit(float x, float y) const {
    for (size_t i = 0; i < items.size(); ++i) {
        const auto& it = items[i];
        if (it.separator || !it.enabled) continue;
        if (x >= it.rc.left && x < it.rc.right && y >= it.rc.top && y < it.rc.bottom) return (int)i;
    }
    return -1;
}

bool Toolbar::Contains(float x, float y) const {
    return visible && x >= bounds.left && x < bounds.right && y >= bounds.top && y < bounds.bottom;
}

bool Toolbar::OnMouseMove(float x, float y) {
    int h = visible ? Hit(x, y) : -1;
    if (h == hover) return false;
    hover = h;
    hoverSince = NowMs();
    return true;
}

bool Toolbar::OnMouseLeave() {
    if (hover < 0 && pressed < 0) return false;
    hover = pressed = -1;
    return true;
}

bool Toolbar::OnMouseDown(float x, float y) {
    if (!Contains(x, y)) return false;
    pressed = Hit(x, y);
    return true;
}

bool Toolbar::OnMouseUp(float x, float y, int& clickedId) {
    clickedId = 0;
    if (pressed < 0) return false;
    int h = Hit(x, y);
    if (h == pressed) clickedId = items[(size_t)h].id;
    pressed = -1;
    return true;
}

bool Toolbar::TipDue() const { return hover >= 0 && pressed < 0 && NowMs() - hoverSince >= 450.0; }

void Toolbar::Draw(UiRes& r) const {
    if (!visible) return;
    const float s = scale;
    DrawPanel(r, bounds, 9.f * s);
    for (size_t i = 0; i < items.size(); ++i) {
        const auto& it = items[i];
        if (it.separator) {
            float cx = std::round((it.rc.left + it.rc.right) / 2) + 0.5f;
            r.dc->DrawLine(D2D1::Point2F(cx, it.rc.top + 7 * s), D2D1::Point2F(cx, it.rc.bottom - 7 * s), r.Color(Rgb(0xFFFFFF, 0.16f)), 1.f);
            continue;
        }
        auto rr = D2D1::RoundedRect(it.rc, 6.f * s, 6.f * s);
        if (it.swatch) {
            const D2D1_POINT_2F c = D2D1::Point2F((it.rc.left + it.rc.right) / 2, (it.rc.top + it.rc.bottom) / 2);
            if ((int)i == hover && !it.toggled) r.dc->FillRoundedRectangle(rr, r.Color(Rgb(0xFFFFFF, 0.11f)));
            if (it.hollow) {
                r.dc->DrawEllipse(D2D1::Ellipse(c, 6.5f * s, 6.5f * s), r.Color(Rgb(it.rgb)), 3.f * s);
                r.dc->DrawEllipse(D2D1::Ellipse(c, 8.f * s, 8.f * s), r.Color(Rgb(0xFFFFFF, 0.35f)), 1.f);
                r.dc->DrawEllipse(D2D1::Ellipse(c, 5.f * s, 5.f * s), r.Color(Rgb(0xFFFFFF, 0.35f)), 1.f);
            } else {
                r.dc->FillEllipse(D2D1::Ellipse(c, 8.f * s, 8.f * s), r.Color(Rgb(it.rgb)));
                r.dc->DrawEllipse(D2D1::Ellipse(c, 8.f * s, 8.f * s), r.Color(Rgb(0xFFFFFF, 0.35f)), 1.f);
            }
            if (it.toggled) r.dc->DrawEllipse(D2D1::Ellipse(c, 11.5f * s, 11.5f * s), r.Color(Rgb(0xFFFFFF, 0.95f)), 1.6f * s);
            continue;
        }
        if (it.ring != 0) {
            const D2D1_POINT_2F c = D2D1::Point2F((it.rc.left + it.rc.right) / 2, (it.rc.top + it.rc.bottom) / 2);
            if (it.toggled) r.dc->FillRoundedRectangle(rr, r.Color(Rgb(kAccent)));
            else if ((int)i == hover) r.dc->FillRoundedRectangle(rr, r.Color(Rgb(0xFFFFFF, 0.11f)));
            const D2D1_COLOR_F ink = Rgb(0xFFFFFF, 0.94f);
            if (it.ring < 0) {   // none: a thin circle with a slash
                const float rad = 7.f * s, d = rad * 0.7071f;
                r.dc->DrawEllipse(D2D1::Ellipse(c, rad, rad), r.Color(ink), 1.2f * s);
                r.dc->DrawLine(D2D1::Point2F(c.x - d, c.y + d), D2D1::Point2F(c.x + d, c.y - d), r.Color(ink), 1.2f * s);
            } else {
                const float rad = 8.f * s - it.ring * s / 2;
                r.dc->DrawEllipse(D2D1::Ellipse(c, rad, rad), r.Color(ink), it.ring * s);
            }
            continue;
        }
        if (it.dot > 0) {
            const D2D1_POINT_2F c = D2D1::Point2F((it.rc.left + it.rc.right) / 2, (it.rc.top + it.rc.bottom) / 2);
            if (it.toggled) r.dc->FillRoundedRectangle(rr, r.Color(Rgb(kAccent)));
            else if ((int)i == hover) r.dc->FillRoundedRectangle(rr, r.Color(Rgb(0xFFFFFF, 0.11f)));
            r.dc->FillEllipse(D2D1::Ellipse(c, it.dot * s / 2, it.dot * s / 2), r.Color(Rgb(0xFFFFFF, 0.94f)));
            continue;
        }
        if (it.toggled) r.dc->FillRoundedRectangle(rr, r.Color(Rgb(kAccent)));
        else if ((int)i == pressed) r.dc->FillRoundedRectangle(rr, r.Color(Rgb(0xFFFFFF, 0.20f)));
        else if ((int)i == hover) r.dc->FillRoundedRectangle(rr, r.Color(Rgb(0xFFFFFF, 0.11f)));
        if (!it.label.empty()) {
            DrawLabel(r, it.label, it.rc, 12.5f * s, Rgb(0xFFFFFF, it.enabled ? 0.94f : 0.62f));
            continue;
        }
        float cx = (it.rc.left + it.rc.right) / 2, cy = (it.rc.top + it.rc.bottom) / 2, h = kIconSz * s / 2;
        DrawIcon(r, it.icon, D2D1::RectF(cx - h, cy - h, cx + h, cy + h), Rgb(0xFFFFFF, it.enabled ? 0.94f : 0.32f));
    }
    if (TipDue()) {
        const auto& it = items[(size_t)hover];
        std::wstring tip = it.tip;
        if (!tip.empty()) {
            D2D1_SIZE_F ts = MeasureText(tip, 12.f * s);
            float w = ts.width + 16 * s, h = 26 * s;
            float cx = (it.rc.left + it.rc.right) / 2;
            const float ty = tipAbove ? bounds.top - 6 * s - h : bounds.bottom + 6 * s;
            D2D1_RECT_F tr = D2D1::RectF(std::round(cx - w / 2), ty, std::round(cx - w / 2) + w, ty + h);
            DrawPanel(r, tr, 5.f * s);
            DrawLabel(r, tip, tr, 12.f * s, Rgb(0xFFFFFF, 0.92f));
        }
    }
}
