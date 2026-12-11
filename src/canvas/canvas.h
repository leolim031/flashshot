#pragma once
#include "common.h"
#include "canvas/guides.h"
#include "canvas/render.h"
#include "canvas/shape.h"
#include "ui/ui.h"

enum class Tool { None, Pen, Highlighter, Rect, Ellipse, Arrow, Line, Text, Mosaic, Number, Eraser, Crop, Cross, Check, Count };

enum class Guide { None, Ruler, Protractor };

struct ToolStyle {
    int color = 0;   // index into Canvas::kPalette
    int size = 1;    // 0..2
};

// Annotation tool controller shared by the capture overlay and the editor window.
// All positions are document coordinates; the host maps window pixels to them.
class Canvas {
public:
    Canvas();
    Document doc;
    ShapeRenderer renderer;
    HWND hwnd = nullptr;             // window that owns keyboard focus (IME placement)
    float uiScale = 1.f;             // DPI scale: size of new shapes and of handles
    float zoom = 1.f;                // document -> window scale
    D2D1_POINT_2F viewOrigin{};      // window position of document (0, 0)
    D2D1_RECT_F bounds{};            // new shapes may only start inside; empty = anywhere
    std::function<void()> onChange;  // redraw and toolbar sync

    static const uint32_t kPalette[8];
    Tool tool() const { return tool_; }
    void SetTool(Tool t);
    ToolStyle& Style(Tool t) { return styles_[(int)t]; }
    static bool HasSizes(Tool t);
    static bool HasColors(Tool t);
    float SizeValue(Tool t) const;   // current size preset of a tool in document pixels
    bool mosaicBrush = false, mosaicBlur = false;
    // Text tool: font size in DIPs, outline level (index into kOutlineLevels) and outline colour (index into kPalette).
    float textSize = 24.f;
    int textOutline = kDefaultOutline;
    int outlineColor = 6;   // black
    int textAlignH = 0, textAlignV = 0;   // Shape::alignH / alignV of new text
    static const float kOutlineLevels[4];   // outline thickness as a fraction of the font size; 0 = none
    static const int kDefaultOutline = 1;

    // Ruler / protractor: an on-screen aid that pen strokes snap to. Not part of the output.
    Guide guide() const { return guide_; }
    void ToggleGuide(Guide g);
    D2D1_POINT_2F guideHome{};       // where a newly shown guide appears (set by the host)
    // Rotates the ruler / resizes the protractor under p, or resizes a cross / check mark: with one of those tools
    // the preview that follows the cursor; without a tool the selected mark while p is over it.
    bool Wheel(D2D1_POINT_2F p, float notches, bool fine);
    void StyleChanged();             // re-applies the tool style to the text being edited
    void StepTextSize(int dir);      // property bar -/+: next font size preset, applied to the text being edited
    // Plain cursor movement (no button held). `inside` is false over a toolbar or outside the window.
    void Hover(D2D1_POINT_2F p, bool inside);

    // Each returns true when the canvas consumed the input.
    bool MouseDown(D2D1_POINT_2F p, bool shift);
    void MouseMove(D2D1_POINT_2F p, bool shift);
    void MouseUp(D2D1_POINT_2F p, bool shift);
    bool KeyDown(UINT vk, bool ctrl, bool shift);
    bool Char(wchar_t ch);

    bool Dragging() const { return drag_ != Drag::None; }
    bool EditingText() const { return editing_; }
    void CommitText();
    bool WouldHit(D2D1_POINT_2F p) const;   // select mode: a shape or one of its handles is under p
    LPCWSTR CursorAt(D2D1_POINT_2F p) const;   // nullptr: the host decides
    void Undo();
    void Redo();
    void Clear();
    bool Empty() const { return doc.cur.shapes.empty() && !editing_ && drag_ == Drag::None; }
    int selected() const { return sel_; }
    void Deselect();
    void AddImage(std::shared_ptr<Image> img, D2D1_POINT_2F topLeft);

    // The device context transform must map document coordinates to the target.
    void DrawShapes(UiRes& r);
    void DrawUi(UiRes& r);   // selection frame, handles, text caret

private:
    // MoveText: the text being edited, by its frame. TextPress: the text tool pressed on a text; a drag moves it,
    // a click edits it. ResizeText: a handle of the text box being edited.
    enum class Drag { None, Create, Move, Resize, Erase, Guide, TextBox, MoveText, TextPress, ResizeText };
    struct Handle {
        D2D1_POINT_2F pos;
        int id;
    };
    void Changed() const {
        if (onChange) onChange();
    }
    bool InBounds(D2D1_POINT_2F p) const;
    float Tol() const { return 5.f * uiScale / zoom; }
    std::vector<Handle> Handles(const Shape& s) const;
    int HitHandle(D2D1_POINT_2F p) const;
    int HitHandle(const Shape& s, D2D1_POINT_2F p) const;   // handle of s under p, or -1
    Shape Resized(int handle, D2D1_POINT_2F p, bool shift) const;   // orig_ with box handle `handle` dragged to p
    void EraseAt(D2D1_POINT_2F p);
    void BeginText(D2D1_POINT_2F p, int existing, const D2D1_RECT_F* box = nullptr);
    void MeasureDraft() { FitText(draft_); }
    int EditHit(D2D1_POINT_2F p) const;   // text being edited: 1 over the text (caret), 2 over its frame (move), else 0
    static void FitText(Shape& s);   // pts[1] from the laid-out text (and the box size of a text box)
    void ApplyTextStyle(Shape& s) const;
    void AdoptTextStyle(const Shape& s);   // tool style follows a text picked up for editing
    void PlaceIme();
    D2D1_POINT_2F CaretPos(float& height) const;
    void InsertText(const std::wstring& s);
    Shape NewShape(ShapeKind k, D2D1_POINT_2F p) const;
    bool OverGuide(D2D1_POINT_2F p) const;
    D2D1_POINT_2F SnapStroke(D2D1_POINT_2F p) const;
    void DrawGuide(UiRes& r);
    static bool IsMarkTool(Tool t) { return t == Tool::Cross || t == Tool::Check; }
    float& MarkSize(Tool t) { return t == Tool::Check ? checkSize_ : crossSize_; }
    float MarkSize(Tool t) const { return t == Tool::Check ? checkSize_ : crossSize_; }
    float MarkStroke(Tool t, float side) const;   // stroke width of a mark with this shorter side
    Shape MarkAt(D2D1_POINT_2F p) const;          // the cross / check a click at p places
    bool PreviewMark() const;                     // the cross / check tool shows its mark under the cursor

    D2D1_POINT_2F hover_{};
    bool hoverOn_ = false;
    float crossSize_ = 40.f, checkSize_ = 40.f;   // side of a new mark in DIPs; follows the wheel
    DocState wheelAfter_;      // state left by the last wheel step: consecutive steps share one undo entry
    Tool tool_ = Tool::None;
    ToolStyle styles_[(int)Tool::Count];
    Drag drag_ = Drag::None;
    Shape draft_;              // shape being drawn, or the text being edited
    DocState before_;
    Shape orig_;
    D2D1_POINT_2F start_{};
    D2D1_POINT_2F boxEnd_{};   // far corner of a text box being dragged out
    bool moved_ = false;
    int handle_ = -1;
    int pressHit_ = -1;        // text under a TextPress
    int sel_ = -1;
    bool editing_ = false;
    int editIndex_ = -1;       // z-position to restore an edited text shape to
    size_t caret_ = 0;
    Guide guide_ = Guide::None;
    RulerGuide ruler_;
    ArcGuide arc_;
    int snapSide_ = 0;         // ruler edge the current stroke follows (0 = free)
    bool snapArc_ = false;
    D2D1_POINT_2F guideStart_{};
};

// Toolbar plumbing shared by both hosts.
namespace barid {
enum : int {
    ToolBase = 100, Undo = 200, Redo = 201, SizeBase = 300, ColorBase = 310, MosaicBrush = 330, MosaicBlur = 331, Ruler = 340, Protractor = 341,
    FontSmaller = 350, FontSize = 351, FontLarger = 352, OutlineBase = 360, OutlineColorBase = 370,
    AlignHBase = 380, AlignVBase = 385
};
}
void AddToolButtons(Toolbar& bar, bool withCrop);
const wchar_t* ToolButtonTip(int id);   // tooltip of a button AddToolButtons adds, in the current language; nullptr otherwise
// Re-reads every tooltip of a bar after a language change: shared tool buttons here, the host's own ids from `own`.
void RetitleBar(Toolbar& bar, const wchar_t* (*own)(int id));
void SyncBars(Toolbar& main, Toolbar& props, Canvas& c);   // toggles, enabled state, contents of the property bar
bool HandleBarClick(int id, Canvas& c);
