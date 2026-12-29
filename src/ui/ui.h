#pragma once
#include "common.h"

enum class Icon {
    None, ModeRect, ModeWindow, ModeFull, ModeFree, Close, Done, Save, Copy, Undo, Redo,
    Select, Pen, Highlighter, Eraser, Rect, Ellipse, Arrow, Line, Text, Mosaic, Number,
    Crop, Ruler, Protractor, Ocr, Timer, Open, Paste, Settings, Blur, Picker, Cross, Check,
    AlignLeft, AlignCenter, AlignRight, AlignTop, AlignMiddle, AlignBottom, List, AddList, Count
};

namespace ui {
inline D2D1_COLOR_F Rgb(uint32_t rgb, float a = 1.f) {
    return D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.f, ((rgb >> 8) & 0xFF) / 255.f, (rgb & 0xFF) / 255.f, a);
}
const uint32_t kAccent = 0x3B8BFF;
const uint32_t kPanel = 0x1F1F1F;
}

// Per-draw helper bound to one device context. Cheap to construct.
struct UiRes {
    ID2D1DeviceContext* dc = nullptr;
    com_ptr<ID2D1SolidColorBrush> brush;
    float scale = 1.f;
    void Init(ID2D1DeviceContext* ctx, float s);
    ID2D1SolidColorBrush* Color(const D2D1_COLOR_F& c) {
        brush->SetColor(c);
        return brush.get();
    }
};

IDWriteTextFormat* TextFormat(const wchar_t* family, float size, int weight = 400);
D2D1_SIZE_F MeasureText(const std::wstring& text, float size, int weight = 400, const wchar_t* family = L"Segoe UI");
// align: -1 left, 0 center, 1 right. Vertically centered in the rect.
void DrawLabel(UiRes& r, const std::wstring& text, const D2D1_RECT_F& rc, float size, const D2D1_COLOR_F& col,
               int align = 0, int weight = 400, const wchar_t* family = L"Segoe UI");
void DrawIcon(UiRes& r, Icon ic, const D2D1_RECT_F& box, const D2D1_COLOR_F& col);
// Dark rounded panel used by toolbars and tooltips.
void DrawPanel(UiRes& r, const D2D1_RECT_F& rc, float radius);
ID2D1StrokeStyle* RoundStroke();
ID2D1StrokeStyle* DashStroke();

struct TbItem {
    int id = 0;
    Icon icon = Icon::None;
    const wchar_t* tip = L"";
    bool toggled = false;
    bool enabled = true;
    bool separator = false;
    D2D1_RECT_F rc{};
    bool swatch = false;   // colour chip instead of an icon
    uint32_t rgb = 0;
    float dot = 0;         // size chip: dot diameter (0 = none)
    std::wstring label;    // text button instead of an icon
    float minWidth = 0;    // label buttons: keep at least this wide (DIPs) so a changing number does not shift the bar
    bool hollow = false;   // swatch drawn as a ring of its colour (outline colour)
    float ring = 0;        // ring chip: stroke width of a white ring in DIPs; < 0 draws the "none" sign
};

class Toolbar {
public:
    std::vector<TbItem> items;
    float scale = 1.f;
    bool visible = false;
    bool tipAbove = false;   // tooltip above the bar instead of below
    D2D1_RECT_F bounds{};

    void Add(int id, Icon icon, const wchar_t* tip) { items.push_back({ id, icon, tip }); }
    void AddSeparator() {
        TbItem t;
        t.separator = true;
        items.push_back(t);
    }
    TbItem* Find(int id);
    D2D1_SIZE_F Measure() const;
    void Layout(float x, float y);
    void Draw(UiRes& r) const;
    bool Contains(float x, float y) const;
    // Each returns true when a redraw is needed. OnMouseUp reports the clicked id (0 if none).
    bool OnMouseMove(float x, float y);
    bool OnMouseDown(float x, float y);
    bool OnMouseUp(float x, float y, int& clickedId);
    bool OnMouseLeave();
    bool TipDue() const;       // hover long enough to show a tooltip
    int Hit(float x, float y) const;   // enabled button under the point, -1 if none
    int hover = -1, pressed = -1;
    double hoverSince = 0;
};
