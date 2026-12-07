#include "common.h"
#include "overlay/select.h"

RectI RectFromPoints(int x0, int y0, int x1, int y1) {
    return { std::min(x0, x1), std::min(y0, y1), std::max(x0, x1) + 1, std::max(y0, y1) + 1 };
}

Grip HitGrip(const RectI& s, int x, int y, int tol) {
    if (s.empty()) return Grip::None;
    if (x < s.l - tol || x >= s.r + tol || y < s.t - tol || y >= s.b + tol) return Grip::None;
    bool nl = std::abs(x - s.l) <= tol, nr = std::abs(x - (s.r - 1)) <= tol;
    bool nt = std::abs(y - s.t) <= tol, nb = std::abs(y - (s.b - 1)) <= tol;
    if (nl && nr) (x - s.l <= (s.r - 1) - x) ? nr = false : nl = false;   // tiny selection: nearest edge wins
    if (nt && nb) (y - s.t <= (s.b - 1) - y) ? nb = false : nt = false;
    if (nl && nt) return Grip::LT;
    if (nr && nt) return Grip::RT;
    if (nl && nb) return Grip::LB;
    if (nr && nb) return Grip::RB;
    if (nl) return Grip::L;
    if (nr) return Grip::R;
    if (nt) return Grip::T;
    if (nb) return Grip::B;
    return s.contains(x, y) ? Grip::Move : Grip::None;
}

RectI DragGrip(const RectI& s, Grip g, int dx, int dy, const RectI& bounds) {
    RectI r = s;
    if (g == Grip::None) return r;
    if (g == Grip::Move) {
        dx = std::clamp(dx, std::min(0, bounds.l - s.l), std::max(0, bounds.r - s.r));
        dy = std::clamp(dy, std::min(0, bounds.t - s.t), std::max(0, bounds.b - s.b));
        return { s.l + dx, s.t + dy, s.r + dx, s.b + dy };
    }
    const bool L = g == Grip::L || g == Grip::LT || g == Grip::LB;
    const bool R = g == Grip::R || g == Grip::RT || g == Grip::RB;
    const bool T = g == Grip::T || g == Grip::LT || g == Grip::RT;
    const bool B = g == Grip::B || g == Grip::LB || g == Grip::RB;
    if (L) r.l += dx;
    if (R) r.r += dx;
    if (T) r.t += dy;
    if (B) r.b += dy;
    // Dragging an edge past the opposite one flips the rectangle around the fixed edge pixel.
    if (r.l >= r.r) {
        int a = r.r - 1, b = r.l + 1;
        r.l = a;
        r.r = b;
    }
    if (r.t >= r.b) {
        int a = r.b - 1, b = r.t + 1;
        r.t = a;
        r.b = b;
    }
    r.l = std::clamp(r.l, bounds.l, bounds.r - 1);
    r.t = std::clamp(r.t, bounds.t, bounds.b - 1);
    r.r = std::clamp(r.r, r.l + 1, bounds.r);
    r.b = std::clamp(r.b, r.t + 1, bounds.b);
    return r;
}

RectI BoundsOfPoints(const std::vector<POINT>& pts) {
    if (pts.empty()) return {};
    RectI r{ pts[0].x, pts[0].y, pts[0].x + 1, pts[0].y + 1 };
    for (auto& p : pts) {
        r.l = std::min<int>(r.l, p.x);
        r.t = std::min<int>(r.t, p.y);
        r.r = std::max<int>(r.r, p.x + 1);
        r.b = std::max<int>(r.b, p.y + 1);
    }
    return r;
}

bool PointInPolygon(const std::vector<POINT>& poly, double x, double y) {
    bool in = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        double xi = poly[i].x, yi = poly[i].y, xj = poly[j].x, yj = poly[j].y;
        if (((yi > y) != (yj > y)) && (x < (xj - xi) * (y - yi) / (yj - yi) + xi)) in = !in;
    }
    return in;
}

int NearestRect(const std::vector<RectI>& rects, double x, double y) {
    int best = -1;
    double bestD = 0;
    for (size_t i = 0; i < rects.size(); ++i) {
        const RectI& r = rects[i];
        const double dx = x < r.l ? r.l - x : x >= r.r ? x - r.r : 0;   // half-open, like contains()
        const double dy = y < r.t ? r.t - y : y >= r.b ? y - r.b : 0;
        const double d = dx * dx + dy * dy;
        if (best < 0 || d < bestD) {
            best = (int)i;
            bestD = d;
        }
    }
    return best;
}

void KeepInside(float& x, float& y, float w, float h, const RectI& area) {
    x = std::max((float)area.l, std::min(x, area.r - w));
    y = std::max((float)area.t, std::min(y, area.b - h));
}
