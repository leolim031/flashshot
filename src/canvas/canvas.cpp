#include "common.h"
#include "canvas/canvas.h"
#include "i18n.h"
#include <imm.h>

using namespace ui;
using geo::Pt;

const uint32_t Canvas::kPalette[8] = { 0xFF3B30, 0xFF9500, 0xFFCC00, 0x34C759, 0x0A84FF, 0xAF52DE, 0x000000, 0xFFFFFF };

const float Canvas::kOutlineLevels[4] = { 0.f, 0.06f, 0.1f, 0.15f };

Canvas::Canvas() { styles_[(int)Tool::Highlighter].color = 2; }

bool Canvas::HasSizes(Tool t) {
    return t == Tool::Pen || t == Tool::Highlighter || t == Tool::Rect || t == Tool::Ellipse || t == Tool::Arrow || t == Tool::Line ||
           t == Tool::Text || t == Tool::Mosaic || t == Tool::Number || IsMarkTool(t);
}

bool Canvas::HasColors(Tool t) { return HasSizes(t) && t != Tool::Mosaic; }

float Canvas::SizeValue(Tool t) const {
    static const float stroke[3] = { 2, 4, 7 }, hl[3] = { 14, 22, 34 }, text[3] = { 16, 24, 36 }, num[3] = { 22, 30, 40 },
                       block[3] = { 8, 14, 22 };
    const int i = std::clamp(styles_[(int)t].size, 0, 2);
    if (IsMarkTool(t)) return MarkStroke(t, MarkSize(t) * uiScale);
    if (t == Tool::Text) return textSize * uiScale;
    const float* v = t == Tool::Highlighter ? hl : t == Tool::Text ? text : t == Tool::Number ? num : t == Tool::Mosaic ? block : stroke;
    return v[i] * uiScale;
}

void Canvas::SetTool(Tool t) {
    if (editing_) CommitText();
    drag_ = Drag::None;
    tool_ = t;
    if (t != Tool::None) sel_ = -1;
    Changed();
}

// ---------------------------------------------------------------- cross / check marks

float Canvas::MarkStroke(Tool t, float side) const {
    static const float ratio[3] = { 0.09f, 0.15f, 0.23f };
    return std::max(1.f, side * ratio[std::clamp(styles_[(int)t].size, 0, 2)]);
}

Shape Canvas::MarkAt(D2D1_POINT_2F p) const {
    const float h = MarkSize(tool_) * uiScale / 2;
    Shape s = NewShape(tool_ == Tool::Check ? ShapeKind::Check : ShapeKind::Cross, p);
    s.pts = { Pt(p.x - h, p.y - h), Pt(p.x + h, p.y + h) };
    return s;
}

bool Canvas::PreviewMark() const {
    return IsMarkTool(tool_) && hoverOn_ && drag_ == Drag::None && !OverGuide(hover_) && InBounds(hover_);
}

void Canvas::Hover(D2D1_POINT_2F p, bool inside) {
    const bool was = PreviewMark();
    const bool moved = p.x != hover_.x || p.y != hover_.y;
    hover_ = p;
    hoverOn_ = inside;
    if (was != PreviewMark() || (was && moved)) Changed();
}

bool Canvas::InBounds(D2D1_POINT_2F p) const {
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) return true;
    return p.x >= bounds.left && p.x < bounds.right && p.y >= bounds.top && p.y < bounds.bottom;
}

void Canvas::Deselect() {
    if (sel_ < 0) return;
    sel_ = -1;
    Changed();
}

void Canvas::Clear() {
    guide_ = Guide::None;
    doc.Reset();
    renderer.ClearSource();
    drag_ = Drag::None;
    editing_ = false;
    sel_ = -1;
    tool_ = Tool::None;
    hoverOn_ = false;
    wheelAfter_ = {};
}

void Canvas::Undo() {
    if (editing_) CommitText();
    if (doc.Undo()) {
        sel_ = -1;
        Changed();
    }
}

void Canvas::Redo() {
    if (editing_) CommitText();
    if (doc.Redo()) {
        sel_ = -1;
        Changed();
    }
}

void Canvas::AddImage(std::shared_ptr<Image> img, D2D1_POINT_2F topLeft) {
    if (!img || img->empty()) return;
    if (editing_) CommitText();
    Shape s;
    s.kind = ShapeKind::Image;
    s.image = img;
    s.pts = { topLeft, Pt(topLeft.x + img->w, topLeft.y + img->h) };
    DocState before = doc.cur;
    doc.cur.shapes.push_back(std::make_shared<const Shape>(std::move(s)));
    doc.PushUndo(before);
    tool_ = Tool::None;
    sel_ = (int)doc.cur.shapes.size() - 1;
    Changed();
}

// ---------------------------------------------------------------- handles

std::vector<Canvas::Handle> Canvas::Handles(const Shape& s) const {
    std::vector<Handle> h;
    if (geo::IsSegment(s.kind) && s.pts.size() >= 2) {
        h.push_back({ s.pts[0], 0 });
        h.push_back({ s.pts[1], 1 });
    } else if ((s.kind != ShapeKind::Text || s.boxW > 0) && s.kind != ShapeKind::Number) {
        const D2D1_RECT_F b = geo::Box(s);
        const float xs[3] = { b.left, (b.left + b.right) / 2, b.right }, ys[3] = { b.top, (b.top + b.bottom) / 2, b.bottom };
        int id = 0;
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i) {
                if (i == 1 && j == 1) continue;
                h.push_back({ Pt(xs[i], ys[j]), id++ });   // 0 LT, 1 T, 2 RT, 3 L, 4 R, 5 LB, 6 B, 7 RB
            }
    }
    return h;
}

int Canvas::HitHandle(const Shape& s, D2D1_POINT_2F p) const {
    const float reach = 7.f * uiScale / zoom;
    for (auto& h : Handles(s))
        if (geo::Dist(p, h.pos) <= reach) return h.id;
    return -1;
}

int Canvas::HitHandle(D2D1_POINT_2F p) const {
    if (sel_ < 0 || sel_ >= (int)doc.cur.shapes.size()) return -1;
    return HitHandle(*doc.cur.shapes[(size_t)sel_], p);
}

bool Canvas::WouldHit(D2D1_POINT_2F p) const {
    if (OverGuide(p)) return true;
    if (tool_ != Tool::None) return false;
    return HitHandle(p) >= 0 || geo::HitTop(doc.cur, p, Tol()) >= 0;
}

LPCWSTR Canvas::CursorAt(D2D1_POINT_2F p) const {
    static const LPCWSTR sizeCur[8] = { IDC_SIZENWSE, IDC_SIZENS, IDC_SIZENESW, IDC_SIZEWE, IDC_SIZEWE, IDC_SIZENESW, IDC_SIZENS, IDC_SIZENWSE };
    if (drag_ == Drag::MoveText) return IDC_SIZEALL;
    if (drag_ == Drag::ResizeText) return sizeCur[std::clamp(handle_, 0, 7)];
    if (editing_) {
        const int h = HitHandle(draft_, p);
        if (h >= 0) return sizeCur[h];
    }
    if (const int e = EditHit(p)) return e == 1 ? IDC_IBEAM : IDC_SIZEALL;
    if (OverGuide(p)) return IDC_SIZEALL;
    switch (tool_) {
    case Tool::None: {
        const int h = HitHandle(p);
        if (h >= 0) {
            const Shape& s = *doc.cur.shapes[(size_t)sel_];
            if (geo::IsSegment(s.kind)) return IDC_CROSS;
            return sizeCur[h];
        }
        return geo::HitTop(doc.cur, p, Tol()) >= 0 ? IDC_SIZEALL : nullptr;
    }
    case Tool::Text: return InBounds(p) ? IDC_IBEAM : nullptr;
    case Tool::Crop: return nullptr;
    case Tool::Eraser: return IDC_HAND;
    default: return InBounds(p) ? IDC_CROSS : nullptr;
    }
}

// ---------------------------------------------------------------- mouse

Shape Canvas::NewShape(ShapeKind k, D2D1_POINT_2F p) const {
    Shape s;
    s.kind = k;
    s.pts = { p };
    const Tool t = tool_;
    s.rgb = kPalette[std::clamp(styles_[(int)t].color, 0, 7)];
    s.width = SizeValue(t);
    return s;
}

void Canvas::EraseAt(D2D1_POINT_2F p) {
    auto& v = doc.cur.shapes;
    bool any = false;
    for (int i = (int)v.size() - 1; i >= 0; --i)
        if (!v[(size_t)i]->locked && geo::Hit(*v[(size_t)i], p, Tol())) {
            v.erase(v.begin() + i);
            any = true;
        }
    if (any) Changed();
}

bool Canvas::MouseDown(D2D1_POINT_2F p, bool shift) {
    (void)shift;
    if (editing_) {
        const int h = HitHandle(draft_, p);   // a text box shows its handles while it is edited
        if (h >= 0) {
            drag_ = Drag::ResizeText;
            handle_ = h;
            orig_ = draft_;
            return true;
        }
        const int e = EditHit(p);
        if (e == 1) {
            D2D1_POINT_2F at{};
            if (auto layout = ShapeTextLayout(draft_, draft_.text, &at)) {   // click inside the text: move the caret
                BOOL trailing = FALSE, inside = FALSE;
                DWRITE_HIT_TEST_METRICS m{};
                layout->HitTestPoint(p.x - at.x, p.y - at.y, &trailing, &inside, &m);
                caret_ = std::min(draft_.text.size(), (size_t)m.textPosition + (trailing ? m.length : 0));
                PlaceIme();
                Changed();
            }
            return true;
        }
        if (e == 2) {   // the frame around it: drag the text somewhere else and keep typing
            drag_ = Drag::MoveText;
            orig_ = draft_;
            start_ = p;
            return true;
        }
        CommitText();
    }
    if (OverGuide(p)) {   // dragging the ruler / protractor body moves it
        drag_ = Drag::Guide;
        start_ = p;
        guideStart_ = guide_ == Guide::Ruler ? ruler_.c : arc_.c;
        return true;
    }
    switch (tool_) {
    case Tool::None: {
        const int h = HitHandle(p);
        if (h >= 0) {
            drag_ = Drag::Resize;
            handle_ = h;
        } else {
            const int i = geo::HitTop(doc.cur, p, Tol());
            if (i < 0) {
                Deselect();
                return false;
            }
            sel_ = i;
            drag_ = Drag::Move;
        }
        before_ = doc.cur;
        orig_ = *doc.cur.shapes[(size_t)sel_];
        start_ = p;
        moved_ = false;
        Changed();
        return true;
    }
    case Tool::Crop:
        return false;
    case Tool::Eraser:
        drag_ = Drag::Erase;
        before_ = doc.cur;
        EraseAt(p);
        return true;
    case Tool::Text: {
        int hit = -1;
        for (int i = (int)doc.cur.shapes.size() - 1; i >= 0 && hit < 0; --i)
            if (doc.cur.shapes[(size_t)i]->kind == ShapeKind::Text && geo::Hit(*doc.cur.shapes[(size_t)i], p, Tol())) hit = i;
        if (hit >= 0) {   // a click edits it, a drag moves it (decided in MouseMove / MouseUp)
            drag_ = Drag::TextPress;
            pressHit_ = hit;
            start_ = p;
            return true;
        }
        if (!InBounds(p)) return false;
        // A click starts a line of text there on release; a drag first draws the box the text wraps in.
        drag_ = Drag::TextBox;
        start_ = boxEnd_ = p;
        Changed();
        return true;
    }
    case Tool::Number: {
        if (!InBounds(p)) return false;
        Shape s = NewShape(ShapeKind::Number, p);
        s.number = geo::NextNumber(doc.cur);
        DocState before = doc.cur;
        doc.cur.shapes.push_back(std::make_shared<const Shape>(std::move(s)));
        doc.PushUndo(before);
        Changed();
        return true;
    }
    case Tool::Cross:
    case Tool::Check: {
        if (!InBounds(p)) return false;
        hover_ = p;
        DocState before = doc.cur;
        doc.cur.shapes.push_back(std::make_shared<const Shape>(MarkAt(p)));
        doc.PushUndo(before);
        Changed();
        return true;
    }
    default:
        break;
    }
    if (!InBounds(p)) return false;
    ShapeKind k = ShapeKind::Pen;
    switch (tool_) {
    case Tool::Highlighter: k = ShapeKind::Highlight; break;
    case Tool::Rect: k = ShapeKind::Rect; break;
    case Tool::Ellipse: k = ShapeKind::Ellipse; break;
    case Tool::Arrow: k = ShapeKind::Arrow; break;
    case Tool::Line: k = ShapeKind::Line; break;
    case Tool::Mosaic: k = mosaicBrush ? ShapeKind::MosaicPen : ShapeKind::MosaicRect; break;
    default: break;
    }
    draft_ = NewShape(k, p);
    if (tool_ == Tool::Mosaic) {
        draft_.blur = mosaicBlur;
        draft_.block = SizeValue(Tool::Mosaic);
        draft_.width = draft_.block * 2.8f;   // brush diameter follows the block size
    }
    if (!geo::IsStroke(k)) draft_.pts.push_back(p);
    // A pen stroke that starts right next to the ruler or protractor follows its edge.
    snapSide_ = 0;
    snapArc_ = false;
    if (k == ShapeKind::Pen || k == ShapeKind::Highlight) {
        const float reach = 26.f * uiScale / zoom;
        if (guide_ == Guide::Ruler) snapSide_ = guide::RulerSide(ruler_, p, reach);
        else if (guide_ == Guide::Protractor) snapArc_ = guide::NearArc(arc_, p, reach);
        draft_.pts[0] = SnapStroke(p);
    }
    start_ = p;
    drag_ = Drag::Create;
    Changed();
    return true;
}

void Canvas::MouseMove(D2D1_POINT_2F p, bool shift) {
    switch (drag_) {
    case Drag::Guide: {
        const D2D1_POINT_2F c = Pt(guideStart_.x + p.x - start_.x, guideStart_.y + p.y - start_.y);
        if (guide_ == Guide::Ruler) ruler_.c = c;
        else arc_.c = c;
        Changed();
        break;
    }
    case Drag::TextBox:
        boxEnd_ = p;
        Changed();
        break;
    case Drag::MoveText:
        draft_ = geo::Translate(orig_, p.x - start_.x, p.y - start_.y);
        PlaceIme();
        Changed();
        break;
    case Drag::TextPress:
        if (std::hypot(p.x - start_.x, p.y - start_.y) < 3.f / zoom) break;
        sel_ = pressHit_;
        before_ = doc.cur;
        orig_ = *doc.cur.shapes[(size_t)sel_];
        drag_ = Drag::Move;
        moved_ = true;
        doc.cur.shapes[(size_t)sel_] = std::make_shared<const Shape>(geo::Translate(orig_, p.x - start_.x, p.y - start_.y));
        Changed();
        break;
    case Drag::Create:
        if (geo::IsStroke(draft_.kind)) {
            p = SnapStroke(p);
            if (geo::Dist(p, draft_.pts.back()) >= 0.75f / zoom) draft_.pts.push_back(p);
        } else {
            draft_.pts[1] = shift ? geo::Constrain(draft_.kind, draft_.pts[0], p) : p;
        }
        Changed();
        break;
    case Drag::Move: {
        const float dx = p.x - start_.x, dy = p.y - start_.y;
        if (!moved_ && std::hypot(dx, dy) < 2.f / zoom) break;
        moved_ = true;
        doc.cur.shapes[(size_t)sel_] = std::make_shared<const Shape>(geo::Translate(orig_, dx, dy));
        Changed();
        break;
    }
    case Drag::Resize:
        moved_ = true;
        doc.cur.shapes[(size_t)sel_] = std::make_shared<const Shape>(Resized(handle_, p, shift));
        Changed();
        break;
    case Drag::ResizeText:
        draft_ = Resized(handle_, p, shift);
        PlaceIme();
        Changed();
        break;
    case Drag::Erase:
        EraseAt(p);
        break;
    default:
        break;
    }
}

Shape Canvas::Resized(int handle, D2D1_POINT_2F p, bool shift) const {
    Shape s = orig_;
    if (geo::IsSegment(orig_.kind)) {
        const int other = handle == 0 ? 1 : 0;
        s.pts[(size_t)handle] = shift ? geo::Constrain(s.kind, s.pts[(size_t)other], p) : p;
        return s;
    }
    const D2D1_RECT_F from = geo::Box(orig_);
    D2D1_RECT_F to = from;
    const bool L = handle == 0 || handle == 3 || handle == 5, R = handle == 2 || handle == 4 || handle == 7;
    const bool T = handle <= 2, B = handle >= 5;
    if (L) to.left = p.x;
    if (R) to.right = p.x;
    if (T) to.top = p.y;
    if (B) to.bottom = p.y;
    // Corner drags keep the aspect ratio for images by default; Shift toggles it for everything.
    const bool corner = (L || R) && (T || B);
    const float fw = from.right - from.left, fh = from.bottom - from.top;
    if (corner && fw > 1 && fh > 1 && ((orig_.kind == ShapeKind::Image) != shift)) {
        const float sc = std::max(std::fabs(to.right - to.left) / fw, std::fabs(to.bottom - to.top) / fh);
        const float w = fw * sc * ((to.right - to.left) < 0 ? -1.f : 1.f), h = fh * sc * ((to.bottom - to.top) < 0 ? -1.f : 1.f);
        if (L) to.left = to.right - w; else to.right = to.left + w;
        if (T) to.top = to.bottom - h; else to.bottom = to.top + h;
    }
    s = geo::MapBox(orig_, from, to);
    if (s.kind == ShapeKind::Text) FitText(s);   // the box got a new width: the text wraps anew
    return s;
}

void Canvas::MouseUp(D2D1_POINT_2F p, bool shift) {
    if (drag_ == Drag::None) return;
    MouseMove(p, shift);
    const Drag d = drag_;   // read after the move: a TextPress may have turned into a Move
    drag_ = Drag::None;
    switch (d) {
    case Drag::TextPress:
        BeginText(start_, pressHit_);
        break;
    case Drag::TextBox: {
        const D2D1_RECT_F b = geo::RectOf(start_, boxEnd_);
        if (b.right - b.left >= 8.f * uiScale / zoom) BeginText(start_, -1, &b);
        else BeginText(start_, -1);
        break;
    }
    case Drag::Create: {
        const bool ok = geo::IsStroke(draft_.kind) || geo::Dist(draft_.pts[0], draft_.pts[1]) >= 3.f / zoom;
        if (ok) {
            DocState before = doc.cur;
            doc.cur.shapes.push_back(std::make_shared<const Shape>(draft_));
            doc.PushUndo(before);
        }
        break;
    }
    case Drag::Move:
    case Drag::Resize:
        if (moved_) doc.PushUndo(before_);
        if (tool_ == Tool::Text) sel_ = -1;   // a text moved with the text tool is not left selected
        break;
    case Drag::Erase:
        if (doc.cur.shapes.size() != before_.shapes.size()) doc.PushUndo(before_);
        break;
    default:
        break;
    }
    Changed();
}

// ---------------------------------------------------------------- ruler / protractor

void Canvas::ToggleGuide(Guide g) {
    if (guide_ == g) {
        guide_ = Guide::None;
    } else {
        guide_ = g;
        const float k = uiScale / zoom;
        if (g == Guide::Ruler) {
            ruler_.c = guideHome;
            ruler_.halfLen = 420 * k;
            ruler_.halfThick = 38 * k;
        } else {
            arc_.c = guideHome;
            arc_.radius = 190 * k;
        }
    }
    Changed();
}

bool Canvas::OverGuide(D2D1_POINT_2F p) const {
    if (editing_) return false;
    if (guide_ == Guide::Ruler) return guide::InRuler(ruler_, p);
    if (guide_ == Guide::Protractor) return guide::InArc(arc_, p);
    return false;
}

D2D1_POINT_2F Canvas::SnapStroke(D2D1_POINT_2F p) const {
    if (snapSide_ != 0) return guide::SnapToRuler(ruler_, p, snapSide_, draft_.width / 2);
    if (snapArc_) return guide::SnapToArc(arc_, p, draft_.width / 2);
    return p;
}

bool Canvas::Wheel(D2D1_POINT_2F p, float notches, bool fine) {
    if (!OverGuide(p)) {
        // Ctrl + wheel stays with the host (editor zoom).
        if (fine || drag_ != Drag::None) return false;
        if (editing_) {   // font size of the text being typed, and of the next text
            textSize = geo::WheelFontSize(textSize, notches);
            StyleChanged();
            return true;
        }
        const float grow = std::pow(1.12f, notches);
        if (IsMarkTool(tool_)) {   // sizes the preview, and with it every mark placed from now on
            MarkSize(tool_) = std::clamp(MarkSize(tool_) * grow, 10.f, 1600.f);
            Changed();
            return true;
        }
        if (tool_ != Tool::None || sel_ < 0 || sel_ >= (int)doc.cur.shapes.size()) return false;
        const Shape& s = *doc.cur.shapes[(size_t)sel_];
        const D2D1_RECT_F b = geo::Bounds(s);
        const float g = 2 * Tol();
        const bool text = s.kind == ShapeKind::Text;
        if ((!geo::IsMark(s.kind) && !text) || p.x < b.left - g || p.x > b.right + g || p.y < b.top - g || p.y > b.bottom + g) return false;
        Shape next = s;
        if (text) {   // font size; the outline follows it
            next.fontSize = geo::WheelFontSize(s.fontSize / uiScale, notches) * uiScale;
            FitText(next);
        } else {
            const D2D1_RECT_F box = geo::Box(s);
            const float side = std::max(box.right - box.left, box.bottom - box.top);
            const float want = std::clamp(side * grow, 10.f * uiScale, 1600.f * uiScale);
            if (side > 1e-3f) next = geo::ResizeAboutCentre(s, want);
        }
        if (std::fabs(geo::Box(next).right - geo::Box(s).right) > 1e-3f || std::fabs(geo::Box(next).bottom - geo::Box(s).bottom) > 1e-3f ||
            next.fontSize != s.fontSize) {
            const DocState before = doc.cur;
            const bool merge = !wheelAfter_.shapes.empty() && wheelAfter_.shapes == doc.cur.shapes;
            doc.cur.shapes[(size_t)sel_] = std::make_shared<const Shape>(std::move(next));
            if (!merge) doc.PushUndo(before);   // consecutive wheel steps share one undo entry
            wheelAfter_ = doc.cur;
            Changed();
        }
        return true;
    }
    if (guide_ == Guide::Ruler) {
        ruler_.angle = std::fmod(ruler_.angle + notches * (fine ? 1.f : 5.f), 360.f);
    } else {
        const float k = uiScale / zoom;
        arc_.radius = std::clamp(arc_.radius * std::pow(1.08f, notches), 70 * k, 900 * k);
    }
    Changed();
    return true;
}

void Canvas::DrawGuide(UiRes& r) {
    if (guide_ == Guide::None) return;
    auto* dc = r.dc;
    const float k = uiScale / zoom;   // one DIP in document units
    const D2D1_COLOR_F body = Rgb(0xF4F4F4, 0.62f), edge = Rgb(0x000000, 0.55f), ink = Rgb(0x000000, 0.72f);
    if (guide_ == Guide::Ruler) {
        D2D1_MATRIX_3X2_F old;
        dc->GetTransform(&old);
        dc->SetTransform(D2D1::Matrix3x2F::Rotation(ruler_.angle, ruler_.c) * old);
        const float L = ruler_.halfLen, T = ruler_.halfThick;
        const D2D1_RECT_F rc = D2D1::RectF(ruler_.c.x - L, ruler_.c.y - T, ruler_.c.x + L, ruler_.c.y + T);
        dc->FillRectangle(rc, r.Color(body));
        dc->DrawRectangle(rc, r.Color(edge), k);
        const float step = 10 * k;
        int i = 0;
        for (float x = 0; x <= L; x += step, ++i) {
            const float len = (i % 10 == 0 ? 14 : i % 5 == 0 ? 10 : 6) * k;
            for (float sx : { ruler_.c.x + x, ruler_.c.x - x }) {
                dc->DrawLine(Pt(sx, rc.top), Pt(sx, rc.top + len), r.Color(ink), k);
                dc->DrawLine(Pt(sx, rc.bottom), Pt(sx, rc.bottom - len), r.Color(ink), k);
            }
        }
        float a = std::fmod(ruler_.angle, 180.f);
        if (a < 0) a += 180.f;
        DrawLabel(r, Format(L"%.0f°", a), D2D1::RectF(ruler_.c.x - 60 * k, ruler_.c.y - 14 * k, ruler_.c.x + 60 * k, ruler_.c.y + 14 * k),
                  14 * k, ink, 0, 600);
        dc->SetTransform(old);
    } else {
        const float R = arc_.radius;
        dc->FillEllipse(D2D1::Ellipse(arc_.c, R, R), r.Color(Rgb(0xF4F4F4, 0.5f)));
        dc->DrawEllipse(D2D1::Ellipse(arc_.c, R, R), r.Color(edge), k);
        for (int d = 0; d < 360; d += 5) {
            const float a = d * 3.14159265f / 180.f, c = std::cos(a), s = std::sin(a);
            const float len = (d % 30 == 0 ? 14 : d % 15 == 0 ? 10 : 6) * k;
            dc->DrawLine(Pt(arc_.c.x + c * R, arc_.c.y - s * R), Pt(arc_.c.x + c * (R - len), arc_.c.y - s * (R - len)), r.Color(ink), k);
            if (d % 30 == 0) {
                const float lr = R - 30 * k;
                const D2D1_POINT_2F lp = Pt(arc_.c.x + c * lr, arc_.c.y - s * lr);
                DrawLabel(r, std::to_wstring(d), D2D1::RectF(lp.x - 24 * k, lp.y - 10 * k, lp.x + 24 * k, lp.y + 10 * k), 11 * k, ink, 0, 600);
            }
        }
        dc->DrawLine(Pt(arc_.c.x - 8 * k, arc_.c.y), Pt(arc_.c.x + 8 * k, arc_.c.y), r.Color(ink), k);
        dc->DrawLine(Pt(arc_.c.x, arc_.c.y - 8 * k), Pt(arc_.c.x, arc_.c.y + 8 * k), r.Color(ink), k);
    }
}

// ---------------------------------------------------------------- text editing

void Canvas::ApplyTextStyle(Shape& t) const {
    t.rgb = kPalette[std::clamp(styles_[(int)Tool::Text].color, 0, 7)];
    t.fontSize = SizeValue(Tool::Text);
    t.outline = kOutlineLevels[std::clamp(textOutline, 0, 3)];
    t.outlineRgb = kPalette[std::clamp(outlineColor, 0, 7)];
    t.alignH = (uint8_t)std::clamp(textAlignH, 0, 2);
    t.alignV = (uint8_t)std::clamp(textAlignV, 0, 2);
}

void Canvas::AdoptTextStyle(const Shape& t) {
    textSize = std::clamp(t.fontSize / uiScale, geo::kMinFontSize, geo::kMaxFontSize);
    int best = 0;
    for (int i = 1; i < 4; ++i)
        if (std::fabs(kOutlineLevels[i] - t.outline) < std::fabs(kOutlineLevels[best] - t.outline)) best = i;
    textOutline = best;
    textAlignH = t.alignH;
    textAlignV = t.alignV;
    for (int i = 0; i < 8; ++i) {
        if (kPalette[i] == t.rgb) styles_[(int)Tool::Text].color = i;
        if (kPalette[i] == t.outlineRgb) outlineColor = i;
    }
}

void Canvas::BeginText(D2D1_POINT_2F p, int existing, const D2D1_RECT_F* box) {
    before_ = doc.cur;
    if (existing >= 0) {
        draft_ = *doc.cur.shapes[(size_t)existing];
        doc.cur.shapes.erase(doc.cur.shapes.begin() + existing);
        editIndex_ = existing;
        AdoptTextStyle(draft_);
    } else {
        draft_ = NewShape(ShapeKind::Text, p);
        ApplyTextStyle(draft_);
        draft_.text.clear();
        if (box) {
            draft_.boxW = std::max(box->right - box->left, draft_.fontSize);
            draft_.boxH = box->bottom - box->top;
            draft_.pts = { Pt(box->left, box->top), Pt(box->left, box->top) };
        } else {
            float h = draft_.fontSize * 1.33f;
            if (auto layout = MakeTextLayout(L" ", draft_.fontSize)) {
                DWRITE_TEXT_METRICS m{};
                layout->GetMetrics(&m);
                h = m.height;
            }
            draft_.pts = { Pt(p.x, p.y - h / 2), Pt(p.x, p.y + h / 2) };
        }
        editIndex_ = -1;
    }
    editing_ = true;
    sel_ = -1;
    caret_ = draft_.text.size();
    MeasureDraft();
    if (hwnd) SetFocus(hwnd);
    PlaceIme();
    Changed();
}

void Canvas::FitText(Shape& t) {
    float w = 2.f, h = t.fontSize * 1.33f;
    // A trailing newline has no glyphs: measure with a placeholder so the box grows with the caret line.
    std::wstring s = t.text.empty() || t.text.back() == L'\n' ? t.text + L" " : t.text;
    if (auto layout = MakeTextLayout(s, t.fontSize, t.boxW)) {
        DWRITE_TEXT_METRICS m{};
        layout->GetMetrics(&m);
        w = std::max(w, m.widthIncludingTrailingWhitespace);
        h = m.height;
    }
    if (t.boxW > 0) {
        w = t.boxW;
        h = std::max(h, t.boxH);
    }
    t.pts.resize(2);
    t.pts[1] = Pt(t.pts[0].x + w, t.pts[0].y + h);
}

D2D1_POINT_2F Canvas::CaretPos(float& height) const {
    height = draft_.fontSize * 1.33f;
    float x = 0, y = 0;
    D2D1_POINT_2F at = draft_.pts[0];
    if (auto layout = ShapeTextLayout(draft_, draft_.text + L" ", &at)) {
        DWRITE_HIT_TEST_METRICS m{};
        if (SUCCEEDED(layout->HitTestTextPosition((UINT32)std::min(caret_, draft_.text.size()), FALSE, &x, &y, &m))) height = m.height;
    }
    return Pt(at.x + x, at.y + y);
}

void Canvas::PlaceIme() {
    if (!hwnd || !editing_) return;
    HIMC imc = ImmGetContext(hwnd);
    if (!imc) return;
    float h = 0;
    const D2D1_POINT_2F c = CaretPos(h);
    COMPOSITIONFORM cf{};
    cf.dwStyle = CFS_POINT;
    cf.ptCurrentPos = { (LONG)(viewOrigin.x + c.x * zoom), (LONG)(viewOrigin.y + c.y * zoom) };
    ImmSetCompositionWindow(imc, &cf);
    LOGFONTW lf{};
    lf.lfHeight = -(LONG)std::lround(draft_.fontSize * zoom);
    lf.lfWeight = FW_SEMIBOLD;
    wcscpy_s(lf.lfFaceName, L"Microsoft YaHei UI");
    ImmSetCompositionFontW(imc, &lf);
    ImmReleaseContext(hwnd, imc);
}

int Canvas::EditHit(D2D1_POINT_2F p) const {
    if (!editing_) return 0;
    const D2D1_RECT_F b = geo::Box(draft_);
    auto within = [&](float g) { return p.x >= b.left - g && p.x <= b.right + g && p.y >= b.top - g && p.y <= b.bottom + g; };
    const float k = uiScale / zoom;   // the frame is drawn 4 DIPs out; it takes presses from 2 to 10 DIPs out
    return within(2 * k) ? 1 : within(10 * k) ? 2 : 0;
}

void Canvas::InsertText(const std::wstring& s) {
    caret_ = std::min(caret_, draft_.text.size());
    draft_.text.insert(caret_, s);
    caret_ += s.size();
    MeasureDraft();
    PlaceIme();
    Changed();
}

void Canvas::CommitText() {
    if (!editing_) return;
    editing_ = false;
    if (drag_ == Drag::MoveText || drag_ == Drag::ResizeText) drag_ = Drag::None;
    // Trailing blank lines are not worth keeping.
    while (!draft_.text.empty() && (draft_.text.back() == L'\n' || draft_.text.back() == L' ')) draft_.text.pop_back();
    if (!draft_.text.empty()) {
        MeasureDraft();
        auto sp = std::make_shared<const Shape>(draft_);
        auto& v = doc.cur.shapes;
        if (editIndex_ >= 0 && editIndex_ <= (int)v.size()) v.insert(v.begin() + editIndex_, sp);
        else v.push_back(sp);
    }
    bool changed = doc.cur.shapes.size() != before_.shapes.size();
    for (size_t i = 0; !changed && i < doc.cur.shapes.size(); ++i) {
        const Shape& a = *doc.cur.shapes[i];
        const Shape& b = *before_.shapes[i];
        changed = &a != &b && (a.kind != b.kind || a.text != b.text || a.rgb != b.rgb || a.fontSize != b.fontSize || a.outline != b.outline ||
                               a.outlineRgb != b.outlineRgb || a.boxW != b.boxW || a.boxH != b.boxH || a.alignH != b.alignH ||
                               a.alignV != b.alignV || a.pts[0].x != b.pts[0].x || a.pts[0].y != b.pts[0].y);
    }
    if (changed) doc.PushUndo(before_);
    editIndex_ = -1;
    Changed();
}

void Canvas::StyleChanged() {
    if (editing_) {
        ApplyTextStyle(draft_);
        MeasureDraft();
        PlaceIme();
    }
    Changed();
}

void Canvas::StepTextSize(int dir) {
    textSize = geo::StepFontSize(textSize, dir);
    StyleChanged();
}

// ---------------------------------------------------------------- keyboard

bool Canvas::KeyDown(UINT vk, bool ctrl, bool shift) {
    if (editing_) {
        std::wstring& t = draft_.text;
        caret_ = std::min(caret_, t.size());
        auto isLow = [&](size_t i) { return i < t.size() && t[i] >= 0xDC00 && t[i] <= 0xDFFF; };
        switch (vk) {
        case VK_ESCAPE:
            CommitText();
            return true;
        case VK_RETURN:
            if (ctrl) CommitText();
            return true;   // plain Enter arrives as a character and inserts a line break
        case VK_BACK:
            if (caret_ > 0) {
                size_t n = (caret_ >= 2 && isLow(caret_ - 1)) ? 2 : 1;
                t.erase(caret_ - n, n);
                caret_ -= n;
            }
            break;
        case VK_DELETE:
            if (caret_ < t.size()) t.erase(caret_, isLow(caret_ + 1) ? 2 : 1);
            break;
        case VK_LEFT:
            if (caret_ > 0) caret_ -= (caret_ >= 2 && isLow(caret_ - 1)) ? 2 : 1;
            break;
        case VK_RIGHT:
            if (caret_ < t.size()) caret_ += isLow(caret_ + 1) ? 2 : 1;
            break;
        case VK_HOME:
            while (caret_ > 0 && t[caret_ - 1] != L'\n') --caret_;
            break;
        case VK_END:
            while (caret_ < t.size() && t[caret_] != L'\n') ++caret_;
            break;
        case 'V':
            if (ctrl && OpenClipboard(hwnd)) {
                if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
                    if (auto* p = (const wchar_t*)GlobalLock(h)) {
                        std::wstring s = p;
                        GlobalUnlock(h);
                        s.erase(std::remove(s.begin(), s.end(), L'\r'), s.end());
                        CloseClipboard();
                        InsertText(s);
                        return true;
                    }
                }
                CloseClipboard();
            }
            return true;
        case 'Z':
        case 'Y':
            if (!ctrl) return true;
            CommitText();
            if (vk == 'Z' && !shift) Undo();
            else Redo();
            return true;
        default:
            return !ctrl;   // typing keys belong to the text; Ctrl shortcuts fall through to the host
        }
        MeasureDraft();
        PlaceIme();
        Changed();
        return true;
    }
    if (ctrl && vk == 'Z') {
        if (shift) Redo();
        else Undo();
        return true;
    }
    if (ctrl && vk == 'Y') {
        Redo();
        return true;
    }
    if (vk == VK_ESCAPE) {
        if (drag_ == Drag::Create || drag_ == Drag::TextBox || drag_ == Drag::TextPress) {
            drag_ = Drag::None;
            Changed();
            return true;
        }
        if (sel_ >= 0) {
            Deselect();
            return true;
        }
        return false;
    }
    if (sel_ >= 0 && sel_ < (int)doc.cur.shapes.size() && drag_ == Drag::None) {
        if (vk == VK_DELETE || vk == VK_BACK) {
            DocState before = doc.cur;
            doc.cur.shapes.erase(doc.cur.shapes.begin() + sel_);
            doc.PushUndo(before);
            sel_ = -1;
            Changed();
            return true;
        }
        if (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN) {
            const float step = shift ? 10.f : 1.f;
            const float dx = vk == VK_LEFT ? -step : vk == VK_RIGHT ? step : 0, dy = vk == VK_UP ? -step : vk == VK_DOWN ? step : 0;
            DocState before = doc.cur;
            doc.cur.shapes[(size_t)sel_] = std::make_shared<const Shape>(geo::Translate(*doc.cur.shapes[(size_t)sel_], dx, dy));
            doc.PushUndo(before);
            Changed();
            return true;
        }
    }
    return false;
}

bool Canvas::Char(wchar_t ch) {
    if (!editing_) return false;
    if (ch == L'\r') InsertText(L"\n");
    else if (ch >= 32 && ch != 127) InsertText(std::wstring(1, ch));
    return true;
}

// ---------------------------------------------------------------- drawing

void Canvas::DrawShapes(UiRes& r) {
    renderer.DrawAll(r, doc.cur);
    if (drag_ == Drag::Create || editing_) renderer.Draw(r, draft_);
}

void Canvas::DrawUi(UiRes& r) {
    DrawGuide(r);
    auto* dc = r.dc;
    const float px = 1.f / zoom;
    const D2D1_COLOR_F accent = Rgb(kAccent);
    if (sel_ >= 0 && sel_ < (int)doc.cur.shapes.size()) {
        const Shape& s = *doc.cur.shapes[(size_t)sel_];
        if (!geo::IsSegment(s.kind)) {
            D2D1_RECT_F b = geo::Bounds(s);
            const float g = 3.f * uiScale * px;
            b = D2D1::RectF(b.left - g, b.top - g, b.right + g, b.bottom + g);
            dc->DrawRectangle(b, r.Color(Rgb(0xFFFFFF, 0.9f)), std::max(1.f, uiScale) * px);
            dc->DrawRectangle(b, r.Color(accent), std::max(1.f, uiScale) * px, DashStroke());
        }
        const float hr = 4.f * uiScale * px;
        for (auto& h : Handles(s)) {
            auto e = D2D1::Ellipse(h.pos, hr, hr);
            dc->FillEllipse(e, r.Color(Rgb(0xFFFFFF)));
            dc->DrawEllipse(e, r.Color(accent), std::max(1.f, uiScale) * px);
        }
    }
    if (PreviewMark()) {   // what a click would place; the layer keeps overlapping strokes from doubling up
        const Shape s = MarkAt(hover_);
        dc->PushLayer(D2D1::LayerParameters(geo::Bounds(s), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), 0.6f), nullptr);
        renderer.Draw(r, s);
        dc->PopLayer();
    }
    if (drag_ == Drag::TextBox) {
        const D2D1_RECT_F b = geo::RectOf(start_, boxEnd_);
        dc->DrawRectangle(b, r.Color(Rgb(0xFFFFFF, 0.9f)), px);
        dc->DrawRectangle(b, r.Color(accent), px, DashStroke());
    }
    if (editing_) {
        D2D1_RECT_F b = geo::Box(draft_);
        const float g = 4.f * uiScale * px;
        b = D2D1::RectF(b.left - g, b.top - g, b.right + g, b.bottom + g);
        dc->DrawRectangle(b, r.Color(Rgb(0xFFFFFF, 0.9f)), px);
        dc->DrawRectangle(b, r.Color(accent), px, DashStroke());
        const float hr = 4.f * uiScale * px;
        for (auto& hd : Handles(draft_)) {
            auto e = D2D1::Ellipse(hd.pos, hr, hr);
            dc->FillEllipse(e, r.Color(Rgb(0xFFFFFF)));
            dc->DrawEllipse(e, r.Color(accent), std::max(1.f, uiScale) * px);
        }
        float h = 0;
        const D2D1_POINT_2F c = CaretPos(h);
        dc->DrawLine(c, Pt(c.x, c.y + h), r.Color(Rgb(draft_.rgb)), std::max(1.f, 1.5f * uiScale) * px);
    }
}

// ---------------------------------------------------------------- toolbars

namespace {
struct ToolButton {
    Tool tool;
    Icon icon;
    S tip;
};
const ToolButton kToolButtons[] = {
    { Tool::Pen, Icon::Pen, S::ToolPen },          { Tool::Highlighter, Icon::Highlighter, S::ToolHighlighter },
    { Tool::Rect, Icon::Rect, S::ToolRect },       { Tool::Ellipse, Icon::Ellipse, S::ToolEllipse },
    { Tool::Arrow, Icon::Arrow, S::ToolArrow },    { Tool::Line, Icon::Line, S::ToolLine },
    { Tool::Text, Icon::Text, S::ToolText },       { Tool::Mosaic, Icon::Mosaic, S::ToolMosaic },
    { Tool::Number, Icon::Number, S::ToolNumber }, { Tool::Cross, Icon::Cross, S::ToolCross },
    { Tool::Check, Icon::Check, S::ToolCheck },    { Tool::Eraser, Icon::Eraser, S::ToolEraser },
    { Tool::Crop, Icon::Crop, S::ToolCrop },
};
}   // namespace

const wchar_t* ToolButtonTip(int id) {
    for (auto& t : kToolButtons)
        if (id == barid::ToolBase + (int)t.tool) return T(t.tip);
    switch (id) {
    case barid::Ruler: return T(S::ToolRuler);
    case barid::Protractor: return T(S::ToolProtractor);
    case barid::Undo: return T(S::Undo);
    case barid::Redo: return T(S::Redo);
    default: return nullptr;
    }
}

void AddToolButtons(Toolbar& bar, bool withCrop) {
    for (auto& t : kToolButtons) {
        if (t.tool == Tool::Crop && !withCrop) continue;
        const int id = barid::ToolBase + (int)t.tool;
        bar.Add(id, t.icon, ToolButtonTip(id));
    }
    bar.AddSeparator();
    bar.Add(barid::Ruler, Icon::Ruler, ToolButtonTip(barid::Ruler));
    bar.Add(barid::Protractor, Icon::Protractor, ToolButtonTip(barid::Protractor));
    bar.AddSeparator();
    bar.Add(barid::Undo, Icon::Undo, ToolButtonTip(barid::Undo));
    bar.Add(barid::Redo, Icon::Redo, ToolButtonTip(barid::Redo));
}

void RetitleBar(Toolbar& bar, const wchar_t* (*own)(int id)) {
    for (auto& it : bar.items) {
        if (it.separator) continue;
        if (const wchar_t* t = ToolButtonTip(it.id)) it.tip = t;
        else if (const wchar_t* o = own ? own(it.id) : nullptr) it.tip = o;
    }
}

void SyncBars(Toolbar& main, Toolbar& props, Canvas& c) {
    const Tool t = c.tool();
    for (auto& it : main.items) {
        if (it.separator) continue;
        if (it.id >= barid::ToolBase && it.id < barid::ToolBase + (int)Tool::Count) it.toggled = it.id - barid::ToolBase == (int)t;
        else if (it.id == barid::Ruler) it.toggled = c.guide() == Guide::Ruler;
        else if (it.id == barid::Protractor) it.toggled = c.guide() == Guide::Protractor;
        else if (it.id == barid::Undo) it.enabled = c.doc.CanUndo() || c.EditingText();
        else if (it.id == barid::Redo) it.enabled = c.doc.CanRedo();
    }
    std::vector<TbItem> items;
    auto push = [&](TbItem i) { items.push_back(i); };
    if (t == Tool::Mosaic) {
        TbItem a{ barid::MosaicBrush, Icon::Pen, T(S::MosaicBrush) };
        a.toggled = c.mosaicBrush;
        push(a);
        TbItem b{ barid::MosaicBlur, Icon::Blur, T(S::MosaicBlur) };
        b.toggled = c.mosaicBlur;
        push(b);
        TbItem sep;
        sep.separator = true;
        push(sep);
    }
    if (t == Tool::Text) {
        TbItem dn{ barid::FontSmaller, Icon::None, T(S::FontSmaller) };
        dn.label = L"−";
        dn.enabled = c.textSize > geo::kMinFontSize;
        push(dn);
        TbItem sz{ barid::FontSize, Icon::None, T(S::FontSize) };
        sz.label = std::to_wstring((int)std::lround(c.textSize));
        sz.minWidth = 44.f;
        push(sz);
        TbItem up{ barid::FontLarger, Icon::None, T(S::FontLarger) };
        up.label = L"+";
        up.enabled = c.textSize < geo::kMaxFontSize;
        push(up);
        TbItem sep;
        sep.separator = true;
        push(sep);
        const S htips[3] = { S::AlignLeft, S::AlignCenter, S::AlignRight }, vtips[3] = { S::AlignTop, S::AlignMiddle, S::AlignBottom };
        const Icon hicons[3] = { Icon::AlignLeft, Icon::AlignCenter, Icon::AlignRight }, vicons[3] = { Icon::AlignTop, Icon::AlignMiddle, Icon::AlignBottom };
        for (int i = 0; i < 3; ++i) {
            TbItem a{ barid::AlignHBase + i, hicons[i], T(htips[i]) };
            a.toggled = c.textAlignH == i;
            push(a);
        }
        push(sep);
        for (int i = 0; i < 3; ++i) {
            TbItem a{ barid::AlignVBase + i, vicons[i], T(vtips[i]) };
            a.toggled = c.textAlignV == i;
            push(a);
        }
        push(sep);
        const S tips[4] = { S::OutlineNone, S::OutlineThin, S::OutlineMedium, S::OutlineThick };
        static const float rings[4] = { -1.f, 1.5f, 3.f, 4.5f };
        for (int i = 0; i < 4; ++i) {
            TbItem o{ barid::OutlineBase + i, Icon::None, T(tips[i]) };
            o.ring = rings[i];
            o.toggled = c.textOutline == i;
            push(o);
        }
    } else if (Canvas::HasSizes(t)) {
        const S tips[3] = { S::SizeThin, S::SizeMedium, S::SizeThick };
        for (int i = 0; i < 3; ++i) {
            TbItem d{ barid::SizeBase + i, Icon::None, T(tips[i]) };
            d.dot = 5.f + i * 4.f;
            d.toggled = c.Style(t).size == i;
            push(d);
        }
    }
    if (Canvas::HasColors(t)) {
        TbItem sep;
        sep.separator = true;
        push(sep);
        for (int i = 0; i < 8; ++i) {
            TbItem s{ barid::ColorBase + i, Icon::None, L"" };
            s.swatch = true;
            s.rgb = Canvas::kPalette[i];
            s.toggled = c.Style(t).color == i;
            push(s);
        }
    }
    if (t == Tool::Text && c.textOutline > 0) {
        TbItem sep;
        sep.separator = true;
        push(sep);
        for (int i = 0; i < 8; ++i) {
            TbItem s{ barid::OutlineColorBase + i, Icon::None, T(S::OutlineColor) };
            s.swatch = s.hollow = true;
            s.rgb = Canvas::kPalette[i];
            s.toggled = c.outlineColor == i;
            push(s);
        }
    }
    props.items = std::move(items);
    props.visible = !props.items.empty();
}

bool HandleBarClick(int id, Canvas& c) {
    const Tool t = c.tool();
    if (id >= barid::ToolBase && id < barid::ToolBase + (int)Tool::Count) {
        const Tool want = (Tool)(id - barid::ToolBase);
        c.SetTool(want == t ? Tool::None : want);   // clicking the active tool switches back to select / move
        return true;
    }
    if (id == barid::Ruler) { c.ToggleGuide(Guide::Ruler); return true; }
    if (id == barid::Protractor) { c.ToggleGuide(Guide::Protractor); return true; }
    if (id == barid::Undo) { c.Undo(); return true; }
    if (id == barid::Redo) { c.Redo(); return true; }
    if (id >= barid::SizeBase && id < barid::SizeBase + 3) {
        c.Style(t).size = id - barid::SizeBase;
        c.StyleChanged();
        return true;
    }
    if (id >= barid::ColorBase && id < barid::ColorBase + 8) {
        c.Style(t).color = id - barid::ColorBase;
        c.StyleChanged();
        return true;
    }
    if (id == barid::FontSmaller || id == barid::FontLarger) {
        c.StepTextSize(id == barid::FontLarger ? 1 : -1);
        return true;
    }
    if (id >= barid::OutlineBase && id < barid::OutlineBase + 4) {
        c.textOutline = id - barid::OutlineBase;
        c.StyleChanged();
        return true;
    }
    if (id >= barid::OutlineColorBase && id < barid::OutlineColorBase + 8) {
        c.outlineColor = id - barid::OutlineColorBase;
        c.StyleChanged();
        return true;
    }
    if (id >= barid::AlignHBase && id < barid::AlignHBase + 3) {
        c.textAlignH = id - barid::AlignHBase;
        c.StyleChanged();
        return true;
    }
    if (id >= barid::AlignVBase && id < barid::AlignVBase + 3) {
        c.textAlignV = id - barid::AlignVBase;
        c.StyleChanged();
        return true;
    }
    if (id == barid::MosaicBrush) { c.mosaicBrush = !c.mosaicBrush; c.StyleChanged(); return true; }
    if (id == barid::MosaicBlur) { c.mosaicBlur = !c.mosaicBlur; c.StyleChanged(); return true; }
    return false;
}
