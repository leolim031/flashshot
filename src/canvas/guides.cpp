#include "common.h"
#include "canvas/guides.h"

namespace guide {

static const float kDeg = 3.14159265358979f / 180.f;

D2D1_POINT_2F ToLocal(const RulerGuide& g, D2D1_POINT_2F p) {
    const float c = std::cos(g.angle * kDeg), s = std::sin(g.angle * kDeg);
    const float dx = p.x - g.c.x, dy = p.y - g.c.y;
    return D2D1::Point2F(dx * c + dy * s, -dx * s + dy * c);
}

D2D1_POINT_2F FromLocal(const RulerGuide& g, D2D1_POINT_2F uv) {
    const float c = std::cos(g.angle * kDeg), s = std::sin(g.angle * kDeg);
    return D2D1::Point2F(g.c.x + uv.x * c - uv.y * s, g.c.y + uv.x * s + uv.y * c);
}

bool InRuler(const RulerGuide& g, D2D1_POINT_2F p) {
    const D2D1_POINT_2F l = ToLocal(g, p);
    return std::fabs(l.x) <= g.halfLen && std::fabs(l.y) <= g.halfThick;
}

int RulerSide(const RulerGuide& g, D2D1_POINT_2F p, float reach) {
    const D2D1_POINT_2F l = ToLocal(g, p);
    if (std::fabs(l.x) > g.halfLen + reach) return 0;
    const float d = std::fabs(l.y) - g.halfThick;
    if (d <= 0 || d > reach) return 0;
    return l.y < 0 ? -1 : 1;
}

D2D1_POINT_2F SnapToRuler(const RulerGuide& g, D2D1_POINT_2F p, int side, float halfStroke) {
    D2D1_POINT_2F l = ToLocal(g, p);
    l.y = (side < 0 ? -1.f : 1.f) * (g.halfThick + halfStroke);
    return FromLocal(g, l);
}

bool InArc(const ArcGuide& g, D2D1_POINT_2F p) { return std::hypot(p.x - g.c.x, p.y - g.c.y) <= g.radius; }

bool NearArc(const ArcGuide& g, D2D1_POINT_2F p, float reach) {
    const float d = std::hypot(p.x - g.c.x, p.y - g.c.y) - g.radius;
    return d > 0 && d <= reach;
}

D2D1_POINT_2F SnapToArc(const ArcGuide& g, D2D1_POINT_2F p, float halfStroke) {
    const float dx = p.x - g.c.x, dy = p.y - g.c.y;
    const float d = std::hypot(dx, dy);
    const float r = g.radius + halfStroke;
    if (d < 1e-3f) return D2D1::Point2F(g.c.x + r, g.c.y);
    return D2D1::Point2F(g.c.x + dx / d * r, g.c.y + dy / d * r);
}

}   // namespace guide
