#pragma once
#include "common.h"
#include "gfx/gfx.h"

// Annotation data model and geometry. No graphics dependencies: unit tested.

enum class ShapeKind { Pen, Highlight, Rect, Ellipse, Line, Arrow, Text, Number, MosaicRect, MosaicPen, Image, Cross, Check };

// pts by kind:
//   Pen / Highlight / MosaicPen       polyline
//   Rect / Ellipse / MosaicRect / Image / Line / Arrow   pts[0], pts[1] (corners or endpoints)
//   Text                              pts[0] top-left, pts[1] bottom-right of the measured text box. boxW > 0: a text box
//                                     dragged out by the user; lines wrap at boxW and the box is at least boxH tall
//   Number                            pts[0] centre; `width` is the diameter
//   Cross / Check                     pts[0], pts[1] corners; a cross draws the two diagonals, a check the tick from
//                                     CheckPoints; `width` scales with the box
struct Shape {
    ShapeKind kind = ShapeKind::Pen;
    std::vector<D2D1_POINT_2F> pts;
    uint32_t rgb = 0xFF3B30;
    float width = 3.f;
    std::wstring text;
    float fontSize = 20.f;
    float outline = 0.f;        // text outline thickness as a fraction of fontSize (0 = none)
    uint32_t outlineRgb = 0x000000;
    float boxW = 0.f, boxH = 0.f;   // text box size; boxW == 0: one line per paragraph, as wide as the text
    uint8_t alignH = 0;   // text: 0 left, 1 centre, 2 right, within the box (or the widest line)
    uint8_t alignV = 0;   // text box: 0 top, 1 middle, 2 bottom, when the box is taller than the text
    int number = 0;
    bool blur = false;     // mosaic shapes: Gaussian blur instead of blocks
    float block = 12.f;    // mosaic cell size / blur strength
    std::shared_ptr<Image> image;
    bool locked = false;   // base picture of the editor: drawn, but never selected, moved or erased
};
using ShapePtr = std::shared_ptr<const Shape>;

struct DocState {
    std::vector<ShapePtr> shapes;   // bottom to top
    D2D1_RECT_F canvas{};           // editor: visible area of the document
};

// Shapes are immutable once committed, so a snapshot of the state is a cheap vector of shared pointers.
class Document {
public:
    DocState cur;
    void PushUndo(const DocState& before);   // call after changing `cur`, passing the state from before the change
    bool Undo();
    bool Redo();
    bool CanUndo() const { return !undo_.empty(); }
    bool CanRedo() const { return !redo_.empty(); }
    void Reset(const DocState& s = {});

private:
    std::vector<DocState> undo_, redo_;
};

namespace geo {
inline D2D1_POINT_2F Pt(float x, float y) { return D2D1::Point2F(x, y); }
float Dist(D2D1_POINT_2F a, D2D1_POINT_2F b);
float DistToSegment(D2D1_POINT_2F p, D2D1_POINT_2F a, D2D1_POINT_2F b);
D2D1_RECT_F RectOf(D2D1_POINT_2F a, D2D1_POINT_2F b);   // normalised
bool IsStroke(ShapeKind k);      // freehand polyline kinds
bool IsSegment(ShapeKind k);     // Line / Arrow
bool IsBox(ShapeKind k);         // defined by two corners
bool IsMark(ShapeKind k);        // Cross / Check: stamps placed by a click
std::array<D2D1_POINT_2F, 3> CheckPoints(const Shape& s);   // start, elbow and end of a check mark
D2D1_RECT_F Box(const Shape& s);      // geometry only
D2D1_RECT_F Bounds(const Shape& s);   // including stroke width
bool Hit(const Shape& s, D2D1_POINT_2F p, float tol);
int HitTop(const DocState& d, D2D1_POINT_2F p, float tol);   // topmost shape index or -1
Shape Translate(const Shape& s, float dx, float dy);
// Maps the shape from box `from` to box `to`. Numbers and auto-width text only move (their size is a style); a text box
// takes the new box as its size (the caller refits its height to the wrapped text).
// A cross or check keeps its stroke in proportion to its shorter side.
Shape MapBox(const Shape& s, const D2D1_RECT_F& from, const D2D1_RECT_F& to);
// Scales the shape about the centre of its box so that the longer side becomes `longSide`.
Shape ResizeAboutCentre(const Shape& s, float longSide);
// Shift-constraint for the second point: 45-degree steps for segments, squares for boxes.
D2D1_POINT_2F Constrain(ShapeKind k, D2D1_POINT_2F p0, D2D1_POINT_2F p1);
int NextNumber(const DocState& d);
float TextOutlineWidth(const Shape& s);   // visible outline thickness of a text shape (0 = none)
// Distance from the top of a text shape's box to the top of its laid-out text, `textHeight` tall: the vertical alignment
// of a text box that is taller than its text.
float TextOffsetY(const Shape& s, float textHeight);
// Font size after one step of the property bar's -/+ buttons (dir < 0 / > 0): the neighbouring preset.
float StepFontSize(float cur, int dir);
// Font size after `notches` wheel steps: about 10 % per notch, at least 1 per notch, whole numbers.
float WheelFontSize(float cur, float notches);
const float kMinFontSize = 6.f, kMaxFontSize = 400.f;
}
