#include "common.h"
#include "canvas/shape.h"

void Document::PushUndo(const DocState& before) {
    undo_.push_back(before);
    if (undo_.size() > 200) undo_.erase(undo_.begin());
    redo_.clear();
}

bool Document::Undo() {
    if (undo_.empty()) return false;
    redo_.push_back(cur);
    cur = undo_.back();
    undo_.pop_back();
    return true;
}

bool Document::Redo() {
    if (redo_.empty()) return false;
    undo_.push_back(cur);
    cur = redo_.back();
    redo_.pop_back();
    return true;
}

void Document::Reset(const DocState& s) {
    cur = s;
    undo_.clear();
    redo_.clear();
}

namespace geo {

float Dist(D2D1_POINT_2F a, D2D1_POINT_2F b) { return std::hypot(a.x - b.x, a.y - b.y); }

float DistToSegment(D2D1_POINT_2F p, D2D1_POINT_2F a, D2D1_POINT_2F b) {
    const float vx = b.x - a.x, vy = b.y - a.y;
    const float len2 = vx * vx + vy * vy;
    if (len2 <= 1e-6f) return Dist(p, a);
    const float t = std::clamp(((p.x - a.x) * vx + (p.y - a.y) * vy) / len2, 0.f, 1.f);
    return Dist(p, Pt(a.x + t * vx, a.y + t * vy));
}

D2D1_RECT_F RectOf(D2D1_POINT_2F a, D2D1_POINT_2F b) {
    return D2D1::RectF(std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y));
}

bool IsStroke(ShapeKind k) { return k == ShapeKind::Pen || k == ShapeKind::Highlight || k == ShapeKind::MosaicPen; }
bool IsSegment(ShapeKind k) { return k == ShapeKind::Line || k == ShapeKind::Arrow; }
bool IsBox(ShapeKind k) {
    return k == ShapeKind::Rect || k == ShapeKind::Ellipse || k == ShapeKind::MosaicRect || k == ShapeKind::Image || k == ShapeKind::Text ||
           IsMark(k);
}
bool IsMark(ShapeKind k) { return k == ShapeKind::Cross || k == ShapeKind::Check; }

std::array<D2D1_POINT_2F, 3> CheckPoints(const Shape& s) {
    if (s.pts.size() < 2) return {};
    const D2D1_POINT_2F a = s.pts[0], b = s.pts[1];
    auto at = [&](float u, float v) { return Pt(a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * v); };
    return { at(0.f, 0.52f), at(0.37f, 0.9f), at(1.f, 0.1f) };
}

D2D1_RECT_F Box(const Shape& s) {
    if (s.pts.empty()) return {};
    if (s.kind == ShapeKind::Number) {
        const float r = s.width / 2;
        return D2D1::RectF(s.pts[0].x - r, s.pts[0].y - r, s.pts[0].x + r, s.pts[0].y + r);
    }
    D2D1_RECT_F b = D2D1::RectF(s.pts[0].x, s.pts[0].y, s.pts[0].x, s.pts[0].y);
    for (auto& p : s.pts) {
        b.left = std::min(b.left, p.x);
        b.top = std::min(b.top, p.y);
        b.right = std::max(b.right, p.x);
        b.bottom = std::max(b.bottom, p.y);
    }
    return b;
}

static bool HasStrokeWidth(ShapeKind k) {
    return IsStroke(k) || IsSegment(k) || k == ShapeKind::Rect || k == ShapeKind::Ellipse || IsMark(k);
}

D2D1_RECT_F Bounds(const Shape& s) {
    D2D1_RECT_F b = Box(s);
    if (s.kind == ShapeKind::Text) {
        const float o = TextOutlineWidth(s);
        return D2D1::RectF(b.left - o, b.top - o, b.right + o, b.bottom + o);
    }
    if (HasStrokeWidth(s.kind)) {
        float h = s.width / 2;
        if (s.kind == ShapeKind::Arrow) h = std::max(h, s.width * 2.2f);   // arrow head is wider than the shaft
        b = D2D1::RectF(b.left - h, b.top - h, b.right + h, b.bottom + h);
    }
    return b;
}

static bool InRect(const D2D1_RECT_F& r, D2D1_POINT_2F p, float grow) {
    return p.x >= r.left - grow && p.x <= r.right + grow && p.y >= r.top - grow && p.y <= r.bottom + grow;
}

bool Hit(const Shape& s, D2D1_POINT_2F p, float tol) {
    if (s.pts.empty()) return false;
    const float reach = s.width / 2 + tol;
    switch (s.kind) {
    case ShapeKind::Pen:
    case ShapeKind::Highlight:
    case ShapeKind::MosaicPen:
        if (!InRect(Box(s), p, reach)) return false;
        if (s.pts.size() == 1) return Dist(p, s.pts[0]) <= reach;
        for (size_t i = 1; i < s.pts.size(); ++i)
            if (DistToSegment(p, s.pts[i - 1], s.pts[i]) <= reach) return true;
        return false;
    case ShapeKind::Line:
    case ShapeKind::Arrow:
        return s.pts.size() >= 2 && DistToSegment(p, s.pts[0], s.pts[1]) <= std::max(reach, s.kind == ShapeKind::Arrow ? s.width + tol : 0.f);
    case ShapeKind::Rect: {
        const D2D1_RECT_F b = Box(s);
        if (!InRect(b, p, reach)) return false;
        const bool inner = p.x > b.left + reach && p.x < b.right - reach && p.y > b.top + reach && p.y < b.bottom - reach;
        return !inner;
    }
    case ShapeKind::Ellipse: {
        const D2D1_RECT_F b = Box(s);
        const float cx = (b.left + b.right) / 2, cy = (b.top + b.bottom) / 2;
        const float rx = (b.right - b.left) / 2, ry = (b.bottom - b.top) / 2;
        const float dx = p.x - cx, dy = p.y - cy;
        const float ox = rx + reach, oy = ry + reach;
        if ((dx * dx) / (ox * ox) + (dy * dy) / (oy * oy) > 1.f) return false;
        const float ix = rx - reach, iy = ry - reach;
        if (ix <= 0 || iy <= 0) return true;
        return (dx * dx) / (ix * ix) + (dy * dy) / (iy * iy) >= 1.f;
    }
    case ShapeKind::Number:
        return Dist(p, s.pts[0]) <= reach;
    case ShapeKind::Check: {
        if (s.pts.size() < 2) return false;
        const auto c = CheckPoints(s);
        return DistToSegment(p, c[0], c[1]) <= reach || DistToSegment(p, c[1], c[2]) <= reach;
    }
    case ShapeKind::Cross: {
        if (s.pts.size() < 2) return false;
        const D2D1_POINT_2F a = s.pts[0], b = s.pts[1];
        return DistToSegment(p, a, b) <= reach || DistToSegment(p, Pt(a.x, b.y), Pt(b.x, a.y)) <= reach;
    }
    case ShapeKind::Text:
    case ShapeKind::MosaicRect:
    case ShapeKind::Image:
        return InRect(Box(s), p, tol);
    }
    return false;
}

int HitTop(const DocState& d, D2D1_POINT_2F p, float tol) {
    for (int i = (int)d.shapes.size() - 1; i >= 0; --i)
        if (!d.shapes[(size_t)i]->locked && Hit(*d.shapes[(size_t)i], p, tol)) return i;
    return -1;
}

Shape Translate(const Shape& s, float dx, float dy) {
    Shape r = s;
    for (auto& p : r.pts) {
        p.x += dx;
        p.y += dy;
    }
    return r;
}

Shape MapBox(const Shape& s, const D2D1_RECT_F& from, const D2D1_RECT_F& to) {
    const bool box = s.kind == ShapeKind::Text && s.boxW > 0;
    if ((s.kind == ShapeKind::Text && !box) || s.kind == ShapeKind::Number) return Translate(s, to.left - from.left, to.top - from.top);
    Shape r = s;
    if (box) {
        const D2D1_RECT_F n = RectOf(Pt(to.left, to.top), Pt(to.right, to.bottom));
        r.boxW = std::max(n.right - n.left, std::max(4.f, s.fontSize));
        r.boxH = n.bottom - n.top;
        r.pts = { Pt(n.left, n.top), Pt(n.left + r.boxW, n.bottom) };
        return r;
    }
    const float fw = from.right - from.left, fh = from.bottom - from.top;
    const float sx = fw > 1e-3f ? (to.right - to.left) / fw : 1.f;
    const float sy = fh > 1e-3f ? (to.bottom - to.top) / fh : 1.f;
    for (auto& p : r.pts) {
        p.x = to.left + (p.x - from.left) * sx;
        p.y = to.top + (p.y - from.top) * sy;
    }
    if (IsMark(s.kind)) {
        const float before = std::min(std::fabs(fw), std::fabs(fh));
        const float after = std::min(std::fabs(to.right - to.left), std::fabs(to.bottom - to.top));
        if (before > 1e-3f) r.width = std::max(1.f, s.width * after / before);
    }
    return r;
}

Shape ResizeAboutCentre(const Shape& s, float longSide) {
    const D2D1_RECT_F b = Box(s);
    const float w = b.right - b.left, h = b.bottom - b.top, m = std::max(w, h);
    if (m <= 1e-3f) return s;
    const float f = longSide / m, cx = (b.left + b.right) / 2, cy = (b.top + b.bottom) / 2;
    return MapBox(s, b, D2D1::RectF(cx - w * f / 2, cy - h * f / 2, cx + w * f / 2, cy + h * f / 2));
}

D2D1_POINT_2F Constrain(ShapeKind k, D2D1_POINT_2F p0, D2D1_POINT_2F p1) {
    const float dx = p1.x - p0.x, dy = p1.y - p0.y;
    if (IsSegment(k)) {
        const float len = std::hypot(dx, dy);
        if (len < 1e-3f) return p1;
        const float step = 3.14159265f / 4;
        const float a = std::round(std::atan2(dy, dx) / step) * step;
        return Pt(p0.x + std::cos(a) * len, p0.y + std::sin(a) * len);
    }
    const float m = std::max(std::fabs(dx), std::fabs(dy));
    return Pt(p0.x + (dx < 0 ? -m : m), p0.y + (dy < 0 ? -m : m));
}

int NextNumber(const DocState& d) {
    int n = 0;
    for (auto& s : d.shapes)
        if (s->kind == ShapeKind::Number) n = std::max(n, s->number);
    return n + 1;
}

float TextOffsetY(const Shape& s, float textHeight) {
    if (s.kind != ShapeKind::Text || s.boxW <= 0 || s.pts.size() < 2) return 0.f;
    const float spare = s.pts[1].y - s.pts[0].y - textHeight;
    return spare > 0 ? spare * std::min<int>(s.alignV, 2) / 2.f : 0.f;
}

float TextOutlineWidth(const Shape& s) {
    if (s.kind != ShapeKind::Text || s.outline <= 0) return 0.f;
    return std::max(1.f, s.fontSize * s.outline);
}

static const float kFontSizes[] = { 8, 10, 12, 14, 16, 18, 20, 24, 28, 32, 36, 40, 48, 56, 64, 72, 96, 128, 160, 200, 256, 320, 400 };

float StepFontSize(float cur, int dir) {
    if (dir > 0) {
        for (float v : kFontSizes)
            if (v > cur + 0.5f) return v;
        return kMaxFontSize;
    }
    if (dir < 0) {
        for (int i = (int)std::size(kFontSizes) - 1; i >= 0; --i)
            if (kFontSizes[i] < cur - 0.5f) return kFontSizes[i];
        return kMinFontSize;
    }
    return cur;
}

float WheelFontSize(float cur, float notches) {
    float v = std::round(cur * std::pow(1.1f, notches));
    if (notches > 0) v = std::max(v, std::round(cur) + std::ceil(notches));
    else if (notches < 0) v = std::min(v, std::round(cur) + std::floor(notches));
    return std::clamp(v, kMinFontSize, kMaxFontSize);
}

}   // namespace geo
